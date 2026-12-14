"""Compare stock host draws with the wall-time and source-time intervals of an aligned guest clip."""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
from statistics import median
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from enemy_motion import SharedClock
from infected_draw_audit import consecutive, read_seat


def range_ms(values):
    return [round(v / 1000, 3) for v in (min(values), median(values), max(values))] if values else []


def summarize(draws):
    measured = [row for row in draws if row.heights is not None]
    neighbors = [(a, b) for a, b in zip(draws, draws[1:]) if consecutive(a, b)]
    clocks = [row.animation["clock"] for row in draws if row.animation.get("clock")]
    return {
        "draws": len(draws),
        "heightsMeasured": len(measured),
        "distinctHeightPairs": len({row.heights for row in measured}),
        "comparableNeighbors": len(neighbors),
        "identicalHeightNeighbors": sum(a.heights == b.heights for a, b in neighbors
                                        if a.heights is not None and b.heights is not None),
        "frameIntervalsMs": range_ms([b.us - a.us for a, b in neighbors]),
        "largestGapBetweenVisibleDrawsMs": max(((b.us - a.us) / 1000 for a, b in zip(draws, draws[1:])), default=None),
        "submittedClockRows": len(clocks),
        "distinctSubmittedClocks": len(set(clocks)),
        "hostJobs": sum(row.animation.get("hostJobs", 0) for row in draws),
        "netRootMetres": math.dist(draws[0].rig[:3], draws[-1].rig[:3]) if draws else None,
    }


def near_host(value, center):
    epoch = 1 << 32
    return center + ((int(value) - center + epoch // 2) % epoch) - epoch // 2


def compare(session, alignment):
    manifest = json.loads((session / "manifest.json").read_bytes())
    matched = json.loads(alignment.read_bytes())
    identity = tuple(matched["subjects"]["('stalker', 0)"]["id"])
    exchanges = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    guest_info, guests, _ = read_seat(session, "PC1", exchanges, manifest, False)
    host_info, hosts, _ = read_seat(session, "LAN", exchanges, manifest, False)
    if not guest_info["manifestVerified"] or not host_info["manifestVerified"]:
        raise ValueError("Unverified guest or host motion journal")
    fit = SharedClock(exchanges[identity[:4]])
    origin = matched["startQpcUs"]
    journal_name, = [name for name in host_info["hashes"] if ".enemy-motion." in name]
    emitted = []
    with (session / "LAN" / journal_name).open("rb") as stream:
        for line in stream:
            for row in json.loads(line).get("animationCommands", ()):
                if tuple(row[:6]) == identity[:6] and row[6] in (0, 2):
                    # The transport journal stores stage, event time, sequence and capture clock.
                    emitted.append((row[7], row[6], row[9]))
    windows = []
    for begin, end in ((22.5, 23.7), (23.033333, 23.333333), (22.45, 23.75)):
        left, right = origin + begin * 1e6, origin + end * 1e6
        guest = [r for r in guests[identity] if left <= r.us <= right and r.rig is not None]
        if not guest or len({r.binding[-1] for r in guest}) != 1:
            raise ValueError("Video window crosses an unidentified clock segment")
        segment = guest[0].binding[-1]
        (h0, e0, _), (h1, e1, _) = fit.host_time(left, segment), fit.host_time(right, segment)
        if max(e0, e1) > 20000:
            raise ValueError("Clock uncertainty exceeds one nominal host frame")
        center = round((h0 + h1) / 2)
        host = [r for r in hosts[identity] if r.binding[-1] == segment and r.rig is not None]
        source = [near_host(row.animation["clock"], center) for row in guest if row.animation.get("clock")]
        captures = [cap for sent, status, cap in emitted if h0 <= sent <= h1 and status == 0]
        if not source or not captures:
            raise ValueError("Guest source clock or successful host emissions absent")
        source_lo, source_hi = min(source), max(source)
        host_capture_steps = [(b - a) % (1 << 32) for a, b in zip(captures, captures[1:])]
        windows.append({
            "clipSeconds": [begin, end], "hostWallMicroseconds": [h0, h1],
            "clockUncertaintyMs": [e0 / 1000, e1 / 1000],
            "guest": summarize(guest), "hostAtSameTime": summarize([r for r in host if h0 <= r.us <= h1]),
            "guestSourceMicroseconds": [source_lo, source_hi],
            "hostAtGuestSourceTime": summarize([r for r in host if source_lo <= r.us <= source_hi]),
            "hostCaptureEvents": len(captures), "distinctHostCaptureTimes": len(set(captures)),
            "hostCaptureIntervalsMs": range_ms(host_capture_steps),
            "hostSendFailures": sum(h0 <= sent <= h1 and status == 2 for sent, status, _ in emitted),
        })
    return {"session": session.name, "identity": identity, "journalHashes": [guest_info["hashes"], host_info["hashes"]],
            "videoFlashResidualMs": matched["maxFlashFitResidualMs"], "windows": windows}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("clip_alignment", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    report = compare(args.session, args.clip_alignment)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
