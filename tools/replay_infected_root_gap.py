"""Replay witnessed signed root times with captured endpoint positions and host-draw geometry."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import subprocess

from replay_infected_network_cadence import collect
from replay_infected_timing import batches, delta, file_sha256, oracle, quantiles


def geometry(host, guest):
    points = defaultdict(dict)
    for batch in batches(host):
        for d in batch.get("draws", []):
            a = batch["actors"][d[0]]
            if a[10] and d[3] and d[4] and d[5]:
                points[(*a[:7],a[8])][d[2]] = d[5]
    tracks = {k: (sorted(p), [p[t] for t in sorted(p)]) for k,p in points.items()}
    endpoints, wires = {}, {}
    for batch in batches(guest):
        for h in batch.get("hostRootDraws", []):
            d = batch["draws"][h["draw"]]
            a = batch["actors"][d[0]]
            key = (*a[:6],a[7],h["hostGeneration"],h["sequence"])
            if h["owner"]!="ordinary" or not h["sequence"]:
                continue
            if d[12] is not None:
                wires.setdefault(key,d[12])
            if (h["pose"] in ("fresh","held") and h["captureUs"]==h["timing"]["bodyCaptureUs"]
                    and h["submitted"] and h["submittedRotation"] and h["timing"]["handbackStepM"] is None):
                endpoints.setdefault(key,(h["submitted"],h["submittedRotation"]))
    return tracks, endpoints, wires


def prepare(host, guest, out):
    tracks, endpoints, wires = geometry(host,guest)
    sources = Counter()
    agreement = []
    observed = []
    with (out/"base.input").open("w") as base, (out/"gap.input").open("w") as gap:
        def segment(rows, key):
            if not rows:
                return
            first = rows[0][1]
            events, seen = [], set()
            for frame,now,_,seq,rx,stamp,clock,body,_ in rows:
                if seq and seq not in seen and 0<rx<=now:
                    seen.add(seq)
                    ident = (*key,seq)
                    estimate = oracle(tracks.get(key,([],[])),stamp)
                    q = None
                    if ident in endpoints:
                        p,q = endpoints[ident]
                        sources["observedEndpoint"] += 1
                        if estimate is not None:
                            agreement.append(math.dist(estimate,p))
                    elif estimate is not None:
                        p = estimate
                        sources["hostDrawEstimate"] += 1
                    elif ident in wires:
                        p = wires[ident]
                        sources["guestWireProxy"] += 1
                    else:
                        raise ValueError(f"missing geometry {ident}")
                    events.append((max(first,rx),0,seq,(stamp,p,q)))
                events.append((now,1,frame,None))
            base.write("R\n")
            gap.write("R\n")
            rotation = (0,0,0,1)
            for now,kind,seq,payload in sorted(events,key=lambda e:(e[0],e[1],str(e[2]))):
                if kind:
                    base.write(f"D {now}\n")
                    gap.write(f"D {now}\n")
                else:
                    stamp,p,q = payload
                    rotation = q or rotation
                    fields = f"{now} {seq} {stamp} 0 "+" ".join(map(str,p))
                    base.write("P "+fields+"\n")
                    gap.write("S "+fields+" "+" ".join(map(str,rotation))+"\n")
            observed.extend((i,r[6],r[7]) for i,r in enumerate(rows))

        for actor,rows in collect(guest).items():
            key = (*actor[:6],actor[7],actor[-1])
            ordinary = []
            for row in sorted({r[0]:r for r in sorted(rows)}.values()):
                if not row[2] or (ordinary and (row[0]!=ordinary[-1][0]+1 or
                        not 0<row[1]-ordinary[-1][1]<=125000)):
                    segment(ordinary,key)
                    ordinary = []
                if row[2]:
                    ordinary.append(row)
            segment(ordinary,key)
    (out/"observed.json").write_text(json.dumps(observed))
    result = dict(host=host.name,guest=guest.name,sources=sources,
                  hostEstimateVsObservedMeters=quantiles(agreement),draws=len(observed))
    (out/"inputs.json").write_text(json.dumps(result,indent=2))


def compare(parent, candidate, out):
    ledger = out/"arrival-positions.txt"
    old, new = out/"parent.txt", out/"candidate.txt"
    subprocess.run([parent,"locomotion-replay",out/"base.input",old],check=True)
    subprocess.run([candidate,"locomotion-gap-replay",out/"gap.input",new,ledger],check=True)
    counts = Counter()
    arrivals = {int(line.split()[1]):int(line.split()[0]) for line in ledger.read_text().splitlines()}
    presented_errors = []
    group = 0
    with old.open() as a, new.open() as b:
        prior = None
        for index,(obs,x,y) in enumerate(zip(json.loads((out/"observed.json").read_text()),a,b,strict=True)):
            if obs[0]==0:
                group += 1
            u,v = x.split(),y.split()
            if u[0]!=v[0]:
                raise ValueError("readiness changed")
            current = int(u[1]),int(v[1])
            if arrivals.get(index)==group and u[0]=="1":
                presented_errors.append(math.dist(tuple(map(float,u[3:6])),tuple(map(float,v[3:6]))))
            if obs[0] and prior and obs[1] and prev_obs[1] and obs[2] is not None and u[0]=="1" and prev_ready:
                before,after = (v==w for v,w in zip(current,prior))
                counts["pairs"]+=1
                counts["parentRepeat"]+=before
                counts["candidateRepeat"]+=after
                counts["added"]+=after and not before
                counts["removed"]+=before and not after
            counts["changedDraws"]+=x!=y
            counts["extrapolatedDraws"]+=v[2]=="extrapolated"
            prior,prev_obs,prev_ready = current,obs,u[0]=="1"
    corrections,reverse,pullback = [],0,0
    for line in ledger.read_text().splitlines():
        values = list(map(float,line.split()[5:]))
        a,p,b = values[:3],values[3:6],values[6:]
        travel = [v-u for u,v in zip(a,p)]
        error = [v-u for u,v in zip(p,b)]
        corrections.append(math.dist(p,b))
        reverse += sum(t*(v-u) for t,u,v in zip(travel,a,b)) < 0
        pullback += sum(t*e for t,e in zip(travel,error)) < 0
    result = dict(counts=counts,arrivalErrorMeters=quantiles(corrections),firstDrawOffsetMeters=quantiles(presented_errors),hostReversed=reverse,
                  correctionOpposedPrediction=pullback,parentSHA256=file_sha256(old),candidateSHA256=file_sha256(new))
    (out/"comparison.json").write_text(json.dumps(result,indent=2))
    print(json.dumps(result))


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode",choices=("prepare","compare"))
    parser.add_argument("first",type=Path,help="host journal or parent test executable")
    parser.add_argument("second",type=Path,help="guest journal or candidate test executable")
    parser.add_argument("out",type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    (prepare if args.mode=="prepare" else compare)(args.first,args.second,args.out)
