"""Count root decisions on clock-matched, visible human melee draws in a two-seat archive."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import enemy_motion as motion
import human_replication as human
from read_human_melee_trace import Evidence


def physical_intervals(events):
    """Accept a shared allocation or a victim-owner stage with an independently bound NPC."""
    by_call = defaultdict(list)
    for event in events:
        by_call[event["call"]].append(event)
    windows = []
    for call, rows in by_call.items():
        returns = [r for r in rows if r["event"] == "return"]
        if len(returns) != 1:
            continue
        start = returns[0]
        alloc, gen = start["allocation"], start["generation"]
        if not alloc or not gen:
            continue
        end = min((r["us"] for r in rows if r["event"] in ("ended", "release")
                   and r["us"] >= start["us"]), default=math.inf)
        npc = 1-start["playerRole"]
        def victim_owner(r):
            return (r["event"] == "signed" and r["seat"] == 0 and r["playerRole"] == 1
                    and r["issuerHost"] == r["host"] and r["wireChannel"] == 2 and r["wire"][0] and r["wire"][1]
                    and r["wire"][3] == start["move"] and r["roles"][npc][4]
                    and r["roles"][npc][5:8] == [alloc, gen, start["move"]]
                    and r["roles"][npc][9] and r["roles"][1][:4] == start["roles"][1][:4]
                    and all(r["roles"][1][:4]))
        witnessed = [r["us"] for r in rows if start["us"] <= r["us"] < end
                     and (r["allocation"], r["generation"]) == (alloc, gen)
                     and r["move"] == start["move"] and r["seat"] == start["seat"]
                     and len(r["roles"]) == 2
                     and (victim_owner(r) or all(role[4] and role[5:8] == [alloc, gen, start["move"]]
                                                and role[9] for role in r["roles"]))]
        if witnessed:
            windows.append((min(witnessed), max(witnessed), start["seat"], call, gen,
                            start["us"], start["playerRole"]))
    return windows


def summarize(rows, field="distanceM"):
    values = sorted(r[field] for r in rows)
    return {name: values[math.ceil(len(values)*q)-1] if values else None
            for name, q in (("p50", .5), ("p90", .9), ("p99", .99), ("max", 1))}


def analyze(archive):
    capture, traces, gates = motion.Capture(), Evidence(), {}
    for seat in ("LAN", "PC1"):
        folder = archive / seat
        status = json.loads((recording_names.recorded(folder / "NoReturnCoop.status.json")).read_bytes())
        source = seat, status["processId"], status["processCreationFiletime"]
        host = seat == "LAN"
        files = list(folder.glob(f"*enemy-motion.{source[1]}.{source[2]}.jsonl"))
        if len(files) != 1:
            raise ValueError(f"{seat}: expected one enemy-motion journal, found {len(files)}")
        with files[0].open("rb") as stream:
            for line in stream:
                batch = json.loads(line)
                part = motion.Capture()
                part.batch(batch, source, host)
                traces.batch(batch, source, host, {}, set())
                for life, sides in part.draws.items():
                    if "human" in part.kinds[life]:
                        capture.draws[life][host].extend(sides[host])
                for room, exchanges in part.clocks.items():
                    for sent, sides in exchanges.items():
                        capture.clocks[room][sent][host].extend(sides[host])
                if not host:
                    for root in batch.get("hostRootDraws", []):
                        actor, frame, us = batch["draws"][root["draw"]][:3]
                        life = tuple(batch["actors"][actor][:8])
                        gates[life, frame, us] = root.get("signedBy") or root.get("owner", "unknown")
    intervals = {key: physical_intervals(events) for key, events in traces.events.items()}
    rows, counts = [], defaultdict(Counter)
    for life, sides in capture.draws.items():
        host, guest = (human.Reference(motion.latest(sides[i])) for i in (True, False))
        clock = motion.SharedClock(capture.clocks[life[:4]])
        prev = None
        for draw in guest.rows:
            state = human.state(draw, prev, guest, {})
            prev = draw
            if state != "melee" or not guest.visible(draw):
                continue
            fit = clock.host_time(draw.us, draw.segment)
            peer = host.at(*fit) if fit else None
            if not peer:
                continue
            distance = math.dist(draw.rig, peer[0])
            gate = gates.get((life, draw.frame, draw.us), "unrecorded")
            fights = {}
            for seat, us, error in (("PC1", draw.us, 0), ("LAN", fit[0], fit[1])):
                fights[seat] = [list(w[2:]) for w in intervals.get((seat, life), [])
                                if w[0] <= us-error and us+error <= w[1]]
            roles = {w[0] for w in fights["PC1"]}
            verdict = ("physical Ellie witnessed" if 0 in roles else
                       "Joel replica witnessed" if roles else "unknown")
            winner = None
            if len(fights["PC1"]) == len(fights["LAN"]) == 1:
                g, h = fights["PC1"][0], fights["LAN"][0]
                if g[0] == h[0] == 0 and g[4] == h[4] == 1:
                    birth = clock.host_time(g[3], draw.segment)
                    if birth and birth[2] == fit[2]:
                        winner = ("Ellie" if birth[0]+birth[1] < h[3] else
                                  "Joel" if h[3] < birth[0]-birth[1] else "unresolved")
            if distance > 2:
                counts[gate][verdict] += 1
            # r477 has no per-draw snapshots of the nomination and registered rows.
            # Preserve observations without affirmative evidence for the new exception.
            decision = ("keep physical fight" if 0 in roles else
                        "keep unresolved nomination" if gate == "strict human participant" else
                        "existing root decision")
            endpoint = math.dist(draw.wire, peer[0]) if draw.wire is not None else None
            # Sensitivity only: give each unresolved strict decision the newest
            # signed endpoint. The native matched-clock/handback may differ.
            alternative = (endpoint if decision == "keep unresolved nomination"
                           and endpoint is not None and 0 <= draw.age <= 150 else distance)
            rows.append(dict(life=life, frame=draw.frame, guestUs=draw.us, hostUs=fit[0],
                             uncertaintyUs=fit[1], gate=gate, distanceM=distance,
                             participants=verdict, liveAllocations=fights, earlierFight=winner,
                             replayDecision=decision, replayDistanceM=distance,
                             replicaOnlyScenarioM=alternative, hostEndpointErrorM=endpoint,
                             endpointAgeMs=draw.age))
    def fights_for(subset):
        return {(tuple(r["life"]), w[1], w[2]) for r in subset
                for w in r["liveAllocations"]["PC1"] if w[0] == 0}
    altered = [r for r in rows if r["distanceM"] != r["replayDistanceM"]]
    return dict(draws=rows, beforeM=summarize(rows), conservativeAfterM=summarize(rows,"replayDistanceM"),
                allUnresolvedReplicaOnlyM=summarize(rows,"replicaOnlyScenarioM"),
                physicalAllocations=len(fights_for(rows)), changedPhysicalAllocations=len(fights_for(altered)),
                overTwoMetersByGate=counts)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = analyze(args.archive)
    args.output.write_text(json.dumps(result, allow_nan=False), encoding="utf-8")
    print(json.dumps({k: v for k, v in result.items() if k != "draws"}, indent=2))
