"""Score signed guest renders using independent final rig and animation-job observations."""
from collections import Counter, defaultdict
from math import dist, sqrt


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def direction(previous, step, start, end, length, threshold):
    if length <= threshold:
        return False, previous
    return bool(previous and end-previous[0] <= 150000 and dot(previous[1], step) < 0), (start, step)


def endpoint(source, d):
    return (source.get("owner") == "ordinary" and source.get("pose") in ("fresh", "interpolated", "extrapolated")
            and source.get("submitted") is not None and dist(source["submitted"], d.rig) <= .001)


def writer_class(witness):
    writer = witness.get("writer")
    if not writer or writer == "host stream":
        return writer
    owner = witness.get("owner")
    if owner in ("signed", "attached", "reaction", "physics", "signed action", "attached physical action"):
        return owner
    if "hold" in writer:
        return "hold"
    return "native"


def score(capture, latest, consecutive):
    totals = defaultdict(Counter)
    episodes, contrary, switches, returns, resets = [], [], [], [], []
    for key, sides in capture.draws.items():
        kinds = capture.kinds[key] - {"untyped", "human"}
        if len(kinds) != 1 or not sides.get(False):
            continue
        kind = next(iter(kinds))
        group = totals[kind]
        frames = latest(sides[False])
        directions = [None, None]
        yaw_step = predicted_step = None
        streak, uncertain = [], []

        def close(rows, unknown=False):
            if rows:
                duration = rows[-1][1].us - rows[0][0].us
                if duration >= 200000 and (not unknown or any(item[2] for item in rows)):
                    group["unknownMovementUs" if unknown else "glideUs"] += duration
                    group["unknownStreaks" if unknown else "glides"] += 1
                    episodes.append(dict(key=key, generation=rows[0][0].gen, segment=rows[0][0].segment,
                                         archetype=kind, start=rows[0][0].frame, end=rows[-1][1].frame,
                                         durationUs=duration, unknown=unknown,
                                         families=dict(sum((Counter(r[3]) for r in rows),Counter())),
                                         frames=[dict(frame=b.frame,us=b.us,rig=b.rig,priorRig=a.rig,source=sample(b)[1],
                                                      animation=sample(b)[0]) for a,b,_,_ in rows]))
            rows.clear()

        def sample(d):
            return capture.infected_renders.get((key, d.gen, d.segment, d.frame, d.us), ({}, {}))

        for d in frames:
            witness, source = sample(d)
            submitted = source.get("submitted")
            if d.drawn() and source.get("owner") == "ordinary" and submitted is not None:
                miss = dist(submitted, d.rig)
                if miss > .001:
                    group["contraryFinalWriters"] += 1
                    contrary.append(dict(key=key,generation=d.gen,frame=d.frame,metres=miss,
                                         writer=witness.get("writer"),submitted=submitted,rig=d.rig))

        for a, b in zip(frames, frames[1:]):
            prev, h = sample(a)
            cur, j = sample(b)
            reasons=("binding","source generation","signed birth","confirmed relocation","expiry","signed or physical handback","reacquisition")
            for bit,name in enumerate(reasons):
                if j.get("resetMask",0)&(1<<bit):
                    resets.append(dict(key=key,generation=b.gen,frame=b.frame,reason=name))
            if not consecutive(a, b) or a.binding[1] != b.binding[1]:
                directions = [None, None]
                yaw_step = predicted_step = None
                close(streak)
                close(uncertain, True)
                continue
            dt = b.us-a.us
            group["visibleUs"] += dt
            step = tuple(y-x for x,y in zip(a.rig,b.rig))
            length = sqrt(dot(step,step))
            flips = []
            for i,threshold in enumerate((0,.01)):
                flip, directions[i] = direction(directions[i],step,a.us,b.us,length,threshold)
                flips.append(flip)
            ya, yb = prev.get("yaw"), cur.get("yaw")
            yaw_flip = False
            if ya is not None and yb is not None:
                group["yawKnownUs"] += dt
                dy = (yb-ya+180)%360-180
                if dy:
                    yaw_flip = bool(yaw_step and b.us-yaw_step[0] <= 150000 and yaw_step[1]*dy < 0)
                    yaw_step = a.us,dy
            else:
                yaw_step = None
            writers = writer_class(prev),writer_class(cur)
            writer_swap = all(writers) and writers[0]!=writers[1]
            if all(writers):
                group["writerKnownUs"] += dt
            if all(writers) and ya is not None and yb is not None:
                group["fullKnownUs"] += dt
            group["geometry1cm"] += bool(flips[1] or length>.30)
            group["full"] += bool(flips[0] or length>.30 or yaw_flip or writer_swap)
            for field, pair in (("owner",(prev.get("owner"),cur.get("owner"))),("writer",writers),("phase",(h.get("pose"),j.get("pose")))):
                if all(pair) and pair[0]!=pair[1]:
                    switches.append(dict(key=key,generation=b.gen,frame=b.frame,kind=field,archetype=kind,
                                         previous=pair[0],current=pair[1],metres=length))
            if (predicted_step and h.get("pose")=="extrapolated" and j.get("pose")=="fresh" and
                    j.get("sequence",0)>h.get("sequence",0) and endpoint(h,a) and endpoint(j,b) and dot(predicted_step,step)<0):
                group["predictionReversals"] += 1
                returns.append(dict(key=key,generation=b.gen,frame=b.frame,metres=length))
            predicted_step = step if endpoint(j,b) and j.get("pose")=="extrapolated" else None
            eligible = endpoint(h,a) and endpoint(j,b)
            if eligible:
                group["eligibleUs"] += dt
            host_job = bool(cur.get("hostJobs") or cur.get("heldJobs"))
            stock_job = bool(cur.get("stockJobs"))
            unknown = host_job==stock_job or (host_job and not (cur.get("drawn") and cur["drawn"][2]))
            if eligible and unknown: group["unknownReplayUs"] += dt
            moving = eligible and length*1e6/dt>.5
            labels = ("binding","ownership","sequence","payload","completion","decoder","unwrap","bodyMismatch","unreadable")
            families = {n:v for n,v in zip(labels,cur.get("refusals",())) if v}
            if not cur.get("arrivals"): families["no arrival"]=1
            item = a,b,unknown,families
            if moving and stock_job and not unknown: streak.append(item)
            else: close(streak)
            if moving and (unknown or stock_job): uncertain.append(item)
            else: close(uncertain,True)
        close(streak)
        close(uncertain,True)
    by_kind = {}
    for kind, counts in totals.items():
        row = {k:counts[k] for k in ("visibleUs","eligibleUs","glides","glideUs","unknownReplayUs","unknownMovementUs",
               "unknownStreaks","full","geometry1cm","yawKnownUs","writerKnownUs","fullKnownUs","contraryFinalWriters","predictionReversals")}
        for key,name in (("full","fullPerMinute"),("geometry1cm","geometry1cmPerMinute")):
            row[name] = 60000000*row[key]/row["visibleUs"] if row["visibleUs"] else None
        row["fullCoverage"] = bool(row["visibleUs"] and row["fullKnownUs"]==row["visibleUs"])
        if not row["fullCoverage"]: row["fullPerMinute"] = None
        row["glideSecondsPerEligibleMinute"] = 60*row["glideUs"]/row["eligibleUs"] if row["eligibleUs"] and not row["unknownMovementUs"] else None
        row["switchStepQuantilesM"] = {}
        for field in ("owner","writer","phase"):
            steps=sorted(s["metres"] for s in switches if s["archetype"]==kind and s["kind"]==field)
            if steps:row["switchStepQuantilesM"][field]=[steps[round((len(steps)-1)*q)] for q in (.5,.9,1)]
        by_kind[kind] = row
    return dict(archetypes=by_kind,streaks=episodes,contrary=contrary,transitions=switches,predictionReturns=returns,resets=resets)
