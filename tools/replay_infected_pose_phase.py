"""Compare matched running draws with the authenticated command bracket and native phase fixture."""
import argparse
from bisect import bisect_right
from collections import Counter, deque
import csv
import json
import math
from pathlib import Path
import subprocess

from replay_enemy_command_transport import read
from replay_infected_command_history import packets
from replay_infected_pose import job, timeline
from replay_infected_timing import delta


def distribution(values):
    ordered = sorted(values)
    if ordered:
        return {k: ordered[round((len(ordered)-1)*q)] for k, q in
                (("median", .5), ("p90", .9), ("p99", .99), ("max", 1))}
    return {}


def running(frames):
    window = deque(maxlen=5)
    for frame, (draw, root, render) in sorted(frames.items()):
        now = draw[2]
        if window and (frame != window[-1][0]+1 or not 0 < now-window[-1][1] <= 125000):
            window.clear()
        if not (all(draw[3:6]) and root.get("owner") == "ordinary"
                and root.get("timing", {}).get("mode") == "matched" and not root.get("resetMask")):
            window.clear()
            continue
        window.append((frame, now, draw[5]))
        elapsed = now-window[0][1]
        if len(window) == 5 and 0 < elapsed <= 250000 and math.dist(window[0][2], draw[5])*1e6 >= 1.5*elapsed:
            yield frame, now, now-window[-2][1], root["timing"].get("bodyCaptureUs"), render


def measure(guest, host):
    received = packets(guest)
    sent, drops = read(host, (0, 2))
    rows = []
    for life, (key, frames) in enumerate(timeline(guest).items(), 1):
        arrivals = received[key[:6]]
        times = [p[0] for p in arrivals]
        for frame, now, dt, target, render in running(frames):
            row = dict(life=life, identity=" ".join(map(str,key)), frame=frame, guestUs=now, elapsedUs=dt,
                       job=job(render), target=target, source=render["sourceClock"], shown=render["clock"],
                       drawn=render["drawn"][0] if render["drawn"] else None, result="unobserved")
            rows.append(row)
            if target is None or not row["drawn"] or not row["source"]:
                continue
            end = bisect_right(times, now)
            seen = arrivals[max(0,end-32):end]
            offsets = [(delta(p[2],target),p) for p in seen]
            left = max((v for v in offsets if v[0] <= 0), default=None)
            right = min((v for v in offsets if v[0] > 0), default=None)
            if left is None or right is None:
                row["result"] = "no received bracket"
                continue
            age, lo = left
            ahead, hi = right
            span = ahead-age
            weight = -age/span
            def departure(packet):
                entries = sent.get((*key[:6],packet[1],packet[2]), ())
                if len(entries)==1 and entries[0][0]==0:
                    return entries[0][1]
            a, b = departure(lo), departure(hi)
            row.update(lower=lo[1], upper=hi[1], lowerUs=lo[2], upperUs=hi[2], spanUs=span,
                       hostSendIntervalUs=b-a if a is not None and b is not None else None,
                       upperArrivalLeadUs=now-hi[0], targetOffsetUs=-age, targetWeight=weight)
            if row["job"] != "host" or render["hostJobs"] != 1 or lo[1] != row["drawn"]:
                row["result"] = "other job or selection"
            elif not delta(row["source"],target):
                row["result"] = "at target" if age else "exact knot"
            elif not delta(row["source"],lo[2]):
                row["result"] = "at earlier knot"
            else:
                row["result"] = "other source"
    return rows, drops


def replay(exe, rows, out, name, check):
    tape = out/"phase-input.txt"
    sample = [r for r in rows if "targetWeight" in r]
    with tape.open("w") as f:
        for i,r in enumerate(sample):
            print(i,r["spanUs"],r["targetOffsetUs"], file=f)
    result = out/(name+"-phase.txt")
    with (out/(name+".log")).open("w") as log:
        subprocess.run([exe,"infected-pose-phase",tape,result],check=True,stdout=log,stderr=subprocess.STDOUT)
    lines = result.read_text().splitlines()
    if len(lines) != len(sample):
        raise ValueError("Incomplete phase replay")
    counts = Counter()
    for i,(line,r) in enumerate(zip(lines,sample,strict=True)):
        index,span,offset,source,weight,phase = line.split()
        if (int(index),int(span),int(offset)) != (i,r["spanUs"],r["targetOffsetUs"]):
            raise ValueError(f"Unexpected result at case {i}")
        r[name+"Phase"] = float(phase)
        r[name+"Weight"] = float(weight)
        exact = (int(source) == int(offset) and abs(float(weight)-r["targetWeight"])<2e-6
                 and abs(float(phase)-(2+10*r["targetWeight"]))<6e-5)
        counts["draws"] += 1
        counts["matchingPoseAndWeight"] += exact
        if r["result"] == "at earlier knot":
            counts["recordedSteps"] += 1
            counts["correctedRecordedSteps"] += exact
        if check and not exact:
            raise ValueError(f"Wrong evaluated phase or blend weight at case {i}: {line}")
    return counts


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("guest","host","exe","out"):
        p.add_argument(name,type=Path)
    p.add_argument("--baseline",type=Path)
    args = p.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    rows,drops = measure(args.guest,args.host)
    counts = Counter(r["result"] for r in rows)
    if not counts["at earlier knot"]:
        raise ValueError("No comparable recorded endpoint steps")
    summary = dict(running=len(rows),jobs=Counter(r["job"] for r in rows),selection=counts,hostTraceDrops=drops)
    for name in ("spanUs","elapsedUs","upperArrivalLeadUs","hostSendIntervalUs"):
        summary[name]=distribution([r[name] for r in rows if r.get(name) is not None])
    if args.baseline:
        summary["baseline"]=replay(args.baseline,rows,args.out,"baseline",False)
    summary["candidate"]=replay(args.exe,rows,args.out,"candidate",True)
    with (args.out/"draws.csv").open("w",newline="") as f:
        writer=csv.DictWriter(f,dict.fromkeys(k for r in rows for k in r))
        writer.writeheader()
        writer.writerows(rows)
    report=json.dumps(summary,indent=2)
    (args.out/"summary.json").write_text(report+"\n")
    print(report)


if __name__=="__main__":
    main()
