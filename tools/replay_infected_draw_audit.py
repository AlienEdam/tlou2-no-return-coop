"""Prepare signed-command and moved-body controls from the infected draw audit's input journal."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import json
from pathlib import Path
import re

from infected_draw_audit import consecutive, read_seat
from replay_infected_timing import delta


def fixture_rigs():
    # Pick a known constructed receiver with the archived look and skeleton where available.
    header = (Path(__file__).resolve().parents[1]/'tests/infected_body_archive.hpp').read_text()
    lives = header.split('constexpr Life Lives[]{', 1)[1].split('};', 1)[0]
    rows = []
    for line in lives.splitlines():
        if not line.strip().startswith('{'):
            continue
        words = line.strip().strip('{},').split(',')
        rows.append((int(re.sub('[uUlL]+$', '', words[13]), 0), int(words[15].rstrip('u'))))
    return rows


def prepare(session, evidence, posture):
    manifest_file = session/'manifest.json'
    manifest = json.loads(manifest_file.read_bytes()) if manifest_file.exists() else {}
    exchange = defaultdict(lambda:defaultdict(lambda:defaultdict(list)))
    _, _, sent = read_seat(session, 'LAN', exchange, manifest)
    _, guests, received = read_seat(session, 'PC1', exchange, manifest)
    verified = {key:{(seq,cap,size) for _,seq,cap,size in rows} for key,rows in sent.items()}
    targets = {}
    if posture:
        with (evidence/'stalker-draws.jsonl').open(encoding='utf8') as stream:
            for row in map(json.loads,stream):
                if any(x and x['raised'] for x in (row['wall'],row['target'],row['submitted'])):
                    targets[tuple(row['life']),row['frame']] = row
    rigs = fixture_rigs()
    cases, clocks, cadence = [], [], []
    counts = Counter()
    with (evidence/'posture.in').open('w') as moves, (evidence/'clock.in').open('w') as stale:
        for key, rows in sorted(guests.items()):
            packets = sorted(p for p in received[key[:6]] if p[1:] in verified.get(key[:6],set()))
            times = [p[0] for p in packets]
            by_seq = {p[1]:p for p in packets}
            known_rigs = {(d.root.get('hostLook'),d.root.get('hostSkeleton')) for d in rows
                          if d.root.get('hostLook') and d.root.get('hostSkeleton')
                          and d.root.get('hostLook')==d.root.get('guestLook')
                          and d.root.get('hostSkeleton')==d.root.get('guestSkeleton')}
            previous = good = last_job = None
            for draw in rows:
                anim, root = draw.animation, draw.root
                idx = bisect_right(times,draw.us)
                at = root.get('timing',{}).get('bodyCaptureUs')
                row = targets.get((key,draw.frame))
                if row:
                    stamp = anim.get('drawn')
                    endpoint = by_seq.get(stamp[0]) if stamp else None
                    if endpoint is None:
                        endpoint = next((p for p in reversed(packets[max(0,idx-32):idx])
                                         if not at or delta(at,p[2])>=0),None)
                    changed = (good is not None and good.binding[0] == draw.binding[0] and
                               good.binding[2:4] == draw.binding[2:4] and good.binding[-1] == draw.binding[-1]
                               and good.binding[1] != draw.binding[1])
                    reason = ('protected root' if root.get('owner')!='ordinary' else
                              'host job' if anim.get('hostJobs') else
                              'moved body' if changed else 'unresolved')
                    index = len(cases)+1
                    case = dict(index=index,life=key,frame=draw.frame,us=draw.us,reason=reason,
                                previousHostJob=good.frame if good else None,
                                sinceHostJobUs=draw.us-good.us if good else None,bodyChanged=changed,
                                wall=(row['wall'] or {}).get('raised'),target=(row['target'] or {}).get('raised'),
                                submitted=(row['submitted'] or {}).get('raised'),height=draw.heights,
                                rootOwner=root.get('owner'),rootWriter=root.get('writer'),poseJobs=
                                [anim.get(k,0) for k in ('hostJobs','heldJobs','stockJobs')], signedReceipt=endpoint,
                                poseBracket=anim.get('poseBracket'), hold=anim.get('holdSelection'),
                                localState=draw.state,modes=[])
                    cases.append(case)
                    if endpoint and reason!='unresolved':
                        look,rig = root.get('guestLook',0),root.get('guestSkeleton',0)
                        if not (look and rig) and len(known_rigs)==1:
                            look,rig = next(iter(known_rigs))
                        match = next((i for i,r in enumerate(rigs,1) if r==(look,rig)),None)
                        if match is None:
                            match = next((i for i,r in enumerate(rigs,1) if rig and r[1]==rig),None)
                        if match is None:
                            match = 1
                        case.update(fixture=match,exactLookAndRig=rigs[match-1]==(look,rig))
                        modes = [1,2] if reason=='moved body' else [0] if reason=='host job' else [3]
                        for mode in modes:
                            _,seq,cap,_=endpoint
                            # Archive sequence/capture are supplied to Store; the encoded clip is controlled.
                            moves.write(f'{match} {seq} {cap} {seq} {index} {mode}\n')
                        case['modes']=modes
                if draw.rig is not None and anim.get('clock') and (anim['hostJobs'] or anim['heldJobs']):
                    continuous = (consecutive(previous,draw) and previous.animation.get('clock') and
                                  (previous.animation['hostJobs'] or previous.animation['heldJobs']))
                    if not continuous:
                        last_job = None
                    receipt = anim.get('drawn')
                    displayed = receipt[0] if receipt else last_job[0] if last_job else None
                    last_path = last_job[1] if last_job else None
                    case_id=0
                    hold = anim.get('holdSelection')
                    if hold and hold[0]==9 and draw.rig is not None:
                        _, target, before, after = hold
                        endpoint=by_seq.get(before)
                        if endpoint:
                            rx,_,cap,_=endpoint
                            evidence_clock=anim['clock']
                            # Signed wrap-safe differences retain relative capture times for the compiled fixture.
                            base=10_000_000
                            lower=base+delta(cap,evidence_clock)
                            play=base+delta(target,evidence_clock)
                            age=draw.us-rx
                            upper=by_seq.get(after)
                            rejected_upper=not after or (upper and delta(upper[2],cap)>400000)
                            matched=bool(at and delta(at,target)==0)
                            if age>=0 and min(lower,play)>0 and play>=lower and rejected_upper and matched:
                                case_id=len(clocks)+1
                                clocks.append(dict(index=case_id,life=key,frame=draw.frame,ageUs=age,
                                    targetAfterLowerUs=play-lower,gainUs=lower-base,old=base,lower=lower,
                                    capture=cap,target=target,recorded=evidence_clock,before=before,after=after,
                                    displayedSequence=displayed,lastPath=last_path))
                                stale.write(f'S {case_id} {draw.frame} {base} {lower} {play} {age} 500000\n')
                        counts['stale']+=1
                    cadence.append([bool(continuous), draw.frame,anim['clock'],bool(anim['heldJobs']),case_id,draw.us])
                    if anim['hostJobs']:
                        last_job = (receipt[0] if receipt else None,(anim.get('poseBracket') or [0])[0])
                previous=draw
                if draw.rig is not None and anim.get('hostJobs'):
                    good=draw
    for name,data in [('posture-cases',cases),('clock-cases',clocks),('clock-stream',cadence)]:
        (evidence/(name+'.json')).write_text(json.dumps(data,separators=(',',':'))+'\n',encoding='utf8')
    print(len(cases),'posture observations,',len(clocks),'replayable stale selections of',counts['stale'])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session',type=Path)
    parser.add_argument('evidence',type=Path)
    parser.add_argument('--posture',action='store_true')
    args=parser.parse_args()
    prepare(args.session,args.evidence,args.posture)
