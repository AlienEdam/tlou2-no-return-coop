"""Prepare a two-seat root-writer audit and chronological runner replay from collector journals."""
import argparse
from collections import Counter
import json
from math import dist
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

import enemy_motion as motion
from melee_trace import Trace
from enemy_motion_writers import WriterIntervals

ROOT_SETTER = 0x1D5A89F
ACTOR_MATRIX = 0x17B88C6
FREE = {"committed navigation", "following corroborated host motion", "held navigation"}
COMMITTED = {"native participant navigation", "signed or attached melee navigation", "committed infected performer",
             "independent infected attack"}
AMBIGUOUS = {"local performer owns navigation or is unreadable", "navigation performer changed or unreadable"}


def read_seats(session, all_launches):
    capture = motion.Capture()
    manifest = json.loads((session / "manifest.json").read_bytes())["machines"]
    status = {}
    for seat, host in (("PC1", False), ("LAN", True)):
        directory = session / seat
        current = status[seat] = json.loads((recording_names.recorded(directory / "NoReturnCoop.status.json")).read_bytes())
        snapshots = [json.loads(p.read_bytes()) for p in recording_names.recordings(directory, "NoReturnCoop.status.*.*.json")]
        # One process in run 4 saved an earlier lobby role. Require the encounter role in
        # a seat status and validate it again on every admitted journal actor and clock.
        processes = {(s["processId"], s["processCreationFiletime"]) for s in ([current] + snapshots if all_launches else [current])
                     if s.get("role") == ("host" if host else "guest") and s.get("build") == current["build"]}
        receipts = {f["path"]: f["sha256"] for f in manifest[seat]["files"] if f.get("kind") == "enemyMotion"}
        for name, digest in receipts.items():
            match = motion.FILE.fullmatch(name)
            if match and (proc := tuple(map(int, match.groups()))) in processes:
                capture.read(directory / name, (seat, *proc), host, digest)
    return capture, status


def navigation(frame, nav_frame, label):
    if frame != nav_frame:
        return "no same-frame navigation decision"
    if label in FREE:
        return "accepted ordinary navigation"
    if label in COMMITTED:
        return "committed native action"
    if label in AMBIGUOUS:
        return "committed or unreadable"
    return label


def run(session, out, all_launches):
    capture, status = read_seats(session, all_launches)
    scored = motion.score_capture(capture)
    exact_moves = {}
    trace_inputs = []
    directory = session / "PC1"
    manifest = json.loads((session / "manifest.json").read_bytes())["machines"]["PC1"]["files"]
    receipts = {a["path"]: a["sha256"] for a in manifest}
    for admitted in capture.files:
        if admitted["seat"] != "PC1":
            continue
        m = motion.FILE.fullmatch(admitted["file"])
        name = recording_names.companion(admitted["file"], f"NoReturnCoop.trace.{m[1]}.{m[2]}.bin")
        if name not in receipts:
            continue
        trace = Trace(directory / name, "PC1", receipts[name])
        trace_inputs.append(dict(file=name, samples=len(trace.samples)))
        for sample in trace.samples:
            if sample["entity"] != sample["guest"] or not sample["move"]:
                continue
            identity = (*sample["room"],sample["spawn"],sample["occ"],sample["host"],sample["guest"])
            key = (identity,sample["generation"],sample["render"])
            exact_moves.setdefault(key,[]).append({k:sample[k] for k in ("move","episode","wire","mask","writer")})
    jumps = []
    for j in scored["guestStepsOver1m"]:
        if j["signedRelocation"] or capture.kinds[j["target"]] != {"stalker"}:
            continue
        wp = j["writerPath"]
        jumps.append(dict(target=j["target"], generation=j["generation"], frame=j["frame"],
                          navFrame=j["navigationFrame"], recordedBranch=j["navigation"], owner=j["owner"],
                          decision=navigation(j["frame"], j["navigationFrame"], j["navigation"]),
                          writer=wp["result"], setter=wp.get("bodyCallerRva"), matrix=wp.get("matrixCallerRva"),
                          direction=j["peerDraw"]["direction"], nativeControllerMove=None,
                          pairedStageAtDraw=exact_moves.get((j["target"],j["generation"],j["frame"]),[])))
    tally = Counter()
    cases = []
    pid = status["PC1"]["processId"]
    tracks = 0
    phases = Counter()
    with (out / "runner-frames.tsv").open("w", encoding="ascii") as replay:
        for key, kinds in sorted(capture.kinds.items()):
            if kinds != {"runner"}:
                continue
            host = motion.HostDraws(motion.latest(capture.draws[key][True]))
            rows = [d for d in motion.latest(capture.draws[key][False]) if d.segment[1] == pid]
            if not rows:
                continue
            tracks += 1
            clock = motion.SharedClock(capture.clocks[key[:4]])
            calls = WriterIntervals(capture.writers[key], capture.writer_sources)
            signed = {(e["segment"], e["generation"], e["frame"]) for e in capture.relocations[key]
                      if e["cause"] in ("signed birth", "confirmed host teleport")}
            for w in capture.writers[key]:
                if w["segment"][1] == pid and w["callerRva"] == ROOT_SETTER:
                    tally["changedRootSetterCalls"] += 1
                    tally["bodyStepOver1m"] += int(dist(w["before"], w["after"]) > 1)
                    tally["rigToSetterOver1m"] += int(w["otherAtEntry"] is not None and dist(w["otherAtEntry"], w["after"]) > 1)
            prev = previous_packet = last_packet = None
            for row in rows:
                if not row.drawn():
                    prev = None
                    continue
                times = clock.host_time(row.us, row.segment)
                remote = host.at(*times) if times else None
                continuous = prev is not None and motion.consecutive(prev,row) and prev.binding[1:3] == row.binding[1:3]
                path = calls.between(prev,row) if continuous else {}
                chain = path.get("bodyCallerRva") == ROOT_SETTER and path.get("matrixCallerRva") == ACTOR_MATRIX
                if chain:
                    tally["setterThroughCompletedRig"] += 1
                    if remote:
                        tally["independentlyBracketedChains"] += 1
                        delta = dist(row.rig,remote[0]) - dist(prev.rig,remote[0])
                        if delta > .001:
                            tally["widenedByMoreThan1mm"] += 1
                            cases.append(dict(target=key, frame=row.frame, generation=row.gen, increase=delta,
                                              step=dist(prev.rig,row.rig), previous=prev.rig, stock=row.rig, receivedHost=row.wire,
                                              lan=remote[0], calls=path["calls"]))
                nav = navigation(row.frame,row.nav_frame,row.nav)
                fresh = row.wire is not None and 0 <= row.age <= 150
                spatial = (row.segment, row.gen, row.frame) in signed
                # Fail closed on a missing/conflicting owner. A nav label is not a
                # second authenticated packet or a read of the native controller.
                free = row.owner == "host ordinary" and nav not in COMMITTED | AMBIGUOUS | {"committed native action","committed or unreadable",
                        "navigation action unreadable","infected performer unreadable","no current navigation track","ordinary navigation ownership released"}
                free = free and (key,row.gen,row.frame) not in exact_moves
                if not continuous:
                    previous_packet = last_packet = None
                if fresh:
                    arrived = row.us - row.age*1000
                    if last_packet is None or arrived-last_packet[0]>2000 or row.wire!=last_packet[1]:
                        previous_packet,last_packet = last_packet,(arrived,row.wire)
                pair = bool(fresh and previous_packet and 0 < last_packet[0]-previous_packet[0] <= 150000
                            and 0 <= row.us-previous_packet[0] <= 150000 and dist(previous_packet[1],row.wire) <= 4)
                own_calls = [w for w in path.get("calls", []) if continuous and prev.us < w["beginUs"] <= w["endUs"] < row.us
                             and prev.frame <= w["firstFrame"] <= w["lastFrame"] <= row.frame]
                setter = any(w["callerRva"]==ROOT_SETTER for w in own_calls)
                ordinary_call = next((w for w in reversed(own_calls) if w["site"]=="ordinary frame object locator"
                                      and w["submittedInWorld"] and w["submitted"] is not None),None)
                ordinary = ordinary_call is not None
                phases[(bool(continuous),bool(fresh),bool(free))] += 1
                vals = [tracks,row.frame,row.us,int(bool(continuous)),int(fresh),int(free),int(spatial),int(bool(remote)),int(pair),int(setter),int(ordinary),
                        *row.rig,*(row.wire or (0,0,0)),*(remote[0] if remote else (0,0,0)),
                        *(ordinary_call["submitted"] if ordinary else (0,0,0))]
                replay.write(" ".join(map(str,vals))+"\n")
                prev = row
    en = status["PC1"]["enemies"]
    counters = en["motionCorrections"]
    cases.sort(key=lambda x:x["increase"], reverse=True)
    report = dict(session=session.name,process=pid,files=scored["files"],issues=scored["issues"],stalkerSteps=jumps,
                  navigationCounts=Counter(j["decision"] for j in jumps),storedBranchCounts=Counter(j["recordedBranch"] for j in jumps),
                  guestActiveMs=counters["guestActiveMs"],actualRunner=counters["byArchetype"]["runner"],
                  runnerWriters=tally,runnerChainsWidening=cases,runnerTracks=tracks,coveredFrameInputs=sum(phases.values()),
                  archivedControllerIDsAvailable=False, pairedTraceInputs=trace_inputs)
    (out / "audit.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(session.name, len(jumps), dict(report["navigationCounts"]), dict(tally), flush=True)


def pack_runs(directory, output):
    with output.open("wb") as stream:
        for number in (2,3,4):
            recording = directory / f"r327-run{number}"
            active_ms = json.loads((recording / "audit.json").read_bytes())["guestActiveMs"]
            with (recording / "runner-frames.tsv").open("rb") as source:
                for line in source:
                    stream.write(f"{number} ".encode("ascii") + line.rstrip() + f" {active_ms}\n".encode("ascii"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("session", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--all-launches", action="store_true")
    ap.add_argument("--pack-runs", action="store_true", help="combine the three scored run directories into the native replay input")
    args = ap.parse_args()
    if args.pack_runs:
        pack_runs(args.session,args.output)
        raise SystemExit(0)
    args.output.mkdir(parents=True,exist_ok=True)
    run(args.session, args.output, args.all_launches)
