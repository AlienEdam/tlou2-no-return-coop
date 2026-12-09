"""Compare archived rig positions with the production host trajectory, using only guest inputs to select it."""
from bisect import bisect_left
from collections import Counter, defaultdict
from math import dist, isclose
import subprocess

import enemy_motion as motion
import human_replication as human
from enemy_motion_writers import WriterIntervals, same
from replication_scorecard import quantile


def subtract(a, b):
    return tuple(x-y for x,y in zip(a,b))


def elapsed(row, dt, first, last):
    row["ms"] += dt
    for threshold in (2, 5):
        row[f"over{threshold}Ms"] += dt*sum(b-a for a,b in motion.outside(first,last,threshold))


def frame_writer(draw, index, helpers):
    p = draw.presentation or {}
    current = helpers.frame_calls(index, draw)
    body = p.get("bodyWriter", "unavailable") if p.get("bodyFrame") == draw.frame else "unobserved this frame"
    matrix = p.get("visualWriter", "unavailable") if p.get("matrixFrame") == draw.frame else "unobserved this frame"
    return dict(frame=draw.frame, generation=draw.gen, rig=draw.rig, body=draw.body, wire=draw.wire,
        bodyWriter=body, visualWriter=matrix, calls=[
        dict(site=c["site"], caller=hex(c["callerRva"]), before=c["before"], after=c["after"],
             changed=not same(c["before"],c["after"]), afterAtRig=same(c["after"],draw.rig),
             submittedAtRig=c["submittedInWorld"] and same(c["submitted"],draw.rig)) for c in current])


def prepare(cap, keys, guest_status, trace, policy, helpers):
    windows = policy.action_windows(guest_status,trace)
    terminal = helpers.terminal_windows(guest_status,trace)
    tracks = []
    for key in sorted(k for k in keys if all(k[6:])):
        guest, host = (human.Reference(motion.latest(cap.draws[key][s])) for s in (False,True))
        if not guest.rows:
            continue
        landings = {(r["segment"],r["generation"],r["frame"]) for r in cap.relocations[key]
                    if r["cause"] in ("signed birth","confirmed host teleport")}
        rows = []
        for i,(d,state) in enumerate(zip(guest.rows,helpers.labels(guest))):
            landing = (d.segment,d.gen,d.frame) in landings
            reset = not i or not guest.continuous(guest.rows[i-1],d) or landing
            owner = helpers.policy(d,key,state,windows,terminal,landing)
            if owner == "ordinary":
                # Only predicates recorded on the guest can change the model.
                if (d.human_state and d.human_state[3]&4) or state=="shooting":
                    owner = "local cover or weapon alignment"
                elif (d.presentation or {}).get("bodyWriter") == "signed action":
                    owner = "signed action writer"
                elif state == "unknown":
                    owner = "unknown local state"
            rows.append((d,state,owner,reset))
        tracks.append((key,guest,host,rows))
    return tracks


def production_positions(tracks, exe, folder):
    observations, output = folder/"source-positions.txt", folder/"selected-positions.txt"
    lookup = {}
    with observations.open("w",encoding="ascii") as f:
        count = 0
        def put(reset, observed, when, age, xyz):
            nonlocal count
            print(int(reset),int(observed),when,age,*xyz,file=f)
            count += 1
            return count
        for key,guest,host,rows in tracks:
            last = None
            prior_owner = None
            for d,state,owner,reset in rows:
                if reset:
                    last = None
                previous = last
                if last and (d.us-last[0]+last[1]>150000 or (d.wire is not None and d.age>150)):
                    last = previous = None
                    reset = True
                observe = False
                if d.drawn() and all(d.binding[1:3]) and d.wire is not None and 0<=d.age<=150:
                    age = d.age*1000
                    renewed = not last or age < last[1] or age+16000 < last[1]+d.us-last[0]
                    observe = renewed or last[2]!=d.wire
                    if observe:
                        last = (d.us,age,d.wire)
                if owner == "ordinary" and last:
                    handback = prior_owner != "ordinary"
                    if handback or reset or previous is None:
                        # Start a new ordinary span with the freshest observation available then.
                        # Keep its original receipt time and age when reseeding the selector.
                        line = put(True,True,*last)
                        if last[0] != d.us:
                            line = put(False,False,d.us,0,(0,0,0))
                    else:
                        line = put(False,observe,d.us,d.age*1000 if observe else 0,d.wire or (0,0,0))
                    lookup[line] = (key,d.frame,d.gen,d.segment)
                prior_owner = owner
    subprocess.run([str(exe),"host-motion-replay",str(observations),str(output)],check=True)
    result = {}
    with output.open(encoding="ascii") as f:
        for i,line in enumerate(f,1):
            if i not in lookup or line.strip()=="missing":
                continue
            values = list(map(float,line.split()))
            if len(values)!=6:
                raise ValueError("unreadable production selector output")
            result[lookup[i]] = tuple(values[:3])
    if i != count:
        raise ValueError("incomplete production selector output")
    return result


def score_tracks(tracks, positions, cap, baseline, helpers, detailed):
    sums, q, cover, pops = defaultdict(lambda: defaultdict(Counter)), defaultdict(lambda: defaultdict(list)), Counter(), defaultdict(Counter)
    animation_arm, cover_sources = Counter(), Counter()
    occurrences = []
    for key,guest,host,rows in tracks:
        clock = motion.SharedClock(cap.clocks[key[:4]])
        hs = helpers.labels(host)
        gi = WriterIntervals(cap.writers[key],cap.writer_sources)
        hi = WriterIntervals(cap.host_writers[key],cap.host_writer_rows)
        lives = defaultdict(lambda:dict(time=Counter(), dispositions=Counter(), matrix=Counter(), chain=Counter()))
        states, covers, ownership = Counter(), Counter(), Counter()
        paired_edges = {}
        prev = prior_match = prior_pose = None
        for d,state,owner,reset in rows:
            if guest.visible(d):
                states[state] += 1
            pose = d.rig if owner!="ordinary" else positions.get((key,d.frame,d.gen,d.segment))
            timing = clock.host_time(d.us,d.segment)
            match = host.at(*timing) if timing and guest.visible(d) else None
            peer = helpers.bracket(host,hs,timing) if match else None
            groups = ["all",state]
            if peer == "in cover": groups.append("host in cover")
            if state == peer and state in ("in cover","death"):
                groups.append("both "+state)
            if match:
                ownership[owner] += 1
                raw = (d.presentation or {}).get("animation",{})
                animation_arm[owner,raw.get("outcome","historical")] += 1
                distance = dist(d.rig,match[0])
                if detailed:
                    observed = dict(frame=d.frame,guestUs=d.us,gapM=distance,guestState=state,hostState=peer)
                    if d.alive and peer not in ("death","transition in clock bracket"):
                        paired_edges["lastGuestAliveWithLivePeer"] = observed
                    if state == peer == "death":
                        paired_edges.setdefault("firstBothDead",observed)
                for group in groups:
                    q[group]["actual"].append(distance)
                    if pose is not None:
                        q[group]["host"].append(dist(pose,match[0]))
                        q[group]["actualOnHostCoverage"].append(distance)
                if peer == "in cover":
                    a = (d.presentation or {}).get("animation",{})
                    label = a.get("outcome","historical")
                    cover_sources[label,bool(a.get("completed")),bool(a.get("peer")),bool(a.get("requestedSequence"))] += 1
                    covers[state,label] += 1
                    cover[state,label] += 1
                if detailed and state in ("melee","death"):
                    life = lives[state]
                    if distance > life.get("maxGapM",-1):
                        hnext = bisect_left(host.times,timing[0])
                        left = max(0,hnext-1)
                        life.update(maxGapM=distance,guest=frame_writer(d,gi,helpers),
                            hostBracket=[frame_writer(h,hi,helpers) for h in host.rows[left:hnext+1]],
                            hostPosition=match[0],hostState=peer, owner=owner,
                            keyFrameBodyToRigM=dist(d.body,d.rig) if d.body else None)
            if prev and guest.continuous(prev,d):
                true_step = dist(prev.rig,d.rig)
                if prior_pose is not None and pose is not None:
                    for group in ("all",state):
                        pops[group]["modelEligible"] += 1
                        pops[group]["modelOver1"] += dist(prior_pose,pose)>1
                        pops[group]["actualOver1OnCoverage"] += true_step>1
                if match and prior_match and match[1:] == prior_match[1:]:
                    dt = (d.us-prev.us)/1000
                    a,b = subtract(prev.rig,prior_match[0]),subtract(d.rig,match[0])
                    for group in groups:
                        if group=="host in cover" and prior_peer != peer:
                            continue
                        if group.startswith("both ") and (prior_peer!=peer or previous_state!=state):
                            continue
                        elapsed(sums[group]["actual"],dt,a,b)
                        if prior_pose is not None and pose is not None:
                            elapsed(sums[group]["host"],dt,subtract(prior_pose,prior_match[0]),subtract(pose,match[0]))
                            elapsed(sums[group]["actualOnHostCoverage"],dt,a,b)
                    if detailed and state in ("melee","death"):
                        life = lives[state]
                        before = life["time"]["over2Ms"]
                        elapsed(life["time"],dt,a,b)
                        over = life["time"]["over2Ms"]-before
                        if over:
                            p = d.presentation or {}
                            body = p.get("bodyWriter","unavailable") if p.get("bodyFrame")==d.frame else "no current-frame body writer"
                            mat = p.get("visualWriter","unavailable") if p.get("matrixFrame")==d.frame else "no current-frame matrix writer"
                            life["dispositions"][body] += over
                            life["matrix"][mat] += over
                            path = gi.between(prev,d)
                            ident = path["result"]
                            if "bodySite" in path: ident += " / "+path["bodySite"]
                            if same(prev.rig,d.rig): ident += " / unchanged guest rig"
                            life["chain"][ident] += over
            prev,prior_match,prior_pose,prior_peer,previous_state=d,match,pose,peer,state
        first = {}
        if detailed:
            for seat,ref,idx in (("guest",guest,gi),("host",host,hi)):
                for i,d in enumerate(ref.rows):
                    if d.alive or not ref.visible(d): continue
                    before=ref.rows[i-1] if i else None
                    edge = (before and before.alive and ref.visible(before) and before.segment==d.segment
                            and before.gen==d.gen and before.binding[1:3]==d.binding[1:3]
                            and before.frame+1==d.frame and 0<d.us-before.us<=motion.MAX_DRAW_US)
                    first[seat]=dict(first=frame_writer(d,idx,helpers), continuous=bool(edge),
                        previous=frame_writer(before,idx,helpers) if edge else None,
                        stepM=dist(d.rig,before.rig) if edge else None)
                    if seat == "guest":
                        for label, sample in (("firstDead",d),("precedingLive",before if edge else None)):
                            timing = clock.host_time(sample.us,sample.segment) if sample else None
                            match = host.at(*timing) if timing else None
                            if match:
                                first[seat][label+"Peer"] = dict(gapM=dist(sample.rig,match[0]),
                                    state=helpers.bracket(host,hs,timing), position=match[0])
                    break
                if seat in first:
                    larger = []
                    for before,after in zip(ref.rows,ref.rows[1:]):
                        if before.alive or after.alive or not ref.continuous(before,after):
                            continue
                        distance = dist(before.rig,after.rig)
                        if distance>1:
                            path = idx.between(before,after)
                            larger.append(dict(fromFrame=before.frame,toFrame=after.frame,metres=distance,
                                writerPath=path["result"],calls=len(path["calls"]),
                                start=before.rig,end=after.rig))
                    first[seat]["postDeathStepsOver1m"] = larger
        occurrences.append(dict(target=key,guestStates=states,pairedOwners=ownership,
            hostCover=[[s,o,n] for (s,o),n in sorted(covers.items())],gaps=lives,firstCorpse=first,
            pairedDeathEdges=paired_edges))
    for state,r in baseline["rows"].items():
        for actual,field in (("ms","pairedMs"),("over2Ms","over2Ms"),("over5Ms","over5Ms")):
            if not isclose(sums[state]["actual"][actual],r[field] or 0,abs_tol=.005):
                raise ValueError(f"baseline {state}/{field} differs from measured rigs")
    return dict(intervals=sums, steps=pops, quantiles={s:{k:dict(n=len(v),p50=quantile(v,.5),p90=quantile(v,.9))
        for k,v in vv.items()} for s,vv in q.items()},hostCover=[[s,o,n] for (s,o),n in sorted(cover.items())],
        animationArm=[[*k,n] for k,n in sorted(animation_arm.items())],
        hostCoverSources=[[*k,n] for k,n in sorted(cover_sources.items())],occurrences=occurrences)
