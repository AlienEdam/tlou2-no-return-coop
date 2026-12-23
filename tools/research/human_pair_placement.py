"""Replay human paired actions and their measured roots from one closed two-seat encounter."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
import json
from math import atan2, cos, degrees, dist, radians, sin
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names
import subprocess

from human_melee_actions import digest, save
from read_human_melee_trace import Evidence, assess, pose
import enemy_motion as motion
import human_replication as human
from replication_scorecard import quantile, target


def distribution(values):
    return dict(count=len(values), median=quantile(values, .5), p90=quantile(values, .9))


def separation(a, b):
    return dist(a[:3], b[:3]) if pose(a) and pose(b) else None


def archive(folder):
    manifest = json.loads((folder / 'manifest.json').read_bytes())['machines']
    evidence, cap = Evidence(), motion.Capture()
    states, hashes, writers, calls = {}, {}, {}, defaultdict(list)
    room = None
    for seat in ('PC1', 'LAN'):
        def verified(path):
            hashed = digest(path)
            if [f['sha256'] for f in manifest[seat]['files'] if f['path'] == path.name] != [hashed]:
                raise ValueError(f'archive hash mismatch for {path}')
            hashes[f'{seat}/{path.name}'] = hashed
            return path
        p = folder / seat
        status = states[seat] = json.loads(verified(recording_names.recorded(p / 'NoReturnCoop.status.json')).read_bytes())
        source = (seat, status['processId'], status['processCreationFiletime'])
        host = status['role'] == 'host'
        wave = status['enemies']['waveSpawnOrder']
        current = tuple(wave[k] for k in ('hostBoot','guestBoot','run','encounter'))
        if room and current != room:
            raise ValueError('different selected rooms')
        room = current
        with verified(recording_names.recorded(p / ('NoReturnCoop.enemy-motion.%s.%s.jsonl' % source[1:]))).open('rb') as stream:
            for seq, line in enumerate(stream, 1):
                batch = json.loads(line)
                if batch['batch'] != seq:
                    raise ValueError('motion journal discontinuity')
                evidence.batch(batch, source, host, {}, set())
                # Retain the draw and clock data only. The writer journals are independent.
                part = motion.Capture()
                part.batch(batch, source, host)
                for life, sides in part.draws.items():
                    if life[:4] == room and 'human' in part.kinds[life]:
                        cap.draws[life][host].extend(sides[host])
                for send, sides in part.clocks[room].items():
                    cap.clocks[room][send][host].extend(sides[host])
                if not host:
                    for r in batch.get('hostRootDraws', []):
                        actor, frame, us = batch['draws'][r['draw']][:3]
                        writers[tuple(batch['actors'][actor][:8]), frame, us] = r['owner']
    for (seat, life), events in evidence.events.items():
        if life[:4] == room:
            for event in events:
                if event['call']:
                    calls[seat, event['call']].append(event)
    return states, hashes, room, cap, writers, evidence, calls


def role_clips(action, events):
    returned = (action['allocation'], action['generation'])
    return [{e['clip'] for e in events if e['event'] == 'clip' and all(returned)
             and (e['allocation'], e['generation']) == returned and e['actor'] == role['body'] and e['clip']}
            for role in action['roles']]


def paired_draws(cap, room, writers):
    clock = motion.SharedClock(cap.clocks[room])
    result, all_melee = {}, []
    for life, sides in cap.draws.items():
        host, guest = [human.Reference(motion.latest(sides[k])) for k in (True, False)]
        rows = []
        prev = None
        for d in guest.rows:
            state = human.state(d, prev, guest, {})
            prev = d
            fit = clock.host_time(d.us, d.segment)
            matched = host.at(*fit) if fit and guest.visible(d) else None
            if not matched:
                continue
            error = dist(d.rig, matched[0])
            owner = writers.get((life, d.frame, d.us))
            if state == 'melee':
                all_melee.append(error)
            rows.append((d.us, fit[0], error, owner, d.frame, d.alive, d.rig, matched[0], state, fit[1]))
        result[life] = rows
    return result, all_melee


def checkpoints(owner, other, events):
    a = events[owner['seat'], owner['call']]
    b = events[other['seat'], other['call']]
    role = owner['playerRole']
    points = {}
    for name in ('entry', 'return'):
        pair = [[e for e in side if e['event'] == name] for side in (a, b)]
        if all(len(s) == 1 for s in pair):
            x, y = [s[0] for s in pair]
            points[name] = dict(playerM=separation(x['roles'][role][11], y['roles'][role][11]),
                                humanM=separation(x['roles'][1-role][11], y['roles'][1-role][11]),
                                referenceM=separation(x['reference'], y['reference']))
    for role_id, label in ((role, 'player'), (1-role, 'human')):
        first = []
        for act, side in ((owner, a), (other, b)):
            first.append(next((e for e in side if e['event']=='firstDraw' and
                               e['actor']==act['roles'][role_id]['body'] and
                               (e['allocation'],e['generation'])==(act['allocation'],act['generation'])), {}))
        points[label+'FirstDrawM'] = separation(*(e.get('locator') for e in first))
    return points


def episode_landmarks(statuses, room, lives):
    episodes = defaultdict(dict)
    for seat, status in statuses.items():
        for a in status['enemies']['wholePairedActions']['actions']:
            life = target(a)
            if life[:4] != room or life not in lives:
                continue
            owner = seat if a['owner'] else next(k for k in statuses if k != seat)
            episodes[life, a['channel'], owner, a['episode']][seat] = a
    result = []
    for (life, channel, owner, episode), sides in episodes.items():
        peer = next(k for k in statuses if k != owner)
        def compare(a,b):
            if not a or not b or not a.get('wireSerial') or any(a.get(k)!=b.get(k) for k in ('wireSerial','phase','move')):
                return None
            x, y = a.get('sample') or {}, b.get('sample') or {}
            def rendered(sample, key):
                actor = sample.get(key) or {}
                return actor.get('renderedXYZQuat') if actor.get('rig') and actor.get('generation') else None
            return dict(wire=a['wireSerial'], phase=a['phase'], move=a['move'],
                        ownerSampleTick=x.get('tick'), peerSampleTick=y.get('tick'),
                        humanM=separation(rendered(x,'infected'),rendered(y,'infected')),
                        playerM=separation(rendered(x,'physical'),rendered(y,'partner')))
        markers = {}
        local, remote = sides.get(owner,{}), sides.get(peer,{})
        for name in ('first','contact','release','firstFree'):
            point = compare(local.get(name),remote.get(name))
            if point:
                markers[name] = point
        peer_phases = defaultdict(list)
        for p in remote.get('phases',[]):
            peer_phases[p['wireSerial']].append(p)
        phases = []
        for p in local.get('phases',[]):
            matches = peer_phases[p['wireSerial']]
            if len(matches)==1:
                point = compare(p,matches[0])
                if point:
                    phases.append(point)
        result.append(dict(life=life, channel=channel, owner=owner, episode=episode, landmarks=markers, phases=phases))
    return result


def forwarded_case(a, b, stage, events, states):
    rows = []
    for action in (a,b):
        sequence = events[action['seat'], action['call']]
        returns = [e for e in sequence if e['event']=='return' and (e['allocation'],e['generation'])==
                   (action['allocation'],action['generation']) and e['allocation'] and e['generation']]
        if len(returns)!=1:
            return None
        row = returns[0]
        positions, yaw = row.get('constructorInputPosition'),row.get('constructorInputYawDeg')
        if not positions or not yaw or not all(p is not None and len(p)==3 for p in positions) or None in yaw:
            return None
        rows.append(row)
    src, dst = rows
    positions = [row['constructorInputPosition'] for row in rows]
    differences = [dist(a,b) for a,b in zip(*positions)]
    result = dict(inputErrorM=differences, inputYawErrorDeg=[
        abs(human.angle(x-y)) for x,y in zip(src['constructorInputYawDeg'],dst['constructorInputYawDeg'])])
    history = states[b['seat']]['enemies']['playerMeleeHistory']
    copies = [r['infectedContactFrames'] for r in history if r['episode']==stage[2] and r['wireSerial']==stage[3]
              and target(r)==a['life'] and int(r['move'])==a['move'] and r.get('infectedContactFrames',{}).get('usedInCopy')]
    if not (stage[0]==1 and a['seat']=='PC1' and a['playerRole']==0 and max(differences)>.001 and
            all(pose(x) for x in [src['reference'],src['locator'],src['roles'][1][11],dst['roles'][0][11],dst['roles'][1][11]])):
        return result
    def original(c):
        def same_heading(q, measured):
            x,y,z,w = q[3:]
            angle = degrees(atan2(2*(x*z+w*y),1-2*(x*x+y*y)))
            return abs(human.angle(angle-measured)) < .02
        return all(same_heading(c[k],yaw) and separation(c[k],v) is not None and separation(c[k],v)<.001 and dist(c[k][:3],xyz)<.001
                   for k,v,xyz,yaw in zip(('primary','secondary'),(src['reference'],src['locator']),positions[0],src['constructorInputYawDeg']))
    copied = next((c for c in copies if original(c)), None)
    if copied:
        clips = role_clips(a,events[a['seat'],a['call']])
        if not all(len(r)==1 for r in clips):
            return result
        result['fixture'] = [stage[3],stage[2],stage[4],stage[6],stage[7],a['move'],
                             *(next(iter(r)) for r in clips),*(r['allocationGeneration'] for r in a['roles']),
                             *(v for p in (copied['primary'],copied['secondary'],src['roles'][1][11],
                                           dst['roles'][0][11],dst['roles'][1][11]) for v in p)]
        result['ownerOrigin'],result['observerOrigin'] = positions[0][0],positions[1][0]
        result['yawCorrectionDeg'] = human.angle(src['constructorInputYawDeg'][0]-dst['constructorInputYawDeg'][0])
        # Both native watches must still cover the draw. A first-draw witness gives a
        # lower bound on the lifetime when the closing observation is missing.
        def span(action, ret):
            side = events[action['seat'],action['call']]
            end = min((e['us'] for e in side if e['event'] in ('ended','release') and e['us']>=ret['us']
                       and (e['allocation'],e['generation'])==(ret['allocation'],ret['generation'])), default=None)
            if end is None:
                end = max((e['us'] for e in side if e['event']=='firstDraw' and
                           (e['allocation'],e['generation'])==(ret['allocation'],ret['generation'])),default=ret['us'])
            return [ret['us'],end]
        result['windowGuest'],result['windowHost'] = span(a,src),span(b,dst)
    return result


def translated_error(row, case):
    # The observer is LAN for this proven chain. Rotate its measured residual
    # about the actual forwarded origin, then restore the owner's original origin.
    x,y,z = [v-o for v,o in zip(row[7],case['observerOrigin'])]
    ox,oy,oz = case['ownerOrigin']
    angle = radians(case['yawCorrectionDeg'])
    return dist(row[6],(ox+x*cos(angle)+z*sin(angle),oy+y,oz-x*sin(angle)+z*cos(angle)))


def replay(folder, executable, fixture):
    states, hashes, room, cap, writers, data, events = archive(folder)
    draws, baseline = paired_draws(cap, room, writers)
    classes = assess(data, {}, states)['classes']
    result, counts, unmatched = [], {}, []
    for cls, part in classes.items():
        owners = [r['ownerAction'] for r in part['actions'] if r['ownerAction']['life'][:4] == room]
        observers = [r['observerAction'] for r in part['actions'] if r['observerAction']] + part['unmatchedObserver']
        unmatched.extend(dict(seat=o['seat'], call=o['call'], life=o['life'], actionClass=cls, stages=o['stageKeys'])
                         for o in part['unmatchedObserver'] if o['life'][:4]==room and not any(
                             o['life']==a['life'] and len(o['stageKeys'])==1 and o['stageKeys'][0] in a['stageKeys'] for a in owners))
        unique = Counter((a['life'], k) for a in owners for k in a['stageKeys'])
        stats = Counter()
        for a in owners:
            own_events = events[a['seat'], a['call']]
            clips = role_clips(a, own_events)
            matches = []
            for k in a['stageKeys']:
                candidates = [o for o in observers if a['life'] == o['life'] and o['stageKeys'] == [k]]
                if len(candidates) == 1 and unique[a['life'], k] == 1:
                    b = candidates[0]
                    peer_events = events[b['seat'], b['call']]
                    other = role_clips(b, peer_events)
                    matches.append(dict(stage=k, call=b['call'], exactBoth=all(x & y for x,y in zip(clips,other)),
                                        checkpoints=checkpoints(a, b, events),
                                        forwarded=forwarded_case(a,b,k,events,states)))
            exact = any(m['exactBoth'] for m in matches)
            stats['calls'] += 1
            stats['ownerBoth'] += int(all(clips))
            stats['exactBoth'] += int(exact)
            signed = [e for e in own_events if e['event']=='signed' and e['wire'][1]
                      and (e['allocation'], e['generation'])==(a['allocation'], a['generation'])]
            ends = [e['us'] for e in own_events if e['event'] in ('ended','release') and e['allocation']==a['allocation']
                    and e['generation']==a['generation']]
            start = min((e['us'] for e in signed), default=None)
            end = min((us for us in ends if start and us >= start), default=None)
            rows = draws.get(a['life'], [])
            times = [r[int(a['host'])] for r in rows]
            def around(t):
                if t is None or not times:
                    return None
                i = bisect_left(times, t)
                near = min(range(max(0,i-1),min(len(times),i+1)), key=lambda j:abs(times[j]-t))
                return rows[near][2] if abs(times[near]-t) <= 20000 else None
            during = rows[bisect_left(times,start):bisect_right(times,end)] if start and end else []
            free = None
            if end:
                i = bisect_right(times,end)
                # Continuous guest draws, signed -> ordinary. Death, gaps and successors censor handback.
                for j in range(i, len(rows)):
                    cur = rows[j]
                    if not j or times[j]-end > 100000 or not cur[5] or cur[4] != rows[j-1][4]+1:
                        break
                    if rows[j-1][3] == 'signed' and cur[3] == 'ordinary':
                        free = cur[2]
                        break
                    if cur[3] != 'signed':
                        break
            result.append(dict(actionClass=cls, seat=a['seat'], call=a['call'], life=a['life'], move=a['move'],
                               ownerClips=[sorted(c) for c in clips], matches=matches,
                               signedStartUs=start, nativeEndUs=end, humanAtSignedStartM=around(start),
                               humanDuringM=distribution([r[2] for r in during]), humanAtEndM=around(end),
                               humanFirstOrdinaryM=free, alignmentQueries=sum(e['event']=='alignment' for e in own_events),
                               actionLosses=len(a['losses'])))
        counts[cls] = stats
    admitted = {}
    proven = defaultdict(list)
    for action in result:
        for match in action['matches']:
            case = match.get('forwarded') or {}
            if match['exactBoth'] and len(case.get('fixture',[]))==45:
                wire = match['stage'][3]
                admitted[wire] = case['fixture']
                proven[tuple(action['life'])].append((wire,case))
    fixture.write_text(''.join(' '.join(map(str,row))+'\n' for row in admitted.values()), encoding='ascii')
    accepted = set()
    if executable:
        run = subprocess.run([str(executable.resolve()),'human-pair-placement',str(fixture.resolve())],
                             text=True,capture_output=True,check=True)
        accepted = {int(w[1]) for line in run.stdout.splitlines() if (w:=line.split())[:1]==['wire'] and w[3]=='1'}
    before,after,whole = [],[],[]
    for life, rows in draws.items():
        for row in rows:
            if row[8]!='melee':
                continue
            cases = [c for wire,c in proven[life] if wire in accepted and row[3]=='signed' and
                     c['windowGuest'][0]<=row[0]<=c['windowGuest'][1] and
                     c['windowHost'][0]<=row[1]-row[9] and row[1]+row[9]<=c['windowHost'][1]]
            value = row[2]
            if len(cases)==1:
                before.append(value)
                value = translated_error(row,cases[0])
                after.append(value)
            whole.append(value)
    model = dict(provenWires=list(admitted),fixtureAccepted=sorted(accepted),
                 coveredBefore=distribution(before),coveredAfter=distribution(after),
                 allMeleeWithUncoveredHeldFixed=distribution(whole) if executable else None)
    return dict(inputs=hashes, room=room, counts=counts, meleeM=distribution(baseline), conditionalReplay=model, actions=result,
                episodes=episode_landmarks(states, room, draws), unmatchedObserver=unmatched, eventCounts={
                    seat:Counter(e['event'] for (s,life),rows in data.events.items() if s==seat and life[:4]==room for e in rows)
                    for seat in states})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--executable', type=Path)
    args = parser.parse_args()
    report = replay(args.archive, args.executable, args.output.with_suffix('.txt'))
    save(args.output, report)
    print(json.dumps({k: report[k] for k in ('counts','meleeM','conditionalReplay')}))
