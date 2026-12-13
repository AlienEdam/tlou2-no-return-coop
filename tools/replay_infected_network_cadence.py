"""Compare two compiled infected root players on identical, causally timed journal inputs."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import subprocess

from replay_infected_timing import batches, delta, quantiles


def collect(path):
    groups = defaultdict(list)
    commands = {}
    for b in batches(path):
        for row in b.get('animationCommands', []):
            if row[6] == 1:
                commands[tuple(row[:6]),row[8]] = row[7],row[9]
        renders = {r['draw']:r for r in b.get('infectedRenderDraws', [])}
        for h in b.get('hostRootDraws', []):
            i = h['draw']
            d = b['draws'][i]
            a = b['actors'][d[0]]
            if a[9] in ('human','untyped') or a[10]:
                continue
            r = renders.get(i,{})
            ordinary = (d[3] and d[4] and d[5] and h['owner']=='ordinary'
                        and h['timing']['mode']=='matched' and not h['resetMask'])
            bracket = r.get('poseBracket')
            bounds = None
            if bracket and bracket[0] in (1,2,3) and r['hostJobs']==1 and not r['heldJobs']:
                left,right = (commands.get((tuple(a[:6]),seq)) for seq in bracket[1:3])
                if left and right and max(left[0],right[0])<=d[2] and delta(right[1],left[1])>0:
                    bounds = left[1],right[1]
            groups[(*a[:10],a[12],a[15],h['hostGeneration'])].append(
                (d[1],d[2],bool(ordinary),h['sequence'],h['receiveUs'],h['captureUs'],
                 r.get('clock',0),h['timing']['bodyCaptureUs'],bounds))
    return groups


def write_segment(segment, tape, observed):
    if not segment: return
    first = segment[0][1]
    events = []
    seen = set()
    for frame, now, _, seq, rx, capture, clock, body, bounds in segment:
        if seq and seq not in seen and rx and rx<=now:
            seen.add(seq)
            events.append((max(first,rx),0,f'P {max(first,rx)} {seq} {capture} 0 0 0 0'))
        events.append((now,1,f'D {now}'))
    tape.write('R\n')
    for _, _, row in sorted(events): tape.write(row+'\n')
    observed.extend((i, r[6], r[7], r[8]) for i,r in enumerate(segment))


def compare(path, parent, candidate, out):
    tape = out.with_suffix('.input')
    observed = []
    with tape.open('w') as f:
        for rows in collect(path).values():
            segment = []
            for row in sorted({r[0]:r for r in sorted(rows)}.values()):
                if not row[2] or (segment and (row[0]!=segment[-1][0]+1 or
                        not 0<row[1]-segment[-1][1]<=125000)):
                    write_segment(segment,f,observed)
                    segment = []
                if row[2]: segment.append(row)
            write_segment(segment,f,observed)
    results = []
    for exe, name in ((parent,'old'),(candidate,'new')):
        dest = out.with_suffix('.'+name)
        subprocess.run([exe,'locomotion-replay',tape,dest],check=True)
        with dest.open() as f:
            results.append([int(r.split()[1]) if r.startswith('1 ') else None for r in f])
    if any(len(x)!=len(observed) for x in results): raise ValueError('incomplete replay')
    count = Counter()
    drift = []
    for i, (index, clock, body, bounds) in enumerate(observed):
        old, new = (v[i] for v in results)
        if old is not None and new is not None:
            drift.append(delta(old,new))
        if not index or not clock or not observed[i-1][1] or body is None: continue
        a,b = (v[i-1] for v in results)
        if None in (a,b,old,new): continue
        count['pairs'] += 1
        count['oldRepeat'] += old==a
        count['newRepeat'] += new==b
        count['addedRepeat'] += old!=a and new==b
        count['removedRepeat'] += old==a and new!=b
        if clock==observed[i-1][1] and old==a and delta(old,clock)==0 and delta(old,body)==0:
            count['observedRepeatAtSameRoot'] += 1
            count['sameRootAdvanced'] += new!=b
            prev_bounds=observed[i-1][3]
            # Both replay targets must still fall inside their respective
            # observed, successfully blended command endpoints on that draw.
            if new!=b and bounds and prev_bounds and delta(new,b)>0:
                inside=lambda t,pair: delta(t,pair[0])>=0 and delta(pair[1],t)>=0
                if inside(new,bounds) and inside(b,prev_bounds):
                    count['advancedInsideTwoVerifiedBrackets'] += 1
    return dict(journal=path.name,draws=len(observed),counts=count,extraSourceLagMs=quantiles(drift,.001))


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('journal','parent','candidate','output'): p.add_argument(key,type=Path)
    args=p.parse_args()
    args.output.write_text(json.dumps(compare(args.journal,args.parent,args.candidate,args.output),indent=2)+'\n')
