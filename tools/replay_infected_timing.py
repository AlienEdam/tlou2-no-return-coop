"""Replay the closed journals through the compiled production clock. Inputs are guest observations only."""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict, deque
from hashlib import sha256
from itertools import chain
import json
import math
from pathlib import Path
import subprocess

from enemy_motion import MAX_DRAW_US
from infected_render_score import direction

MASK = (1 << 32) - 1
FRESH = 150_000


def delta(a, b):
    return ((a - b + (1 << 31)) & MASK) - (1 << 31)


def quantiles(values, scale=1):
    if not values:
        return {"n": 0}
    a = sorted(values)
    at = lambda p: round(scale * a[min(len(a) - 1, int(len(a) * p))], 4)
    return dict(n=len(a), p50=at(.50), p90=at(.90), p99=at(.99), maximum=at(1.))


def file_sha256(path):
    digest = sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def batches(path):
    with path.open(encoding="utf8") as f:
        for line in f:
            yield json.loads(line)


def tracks(path, guest):
    result = defaultdict(dict)
    for b in batches(path):
        roots = {v["draw"]: v for v in b.get("hostRootDraws", [])}
        anims = {v["draw"]: v for v in b.get("infectedRenderDraws", [])}
        for i, d in enumerate(b["draws"]):
            a = b["actors"][d[0]]
            if a[9] in ("human", "untyped") or bool(a[10]) == guest:
                continue
            # Signed boots, room, spawner, occurrence and host ID. The last key
            # item is local generation; validate host generation separately.
            key = (*a[:7], a[8], a[9])
            result[key][d[1]] = (d, roots.get(i, {}), anims.get(i, {}))
    return {k: sorted(v.values(), key=lambda row: row[0][2]) for k, v in result.items()}


def marker(q):
    if q is None:
        return (0., 0., 0., 1.)
    r = math.radians(q) / 2
    return (0., math.sin(r), 0., math.cos(r))


def fmt(values):
    return " ".join(map(str, values))


def extract(rows, exact_only):
    events = []
    roots = {}
    clips = set()
    receipt_gaps = []
    previous_rx = 0
    for d, h, a in rows:
        frame, now = d[1:3]
        if not d[3] or not d[4] or not d[5]:
            # A missing or invisible draw breaks the blend seed.
            continue
        cap = h.get("captureUs")
        if h.get("sequence") and cap is not None and h["receiveUs"] <= now:
            # The 'fresh' submission is the actual bound transform. Interpolated
            # submissions are display results and cannot be fed back as packets.
            # The contemporaneous latest signed position is a separate observation.
            fresh = h["pose"] == "fresh" and h.get("submitted") is not None
            wire = d[12]
            if fresh or (not exact_only and h["pose"] == "interpolated" and wire):
                pos = h["submitted"] if fresh else wire
                rotation = h.get("submittedRotation") if fresh else None
                # A fresh signed endpoint identifies exactly what arrived at receiveUs.
                # A latest-wire observation on an interpolated draw is only available
                # at this draw, and its position is a proxy for that upper sequence.
                seen = h["receiveUs"] if fresh else now
                seq = h["sequence"]
                if seq not in roots or (fresh and not roots[seq][-1]):
                    roots[seq] = (seen, cap, pos, rotation, max(0, h["ageUs"] - (now - seen)), fresh)
        # A completed draw also proves that a list with a missing store row
        # had arrived by this time. Never backdate that observation.
        for record in (a.get("drawn"), a.get("stored")):
            if record and record[0] not in clips:
                seq,stamp=record[:2]
                clips.add(seq)
                events.append((now, 1, ("A", now, stamp)))
        ordinary = a.get("owner") in ("ordinary", "ordinary AI") and h.get("owner") == "ordinary"
        events.append((now, 2, ("D", now, frame, int(ordinary), *d[5], *marker(a.get("yaw")))))
    measured_rotations = exact_positions = 0
    prior_q = (0., 0., 0., 1.)
    for seq, (rx, cap, pos, q, age, fresh) in sorted(roots.items(), key=lambda x: (x[1][0], x[0])):
        exact_positions += int(fresh)
        if previous_rx and rx > previous_rx and rx-previous_rx <= FRESH:
            receipt_gaps.append(rx-previous_rx)
        previous_rx = rx
        if q is not None:
            prior_q = q
            measured_rotations += 1
        # Rotation is only independently observed on a fresh submission; carry
        # the preceding measured quaternion on interpolated rows, report coverage.
        events.append((rx, 0, ("P", rx, seq, cap, age, *pos, *prior_q)))
    events.sort(key=lambda e: (e[0], e[1], e[2][2]))
    return events, receipt_gaps, measured_rotations, exact_positions


def oracle_track(rows):
    samples = [(d[2], d[5]) for d, _, _ in rows if d[3] and d[4] and d[5]]
    return [t for t, _ in samples], [p for _, p in samples]


def oracle(track, raw):
    ts, points = track
    if not ts:
        return None
    # Host journal QPC and wire stamps share the physical host's timebase.
    # The oracle can interpolate two host draws; neither enters the selector.
    t = ts[0] + delta(raw, ts[0])
    j = bisect_left(ts, t)
    if j < len(ts) and ts[j] == t:
        return points[j]
    if not 0 < j < len(ts) or ts[j] - ts[j-1] > 100000:
        return None
    w = (t - ts[j-1])/(ts[j]-ts[j-1])
    return [x + w*(y-x) for x,y in zip(points[j-1],points[j])]


def motion_metrics(segments):
    moving=stalled=0
    for rows in segments:
        for i in range(6,len(rows)-6):
            p,a,b,q=rows[i-6],rows[i-1],rows[i],rows[i+6]
            def speed(x,y):
                return 1e6*math.hypot(y[2][0]-x[2][0], y[2][2]-x[2][2])/(y[1]-x[1])
            if not 0<q[1]-p[1]<=400000 or b[1]<=a[1]:
                continue
            v=speed(p,q)
            if .8<=v<=9:
                moving+=1
                stalled+=speed(a,b)<.1*v
    return dict(stalled=stalled,moving=moving,percent=round(100*stalled/moving,3) if moving else None)


def geometry_metrics(segments):
    count = duration = 0
    for rows in segments:
        previous = None
        for (_, start, a), (_, end, b) in zip(rows, rows[1:]):
            if not 0 < end - start <= MAX_DRAW_US:
                previous = None
                continue
            step = tuple(y - x for x, y in zip(a, b))
            length = math.sqrt(sum(x * x for x in step))
            flip, previous = direction(previous, step, start, end, length, .01)
            count += bool(flip or length > .30)
            duration += end - start
    return dict(count=count, ordinaryUs=duration, perMinute=round(count * 60e6 / duration, 3) if duration else None)


def compare(executable, label, guestfile, hostfile, evidence, exact_only=False):
    guest, host = tracks(guestfile, True), tracks(hostfile, False)
    path=evidence/(label+"-events.tsv")
    ordered=[];all_gaps=[];sources=rotations=exact_roots=0
    with path.open("w", encoding="ascii") as f:
        for key,rows in sorted(guest.items()):
            events, gaps, measured, exact = extract(rows, exact_only)
            if not any(e[2][0]=="P" for e in events):
                continue
            f.write("R\n")
            all_gaps.extend(gaps);rotations+=measured;exact_roots+=exact
            sources+=sum(e[2][0]=="P" for e in events)
            for _,_,event in events:
                f.write(fmt(event)+"\n")
            ordered.append((key,rows,events))
    output=evidence/(label+"-choices.tsv")
    subprocess.run([executable,"infected-timing-replay",path,output],check=True)
    base_by_type=defaultdict(list);matched_by_type=defaultdict(list)
    base_skew=[];matched_skew=[];base_step=[];matched_step=[]
    oracle_errors=[];signed_errors=[];delays=[];gaps_count=Counter();blends=Counter()
    oracle_by_type=defaultdict(list);counts=Counter()
    with output.open(encoding="ascii") as f:
        for key,rows,events in ordered:
            base_seg=base_by_type[key[-1]];matched_seg=matched_by_type[key[-1]]
            by_frame={d[1]:(d,h,a) for d,h,a in rows}
            host_tracks={k[7]:oracle_track(v) for k,v in host.items() if key[:7]==k[:7]}
            prior=None;base=[];matched=[];clip_times=deque(maxlen=8)
            life_blends=None
            for _,_,event in events:
                if event[0]=="P":
                    continue
                if event[0]=="A":
                    if not clip_times or delta(event[2],clip_times[-1])>=0:
                        clip_times.append(event[2])
                    continue
                _,now,frame,ordinary,*_=event
                parts=next(f).split()
                ready=int(parts[0]);stamp=int(parts[1]);delay=float(parts[2])
                pos=tuple(map(float,parts[3:6]));life_blends=list(map(int,parts[10:14]))
                d,h,a=by_frame[frame];displayed=d[5];generation=h.get("hostGeneration")
                if not ordinary:
                    clip_times.clear()
                if ordinary and prior and not prior[0] and frame==prior[1]+1 and ready:
                    base_step.append(math.dist(displayed,prior[2]));matched_step.append(math.dist(pos,prior[2]))
                if not ordinary or not ready or (prior and frame!=prior[1]+1):
                    base_seg.append(base);matched_seg.append(matched);base=[];matched=[]
                if ordinary and ready:
                    base.append((frame,now,displayed));matched.append((frame,now,pos));delays.append(delay)
                    if a.get("drawn") and (a["hostJobs"] or a["heldJobs"]) and h.get("captureUs"):
                        base_skew.append(abs(delta(h["captureUs"],a["drawn"][1])))
                    rel=sorted(delta(t,stamp) for t in clip_times)
                    if rel and rel[-1]>=-FRESH and rel[0]<=FRESH:
                        # Independently evaluate the available animation endpoints:
                        # a bracket interpolates, otherwise only one endpoint exists.
                        leg=0 if rel[0]<=0<=rel[-1] else min(rel,key=abs)
                        matched_skew.append(abs(leg));gaps_count["bracket" if leg==0 else "endpoint"]+=1
                    else:
                        gaps_count["noFreshAnimation"]+=1
                    expected=oracle(host_tracks.get(generation,([],[])),stamp)
                    if expected is not None:
                        error=math.dist(pos,expected);oracle_errors.append(error);oracle_by_type[key[-1]].append(error)
                    else:
                        counts["unpairedHostDraw"]+=1
                    if h.get("pose")=="fresh" and h.get("submitted") and generation in host_tracks:
                        sample=oracle(host_tracks[generation],h["captureUs"])
                        if sample is not None:signed_errors.append(math.dist(sample,h["submitted"]))
                prior=(ordinary,frame,displayed)
            base_seg.append(base);matched_seg.append(matched)
            if life_blends:blends.update(dict(zip(("started","finished","cut","large"),life_blends)))
        if f.readline():raise ValueError("unused production choices")
    if not (oracle_errors and signed_errors and matched_skew and all_gaps):
        raise ValueError("no independent host trajectory or animation coverage")
    report=dict(run=label,guestFile=str(guestfile),hostFile=str(hostfile),
        sha256={k:file_sha256(p) for k,p in (("guest",guestfile),("host",hostfile))},
        lives=len(ordered),receivedRoots=sources,exactBoundPositions=exact_roots,wirePositionProxies=sources-exact_roots,
        rootsWithMeasuredRotation=rotations,observationSpacingMs=quantiles(all_gaps,.001),
        baseRecordedRootUpperMinusAnimationLowerAbsMs=quantiles(base_skew,.001),
        matchedModeledEffectiveAnimationSkewAbsMs=quantiles(matched_skew,.001),animationCoverage=dict(gaps_count),
        displayDelayMs=quantiles(delays,.001),recordedNewestStalls=motion_metrics(chain.from_iterable(base_by_type.values())),
        modeledMatchedStalls=motion_metrics(chain.from_iterable(matched_by_type.values())),
        twitch1cmByType={kind:dict(recordedNewest=geometry_metrics(base_by_type[kind]),
                                   modeledMatched=geometry_metrics(matched_by_type[kind])) for kind in base_by_type},
        recordedNewestHandbackCm=quantiles(base_step,100),modeledMatchedHandbackCm=quantiles(matched_step,100),blends=dict(blends),
        independentHostErrorM=quantiles(oracle_errors),hostErrorByType={k:quantiles(v) for k,v in oracle_by_type.items()},
        measuredFreshWireVsHostM=quantiles(signed_errors),unpairedHostDraws=counts["unpairedHostDraw"],
        note="Clock consumes only received guest inputs. Host draws score the emitted capture times. Animation endpoints and blends are modeled; native clip evaluation and feet are unmeasured.")
    if report["independentHostErrorM"]["p90"]>1:
        raise AssertionError(("host trajectory p90 exceeds 1 m",report))
    (evidence/(label+"-result.json")).write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("executable",type=Path);parser.add_argument("label")
    parser.add_argument("guest",type=Path);parser.add_argument("host",type=Path);parser.add_argument("evidence",type=Path)
    parser.add_argument("--exact-only", action="store_true", help="only admit measured, authenticated fresh root transforms")
    args=parser.parse_args()
    args.evidence.mkdir(parents=True,exist_ok=True)
    compare(args.executable,args.label,args.guest,args.host,args.evidence,args.exact_only)
