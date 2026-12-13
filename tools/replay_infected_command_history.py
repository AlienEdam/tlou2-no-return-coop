"""Replay recorded guest receipt order and shared-clock targets through the native infected job."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import json
from pathlib import Path
import subprocess

from replay_infected_pose import timeline
from replay_infected_timing import batches, delta


def packets(path):
    result = defaultdict(list)
    for batch in batches(path):
        for row in batch.get("animationCommands", []):
            if row[6] == 1:
                result[tuple(row[:6])].append((row[7], row[8], row[9]))
    for rows in result.values():
        rows.sort()
    return result


def host_samples(path):
    result = defaultdict(dict)
    for batch in batches(path):
        for d in batch["draws"]:
            a = batch["actors"][d[0]]
            if a[10] and all(d[3:6]):
                result[tuple(a[:7])][d[2]] = a
    return result


def score(a, b, elapsed):
    if not a or not b:
        return None
    step = delta(b, a)
    return dict(step=step, repeated=step == 0, large=step > elapsed + 20000)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("guest", "host", "events", "exe", "out"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    events = json.loads(args.events.read_bytes())
    lives = timeline(args.guest)
    received = packets(args.guest)
    host = host_samples(args.host)
    ledgers = []
    tapes = [[], []]
    for number, event in enumerate(events):
        key = tuple(event["identity"])
        frames = lives[key]
        frame = event["frame"]
        prior, release = frames[frame-1], frames[frame]
        rows = sorted((i, frames[i]) for i in range(frame-32, frame+1) if i in frames)
        target = prior[1].get("timing", {}).get("bodyCaptureUs")
        origin = target or prior[2]["sourceClock"]
        queue = received[key[:6]]
        times = [r[0] for r in queue]
        at = bisect_right(times, prior[0][2])
        knots = queue[:at]
        late = [q for q in knots[-64:] if target and delta(q[2], target)>0]
        lower = [q for q in knots[-64:] if target and delta(q[2], target)<=0]
        entry = dict(frame=frame, life=event["life"], identity=key, group=event["classification"],
                     previousHeldJobs=prior[2]["heldJobs"], previousTarget=target,
                     newer=len(late), lower=lower[-1] if lower else None, upper=late[0] if late else None,
                     previousDraw=prior[0][2], previousArrival=prior[2]["arrival"],
                     previousDrawn=prior[2]["drawn"], releaseDrawn=release[2]["drawn"],
                     actualSource=score(prior[2]["sourceClock"], release[2]["sourceClock"],event["elapsedUs"]),
                     actualShown=score(prior[2]["clock"], release[2]["clock"],event["elapsedUs"]),
                     actualPreviousShown=score(frames[frame-2][2].get("clock"),prior[2]["clock"],prior[0][2]-frames[frame-2][0][2]),
                     actualPreviousSource=score(frames[frame-2][2].get("sourceClock"),prior[2]["sourceClock"],prior[0][2]-frames[frame-2][0][2]),
                     previousElapsed=prior[0][2]-frames[frame-2][0][2],
                     bracketSpan=delta(late[0][2],lower[-1][2]) if late and lower else None,
                     historicalSnapshot=None,
                     elapsed=event["elapsedUs"], missingTargets=[])
        extra = []
        if event["senderGapStartingSequences"]:
            p, q = event["packets"][:2]
            draws = sorted((t,a) for t,a in host[key[:7]].items() if p[2]<t<q[2])
            preceding = max((t for t in host[key[:7]] if t<=p[2]), default=None)
            if preceding is not None:
                boundary = host[key[:7]][preceding]
                entry["lastHostDrawBeforeSend"] = [preceding,boundary[11],boundary[12],boundary[8],boundary[13]]
            entry["hostBodies"] = sorted({a[11] for _,a in draws})
            entry["hostHandles"] = sorted({a[12] for _,a in draws})
            entry["hostGenerations"] = sorted({a[8] for _,a in draws})
            entry["hostRigs"] = sorted({a[13] for _,a in draws})
            # Sensitivity only. Intermediate host payloads and their network latency were never recorded.
            for index,(t,_) in enumerate(draws,1):
                alpha = (t-p[2])/(q[2]-p[2])
                cap = (p[1]+round(alpha*delta(q[1],p[1]))) & 0xffffffff
                rx = p[3]+round(alpha*(q[3]-p[3]))
                extra.append((rx,p[0]*64+index,cap))
            entry["assumedAdditionalCommands"] = len(extra)
            entry["estimatedAddedBytes"] = round(len(extra)*(p[4]+q[4])/2)
        first = max(0,bisect_right(times,rows[0][1][0][2])-40)
        end = bisect_right(times,release[0][2])
        for mode,tape in enumerate(tapes):
            tape.append(f"C {number}")
            stream = sorted([(t,s*64,c) for t,s,c in queue[first:end]]+(extra if mode else []))
            cursor = 0
            for f,(d,h,j) in rows:
                while cursor<len(stream) and stream[cursor][0]<=d[2]:
                    _,seq,cap=stream[cursor]
                    tape.append(f"P {seq} {10000000+delta(cap,origin)}")
                    cursor+=1
                t=h.get("timing",{}).get("bodyCaptureUs")
                if t is None:
                    if not mode:
                        entry["missingTargets"].append(f)
                    t=j.get("sourceClock")
                if not t:
                    continue
                elapsed=d[2]-frames.get(f-1,(d,None,None))[0][2]
                tape.append(f"D {f} {max(1,elapsed)} {10000000+delta(t,origin)}")
        ledgers.append(entry)
    summary={}
    for name,mode,depth in (("legacy",0,8),("fixedGuest",0,32),("hostScenario",1,32)):
        tape=args.out/(name+".txt")
        tape.write_text("\n".join(tapes[mode])+"\n")
        output=args.out/(name+".out")
        with (args.out/(name+".log")).open("w") as log:
            subprocess.run([str(args.exe),"infected-command-history",str(tape),str(output),str(depth)],
                           stdout=log,stderr=subprocess.STDOUT,check=True)
        results={}
        for line in output.read_text().splitlines():
            event,fr,ok,source,shown,reason,lo,hi,blend=map(int,line.split())
            results[event,fr]=dict(ok=ok,source=source,shown=shown,reason=reason,lower=lo/64,upper=hi/64,blend=blend)
        counts=defaultdict(Counter)
        for n,e in enumerate(ledgers):
            f=e["frame"]
            a,b,c=(results.get((n,i),{}) for i in (f-2,f-1,f))
            pair=dict(previous=b,release=c,source=score(b.get("source"),c.get("source"),e["elapsed"]),
                      shown=score(b.get("shown"),c.get("shown"),e["elapsed"]),
                      previousShown=score(a.get("shown"),b.get("shown"),e["previousElapsed"]),
                      previousSource=score(a.get("source"),b.get("source"),e["previousElapsed"]))
            e[name]=pair
            count=counts[e["group"]]
            count["events"]+=1
            count["noEarlier"]+=b.get("reason")==8
            count["previousBlend"]+=bool(b.get("blend"))
            count["releaseBlend"]+=bool(c.get("blend"))
            for field in ("source","shown","previousShown","previousSource"):
                if pair[field]:
                    count[field+"Comparable"]+=1
                    count[field+"Repeated"]+=pair[field]["repeated"]
                    count[field+"Large"]+=pair[field]["large"]
        summary[name]=counts
    for e in ledgers:
        if e["group"]=="guest hold":
            e["assignedPath"] = ("NoEarlier -> last good" if e["legacy"]["previous"].get("reason")==8 and
                                 e["previousHeldJobs"] and e["newer"]==8 and e["lower"] else "unresolved")
            e["offlineBracketRestored"] = bool(e["fixedGuest"]["previous"].get("blend"))
        else:
            e["assignedPath"] = "sender publication gap"
    (args.out/"events.json").write_text(json.dumps(ledgers,indent=2))
    (args.out/"summary.json").write_text(json.dumps(summary,indent=2))
    print(json.dumps(summary,indent=2))


if __name__=="__main__":
    main()
