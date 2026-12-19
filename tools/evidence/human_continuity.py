"""Print JSON lines for guest human height jumps, then totals. Use --changes for all switches.
Pass one guest enemy-motion JSONL and optionally --host HOST_JSONL. The v1 companion
is discovered beside the guest trace. A class describes evidence, never culpability.
Null means unconfirmed. Overlap bins list affirmative observations only. History
includes a new reset or a recorded refusal. Only loss requires both and a compatible gap.
The final check and first gap are independent. Receiver numbers are one-based.
"""
import argparse
import json
import struct
from bisect import bisect_left
from collections import Counter, defaultdict
from pathlib import Path

ROW = struct.Struct("<IIQQQIBBH")
EXT = struct.Struct("<IBBH")
COMMANDS = ("unknown", "direct", "interpolated", "advanced")
CHECK = ("unknown unmatched registration cursor route controller death movement admission "
         "participant permit hierarchy clock-owner clock-busy clock-time receive-busy rig "
         "queue-epoch scratch life revoked no-hold cache-busy no-cache cache-stream "
         "cache-body cache-epoch clock-order timeline expired held-submit held-resolve required host-program empty-queue").split()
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
            stream = receiver = None
            commands = 0
            if seal == 0x4844:
                tail = f.read(EXT.size)
                if len(tail) < EXT.size:
                    stats["short tail"] += 1
                    break
                stream, receiver, commands, seal = EXT.unpack(tail)
                if commands >= len(COMMANDS) or receiver > 32 or stream > 0xfffffff:
                    stats["invalid tail"] += 1
                    break
            if (batch, index) <= prev or seal != 0x4843 or check >= len(CHECK) or gap >= len(GAP):
                stats["invalid tail"] += 1
                break
            prev = (batch, index)
            final = CHECK[check]
            if stream is None and final in ("held-resolve", "required"):
                final = "legacy-retry-unknown"
            yield prev, us, control or None, stamp, epoch, final, GAP[gap], stream or None, receiver or None, COMMANDS[commands]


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
                stream = receiver = None
                commands = "unknown"
                if pending and pending[0] == ref:
                    if pending[1] == d[2] and d[3]:
                        control, stamp, epoch, check, gap, stream, receiver, commands = pending[2:]
                        stats["companion rows"] += 1
                    else:
                        stats["timestamp or life mismatch"] += 1
                    pending = next(extra, None)
                h, r = ai.get(k, {}), root.get(k, {})
                anim = h.get("animation", {})
                source = ("host" if anim.get("peer") else "local") if anim.get("completed") else None
                flags = h.get("localAiFlags") if h.get("aiSampleTick") else None
                yield dict(life=tuple(a[:9]+[a[15]]), parts=(*a[11:15], control), frame=d[1],
                           us=d[2], tick=h.get("drawTick"), visible=bool(d[3] and d[4] and d[5]),
                           alive=bool(d[3]), root=d[5], heights=heights.get(k), source=source,
                           seq=anim.get("sequence"), capture=anim.get("captureUs"), owner=r.get("owner"),
                           afterSequence=anim.get("afterSequence"), afterCaptureUs=anim.get("afterCaptureUs"),
                           commands=commands, fallback=anim.get("fallback"),
                           alpha=anim.get("alpha"), fallbacks=anim.get("fallbacks"), stream=stream, receiver=receiver,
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

    def endpoints(self, g):
        key = (*g["life"][:8], g["hostGen"])
        def unique(seq, capture):
            hits = self.by_sequence.get((key, seq, capture), [])
            if all(key[6:]) and len(hits) == 1:
                return hits[0]
        return unique(g["seq"], g["capture"]), unique(g.get("afterSequence"), g.get("afterCaptureUs"))

    def match(self, g):
        key = (*g["life"][:8], g["hostGen"])
        if not all(key[6:]) or key not in self.samples:
            return None
        first, second = self.endpoints(g)
        if first or second:
            if g.get("afterSequence") or g.get("afterCaptureUs"):
                # Even two endpoint matches do not give us a measured intermediate rig.
                return first or second, "approximate blend endpoint"
            if g["source"] != "host" or not first["source"] or mixed(g) or mixed(first):
                return first, "approximate command"
            if g.get("commands", "unknown") == "unknown":
                return first, "unknown"
            return first, "command"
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


def mixed(r):
    return (r.get("fallback") or r.get("commands") in ("interpolated", "advanced") or
            r.get("afterSequence") or r.get("afterCaptureUs") or
            {"held pose", "recovery blend"}.intersection(r.get("fallbacks") or ()))


def query(row, bit):
    flags = row["flags"]
    if flags is not None and (flags & bit or not flags & 32):
        return bool(flags & bit)
    return None


def action(a, b):
    for row in (a, b):
        if (row["signed"] or row["owner"] in ("signed", "reaction", "physics")
                or row["move"] or row["shot"] or (row["flags"] or 0) & 24 or row["check"] == "participant"):
            return "combat or participant"
    # Protected also means stale, stationary or unreadable. Look IDs identify appearance.
    if {a["stance"], b["stance"]} == {2, 3}:
        return "signed stance change"
    for bit, name in ((2, "combat"), (4, "cover")):
        if {query(a, bit), query(b, bit)} == {False, True}:
            return name+" change"
    if (a["cover"] is not None and b["cover"] is not None and a["cover"] != b["cover"]
            and all(query(r, 4) is True for r in (a, b))):
        return "cover anchor change"


def host_step(a, b, matched):
    if all(matched):
        p, q = [x[0] for x in matched]
        if jump(p, q) and not changes(p, q):
            delta = lambda r, s: [y-x for x, y in zip(r["heights"], s["heights"])]
            if distance(delta(a, b), delta(p, q)) <= .15:
                return "corresponding host step" if all(x[1] == "command" for x in matched) else "possible host step"


def generation_conflict(a, b):
    return a["hostGen"] and b["hostGen"] and a["hostGen"] != b["hostGen"]


def observe_reset(row, previous):
    stamp = row["stamp"]
    if stamp & 8:
        row["resetUnknown"] = "contended or out of range"
        return
    if not 0 < stamp & 15 < len(RESET):
        return
    reason, epoch, revision = RESET[stamp & 15], stamp >> 32, (stamp >> 4) & 0xfffffff
    if not row["source"]:
        row["candidateReset"] = [reason, epoch, revision]
        return
    if epoch != row["epoch"]:
        row["otherBindingReset"] = [reason, epoch, revision]
        return
    row["reset"] = [reason, epoch, revision]
    if (not previous or not adjacent(previous, row) or not previous["source"] or not epoch or not row.get("receiver")
            or previous.get("receiver") != row["receiver"]
            or previous["epoch"] != epoch or previous["stamp"] & 8 or not previous.get("stream")
            or not previous["stream"] < revision == row.get("stream")
            or revision <= ((previous["stamp"] >> 4) & 0xfffffff)):
        return
    row["advancedReset"] = True
    if generation_conflict(previous, row):
        return
    # A busy receiver, expired permit, rig mismatch or rejected submission says nothing
    # about whether the initial list was empty. A cache check alone is insufficient.
    if (previous["source"] == "host" and row["source"] == "local" and
            reason not in ("handback", "denied") and
            ((row["check"] == "empty-queue" and row["gap"] == "none") or
             (row["gap"] in ("empty", "queue-reset") and row["check"] in ("no-cache", "cache-stream")))):
        row["newLoss"] = True


def classify(a, b, change, activity, step):
    if not adjacent(a, b):
        return "e", "nonconsecutive or hidden"
    if generation_conflict(a, b):
        return "e", "same-life attribution unknown: host generation changed"
    if activity:
        return "d", activity
    if step:
        return "e", step
    if any(k != "source" for k in change):
        return "a", "observed component change"
    if "source" not in change:
        return "e", "no verified source switch"
    local = a if a["source"] == "local" else b
    if b.get("newLoss"):
        return "b", "same-binding reset and history refusal"
    if local["check"] in ("hierarchy", "permit", "cache-busy", "scratch", "controller", "registration",
                          "movement", "expired", "admission", "clock-owner", "timeline", "held-submit",
                          "held-resolve", "receive-busy", "clock-busy"):
        return "c", "observed local refusal"
    return "e", "source changed, cause unresolved"


def components(a, b, change, activity):
    refused = [r for r in (a, b) if r["source"] == "local" and r["check"] not in
               ("unknown", "host-program", "legacy-retry-unknown")]
    # None is unobserved. Counts are positive evidence, never counts of proven causes.
    body = "body" in change if a["parts"][0] and b["parts"][0] else None
    component = True if set(change)-{"source"} else (False if all(a["parts"]+b["parts"]) else None)
    return dict(body=body, component=component,
                reset=b.get("advancedReset"), refusal=True if refused else None,
                history=True if b.get("advancedReset") or refused else None,
                loss=b.get("newLoss"),
                action=activity or None)


def count_jump(stats, flags):
    for name, value in flags.items():
        stats["jump "+name] += int(bool(value))
    for key in ("body", "component", "history", "action"):
        if flags[key] is None:
            stats["jump "+key+" unconfirmed"] += 1
    for part, prefix in (("component", "overlap "), ("body", "body overlap ")):
        positive = "+".join(k for k in (part, "history", "action") if flags[k])
        stats[prefix+(positive or "none")] += 1


def pair(rows, i):
    a, b = rows[i-1:i+1]
    if generation_conflict(a, b) or not jump(a, b) or not set(changes(a, b)) - {"source"}:
        return
    for j in range(i+1, len(rows)):
        p, q = rows[j-1:j+1]
        if (not adjacent(p, q) or generation_conflict(p, q) or q["us"]-b["us"] > 250000
                or set(changes(p, q)) - {"source"}):
            break
        if jump(p, q) and (p["source"], q["source"]) == ("local", "host"):
            return dict(frame=q["frame"], animation=animation(q), ms=round((q["us"]-b["us"])/1000, 2),
                        residual=round(distance(a["heights"], q["heights"]), 3))


def animation(r):
    return {key: r.get(key) for key in ("seq", "capture", "afterSequence", "afterCaptureUs", "alpha",
                                          "commands", "fallback", "fallbacks")}


def brief(r):
    keys = ("frame", "tick", "us", "root", "heights", "parts", "source", "epoch", "receiver", "stream",
            "reset", "resetUnknown", "otherBindingReset", "candidateReset", "advancedReset", "check", "gap",
            "candidate", "candidateGap", "newLoss", "owner", "signed", "stance", "look", "cover", "move",
            "shot", "flags", "hostGen")
    return dict(animation(r), combat=query(r, 2), inCover=query(r, 4), **{key: r.get(key) for key in keys})


def report(guest, host, stats, switches=False, paired=False):
    for combination in ("none", "component", "history", "action", "component+history",
                        "component+action", "history+action", "component+history+action"):
        stats["overlap "+combination] += 0
        stats["body overlap "+combination.replace("component", "body")] += 0
    groups = defaultdict(list)
    for g in guest:
        groups[g["life"]].append(g)
    for life, rows in groups.items():
        rows.sort(key=lambda x: (x["frame"], x["us"]))
        for i, original in enumerate(rows):
            b = rows[i] = original.copy()
            if not b["alive"]:
                continue
            if not b["source"] and b["check"] != "unknown":
                b["candidate"] = b["check"]
                b["check"] = "unknown"
                b["candidateGap"] = b["gap"]
                b["gap"] = "none"
            observe_reset(b, rows[i-1] if i and rows[i-1]["alive"] else None)
            if not i or not rows[i-1]["alive"]:
                continue
            a = rows[i-1]
            changed = changes(a, b)
            if changed:
                stats.update("all changes "+k for k in changed)
            is_jump = jump(a, b)
            if not is_jump and not (switches and changed):
                continue
            paired_return = pair(rows, i)
            if paired and not paired_return:
                continue
            matches = [host.match(r) for r in (a, b)]
            step = host_step(a, b, matches)
            activity = action(a, b) or (step if step == "corresponding host step" else None)
            flags = components(a, b, changed, activity)
            if is_jump:
                count_jump(stats, flags)
            kind, why = classify(a, b, changed, activity, step)
            stats["class "+kind] += 1
            stats["height jumps"] += int(is_jump)
            stats["matched returns"] += int(bool(paired_return))
            stats["rows"] += 1
            context = [[x["frame"], x["tick"], x["root"], x["heights"], x["source"]]
                       for x in rows[max(0, i-12):i+25] if abs(x["us"]-b["us"]) <= 150000 and x["visible"]]
            yield dict(life=life, frame=b["frame"], jump=is_jump, changes=changed, classification=kind,
                       observations=flags, hostStep=step,
                       endpointFrames=[[x["frame"] if x else None for x in host.endpoints(r)] for r in (a, b)],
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
