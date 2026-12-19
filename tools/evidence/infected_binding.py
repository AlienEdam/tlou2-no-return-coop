"""Read one NoReturnStandalone.infected-binding.v1.*.bin after play.

A later stock job must precede the next fresh host clip. A held clip is
separate. A completed write on the stock frame proves co-occurrence only.
No ordering within one game frame is inferred from the order of callbacks.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import struct
from typing import NamedTuple

ROW = struct.Struct("<6Q6I8BQ")
CHECKS = ("none", "epoch", "actor", "binding", "flags read", "removed", "ID read",
          "identity", "generation read", "generation", "look read", "look",
          "back pointer read", "back pointer", "handle read", "occupant", "rebound",
          "controller", "model", "hierarchy", "rig", "lease", "death", "job",
          "read", "changed", "matcher", "joint count", "unknown")
SITES = ("none", "flags", "ID", "generation", "look", "back pointer", "handle",
         "controller", "instance", "override", "base", "visible ID", "body hierarchy",
         "job skeleton", "job hierarchy", "job hierarchy ID", "job ID", "joints",
         "search handle", "search controller", "verification handle", "final handle")
CAUSES = ("stable", "living move", "dead or removed", "controller only", "model only",
          "hierarchy only", "unreadable", "reuse", "multiple", "other")
OUTCOMES = ("stored", "ownership", "duplicate", "payload", "clock", "deferred",
            "opening", "clip table", "decoder", "rig refusal", "death", "stock",
            "no job", "host", "held", "matcher", "protected", "unmatched")
KINDS = ("invalid", "accepted", "refused", "draw", "write", "component", "terminal",
         "removed", "buffered")
INVALID, ACCEPTED, REFUSED, DRAW, WRITE, COMPONENT, TERMINAL, REMOVED, BUFFERED = range(9)
HOST, HELD = 13, 14
HOLD = ("none", "admission", "permit", "clock", "busy", "rig waiting", "reset",
        "empty", "no earlier clip", "stale", "torn", "submit", "commit", "gap pose")
MASK = (1 << 64) - 1


class Fact(NamedTuple):
    serial: int
    frame: int
    tick: int
    scope: int
    spawner: int
    actor: int
    life: int
    occurrence: int
    generation: int
    sequence: int
    sender: int
    visible: int
    kind: int
    outcome: int
    check: int
    site: int
    strict: int
    cause: int
    components: int
    flags: int
    seal: int

    @property
    def draw_reason(self):
        if self.check:
            return CHECKS[self.check]
        if self.flags >> 4:
            return HOLD[self.flags >> 4]
        return OUTCOMES[self.outcome]

    @property
    def stock(self):
        return self.kind == DRAW and self.flags & 1

    @property
    def failure(self):
        return self.kind == REFUSED or (self.kind == DRAW and self.check)


def rows(stream, stats):
    """Files are drained in serial order. Never join evidence across a hole."""
    last = 0
    while data := stream.read(ROW.size):
        if len(data) < ROW.size:
            stats["partialBytes"] = len(data)
            stats["dropped"] += 1
            yield None
            break
        f = Fact(*ROW.unpack(data))
        if f.serial <= last or f.seal != MASK ^ f.serial:
            stats["invalid"] += 1
            if f.serial == last + 1:
                stats["dropped"] += 1
                last = f.serial
            yield None
            continue
        if f.serial != last + 1:
            stats["dropped"] += f.serial - last - 1
            yield None
        last = f.serial
        if (not 0 < f.kind < len(KINDS) or f.check >= len(CHECKS) or
                f.site >= len(SITES) or f.outcome >= len(OUTCOMES) or
                f.cause >= len(CAUSES) or f.strict > 3 or f.flags >> 4 >= len(HOLD)):
            stats["dropped"] += 1
            yield None
            continue
        stats[KINDS[f.kind]] += 1
        if f.kind == DRAW:
            stats["stock" if f.stock else OUTCOMES[f.outcome]] += 1
        if not f.life:
            stats["unknownLife"] += 1
        else:
            yield f


def observations(events):
    """One life in a contiguous serial range. Return one answer per refusal."""
    events = sorted(events, key=lambda f: f.serial)
    writes = {f.frame for f in events if f.kind == WRITE and f.frame}
    stock_frames = {f.frame for f in events if f.stock}
    host_frames = {f.frame for f in events if f.kind == DRAW and f.outcome == HOST}
    back = None
    stock = placed = 0
    for f in reversed(events):
        if f.kind in (TERMINAL, REMOVED):
            back = None
            stock = placed = 0
            continue
        if f.kind == DRAW and f.outcome == HOST:
            back, stock, placed = f, 0, 0
        if f.failure:
            # The draw's own result is direct evidence, unlike a second job
            # tied with the failure or the return on the same frame.
            own = bool(f.stock)
            tied = (not f.frame or f.frame in host_frames or
                    (not own and f.frame in stock_frames))
            # Keep the furthest eligible frame so a tie never hides a
            # later, definite stock job. Serial order bounds this interval.
            tied |= bool(back and back.frame in stock_frames)
            with_write = (own and f.frame in writes) or bool(f.frame and placed > f.frame)
            followed = own or bool(f.frame and stock > f.frame)
            delay = None
            if back and back is not f:
                if back.frame > f.frame and f.frame:
                    delay = back.frame - f.frame
                else:
                    tied = True
            yield f, followed, with_write, delay, tied
        if f.stock and f.frame and (not back or f.frame < back.frame):
            stock = max(stock, f.frame)
            if f.frame in writes:
                placed = max(placed, f.frame)


def analyze(stream):
    stats = Counter(dropped=0, invalid=0)
    groups, lives = defaultdict(Counter), defaultdict(list)

    def finish():
        for enemy, events in lives.items():
            for f, stock, placed, delay, tie in observations(events):
                reason = f.draw_reason
                site = SITES[f.site] if f.site and not f.flags & 2 else "none"
                key = (enemy, KINDS[f.kind], reason, site, CAUSES[f.cause])
                g = groups[key]
                g.update(failures=1, followedByStock=int(stock), stockWithHostRoot=int(placed),
                         ambiguous=int(tie), wouldAllow=int(f.strict == 1),
                         wouldRefuse=int(f.strict == 2), strictUnknown=int(f.strict == 3))
                if delay is not None:
                    g[delay] += 1
        lives.clear()

    for f in rows(stream, stats):
        if f is None:
            finish()
        elif f.failure or f.stock or f.kind in (WRITE, TERMINAL, REMOVED) or (
                f.kind == DRAW and f.outcome == HOST):
            lives[(f.life, f.scope, f.spawner, f.occurrence, f.actor, f.generation)].append(f)
    finish()
    result = []
    for (enemy, stage, reason, site, cause), counts in sorted(groups.items()):
        item = dict(zip(("life", "scope", "spawner", "occurrence", "actor", "generation"), enemy))
        item.update(stage=stage, reason=reason, failedRead=site, sample=cause)
        item.update((k, v) for k, v in counts.items() if isinstance(k, str))
        # These are same-frame co-occurrences. Their physical ordering is unknown.
        item["placementOrderAmbiguous"] = item["stockWithHostRoot"]
        item["returnFrames"] = {k: counts[k] for k in sorted(x for x in counts if isinstance(x, int))}
        result.append(item)
    return {"rows": stats, "causes": result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--json", action="store_true", help="include full life keys and return frame histograms")
    args = parser.parse_args()
    with args.file.open("rb") as stream:
        report = analyze(stream)
    if args.json:
        print(json.dumps(report))
        return
    print(" ".join(f"{k}={v}" for k, v in report["rows"].items()))
    print("+write counts same-frame completion only. Placement order is ambiguous.")
    print("life gen  failures stock +write ambiguous allow  return frames(count)  reason / failed read / sample")
    for g in report["causes"]:
        delays = " ".join(f"{d}({n})" for d, n in g["returnFrames"].items()) or "-"
        print(g["life"], g["generation"], g["failures"], g["followedByStock"],
              g["stockWithHostRoot"], g["ambiguous"], g["wouldAllow"], delays,
              g["stage"], g["reason"], "/", g["failedRead"], "/", g["sample"])


if __name__ == "__main__":
    main()
