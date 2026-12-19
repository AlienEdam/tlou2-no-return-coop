"""Compare rescue-alignment.v2 recordings. A and B follow argument order."""
import argparse
import bisect
import collections
import json
import math
from pathlib import Path
import struct

ROW = struct.Struct("<23Q2I8f32s64s")
FIELDS = ("utc tick frame press sequence clip age detail scope grab spawner owner copy variant "
          "hostBoot joinBoot encounter sample op parent caller order loss role flags phase").split()
ROLES = ("helper", "victim", "infected")
STAGES = ("asked", "issued", "finished", "readback")
LOCAL, REJECTED, CLOCK_OFFER = 128, 512, 2048
THRESHOLDS = (10, 20, 40)


def decode(v):
    r = dict(zip(FIELDS, v))
    r["event"], r["reason"] = [s.rstrip(b"\0").decode() for s in v[-2:]]
    if r["role"] > 3 or not all(r[k] for k in ("utc", "grab", "order", "hostBoot", "joinBoot")):
        raise ValueError("invalid row identity")
    if not r["press"] and not (r["flags"] & CLOCK_OFFER and r["event"] in ("send", "receive")
                               and r["detail"] == 1 and r["role"] == 3 and r["sequence"]):
        raise ValueError("invalid clock offer")
    if r["event"] == "press":
        r["tap"] = r["detail"] or r["press"]
    flags, p = r["flags"], v[26:33]
    if flags & (1 | 32 | 64):
        r["space"] = "local" if flags & LOCAL else "world"
        if flags & (1 | 32):
            if not all(map(math.isfinite, p[:3])):
                raise ValueError("invalid position")
            r["position"] = p[:3]
        if flags & (1 | 64):
            if not .5 < sum(q*q for q in p[3:]) < 1.5:
                raise ValueError("invalid rotation")
            r["rotation"] = p[3:]
        if flags & 1:
            r["pose"] = p
    return r


def key(r):
    return tuple(r[k] for k in ("hostBoot", "joinBoot", "encounter", "grab", "press",
                                "spawner", "owner", "copy", "variant"))


def unpack_mask(data, n, checksum, counts=b""):
    value = 2166136261
    for byte in data+counts:
        value = ((value ^ byte)*16777619) & 0xffffffff
    if value != checksum:
        raise ValueError("batch checksum")
    row = bytearray(ROW.size)
    payload = bytearray()
    pos = 0
    try:
        for _ in range(n):
            for base in range(0, ROW.size, 8):
                mask = data[pos]
                pos += 1
                while mask:
                    bit = mask & -mask
                    row[base + bit.bit_length()-1] = data[pos]
                    pos += 1
                    mask ^= bit
            payload.extend(row)
    except IndexError as exc:
        raise ValueError("short batch") from exc
    if pos != len(data):
        raise ValueError("extra batch bytes")
    return payload


TAG2_KINDS = (
    "asked","issued","finished","readback","body",
    "draw","script","unbound","binding break","clip",
    "projection","layer","fade","infected receive","infected sent",
    "infected received","infected packet","stock entry body","owner read mask","saved result",
    "local intro","local reference","copy plan","start gate","signed intro",
    "intro guard draw","reserved","press","receive","send",
    "publish","selected clip","signed reference","post input","post rejected",
    "post animation","post hold","ordinary outcome","permission","cached receive",
    "partner receive","owner","cached owner","permission refusal","buffered input",
    "buffer upper","cache blocked","cache decision","writer selection","permission recheck",
    "traversal permission","other",
)
LOSS_KINDS = TAG2_KINDS + ("helper root", "helper begin", "helper dispatch")
TABLES = {tag: (names, struct.Struct(f"<{len(names)}Q"))
          for tag, names in ((2, TAG2_KINDS), (3, LOSS_KINDS))}


def read(path):
    groups = collections.defaultdict(list)
    info = dict(rows=0, batches=0, lost=0, capped=False)
    with Path(path).open("rb") as f:
        end = f.seek(0, 2)
        f.seek(0)
        while f.tell() < end:
            start = f.tell()
            try:
                header = ROW.unpack(f.read(ROW.size))
                n = header[4]
                encoding = header[-1].rstrip(b"\0")
                packed = encoding == b"mask1"
                if encoding and not packed:
                    raise ValueError("unknown batch encoding")
                if (header[-2].rstrip(b"\0") != b"alignment-v2" or not 0 <= n <= 8192+14500+384
                        or header[21]*(1 if packed else ROW.size) != start):
                    raise ValueError("invalid batch header")
                size = header[6] if packed else n*ROW.size
                if not n*40 <= size <= n*360:
                    raise ValueError("invalid batch length")
                data = f.read(size)
                tag = header[22]
                if tag not in (0, 1) and tag not in TABLES:
                    raise ValueError("unknown loss table")
                counts = f.read(TABLES[tag][1].size) if tag in TABLES else b""
                footer = ROW.unpack(f.read(ROW.size))
                if (footer[-2].rstrip(b"\0") != b"committed-v2" or footer[4] != n
                        or footer[21] != header[21] or footer[-1][-8:] != struct.pack("<Q", n)):
                    raise ValueError("missing commit marker")
                if packed:
                    if footer[5:7] != header[5:7] or footer[-1][:56].rstrip(b"\0") != encoding:
                        raise ValueError("inconsistent batch footer")
                    if tag in TABLES or footer[22] >= 2:
                        if tag not in TABLES or footer[22]!=tag or footer[3]!=1:
                            raise ValueError("invalid final loss table")
                        names, table = TABLES[tag]
                        losses = dict(zip(names, table.unpack(counts)))
                    data = unpack_mask(data, n, header[5], counts)
                if not n and not (packed and footer[22] in (1,2,3) and footer[3]==1):
                    raise ValueError("invalid empty batch")
                batch = [decode(v) for v in ROW.iter_unpack(data)]
            except (struct.error, ValueError) as exc:
                if not info["batches"]:
                    raise ValueError("no complete v2 batch") from exc
                info["warning"] = f"ignored {end-start} uncommitted or damaged bytes"
                break
            if packed and footer[22] in TABLES:
                info.update(lostByKind=losses, edgeLoss=footer[8], lateEdges=footer[9],
                            afterCap=footer[10], writeFailed=footer[11], entityBusy=footer[12],
                            missedBindings=footer[13], lostRows=sum(losses.values()))
            if footer[22] in (1,2,3):
                info.update(busy=footer[17],full=footer[18],historyOverflow=footer[19],
                            idleFiltered=footer[20],closed=bool(footer[3]))
            for r in batch:
                groups[key(r)].append(r)
            info.update(rows=info["rows"]+n, batches=info["batches"]+1,
                        lost=footer[7], capped=bool(footer[24] & 16))
    if not info["batches"]:
        raise ValueError("empty file")
    for rows in groups.values():
        rows.sort(key=lambda r: r["order"])
    return groups, info


def bounds(a, b):
    # Only authenticated, uniquely paired transmissions. A send precedes
    # dispatch and the receive time is sampled on entry to the decoder.
    def delays(src, dst):
        sent = collections.defaultdict(list)
        for r in src:
            if r["event"] == "send":
                sent[key(r), r["sequence"], r["detail"], r["age"]].append(r["utc"])
        for r in dst:
            if r["event"] == "receive" and r["role"] == 3:
                stamps = sent[key(r), r["sequence"], r["detail"], r["age"]]
                if len(stamps) == 1:
                    yield r["utc"]-stamps[0]
    ab, ba = list(delays(a, b)), list(delays(b, a))
    if not ab or not ba or -min(ba) > min(ab):
        return None
    return -min(ba), min(ab)


def relative(pose, origin):
    x, y, z, w = origin[3:]
    yaw = math.atan2(2*(w*y+x*z), 1-2*(x*x+y*y))
    dx, dy, dz = (v-u for v, u in zip(pose[:3], origin))
    c, s = math.cos(yaw), math.sin(yaw)
    return c*dx-s*dz, dy, s*dx+c*dz


def starts(rows):
    attempts = [r for r in rows if r["event"] in ("start gate", "signed intro", "local intro")]
    for i, r in enumerate(attempts):
        if r["reason"] == "accepted":
            late = i > 0 or r["clip"] != r["detail"]
            return dict(state="late" if late else "applied", frame=r["frame"], sequence=r["sequence"],
                        firstSequence=attempts[0]["sequence"], clip=r["clip"], phase=r["phase"])
    return dict(state="unknown", gates=[r["reason"] for r in attempts])


def agrees(r, draw):
    if r["flags"] & LOCAL or "position" not in r:
        return False
    if math.dist(r["position"], draw["position"]) > .005:
        return False
    return "rotation" not in r or abs(sum(x*y for x, y in zip(r["rotation"], draw["rotation"]))) >= .99984


def trace(rows, draw):
    # Include the previous body even when the display lags by a sample.
    # Serial order is local observation order. Pose agreement is not causality.
    role = draw["role"]
    recent = []
    seen_draws = 0
    for r in reversed(rows):
        if r["order"] > draw["order"]:
            continue
        if draw["utc"]-r["utc"] > 800000:
            break
        if r["role"] == role:
            if r["event"] in ("binding break", "unbound"):
                break
            seen_draws += r["event"] == "draw"
            if seen_draws == 3:
                break
        recent.append(r)
    recent.reverse()
    ops = collections.defaultdict(list)
    evidence = dict(writer="candidates", candidates=[], bodies=[], rig=[], timeline=[])
    bodies = []
    for r in recent:
        if r["role"] != role:
            continue
        event = r["event"]
        if event in STAGES and r["op"]:
            ops[r["op"]].append(r)
        elif event not in ("body", "draw"):
            continue
        item = dict(order=r["order"], frame=r["frame"], ms=(r["utc"]-draw["utc"])/10000,
                    event=event, matches=agrees(r, draw), loss=r["loss"])
        if "position" in r:
            item.update(position=r["position"], space=r.get("space", "world"))
        if "rotation" in r:
            item["rotation"] = r["rotation"]
        if event in STAGES:
            item.update(op=r["op"], name=r["reason"], rejected=bool(r["flags"] & REJECTED))
        else:
            item["sample"] = r["sample"]
        if event == "body":
            bodies.append(r)
            evidence["bodies"].append(item)
        evidence["timeline"].append(item)
    for body, item in zip(bodies, evidence["bodies"]):
        item["firstDraw"] = next((dict(frame=s["frame"], sample=s["sample"]) for s in recent
            if s["order"] > body["order"] and s["role"] == role and s["event"] == "draw"
            and "pose" in s and agrees(body, s)), None)
    for n, chain in ops.items():
        r = chain[0]
        evidence["candidates"].append(dict(op=n, parent=r["parent"], caller=hex(r["caller"]),
            name=r["reason"], frame=r["frame"], stages=[s["event"] for s in chain],
            matches=[s["event"] for s in chain if agrees(s, draw)]))
        if r["reason"] == "rig commit":
            evidence["rig"].append(n)
    # Only one root and its single nested rig can establish this link.
    # An earlier loss outside this interval does not taint later evidence.
    if len(ops) != 2 or len(evidence["rig"]) != 1 or not bodies:
        return evidence
    root, rig = ops.values()
    for chain in (root, rig):
        r = chain[0]
        if ([s["event"] for s in chain] != list(STAGES)
                or any(s["flags"] & (REJECTED | LOCAL) for s in chain)
                or any((s["reason"], s["parent"], s["caller"]) != (r["reason"], r["parent"], r["caller"]) for s in chain)
                or not agrees(chain[1], draw) or not agrees(chain[-1], draw)):
            return evidence
    r = root[0]
    body = bodies[-1]
    if (not r["parent"] and rig[0]["op"] == evidence["rig"][0] and rig[0]["parent"] == r["op"]
            and root[1]["order"] < rig[0]["order"] < rig[-1]["order"] < root[2]["order"]
            and root[-1]["order"] < body["order"] < draw["order"] and body["sample"] == draw["sample"]
            and agrees(body, draw) and all(s["loss"] == r["loss"] for s in recent if s["order"] >= r["order"])
            and all(s["order"] < r["order"] or s is draw for s in recent if s["role"] == role and s["event"] == "draw")):
        evidence["writer"] = f'{r["reason"]} #{r["op"]} ({hex(r["caller"])})'
    return evidence


class Track:
    def __init__(self, rows):
        self.rows = rows
        self.frames = {}
        self.missing = []
        self.steps = []
        self.traces = {}
        self.previous = {}
        last = {}
        for r in rows:
            if not r["sample"]:
                continue
            frame = self.frames.setdefault(r["sample"], dict(at=r["utc"], sample=r["sample"], frame=r["frame"], roles={}))
            i = r["role"]
            if r["event"] in ("binding break", "unbound"):
                last.pop(i, None)
                self.missing.append((r["sample"], ROLES[i], r["event"]))
            if r["event"] != "draw" or "pose" not in r or r["flags"] & LOCAL:
                continue
            frame["roles"][i] = r
            if i in last:
                prev = last[i]
                self.previous[r["order"]] = prev
                cm = math.dist(prev["position"], r["position"])*100
                if cm > 15.0001:
                    self.steps.append(dict(role=ROLES[i], samples=[prev["sample"], r["sample"]],
                                           frames=[prev["frame"], r["frame"]], cm=round(cm, 3),
                                           interrupted=r["sample"] != prev["sample"]+1, evidence=self.writer(r)))
            last[i] = r
        for f in self.frames.values():
            for i in range(3):
                if i not in f["roles"]:
                    self.missing.append((f["sample"], ROLES[i], "missing draw"))

    def writer(self, draw):
        if draw["order"] not in self.traces:
            self.traces[draw["order"]] = trace(self.rows, draw)
        return self.traces[draw["order"]]

    def relative_steps(self):
        previous = {}
        for frame in self.frames.values():
            roles = frame["roles"]
            for i in (0, 1):
                if i not in roles or 2 not in roles:
                    previous.pop(i, None)
                    continue
                p = relative(roles[i]["pose"], roles[2]["pose"])
                sample = frame["sample"]
                if i in previous and previous[i][0]+1 == sample:
                    cm = 100*math.dist(p, previous[i][1])
                    if cm > 15.0001:
                        yield dict(role=ROLES[i], samples=[sample-1, sample], cm=round(cm, 3),
                                   player=self.writer(roles[i]), infected=self.writer(roles[2]))
                previous[i] = sample, p

    def summary(self):
        return dict(start=starts(self.rows), localSteps=self.steps, relativeSteps=list(self.relative_steps()), missing=self.missing,
                    losses=max((r["loss"] for r in self.rows), default=0))


def intervals(a, b, clock):
    # Each pair is nearest in one direction on a closed interval bounded
    # by adjacent timestamp midpoints and the 40 ms distance limit. Use
    # doubled ticks so half-tick boundaries survive FILETIME arithmetic.
    lo, hi = (2*t for t in clock)
    for left, right, reverse in ((a, b, False), (b, a, True)):
        times = [r["at"] for r in right]
        low, high = (-hi, -lo) if reverse else (lo, hi)
        for x in left:
            t = x["at"]
            begin = bisect.bisect_left(times, t+low//2-400000)
            stop = bisect.bisect_right(times, t+(high+1)//2+400000)
            for j in range(begin, stop):
                u = times[j]
                start = max(low, 2*(u-t-400000), times[j-1]+u-2*t if j else low)
                end = min(high, 2*(u-t+400000), times[j+1]+u-2*t if j+1 < len(times) else high)
                if start <= end:
                    yield (right[j], x, -end, -start) if reverse else (x, right[j], start, end)


def first(hits, clock):
    if clock is None:
        return dict(state="unknown", reason="no consistent two-way clock bounds")
    if not hits:
        return dict(state="not observed")
    lo, hi = (2*t for t in clock)

    def rank(h, offset):
        x, y = h[:2]
        return max(2*x["at"], 2*y["at"]-offset), x["sample"], y["sample"]

    initial = [h for h in hits if h[2] == lo]
    uncertain = dict(state="unknown", reason="first crossing depends on clock offset")
    if not initial:
        return uncertain
    winner = min(initial, key=lambda h: rank(h, lo))
    x, y = winner[:2]
    through = lo
    for left, right in sorted((h[2], h[3]) for h in hits if h[0] is x and h[1] is y):
        if left > through:
            return uncertain
        through = max(through, right)
    if through < hi:
        return uncertain
    # Difference of two max(A, B-offset) functions is monotone, so both
    # endpoints of every competitor interval prove the entire range.
    for h in hits:
        if any(rank(h, k) < rank(winner, k) for k in h[2:4]):
            return uncertain
    return dict(state="first observed", samples=[x["sample"], y["sample"]],
                frames=[x["frame"], y["frame"]], cm=round(winner[4], 3))


def compare(tracks, clock):
    a, b = tracks
    fs = [sorted(t.frames.values(), key=lambda f: f["at"]) for t in tracks]
    valid = clock is not None and all(fs)
    pairs = list(intervals(*fs, clock)) if valid else []
    presses = [[r["utc"] for r in t.rows if r["event"] == "press"] for t in tracks]
    # Clip the eligible offset interval to the observed press. With no
    # physical edge use the marked history boundary on each seat.
    def eligible(x, y, l, h):
        if presses[0] and x["at"] < min(presses[0]):
            h = min(h, 2*(y["at"]-min(presses[0])))
        if presses[1] and y["at"] < min(presses[1]):
            l = max(l, 2*(min(presses[1])-x["at"]))
        return l, h

    result = {}
    for metric, roles in (("world", range(3)), ("relative", range(2))):
        result[metric] = {}
        for i in roles:
            needed = (i, 2) if metric == "relative" else (i,)
            hits, coverage = [], []
            for x, y, l, h in pairs:
                if not all(k in f["roles"] for f in (x, y) for k in needed):
                    continue
                if not any(presses) and all(f["roles"][i]["flags"] & 8 for f in (x, y)):
                    continue
                l, h = eligible(x, y, l, h)
                if l > h:
                    continue
                coverage.append((l, h))
                p, q = x["roles"], y["roles"]
                if metric == "world":
                    cm = 100*math.dist(p[i]["position"], q[i]["position"])
                else:
                    cm = 100*math.dist(relative(p[i]["pose"], p[2]["pose"]), relative(q[i]["pose"], q[2]["pose"]))
                if cm > 10.0001:
                    hits.append((x, y, l, h, cm))
            covered = False
            if clock and coverage:
                through = 2*clock[0]
                for left, right in sorted(coverage):
                    if left > through:
                        break
                    through = max(through, right)
                    if through >= 2*clock[1]:
                        covered = True
                        break
            by_threshold = result[metric][ROLES[i]] = {}
            for threshold in THRESHOLDS:
                entry = first([h for h in hits if h[4] > threshold+.0001], clock)
                if clock and not covered:
                    entry = dict(state="unknown", reason="no corresponding draws")
                by_threshold[threshold] = entry
                if entry["state"] != "first observed":
                    continue
                evidence, names = {}, []
                for seat, track, sample in zip("AB", tracks, entry["samples"]):
                    for role in needed:
                        draw = track.frames[sample]["roles"][role]
                        prev = track.previous.get(draw["order"])
                        label = seat+" "+ROLES[role]
                        evidence[label] = track.writer(draw)
                        if not prev or prev["sample"]+1 != sample:
                            names.append("candidates")
                        elif not agrees(prev, draw):
                            name = evidence[label]["writer"]
                            names.append(label+" "+name if name != "candidates" else name)
                entry.update(writer=names[0] if len(names) == 1 else "candidates", evidence=evidence)
    return result


def analyze(a, b):
    pools = collections.defaultdict(lambda: [[], []])
    for seat, groups in enumerate((a, b)):
        for k, rows in groups.items():
            pools[k[:2]][seat].extend(rows)
    clocks = {k: bounds(*v) for k, v in pools.items()}
    for k in sorted(a.keys() | b.keys()):
        if not k[4]:  # signed hold clock samples are not attempts
            continue
        tracks = Track(a.get(k, [])), Track(b.get(k, []))
        record = dict(key=k, A=tracks[0].summary(), B=tracks[1].summary())
        if k not in a or k not in b:
            yield dict(record, state="unpaired")
            continue
        clock = clocks[k[:2]]
        if (not (a[k][0]["flags"] ^ b[k][0]["flags"]) & 4
                or any(len({r["scope"] for r in t.rows}) != 1 for t in tracks)):
            clock = None
        record["offsetRangeMs"] = [v/10000 for v in clock] if clock else None
        yield dict(record, **compare(tracks, clock))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--json", type=Path)
    p.add_argument("--timeline", type=Path, help="all raw rows, including unpaired attempts, in local order")
    args = p.parse_args()
    a, ha = read(args.a)
    b, hb = read(args.b)
    results = dict(A=ha, B=hb, rescues=list(analyze(a, b)))
    print("A", ha, "B", hb)
    for record in results["rescues"]:
        print("grab", record["key"][3], "press", record["key"][4],
              "clock range ms", record.get("offsetRangeMs") or record.get("state", "unknown"))
        for seat in "AB":
            summary = record[seat]
            print(seat, summary["start"]["state"], "missing", len(summary["missing"]))
            for step in summary["localSteps"]:
                print("  step", step["role"], step["frames"], step["cm"], "cm", step["evidence"]["writer"])
        for metric in ("world", "relative"):
            for name, entries in record.get(metric, {}).items():
                print(metric, name, *(f'{cm}cm {e.get("frames", e["state"])} {e.get("writer", "")}' for cm, e in entries.items()))
    if args.timeline:
        with args.timeline.open("w", encoding="utf8") as out:
            for seat, groups in zip("AB", (a, b)):
                for rows in groups.values():
                    for r in rows:
                        print(json.dumps(dict(r, seat=seat)), file=out)
    if args.json:
        args.json.write_text(json.dumps(results, indent=2)+"\n", encoding="utf8")


if __name__ == "__main__":
    main()
