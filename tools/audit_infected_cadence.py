"""Compare ordinary infected running draws and the command samples witnessed on each life."""
import argparse
from collections import Counter
import csv
import gzip
import json
from pathlib import Path

from replay_infected_pose import job, timeline
from replay_infected_timing import delta, quantiles


def audit(path, running):
    with gzip.open(running, 'rt') as source:
        pairs = {(int(r['life']), int(r['guestFrame'])):r for r in csv.DictReader(source)}
    lives = timeline(path)
    sequences = {}
    for key, frames in lives.items():
        for _, _, r in frames.values():
            for mark in (r['stored'], r['drawn']):
                if mark:
                    sequences.setdefault((key[:4], mark[0]), set()).add(key[:7])
    hist = {k:[] for k in ('draw','capture','storeDraw','completeCapture','numberedCapture','rootCapture','rootReceive')}
    counts = Counter()
    switches = Counter()
    jumps, handbacks = [], []
    for life, (key, frames) in enumerate(lives.items(), 1):
        previous = prev_store = prev_root = None
        recent = []
        witnessed = {}
        def finish_run():
            ordered = sorted(witnessed.items())
            for (start, left), (end, right) in zip(ordered, ordered[1:]):
                if end-start <= 1000 and all(sequences.get((key[:4], seq)) and
                        key[:7] not in sequences[(key[:4], seq)] for seq in range(start+1, end)):
                    hist["numberedCapture"].append(delta(right[1], left[1]))
            witnessed.clear()
        for frame, (d, h, r) in sorted(frames.items()):
            row = pairs.get((life, frame))
            visible = bool(d[3] and d[4] and d[5])
            own = h.get('owner')
            projected = h.get('timing',{}).get('handbackStepM')
            if projected is not None:
                handbacks.append(dict(kind=key[9],occurrence=key[5],frame=frame,step=projected,
                                      before=previous[2].get('owner') if previous else None,after=own))
            if previous:
                last_frame, a, g, q = previous
                contiguous = last_frame+1 == frame and 0 < d[2]-a[2] <= 125000
                if contiguous and visible and a[3] and a[4] and a[5] and own and g.get('owner') and own!=g['owner']:
                    switches[g['owner']+' to '+own] += 1
                if not contiguous:
                    recent.clear()
            info = (frame, d[2], r['clock'],r['sourceClock'],r['drawn'],r['stored'],r['arrivals'], job(r), own,
                    h.get('resetMask'),h.get('timing',{}).get('bodyCaptureUs'))
            if not row:
                finish_run()
                prev_store = prev_root = None
            else:
                for mark in (r['stored'], r['drawn']):
                    if mark:
                        witnessed[mark[0]] = mark
                dt = int(row['elapsedUs'])
                hist['draw'].append(dt)
                if r['stored']:
                    mark = r['stored']
                    if prev_store and mark[0] > prev_store[0][0]:
                        old, old_us = prev_store
                        diff = delta(mark[1],old[1])
                        hist['capture'].append(diff)
                        hist['storeDraw'].append(d[2]-old_us)
                        complete = all(sequences.get((key[:4], seq),set()) and
                                       key[:7] not in sequences[(key[:4],seq)]
                                       for seq in range(old[0]+1,mark[0])) if mark[0]-old[0] <= 1000 else False
                        if complete:
                            hist['completeCapture'].append(diff)
                        counts['distinctSeqSameStamp'] += diff==0
                        counts['distinctSeqSameFingerprint'] += old[2]==mark[2]
                    elif prev_store and mark==prev_store[0]:
                        counts['repeatStoreMark'] += 1
                    if prev_store is None or mark!=prev_store[0]:
                        prev_store = mark,d[2]
                if h.get('receiveUs') and h.get('captureUs') and h['sequence']:
                    cur = h['sequence'], h['captureUs'], h['receiveUs']
                    if prev_root and cur[0]>prev_root[0]:
                        hist['rootCapture'].append(delta(cur[1],prev_root[1]))
                        hist['rootReceive'].append(cur[2]-prev_root[2])
                    prev_root = cur
                if row['observedAdvanceUs'] and int(row['observedAdvanceUs'])>dt+20000:
                    jumps.append(dict(kind=key[9],occurrence=key[5],frame=frame,elapsed=dt,
                                      advance=int(row['observedAdvanceUs']),window=recent[-8:]+[info]))
            recent.append(info)
            recent=recent[-8:]
            previous = frame,d,h,r
        finish_run()
    return dict(intervals={k:dict(**quantiles(v),over50=sum(x>50000 for x in v),over100=sum(x>100000 for x in v)) for k,v in hist.items()},
                counts=counts,ownerSwitches=switches,jumps=jumps,handbacks=handbacks)


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('journal','running','output'):
        p.add_argument(name,type=Path)
    a=p.parse_args()
    a.output.write_text(json.dumps(audit(a.journal,a.running),indent=2)+'\n')
