"""Compare ordinary enemy root playback on the two encounter launches in a collector archive."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
from dataclasses import replace
from hashlib import sha256
import json
from math import dist, isclose
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
import subprocess

import enemy_motion as motion
from enemy_motion_writers import WriterIntervals
from evidence.session_digest import INFECTED_REACTION_IDS
from infected_root_archive import ACTOR_MATRIX, AMBIGUOUS, COMMITTED, ROOT_SETTER, read_seats
from melee_trace import Trace

KINDS = motion.KINDS[:-1]
ZERO = (0., 0., 0.)
# The native test prints the production decision enum; keep the file human-readable
# by converting the four archived replay decisions to names on input.
DECISIONS = {0: "retained", 2: "stream", 3: "hold displayed", 4: "corroborated warp"}
ORDINARY = "ordinary owner inferred"
START = "new segment or missing previous draw"
REBIND = "drawn rig or handle changed"
SAME_RIG_REBIND = "body or model changed on same drawn rig"
UNBOUND_RIG = "unbound drawn rig"
SPATIAL = "recorded signed spatial landing"
ANCHORS = {START, REBIND, UNBOUND_RIG, SPATIAL}
NAV_YIELDS = {
    "signed or attached melee navigation": "signed or attached melee",
    "native participant navigation": "committed native participant",
    "committed infected performer": "committed native performer",
    "independent infected attack": "committed native attack",
    "no current navigation track": "missing navigation track",
    "ordinary navigation ownership released": "ordinary ownership released",
    "navigation life changed or unreadable": "life changed or unreadable",
    "infected life changed or unreadable": "life changed or unreadable",
    "navigation action unreadable": "unreadable native controller",
    "infected performer unreadable": "unreadable native controller",
    **{label: "committed or unreadable performer" for label in AMBIGUOUS},
}
assert COMMITTED <= NAV_YIELDS.keys()


def save(path, obj):
    path.write_text(json.dumps(obj, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def stun_windows(history, anchors):
    """Join positive readbacks to their own clear/cleanup, bounded by this process's tick/QPC witnesses."""
    anchors=sorted(anchors)  # (GetTickCount64 milliseconds, QPC microseconds)
    ticks=[tick for tick,_ in anchors]
    offsets=[qpc/1000-tick for tick,qpc in anchors]
    low,high=(min(offsets),max(offsets)) if offsets else (0.,0.)
    def event_bounds(tick):
        left,right=bisect_left(ticks,tick)-1,bisect_right(ticks,tick)
        if left<0 or right==len(ticks) or high-low>2*motion.MAX_CLOCK_ERROR_US/1000:
            return None
        # Allow one observed offset span for tick quantization, plus the scorer's
        # 0.1% clock-rate tolerance over the distance to the nearer bracketing anchor.
        margin=max(1.,high-low)+.001*min(tick-ticks[left],ticks[right]-tick)
        begin=max(anchors[left][1],(tick+low-margin)*1000)
        end=min(anchors[right][1],(tick+high+margin)*1000)
        return (begin,end) if begin<=end else None
    opened,windows={},defaultdict(list)
    for event in history:
        key=tuple(event[k] for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId"))
        who=(key,event["generation"])
        tick=event["tick"]
        if event["event"]=="guest-stun-readback":
            opened.setdefault(who,tick)
        elif event["event"] in ("guest-clear-readback","guest-cleanup-readback") and who in opened:
            start=opened.pop(who)
            if tick<=start:
                continue
            a,b=event_bounds(start),event_bounds(tick)
            interior=[q for t,q in anchors if start<t<tick]
            if a and b and a[1]<b[0]:
                windows[who].append((a[0],a[1],b[0],b[1],min(interior,default=None),max(interior,default=None)))
            elif len(interior)>=2:
                lo,hi=min(interior),max(interior)
                windows[who].append((lo,lo,hi,hi,lo,hi))
    return windows


def stun_at(windows,us):
    for enter_lo,enter_hi,exit_lo,exit_hi,first,last in windows:
        if first is not None and first<=us<=last:
            return "guest stun between clock witnesses"
        if enter_hi<=us<=exit_lo:
            return "guest stun in calibrated readback window"
        if enter_lo<=us<=exit_hi:
            return "stun transition timing uncertain"
    return None


def traces(session, capture):
    receipts = json.loads((session / "manifest.json").read_bytes())["machines"]["PC1"]["files"]
    inputs = {file["path"]:file["sha256"] for file in receipts}
    stages, names, stuns, stun_sources = {}, {}, {}, {}
    for admitted in capture.files:
        if admitted["seat"] != "PC1":
            continue
        name = admitted["file"].replace(".enemy-motion.", ".trace.").replace(".jsonl", ".bin")
        trace = Trace(session / "PC1" / name, "PC1", inputs[name])
        names[name] = inputs[name]
        choices=[]
        for filename in (name.replace(".trace.",".status.").replace(".bin",".json"),recording_names.companion(name, "NoReturnCoop.status.json")):
            path=session/"PC1"/filename
            if filename not in inputs:
                continue
            raw=path.read_bytes()
            if sha256(raw).hexdigest()!=inputs[filename]:
                raise ValueError("guest stun status fingerprint changed")
            status=json.loads(raw)
            if status.get("role")=="guest" and (status.get("processId"),status.get("processCreationFiletime"))==trace.identity[1:]:
                journal=status.get("enemies",{}).get("sharedAwareness",{}).get("enemyStuns",{})
                choices.append((journal.get("total",0),filename,journal.get("history",[])))
        if choices:
            total,filename,history=max(choices,key=lambda item:item[0])
            anchors=[(tick,q*1_000_000/trace.freq) for q,tick in trace.clock_anchors]
            anchors.extend((s["uptime"],s["q"]*1_000_000/trace.freq) for s in trace.samples if s["uptime"])
            windows=stun_windows(history,anchors)
            for (key,gen),intervals in windows.items():
                stuns[trace.identity,key,gen]=intervals
            stun_sources[filename]=dict(sha256=inputs[filename],events=total,retained=len(history),
                matchedWindows=sum(map(len,windows.values())),clockAnchors=len(anchors))
        for row in trace.samples:
            if row["entity"] == row["guest"] and row["move"]:
                key = (*row["room"], row["spawn"], row["occ"], row["host"], row["guest"])
                identity = (trace.identity, key, row["generation"], row["render"])
                # Entry, evaluated layer, full weight and contact are active-stage witnesses.
                # Release/ordinary windows alone establish only a hand-back observation.
                priority, label = 0, "action trace hand-back"
                if row["mask"] & 15:
                    if str(row["move"]) in INFECTED_REACTION_IDS:
                        priority, label = 3, "hit reaction trace"
                    elif row["wire"]:
                        priority, label = 2, "signed action trace"
                    else:
                        priority, label = 1, "action trace without signed receipt"
                stages[identity] = max(stages.get(identity, (-1, "")), (priority, label))
    return {key: value[1] for key, value in stages.items()}, names, stuns, stun_sources


def modeled_tracks(cap):
    # Use precisely the same last draw selection as the production scorer.
    for track, (key, labels) in enumerate(sorted(cap.kinds.items()), 1):
        known = labels - {"untyped"}
        kind = next(iter(known)) if len(known) == 1 else "untyped"
        yield track, key, kind, motion.latest(cap.draws[key][False])


def landings(cap, key):
    return {(e["segment"], e["generation"], e["frame"]) for e in cap.relocations[key]
            if e["cause"] in ("signed birth", "confirmed host teleport")}


def reason_identity(track, draw):
    return "\t".join(map(str, (track, draw.frame, draw.us, draw.gen, *draw.segment[1:], *draw.binding)))


def same_drawn_rig(prev, draw):
    # The production writer join uses the live handle and rendered rig instance.
    # A body/model relocation can retire the writer's binding while these draws continue.
    return (prev is not None and motion.consecutive(prev,draw) and all(draw.binding[1:3])
            and prev.binding[1:3] == draw.binding[1:3])


def frame_reason(kind, prev, draw, spatial, stage, stun=None):
    if spatial:
        return SPATIAL
    if prev is None or not motion.consecutive(prev, draw):
        return START
    if not all(prev.binding[1:3]) or not all(draw.binding[1:3]):
        return UNBOUND_RIG
    if prev.binding[1:3] != draw.binding[1:3]:
        return REBIND
    if prev.binding != draw.binding:
        return SAME_RIG_REBIND
    if kind not in KINDS:
        return "untyped actor"
    if stage:
        return stage
    if stun:
        return stun
    if draw.nav_frame == draw.frame and draw.nav in NAV_YIELDS:
        return NAV_YIELDS[draw.nav]
    if draw.owner == "local":
        return "local actor owns movement"
    if draw.owner == "unmapped":
        return "unmapped actor"
    return ORDINARY if draw.owner == "host ordinary" else "owner unobserved"


def prepare(session, out):
    cap, status = read_seats(session, False)
    if cap.issues or {row["seat"] for row in cap.files} != {"PC1", "LAN"}:
        raise ValueError(f"incomplete or invalid current-launch input: {cap.issues}")
    stages, trace_inputs, stuns, stun_sources = traces(session, cap)
    reasons, writer_coverage, chains = defaultdict(Counter), defaultdict(Counter), defaultdict(Counter)
    frames = out / "puppet-input.tsv"
    reason_file = out / "puppet-reasons.tsv"
    with frames.open("w", encoding="ascii") as stream, reason_file.open("w", encoding="ascii") as labels:
        for track, key, kind, rows in modeled_tracks(cap):
            spatial = landings(cap, key)
            writers = WriterIntervals(cap.writers[key], cap.writer_sources)
            has_writer = any(d.segment[:3] in cap.writer_sources for d in rows)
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
                body=(d.segment[:3],key,d.gen)
                stun=stun_at(stuns.get(body,()),d.us)
                reason = frame_reason(kind, prev, d, signed, stages.get((*body,d.frame)),stun)
                print(reason_identity(track, d), reason, sep="\t", file=labels)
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
                    if reason == ORDINARY:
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
                values = (track,d.frame,now,int(same_drawn_rig(prev,d)),int(reason==ORDINARY),int(signed),
                          serial,last_packet[0] if last_packet else 0)
                # Position and age are recorder inputs. Host draw is reserved exclusively for scoring.
                print(*values[:5],int(fresh),*values[5:],*d.rig,*(d.wire or ZERO),file=stream)
                prev=d
    save(out/"puppet-input.json",dict(session=session.name,journals=cap.files,traces=trace_inputs,inputsSha256=digest(frames),
        reasonsSha256=digest(reason_file),stunSources=stun_sources,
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


def decision_label(decision, premise, draw):
    if decision == "retained":
        if premise == ORDINARY:
            raise ValueError("ordinary witness unexpectedly yielded in compiled replay")
        return premise
    if premise != ORDINARY:
        raise ValueError("compiled replay took movement on a protected or discontinuous frame")
    if decision != "hold displayed":
        return decision
    if draw.wire is None:
        return "hold missing host position"
    if draw.age < 0:
        return "hold unknown packet age"
    return "hold stale host packet" if draw.age > 150 else "hold rejected packet order"


def apply_mode(cap, output, mode, reason_file):
    counts, attribution, displacement = defaultdict(Counter), {}, defaultdict(Counter)
    with output.open(encoding="ascii") as stream, reason_file.open(encoding="ascii") as labels:
        for track,key,kind,rows in modeled_tracks(cap):
            replacements = {}
            prev = prev_shown = None
            for d in rows:
                if not d.drawn():
                    prev = prev_shown = None
                    continue
                fields = stream.readline().split()
                identity, premise = labels.readline().rstrip("\r\n").rsplit("\t", 1)
                if (identity != reason_identity(track,d) or len(fields) != 7 or
                        tuple(map(int,fields[:3])) != (track,d.frame,1)):
                    raise ValueError("native output or decision witness differs from admitted draw")
                decision = DECISIONS[int(fields[3])]
                label = decision_label(decision, premise, d)
                counts[kind][decision] += 1
                attribution[key,d.segment,d.frame,d.us,d.gen] = (kind,label)
                retained = decision == "retained"
                use_recorded = mode == "local" or (retained and (mode == "puppet" or premise in ANCHORS))
                shown = d.rig if use_recorded else tuple(map(float,fields[4:]))
                if mode == "puppetDisplacement" and retained and premise not in ANCHORS:
                    if not same_drawn_rig(prev,d):
                        raise ValueError("native displacement crossed an identity or visibility boundary")
                    native_step = tuple(b-a for a,b in zip(prev.rig,d.rig))
                    projected_step = tuple(b-a for a,b in zip(prev_shown,shown))
                    error = dist(native_step,projected_step)
                    if error > .00025:
                        raise ValueError(f"yield failed to retain the recorded displacement ({error} m)")
                    audit = displacement[kind]
                    audit["continuousYieldFrames"] += 1
                    audit["maxVectorErrorM"] = max(audit["maxVectorErrorM"], error)
                replacements[d.segment,d.frame,d.us] = replace(d,rig=shown)
                prev, prev_shown = d, shown
            # Keep duplicate/ambiguous observations. Only replace the final admitted rig.
            cap.draws[key][False] = [replacements.get((d.segment,d.frame,d.us),d) for d in cap.draws[key][False]]
        if stream.readline() or labels.readline():
            raise ValueError("extra compiled draw or reason witness")
    return counts, attribution, displacement


class FarTime:
    """Attribute the production scorer's fractional intervals to the frame that finishes the movement."""
    def __init__(self, attribution):
        self.attribution = attribution
        self.rows = defaultdict(lambda: defaultdict(Counter))

    def interval(self, key, draw, paired_ms, over2_ms, over5_ms):
        kind, label = self.attribution[key,draw.segment,draw.frame,draw.us,draw.gen]
        bucket = self.rows[kind][label]
        bucket["intervals"] += 1
        bucket["pairedMs"] += paired_ms
        bucket["over2Ms"] += over2_ms
        bucket["over5Ms"] += over5_ms

    def reconcile(self, official):
        for kind,row in official.items():
            for field in ("pairedMs", "over2Ms", "over5Ms"):
                combined = sum(reason[field] for reason in self.rows[kind].values())
                if not isclose(combined, row[field] or 0., rel_tol=1e-10, abs_tol=1e-6):
                    raise ValueError(f"{kind} reasons do not reconcile with {field}: {combined} vs {row[field]}")


def score(session, out):
    proof=json.loads((out/"puppet-input.json").read_bytes())
    data, reason_file = out/"puppet-input.tsv", out/"puppet-reasons.tsv"
    if "reasonsSha256" not in proof:
        prepare(session,out)
        proof=json.loads((out/"puppet-input.json").read_bytes())
    if proof["inputsSha256"] != digest(data) or proof["reasonsSha256"] != digest(reason_file):
        raise ValueError("archive replay input or reason fingerprint changed")
    executable = str(Path("build/standalone-tests.exe").resolve())
    absolute, relative = out/"puppet-draws.tsv", out/"puppet-displacement-draws.tsv"
    for command, dest in (("enemy-puppet-replay",absolute),("enemy-puppet-displacement",relative)):
        subprocess.run([executable,command,str(data),str(dest)],check=True)

    cap,status=read_seats(session, False)
    before=motion.score_capture(cap)
    original = {key:sides[False] for key,sides in cap.draws.items()}
    facts=status["PC1"]["enemies"]["motionCorrections"]
    mins=facts["guestActiveMs"]/60000
    result, reasons, encounters = {}, {}, {}
    expected_reasons = None
    for mode, draws in (("local",absolute),("puppet",absolute),("puppetDisplacement",relative)):
        for key, rows in original.items():
            cap.draws[key][False] = rows
        counts, attribution, displacement = apply_mode(cap,draws,mode,reason_file)
        if expected_reasons is None:
            expected_reasons = attribution
        elif attribution != expected_reasons:
            raise ValueError("the two yield models used different ownership or packet decisions")
        times = FarTime(attribution)
        scored = motion.score_capture(cap,observe_interval=times.interval)
        if mode == "local" and scored != before:
            raise ValueError("local output differs from the archived motion score")
        times.reconcile(scored["byArchetype"])
        reasons[mode], encounters[mode] = times.rows, scored["stalkerEncounters"]
        extra=extras(cap)
        result[mode]={}
        for k in KINDS:
            row=scored["byArchetype"][k]
            glides=facts["byArchetype"][k]["glides"] if mode=="local" else 0
            result[mode][k]=dict(**{field:row[field] for field in ("occurrences","guestDraws","hostDraws","matchedDraws",
                "pairedMs","over2Ms","over5Ms","unmeasuredMs","unknownDraws","unsignedStepsOver1m","signedStepsOver1m")},
                **extra[k],glides=glides,glidesPerMinute=glides/mins if row["guestDraws"] else None,
                slidesPerMinute=extra[k]["slideCount"]/mins if row["matchedDraws"] else None)
    save(out/"puppet-score.json",dict(guestActiveMs=facts["guestActiveMs"],identicalLocalMotionScore=True,
        compiledDrawsSha256=digest(absolute),compiledDisplacementDrawsSha256=digest(relative),byMode=result,
        premises=counts,stalkerEncounters=encounters,farTimeByReason=reasons,displacementAudit=displacement,
        reasonAssignment="ending render, same frame evidence; local uses matched puppet decision strata",
        sameDecisionFrames=len(expected_reasons)))
    print(session.name,json.dumps(result["puppetDisplacement"]["runner"]),flush=True)


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("operation",choices=["prepare","score"])
    ap.add_argument("session",type=Path)
    ap.add_argument("output",type=Path)
    args=ap.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    (prepare if args.operation=="prepare" else score)(args.session,args.output)
