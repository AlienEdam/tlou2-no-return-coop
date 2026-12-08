"""Compare ordinary enemy root playback on the two encounter launches in a collector archive."""
import argparse
from collections import Counter, defaultdict
from dataclasses import replace
from hashlib import sha256
import json
from math import dist
from pathlib import Path
import subprocess

import enemy_motion as motion
from enemy_motion_writers import WriterIntervals
from infected_root_archive import ACTOR_MATRIX, AMBIGUOUS, COMMITTED, ROOT_SETTER, read_seats
from melee_trace import Trace

KINDS = motion.KINDS[:-1]
ZERO = (0., 0., 0.)
# The native test prints the production decision enum; keep the file human-readable
# by converting the four archived replay decisions to names on input.
DECISIONS = {0: "retained", 2: "stream", 3: "hold displayed", 4: "corroborated warp"}


def save(path, obj):
    path.write_text(json.dumps(obj, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def traces(session, capture):
    receipts = json.loads((session / "manifest.json").read_bytes())["machines"]["PC1"]["files"]
    inputs = {file["path"]:file["sha256"] for file in receipts}
    stages, names = set(), {}
    for admitted in capture.files:
        if admitted["seat"] != "PC1":
            continue
        name = admitted["file"].replace(".enemy-motion.", ".trace.").replace(".jsonl", ".bin")
        trace = Trace(session / "PC1" / name, "PC1", inputs[name])
        names[name] = inputs[name]
        for row in trace.samples:
            if row["entity"] == row["guest"] and row["move"]:
                key = (*row["room"], row["spawn"], row["occ"], row["host"], row["guest"])
                stages.add((key, row["generation"], row["render"]))
    return stages, names


def modeled_tracks(cap):
    # Use precisely the same last draw selection as the production scorer.
    for track, (key, labels) in enumerate(sorted(cap.kinds.items()), 1):
        known = labels - {"untyped"}
        kind = next(iter(known)) if len(known) == 1 else "untyped"
        yield track, key, kind, motion.latest(cap.draws[key][False])


def landings(cap, key):
    return {(e["segment"], e["generation"], e["frame"]) for e in cap.relocations[key]
            if e["cause"] in ("signed birth", "confirmed host teleport")}


def prepare(session, out):
    cap, status = read_seats(session, False)
    if cap.issues or {row["seat"] for row in cap.files} != {"PC1", "LAN"}:
        raise ValueError(f"incomplete or invalid current-launch input: {cap.issues}")
    stages, trace_inputs = traces(session, cap)
    reasons, writer_coverage, chains = defaultdict(Counter), defaultdict(Counter), defaultdict(Counter)
    frames = out / "puppet-input.tsv"
    with frames.open("w", encoding="ascii") as stream:
        for track, key, kind, rows in modeled_tracks(cap):
            spatial = landings(cap, key)
            writers = WriterIntervals(cap.writers[key], cap.writer_sources)
            has_writer = any(s[:3] in cap.writer_sources for s in [d.segment for d in rows])
            host = motion.HostDraws(motion.latest(cap.draws[key][True]))
            clock = motion.SharedClock(cap.clocks[key[:4]])
            prev = last_packet = None
            serial = 0
            for d in rows:
                if not d.drawn():
                    prev = None
                    continue
                continuous = prev is not None and motion.consecutive(prev,d) and prev.binding == d.binding
                if not continuous:
                    serial = 0
                    last_packet = None
                signed = (d.segment, d.gen, d.frame) in spatial
                reason = "ordinary owner inferred"
                if kind not in KINDS:
                    reason = "untyped"
                elif not continuous:
                    reason = "new segment or binding"
                elif signed:
                    reason = "recorded spatial event"
                elif d.owner != "host ordinary" or (key,d.gen,d.frame) in stages:
                    reason = "protected or unobserved owner"
                elif d.nav_frame == d.frame and d.nav in COMMITTED | AMBIGUOUS | {
                        "navigation action unreadable","infected performer unreadable","no current navigation track",
                        "ordinary navigation ownership released","infected life changed or unreadable"}:
                    reason = "native ownership or missing binding"
                if continuous:
                    path = writers.between(prev,d)
                    if path.get("bodyCallerRva")==ROOT_SETTER and path.get("matrixCallerRva")==ACTOR_MATRIX:
                        chains[kind]["setterToCompletedRig"] += 1
                        timing = clock.host_time(d.us,d.segment)
                        lan = host.at(*timing) if timing else None
                        if lan:
                            chains[kind]["withHostBracket"] += 1
                            if dist(d.rig,lan[0]) > dist(prev.rig,lan[0])+.001:
                                chains[kind]["widened"] += 1
                    if reason == "ordinary owner inferred":
                        own = [w for w in path.get("calls", []) if prev.us < w["beginUs"] <= w["endUs"] < d.us
                               and prev.frame <= w["firstFrame"] <= w["lastFrame"] <= d.frame]
                        observed = any(w["callerRva"]==ROOT_SETTER or w["site"]=="ordinary frame object locator" for w in own)
                        writer_coverage[kind]["observed setter or presenter" if observed else
                            "unrecorded opportunity" if has_writer else "no writer journal"] += 1
                fresh = d.wire is not None and 0 <= d.age <= 150
                now = d.us//1000
                if fresh:
                    arrived = now-d.age
                    if last_packet is None or arrived-last_packet[0]>2 or d.wire!=last_packet[1]:
                        serial += 1
                        last_packet=(arrived,d.wire)
                reasons[kind][reason]+=1
                values = (track,d.frame,now,int(continuous),int(reason=="ordinary owner inferred"),int(signed),
                          serial,last_packet[0] if last_packet else 0)
                # Position and age are recorder inputs. Host draw is reserved exclusively for scoring.
                print(*values[:5],int(fresh),*values[5:],*d.rig,*(d.wire or ZERO),file=stream)
                prev=d
    save(out/"puppet-input.json",dict(session=session.name,journals=cap.files,traces=trace_inputs,inputsSha256=digest(frames),
        launch={seat:s["processId"] for seat,s in status.items()},guestActiveMs=status["PC1"]["enemies"]["motionCorrections"]["guestActiveMs"],
        framePremises=reasons,writerCoverage=writer_coverage,strictWriterChains=chains))


def percentile(xs, p):
    if not xs:
        return None
    ordered=sorted(xs)
    i=(len(ordered)-1)*p
    k=int(i)
    return ordered[k]+(i-k)*(ordered[min(k+1,len(ordered)-1)]-ordered[k])


def extras(cap):
    gaps, slides = defaultdict(list), Counter()
    for _, key, kind, rows in modeled_tracks(cap):
        host = motion.HostDraws(motion.latest(cap.draws[key][True]))
        clock = motion.SharedClock(cap.clocks[key[:4]])
        spatial=landings(cap,key)
        start=prev=None
        crossed=False
        for d in rows:
            timing=clock.host_time(d.us,d.segment)
            peer=host.at(*timing) if timing and d.drawn() else None
            if peer:
                gaps[kind].append(dist(d.rig,peer[0]))
            contiguous=prev is not None and motion.consecutive(prev,d) and prev.binding[1:3]==d.binding[1:3]
            prev=d
            if not contiguous or not peer or (d.segment,d.gen,d.frame) in spatial:
                start=None
            if not peer or (d.segment,d.gen,d.frame) in spatial:
                continue
            if start is None or dist(start[0],peer[0])>.30:
                start=(peer[0],d.rig)
                crossed=False
            if not crossed and dist(start[1],d.rig)>1:
                slides[kind]+=1
                crossed=True
    return {k:dict(medianM=percentile(gaps[k],.5),p90M=percentile(gaps[k],.9),slideCount=slides[k]) for k in KINDS}


def apply_mode(cap, output, puppet):
    counts=defaultdict(Counter)
    with output.open(encoding="ascii") as stream:
        for track,key,kind,rows in modeled_tracks(cap):
            projected=[]
            for d in rows:
                if d.drawn():
                    fields=stream.readline().split()
                    if len(fields)!=7 or tuple(map(int,fields[:3]))!=(track,d.frame,1):
                        raise ValueError("native replay lost the binding, frame, or local pass-through")
                    decision=DECISIONS[int(fields[3])]
                    counts[kind][decision]+=1
                    if puppet and decision!="retained":
                        d=replace(d,rig=tuple(map(float,fields[4:])))
                projected.append(d)
            # Preserve duplicate/ambiguous frame witnesses. Only replace the final admitted rig.
            final={(d.segment,d.frame,d.us):d for d in projected if d.drawn()}
            cap.draws[key][False]=[final.get((d.segment,d.frame,d.us),d) for d in cap.draws[key][False]]
        if stream.readline():
            raise ValueError("extra compiled draws")
    return counts


def score(session, out):
    proof=json.loads((out/"puppet-input.json").read_bytes())
    data=out/"puppet-input.tsv"
    if proof["inputsSha256"]!=digest(data):
        raise ValueError("archive replay input fingerprint changed")
    draws=out/"puppet-draws.tsv"
    subprocess.run([str(Path("build/standalone-tests.exe").resolve()),"enemy-puppet-replay",str(data),str(draws)],check=True)
    cap,status=read_seats(session, False)
    before=motion.score_capture(cap)
    apply_mode(cap,draws,False)
    local=motion.score_capture(cap)
    if local!=before:
        raise ValueError("local output differs from the archived motion score")
    local_extra=extras(cap)
    counted=apply_mode(cap,draws,True)
    candidate=motion.score_capture(cap)
    puppet_extra=extras(cap)
    facts=status["PC1"]["enemies"]["motionCorrections"]
    mins=facts["guestActiveMs"]/60000
    result={}
    for mode,scored,extra in (("local",local,local_extra),("puppet",candidate,puppet_extra)):
        result[mode]={}
        for k in KINDS:
            row=scored["byArchetype"][k]
            glides=facts["byArchetype"][k]["glides"] if mode=="local" else 0
            # Eligible puppet calls never enter the legacy glide starter. A protected
            # writer delegates to stock. An absent archetype has no measured rate.
            result[mode][k]=dict(**{field:row[field] for field in ("occurrences","guestDraws","hostDraws","matchedDraws",
                "pairedMs","over2Ms","over5Ms","unmeasuredMs","unsignedStepsOver1m","signedStepsOver1m")},
                **extra[k],glides=glides,glidesPerMinute=glides/mins if row["guestDraws"] else None,
                slidesPerMinute=extra[k]["slideCount"]/mins if row["matchedDraws"] else None)
    save(out/"puppet-score.json",dict(guestActiveMs=facts["guestActiveMs"],identicalLocalMotionScore=True,
        compiledDrawsSha256=digest(draws),byMode=result,premises=counted,
        stalkerEncounters={k:v["stalkerEncounters"] for k,v in (("local",local),("puppet",candidate))}))
    print(session.name,json.dumps(result["puppet"]["runner"]),flush=True)


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("operation",choices=["prepare","score"])
    ap.add_argument("session",type=Path)
    ap.add_argument("output",type=Path)
    args=ap.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    (prepare if args.operation=="prepare" else score)(args.session,args.output)
