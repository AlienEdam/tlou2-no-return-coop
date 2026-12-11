"""Model the opt-in matched selector on selected archived draws. Missing native operands limit the model."""
import argparse
from bisect import bisect_right
from collections import Counter
import json
import math
from pathlib import Path
import subprocess

import death_outcomes
import enemy_motion as motion
import human_replication as human
import replication_scorecard as sc
from replay_infected_timing import marker

FREE = {int(sc.sid(n)) for n in ("BehaviorMoveTo", "BehaviorShootMoving")}


def candidate(d, follow_proxy=False):
    if not d.drawn() or not d.human_state or not all(d.binding):
        return False
    tick, behavior, move, flags, firing = d.human_state
    following = follow_proxy and not behavior and (d.presentation or {}).get("animation",{}).get("peer")
    return bool(tick and (behavior in FREE or following) and not move and not flags & 60 and not firing
                and (d.presentation or {}).get("navChoice") is not None)


def source_state(ref, when, error, segment):
    # The archived wire lacks a stance. Require a continuous host bracket at
    # estimated source time plus ground travel during the preceding 100 ms.
    if not ref.at(when,error,segment):
        return False
    last = bisect_right(ref.times,when-error)-1
    end = bisect_right(ref.times,when+error)
    prev = bisect_right(ref.times,when-100000)-1
    if prev < 0 or end >= len(ref.rows) or any(not candidate(d) for d in ref.rows[prev:end+1]):
        return False
    if ref.breaks[prev] != ref.breaks[end]:
        return False
    a,b = ref.rows[prev],ref.rows[last]
    dt = (b.us-a.us)/1000
    x,y,z = (v-w for v,w in zip(b.rig,a.rig))
    horizontal = math.hypot(x,z)
    return 0 < dt <= 250 and .0001*dt < horizontal < .012*dt and abs(y)<=.04+.6*horizontal


def replay(folder, exe, out):
    out.mkdir(parents=True,exist_ok=True)
    statuses, _, _, _, seats = sc.load_archive(folder,True)
    cap = death_outcomes.read_motion(folder,seats,statuses)
    keys = {k for k,kinds in cap.kinds.items() if kinds-{"untyped"}=={"human"} and all(k[6:])}
    guest = next(s for s in statuses.values() if s["role"]=="guest")
    windows = human.finisher_returns(guest)
    events, poses = out/"human-events.txt", out/"human-poses.txt"
    indices = []
    counts = Counter()
    with events.open("w",encoding="ascii") as f:
        for key in sorted(keys):
            ref = human.Reference(motion.latest(cap.draws[key][True]))
            local = human.Reference(motion.latest(cap.draws[key][False]))
            if not all(len(cap.sources[key[:4]][s])==1 for s in (True,False)):
                continue
            clock = motion.SharedClock(cap.clocks[key[:4]])
            prev = last = host_free = None
            seq = 0
            for d in local.rows:
                if not d.drawn():
                    prev=None
                    continue
                fit=clock.host_time(d.us,d.segment)
                reset=not prev or not local.continuous(prev,d)
                if reset:
                    print("R",file=f)
                    last=host_free=None
                observed=d.wire is not None and 0<=d.age<=150
                ordinary=False
                if fit and observed:
                    t,e,segment=fit
                    when=t-d.age*1000
                    source_free=source_state(ref,when,e,segment)
                    ordinary=candidate(d, follow_proxy=True) and source_free
                    if last is None or last[0]!=d.wire or d.age<last[1] or d.age*1000+16000<last[1]*1000+d.us-last[2]:
                        if source_free != host_free:
                            print("S",d.us,file=f)
                            host_free=source_free
                        seq+=1
                        print("P",d.us,seq,round(when)&0xffffffff,d.age*1000,*d.wire,*marker(d.yaw),file=f)
                        last=(d.wire,d.age,d.us)
                ordinary=ordinary and bool(host_free)
                animation=(d.presentation or {}).get("animation",{})
                if animation.get("peer") and animation.get("completed") and animation.get("captureUs"):
                    print("A",d.us,animation["captureUs"],file=f)
                if d.owner in ("signed action","physical combat") or not d.alive:
                    ordinary=False
                if reset:
                    ordinary=False
                print("D",d.us,d.frame,int(ordinary),*d.rig,*marker(d.yaw),file=f)
                indices.append((key,d.segment,d.gen,d.frame))
                counts["guestDraws"]+=1
                counts["candidateDraws"]+=ordinary
                prev=d
    subprocess.run([str(exe),"human-timing-replay",str(events),str(poses)],check=True)
    positions={}
    with poses.open() as f:
        for idx,line in zip(indices,f,strict=True):
            v=line.split()
            if v[0]=="1":
                positions[idx]=tuple(map(float,v[3:6]))
    counts["selectedDraws"]=len(positions)
    result={"scope":"counterfactual using observed guest wire XYZ, estimated capture time, guest yaw proxy, host class proxy, completed peer job as a guest follow-lease proxy and no simulated AI response",
            "coverage":counts,"issues":cap.issues}
    for name, override in (("recorded",None),("modeled",positions)):
        r=human.motion_rows(cap,keys,sc.sid,sc.quantile,windows,override)
        combat = r["rows"]["combat moving"]
        unsigned = [j["metres"] for j in r["steps"] if not j["signed"] and j["state"]=="combat moving"]
        result[name]={"all":r["rows"]["all"],"combat moving":dict(combat,
            unsignedOver5m=sum(step>5 for step in unsigned),maxUnsignedOver1m=max(unsigned,default=None)),**r["driftClasses"]}
    (out/"comparison.json").write_text(json.dumps(result,indent=2,allow_nan=False),encoding="utf8")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("session","exe","output"):
        p.add_argument("--"+name,type=Path,required=True)
    args=p.parse_args()
    replay(args.session,args.exe.resolve(),args.output)
