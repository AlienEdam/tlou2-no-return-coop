"""Read one NoReturnStandalone.infected-binding.v1.*.bin after play.

A later stock job must precede the next fresh host clip. A held clip is
separate. A completed write on the stock frame proves co-occurrence only.
No ordering within one game frame is inferred from the order of callbacks.
"""
import argparse
from array import array
from bisect import bisect_left
from collections import Counter, defaultdict
import json
import mmap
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
         "removed", "buffered", "limit")
INVALID, ACCEPTED, REFUSED, DRAW, WRITE, COMPONENT, TERMINAL, REMOVED, BUFFERED, LIMIT = range(10)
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


def seal(data):
    value = 14695981039346656037
    for word in struct.unpack_from("<10Q", data):
        value = ((value ^ word) * 1099511628211) & MASK
    return (value ^ (value >> 32)) & (MASK >> 1)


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
        legacy = f.seal == MASK ^ f.serial
        if f.serial <= last or (not legacy and f.seal != seal(data)):
            stats["invalid"] += 1
            if f.serial == last + 1:
                stats["dropped"] += 1
                last = f.serial
            yield None
            continue
        if legacy:
            stats["uncheckedPayloads"] += 1
        if f.serial != last + 1:
            stats["dropped"] += f.serial - last - 1
            yield None
        last = f.serial
        if f.kind == LIMIT:
            stats["capped"] = True
            stats["coverageLostFromSerial"] = f.serial
            stats["dropped"] += 1  # Lower bound. Later losses are in status.
            yield None
            break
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


class FrameIndex:
    """Compact the same-frame lookups. Callbacks can arrive out of frame order."""
    def __init__(self):
        self.frames = array("Q")
        self.ordered = True

    def add(self, frame):
        if self.frames and frame < self.frames[-1]:
            self.ordered = False
        self.frames.append(frame)

    def __contains__(self, frame):
        if not self.ordered:
            self.frames = array("Q", sorted(self.frames))
            self.ordered = True
        i = bisect_left(self.frames, frame)
        return i < len(self.frames) and self.frames[i] == frame


def observations(events):
    ordered = sorted(events, key=lambda f: f.serial)
    return backwards(reversed(ordered), indexes(ordered))


def indexes(events):
    writes, stocks, hosts = FrameIndex(), FrameIndex(), FrameIndex()
    for f in events:
        if f.kind == WRITE and f.frame:
            writes.add(f.frame)
        if f.stock:
            stocks.add(f.frame)
        if f.kind == DRAW and f.outcome == HOST:
            hosts.add(f.frame)
    return writes, stocks, hosts


def backwards(events, frames):
    """One life in a contiguous serial range. Return one answer per refusal."""
    writes, stock_frames, host_frames = frames
    back = None
    stock = placed = 0
    for f in events:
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
    # Stream validated rows once. Keep only offsets, then revisit each life
    # with failures in isolation. No list of decoded rows survives either pass.
    groups, lives = defaultdict(Counter), defaultdict(lambda: array("Q"))
    failed = set()

    def read_at(offsets):
        for offset in offsets:
            stream.seek(offset)
            yield Fact(*ROW.unpack(stream.read(ROW.size)))

    def finish():
        resume = stream.tell()
        for enemy in failed:
            offsets = lives[enemy]
            frames = indexes(read_at(offsets))
            for f, stock, placed, delay, tie in backwards(read_at(reversed(offsets)), frames):
                reason = f.draw_reason
                site = SITES[f.site] if f.site and not f.flags & 2 else "none"
                hold = HOLD[f.flags >> 4] if f.kind == DRAW else "none"
                key = (enemy, KINDS[f.kind], reason, site, CAUSES[f.cause], hold)
                g = groups[key]
                g.update(failures=1, followedByStock=int(stock), stockWithHostRoot=int(placed),
                         ambiguous=int(tie), wouldAllow=int(f.strict == 1),
                         wouldRefuse=int(f.strict == 2), strictUnknown=int(f.strict == 3))
                if delay is not None:
                    g[delay] += 1
        lives.clear()
        failed.clear()
        stream.seek(resume)

    for f in rows(stream, stats):
        if f is None:
            finish()
        elif f.failure or f.stock or f.kind in (WRITE, TERMINAL, REMOVED) or (
                f.kind == DRAW and f.outcome == HOST):
            enemy = (f.life, f.scope, f.spawner, f.occurrence, f.actor, f.generation)
            lives[enemy].append(stream.tell() - ROW.size)
            if f.failure:
                failed.add(enemy)
    finish()
    result = []
    for (enemy, stage, reason, site, cause, hold), counts in sorted(groups.items()):
        item = dict(zip(("life", "scope", "spawner", "occurrence", "actor", "generation"), enemy))
        item.update(stage=stage, reason=reason, failedRead=site, sample=cause, holdReason=hold)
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
        if args.file.stat().st_size:
            with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as recording:
                report = analyze(recording)
        else:
            report = analyze(stream)
    if args.json:
        print(json.dumps(report))
        return
    print(" ".join(f"{k}={v}" for k, v in report["rows"].items()))
    if report["rows"].get("capped"):
        print("Recording limit reached. Coverage ends here. See lostAfterCap in status for later losses.")
    print("+write counts same-frame completion only. Placement order is ambiguous.")
    print("life gen  failures stock +write ambiguous allow  return frames(count)  reason / failed read / sample / hold")
    for g in report["causes"]:
        delays = " ".join(f"{d}({n})" for d, n in g["returnFrames"].items()) or "-"
        print(g["life"], g["generation"], g["failures"], g["followedByStock"],
              g["stockWithHostRoot"], g["ambiguous"], g["wouldAllow"], delays,
              g["stage"], g["reason"], "/", g["failedRead"], "/", g["sample"], "/", g["holdReason"])


if __name__ == "__main__":
    main()
