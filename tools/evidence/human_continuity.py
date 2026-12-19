"""Print JSON lines for guest human height jumps, then totals. Use --changes for all switches.
Pass one guest enemy-motion JSONL and optionally --host HOST_JSONL. The v1 companion
is discovered beside the guest trace. A class describes evidence, never culpability.
"""
import argparse
import json
import struct
from bisect import bisect_left
from collections import Counter, defaultdict
from pathlib import Path

ROW = struct.Struct("<IIQQQIBBH")
CHECK = ("unknown unmatched registration cursor route controller death movement admission "
         "participant permit hierarchy clock-owner clock-busy clock-time receive-busy rig "
         "queue-epoch scratch life revoked no-hold cache-busy no-cache cache-stream "
         "cache-body cache-epoch clock-order timeline expired held-submit held-resolve required host-program").split()
RESET = "unknown clear identity native-marker rig-change handback denied".split()
GAP = ("none admission permit clock receive-busy rig-wait queue-reset empty future-only "
       "stale torn submit commit gap-pose").split()


def companion(path, stats):
    path = Path(path)
    ext = path.with_name(path.name.replace(".enemy-motion.", ".human-continuity.v1.")).with_suffix(".bin")
    if ext == path or not ext.exists():
        return
    prev = (0, -1)
    with ext.open("rb") as f:
        while buf := f.read(ROW.size):
            if len(buf) < ROW.size:
                stats["short tail"] += 1
                break
            batch, index, us, control, stamp, epoch, check, gap, seal = ROW.unpack(buf)
            if (batch, index) <= prev or seal != 0x4843 or check >= len(CHECK) or gap >= len(GAP):
                stats["invalid tail"] += 1
                break
            prev = (batch, index)
            yield prev, us, control or None, stamp, epoch, CHECK[check], GAP[gap]


def draws(path, host, stats):
    extra = iter(()) if host else companion(path, stats)
    pending = next(extra, None)
    with open(path, "rb") as f:
        for line in f:
            if not line.endswith(b"\n"):
                stats["short motion tail"] += 1
                break
            batch = json.loads(line)
            heights = {k: [p, n] for k, p, n in batch.get("rigPostureHeights", [])}
            ai = {v["draw"]: v for v in batch.get("humanPresentation", [])}
            root = {v["draw"]: v for v in batch.get("hostRootDraws", [])}
            shots = {v[0] for v in batch.get("humanDraws", []) if v[-1]}
            for k, d in enumerate(batch["draws"]):
                a = batch["actors"][d[0]]
                if a[9] != "human" or bool(a[10]) != host:
                    continue
                ref = (batch["batch"], k)
                while pending and pending[0] < ref:
                    stats["unmatched companion"] += 1
                    pending = next(extra, None)
                control, stamp, epoch, check, gap = None, 0, 0, "unknown", "none"
                if pending and pending[0] == ref:
                    if pending[1] == d[2] and d[3]:
                        control, stamp, epoch, check, gap = pending[2:]
                        stats["companion rows"] += 1
                    else:
                        stats["timestamp or life mismatch"] += 1
                    pending = next(extra, None)
                h, r = ai.get(k, {}), root.get(k, {})
                anim = h.get("animation", {})
                source = ("host" if anim.get("peer") else "local") if anim.get("completed") else None
                flags = h.get("localAiFlags", 0) if h.get("aiSampleTick") else None
                yield dict(life=tuple(a[:9]+[a[15]]), parts=(*a[11:15], control), frame=d[1],
                           us=d[2], tick=h.get("drawTick"), visible=bool(d[3] and d[4] and d[5]),
                           alive=bool(d[3]), root=d[5], heights=heights.get(k), source=source,
                           seq=anim.get("sequence"), capture=anim.get("captureUs"), owner=r.get("owner"),
                           signed=r.get("signedBy"), look=(r.get("guestLook") or None, r.get("hostLook") or None),
                           stance=h.get("hostStance"), flags=flags, shot=k in shots, cover=h.get("coverHandle"),
                           move=h.get("localAiMove") or None, hostGen=r.get("hostGeneration"),
                           rootCapture=r.get("captureUs"), epoch=epoch, stamp=stamp, check=check, gap=gap)
    if pending:
        stats["unmatched companion"] += 1 + sum(1 for _ in extra)


def distance(a, b):
    if a and b:
        return max(abs(x-y) for x, y in zip(a, b))
    return 0


def adjacent(a, b):
    return (a["visible"] and b["visible"] and a["life"] == b["life"] and
            b["frame"] == a["frame"]+1 and 0 < b["us"]-a["us"] <= 100000)


def changes(a, b):
    names = ("body", "handle", "rig", "model", "controller", "source")
    return [name for name, x, y in zip(names, (*a["parts"], a["source"]), (*b["parts"], b["source"]))
            if x and y and x != y]


def jump(a, b):
    return adjacent(a, b) and distance(a["heights"], b["heights"]) > .20


class Host:
    """Use the sender's own capture clock, never subtract the two machines' ticks."""
    def __init__(self, rows):
        self.samples = defaultdict(list)
        self.by_sequence = defaultdict(list)
        for h in rows:
            if not h["visible"] or not h["heights"]:
                continue
            key = h["life"][:9]
            self.samples[key].append(h)
            if h["seq"] and h["capture"]:
                self.by_sequence[key, h["seq"], h["capture"]].append(h)
        self.times = {}
        for key, group in self.samples.items():
            group.sort(key=lambda h: h["us"])
            self.times[key] = [h["us"] for h in group]

    def match(self, g):
        key = (*g["life"][:8], g["hostGen"])
        if not all(key[6:]) or key not in self.samples:
            return None
        exact = self.by_sequence.get((key, g["seq"], g["capture"]), [])
        if len(exact) == 1:
            return exact[0], "command"
        stamp = g["rootCapture"]
        if not stamp:
            return None
        times = self.times[key]
        target = times[0] + ((stamp-times[0]+2**31) % 2**32 - 2**31)
        n = bisect_left(times, target)
        options = [j for j in (n-1, n) if 0 <= j < len(times) and abs(times[j]-target) <= 25000]
        if not options:
            return None
        j = min(options, key=lambda k: abs(times[k]-target))
        if (times[-1]-times[0] >= 2**31 or (j and times[j-1] == times[j])
                or (j+1 < len(times) and times[j+1] == times[j])):
            return None
        return self.samples[key][j], "near root capture"


def protection(a, b):
    for row in (a, b):
        if (row["signed"] or row["owner"] in ("signed", "attached", "reaction", "physics", "dead")
                or row["move"] or row["shot"] or (row["flags"] or 0) & 24 or row["check"] == "participant"):
            return "combat or participant"
    if any(x and y and x != y for x, y in zip(a["look"], b["look"])):
        return "look change"
    if a["stance"] and b["stance"] and a["stance"] != b["stance"]:
        return "signed stance change"
    if a["flags"] is not None and b["flags"] is not None and (a["flags"] ^ b["flags"]) & 2:
        return "combat change"
    if a["flags"] is not None and b["flags"] is not None and (a["flags"] ^ b["flags"]) & 4:
        return "cover change"
    if a["cover"] is not None and b["cover"] is not None and a["cover"] != b["cover"]:
        return "cover anchor change"


def classify(a, b, matched):
    change = changes(a, b)
    reason = protection(a, b)
    if reason:
        return "d", reason
    if all(matched):
        p, q = [x[0] for x in matched]
        if adjacent(p, q) and jump(p, q) and not changes(p, q):
            delta = lambda r, s: [y-x for x, y in zip(r["heights"], s["heights"])]
            if distance(delta(a, b), delta(p, q)) <= .15:
                return ("d", "corresponding host step") if all(x[1] == "command" for x in matched) else ("e", "possible host step")
    if any(k != "source" for k in change):
        return "a", "observed component change"
    if "source" not in change:
        return "e", "no verified source switch"
    local = a if a["source"] == "local" else b
    if (local["check"] in ("cache-stream", "queue-epoch", "no-cache", "rig") and local.get("newLoss")
            and local["reset"][0] not in ("handback", "denied")):
        return "b", "reset with history refusal"
    if local["check"] in ("hierarchy", "permit", "cache-busy", "scratch", "controller", "registration",
                          "movement", "expired", "required", "admission", "clock-owner", "timeline", "held-submit"):
        return "c", "other source refusal"
    return "e", "source changed, cause unresolved"


def pair(rows, i):
    a, b = rows[i-1:i+1]
    if not jump(a, b) or not set(changes(a, b)) - {"source"}:
        return
    for j in range(i+1, len(rows)):
        p, q = rows[j-1:j+1]
        if (not adjacent(p, q) or q["us"]-b["us"] > 250000
                or set(changes(p, q)) - {"source"}):
            break
        if jump(p, q) and (p["source"], q["source"]) == ("local", "host"):
            return dict(frame=q["frame"], ms=round((q["us"]-b["us"])/1000, 2),
                        residual=round(distance(a["heights"], q["heights"]), 3))


def brief(r):
    return {key: r.get(key) for key in ("frame", "tick", "us", "root", "heights", "parts", "source",
            "seq", "epoch", "reset", "check", "gap", "candidate", "candidateGap", "newLoss", "owner", "signed", "stance", "look", "cover",
            "move", "shot", "flags", "hostGen")}


def report(guest, host, stats, switches=False, paired=False):
    groups = defaultdict(list)
    for g in guest:
        groups[g["life"]].append(g)
    for life, rows in groups.items():
        rows.sort(key=lambda x: (x["frame"], x["us"]))
        epochs = set()
        last_host = None
        for i, b in enumerate(rows):
            if not b["alive"]:
                last_host = None
                epochs.clear()
                continue
            if not b["source"] and b["check"] != "unknown":
                b["candidate"] = b["check"]
                b["check"] = "unknown"
                b["candidateGap"] = b["gap"]
                b["gap"] = "none"
            if b["epoch"] and b["source"]:
                epochs.add(b["epoch"])
            stamp = b["stamp"]
            if stamp and stamp >> 32 in epochs and 0 < stamp & 15 < len(RESET):
                b["reset"] = [RESET[stamp & 15], stamp >> 32, (stamp >> 4) & 0xfffffff]
            if b["source"] == "local" and b.get("reset") and last_host and last_host["stamp"] != stamp:
                b["newLoss"] = True
            if b["source"] == "host":
                last_host = b
            if not i or not rows[i-1]["alive"]:
                continue
            a = rows[i-1]
            changed = changes(a, b)
            if changed:
                stats.update(changed)
            is_jump = jump(a, b)
            if not is_jump and not (switches and changed):
                continue
            paired_return = pair(rows, i)
            if paired and not paired_return:
                continue
            matches = [host.match(r) for r in (a, b)]
            kind, why = classify(a, b, matches)
            if not adjacent(a, b):
                kind, why = "e", "nonconsecutive or hidden"
            stats["class "+kind] += 1
            stats["height jumps"] += int(is_jump)
            stats["matched returns"] += int(bool(paired_return))
            stats["rows"] += 1
            context = [[x["frame"], x["tick"], x["root"], x["heights"], x["source"]]
                       for x in rows[max(0, i-12):i+25] if abs(x["us"]-b["us"]) <= 150000 and x["visible"]]
            yield dict(life=life, frame=b["frame"], jump=is_jump, changes=changed, classification=kind,
                       evidence=why, before=brief(a), after=brief(b), pairedReturn=paired_return,
                       host=[None if not m else [m[1], brief(m[0])] for m in matches], context=context)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("guest")
    ap.add_argument("--host")
    view = ap.add_mutually_exclusive_group()
    view.add_argument("--changes", action="store_true", help="also print non-jump switches")
    view.add_argument("--paired", action="store_true", help="component jumps with local-to-host return within 250 ms")
    args = ap.parse_args()
    stats = Counter()
    host = Host(draws(args.host, True, stats) if args.host else [])
    for row in report(draws(args.guest, False, stats), host, stats, args.changes, args.paired):
        print(json.dumps(row, separators=(",", ":")))
    print(json.dumps({"totals": stats}))


if __name__ == "__main__":
    main()
