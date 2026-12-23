"""Score visible infected draws in an archived two-seat session, including stalker posture."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
from dataclasses import dataclass
from hashlib import sha256
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

from enemy_motion import KINDS, MAX_DRAW_US, SharedClock
from replay_infected_timing import delta


@dataclass
class Draw:
    frame: int
    us: int
    binding: tuple
    rig: list | None
    heights: tuple | None
    root: dict
    animation: dict
    state: list | None


def consecutive(a, b):
    return (a is not None and a.rig is not None and b.rig is not None
            and a.binding == b.binding and a.frame + 1 == b.frame and 0 < b.us-a.us <= MAX_DRAW_US)


def read_seat(session, name, exchanges, manifest, keep_commands=True):
    folder = session / name
    status_file = recording_names.recorded(folder / 'NoReturnCoop.status.json')
    status_bytes = status_file.read_bytes()
    status = json.loads(status_bytes)
    host = status['role'] == 'host'
    if host != (name == 'LAN'):
        raise ValueError(f'Unexpected {name} role')
    journal = recording_names.recorded(folder / f"NoReturnCoop.enemy-motion.{status['processId']}.{status['processCreationFiletime']}.jsonl")
    digest = sha256()
    tracks = defaultdict(list)
    commands = defaultdict(list)
    transport = Counter()
    counts = Counter()
    with journal.open('rb') as stream:
        for number, line in enumerate(stream, 1):
            digest.update(line)
            b = json.loads(line)
            if b['batch'] != number or b['v'] != 1 or not line.endswith(b'\n'):
                raise ValueError(f'Journal discontinuity at {journal}:{number}')
            for hb, gb, run, enc, sent, at, side, seg in b['clocks']:
                if bool(side) != host:
                    raise ValueError('Clock role mismatch')
                exchanges[(hb, gb, run, enc)][sent][host].append((at, seg))
            for c in b.get('animationCommands', ()):
                transport[c[6]] += 1
                if keep_commands and c[6] == int(not host):
                    commands[tuple(c[:6])].append(tuple(c[7:11]))
            counts['commandDrops'] += b.get('animationCommandDrops', 0)
            roots = {r['draw']:r for r in b.get('hostRootDraws', ())}
            animations = {r['draw']:r for r in b.get('infectedRenderDraws', ())}
            heights = {i:(p,n) for i,p,n in b.get('rigPostureHeights', ())}
            states = {s[0]:[b['labels'][s[j]] for j in (1,3,4,6)] for s in b.get('drawStates', ())}
            for i, d in enumerate(b['draws']):
                a = b['actors'][d[0]]
                if a[9] not in KINDS:
                    continue
                if bool(a[10]) != host:
                    raise ValueError('Draw role mismatch')
                # The host can draw before a guest id is paired. Never alias that row to a paired life.
                key = (*a[:8], a[9])
                rig = d[5] if d[3] and d[4] else None
                h = heights.get(i)
                if h and not all(map(math.isfinite, h)):
                    raise ValueError('Nonfinite height')
                if a[9] == 'stalker' and rig is not None:
                    counts['visibleStalker'] += 1
                    counts['measuredStalker'] += h is not None
                tracks[key].append(Draw(d[1], d[2], (a[8], *a[11:16]), rig, h,
                                        roots.get(i, {}), animations.get(i, {}), states.get(i)))
    hashes = {journal.name:digest.hexdigest(), status_file.name:sha256(status_bytes).hexdigest()}
    listed = {f['path']:f for f in manifest.get('machines', {}).get(name, {}).get('files', ())}
    for file, value in hashes.items():
        if file in listed and (value != listed[file]['sha256'] or (folder/file).stat().st_size != listed[file]['bytes']):
            raise ValueError(f'Manifest mismatch in {name}/{file}')
    for rows in tracks.values():
        rows.sort(key=lambda r:(r.us,r.frame))
    info = dict(pid=status['processId'], creation=status['processCreationFiletime'], role=status['role'],
                build=status['build'], journalDrops=status['enemyMotion']['queueDrops'], hashes=hashes,
                manifestVerified=all(k in listed for k in hashes), counts=counts, commandStages=transport)
    return info, tracks, commands


def host_bracket(rows, times, center, error, segment):
    left, right = bisect_right(times, center-error)-1, bisect_left(times, center+error)
    if left < 0 or right >= len(rows):
        return []
    bracket = rows[left:right+1]
    if not all(r.rig is not None and r.heights and r.binding[-1] == segment for r in bracket):
        return []
    if not all(consecutive(a,b) for a,b in zip(bracket, bracket[1:])):
        return []
    return bracket


def low_mask(bracket, low):
    return [all(h.heights[j] <= low[j] for h in bracket) for j in (0,1)]


def discrepancy(g, bracket, low, high, gap):
    if not bracket or g.rig is None or not g.heights:
        return None
    low_joints = low_mask(bracket, low)
    raised = [j for j in (0,1) if low_joints[j] and g.heights[j] >= high[j]
              and all(g.heights[j]-h.heights[j] >= gap for h in bracket)]
    return dict(low=any(low_joints), raised=raised,
                host=[[h.frame,h.us,*h.heights] for h in bracket])


def count_timing(rows, totals, repeats, spans):
    prev = None
    for draw in rows:
        anim = draw.animation
        if draw.rig is not None:
            totals['visible'] += 1
            totals['held'] += bool(anim.get('heldJobs'))
            bracket = anim.get('poseBracket', ())
            path = bracket[0] if bracket else 0
            totals['earlierShape'] += path == 5
            totals['localPoses'] += path == 3
            if consecutive(prev, draw):
                dt = draw.us - prev.us
                totals['visibleUs'] += dt
                totals['visiblePairs'] += 1
                totals['rigStepsOver1m'] += math.dist(draw.rig, prev.rig) > 1
                clock = anim.get('clock')
                old = prev.animation
                if (clock and old.get('clock') and (anim['heldJobs'] or anim['hostJobs'])
                        and (old['heldJobs'] or old['hostJobs'])):
                    totals['clockPairs'] += 1
                    totals['clockUs'] += dt
                    advance = delta(clock, old['clock'])
                    totals['repeat'] += advance == 0
                    totals['rewind'] += advance < 0
                    totals['clockJump'] += advance > dt + 20000
                    if not advance:
                        hold = anim.get('holdSelection', [0])[0]
                        phase = draw.root.get('pose', 'unobserved')
                        repeats[(hold, path, phase)] += 1
                        spans.append((draw.frame,draw.us,hold,path,phase))
        prev = draw


def audit(session, output, low, high, gap, posture=True):
    manifest_path = session/'manifest.json'
    manifest = json.loads(manifest_path.read_bytes()) if manifest_path.exists() else {}
    exchanges = defaultdict(lambda:defaultdict(lambda:defaultdict(list)))
    host_info, hosts, _ = read_seat(session,'LAN',exchanges,manifest,False)
    guest_info, guests, _ = read_seat(session,'PC1',exchanges,manifest,False)
    if host_info['build'] != guest_info['build']:
        raise ValueError('Seat build mismatch')
    clocks = {room:SharedClock(x) for room,x in exchanges.items()}
    output.mkdir(exist_ok=True,parents=True)
    totals, repeats, sightings = Counter(), Counter(), Counter()
    episodes, tracks, repeated = [], [], []
    with (output/'stalker-draws.jsonl').open('w',encoding='utf8') as draws:
        for key, guest in sorted(guests.items()):
            kind = key[-1]
            counts, reasons, spans = Counter(), Counter(), []
            count_timing(guest,counts,reasons,spans)
            totals.update(counts)
            repeats.update(reasons)
            repeated.extend([*key[2:6],kind,*s] for s in spans)
            tracks.append(dict(life=key,counts=counts,repeatReasons=[[*k,v] for k,v in reasons.items()]))
            if not posture or kind != 'stalker':
                continue
            host = hosts.get(key, ())
            times = [h.us for h in host]
            clock = clocks.get(key[:4])
            previous, previous_low, episode = None, False, None
            for g in guest:
                fit = clock.host_time(g.us,g.binding[-1]) if clock else None
                wall = target = submitted = None
                anim = g.animation
                if fit:
                    center,error,seg = fit
                    wall = discrepancy(g,host_bracket(host,times,center,error,seg),low,high,gap)
                    body = g.root.get('timing',{}).get('bodyCaptureUs')
                    def compare_at(stamp):
                        if not stamp:
                            return None
                        t = round(center)+delta(stamp,round(center))
                        return discrepancy(g,host_bracket(host,times,t,0,seg),low,high,gap)
                    target = compare_at(body)
                    if anim.get('heldJobs') or anim.get('hostJobs'):
                        submitted = compare_at(anim.get('clock'))
                row = dict(life=key,frame=g.frame,us=g.us,heights=g.heights,visible=g.rig is not None,
                           wall=wall,target=target,submitted=submitted,clockFit=fit,
                           rootOwner=g.root.get('owner'),rootWriter=g.root.get('writer'),rootPhase=g.root.get('pose'),
                           job=anim,state=g.state)
                draws.write(json.dumps(row,separators=(',',':'))+'\n')
                same = consecutive(previous,g)
                is_low = bool(wall and wall['low'])
                raised = wall['raised'] if wall else []
                sightings['guestRows'] += 1
                sightings['comparable'] += wall is not None
                sightings['low'] += is_low
                if same and previous_low and is_low:
                    sightings['lowUs'] += g.us - previous.us
                if episode and (not same or not raised):
                    episode['throughNextUs'] = g.us-episode['startUs'] if same and wall else None
                    episode = None
                if raised:
                    sightings['raised'] += 1
                    if episode is None:
                        episode = dict(life=key,startUs=g.us,first=g.frame,last=g.frame,draws=0,spanUs=0,
                                       throughNextUs=None,joints=Counter(),owners=Counter(),jobs=Counter(),
                                       brackets=Counter(),holds=Counter(),atSubmitted=Counter())
                        episodes.append(episode)
                    episode.update(last=g.frame,spanUs=g.us-episode['startUs'],draws=episode['draws']+1)
                    episode['joints'][','.join(('pelvis','neck')[j] for j in raised)] += 1
                    episode['owners'][str(row['rootOwner'])+'/'+str(row['rootWriter'])] += 1
                    episode['jobs'][str(anim.get('writer'))] += 1
                    episode['brackets'][anim.get('poseBracket', [0])[0]] += 1
                    episode['holds'][anim.get('holdSelection', [0])[0]] += 1
                    episode['atSubmitted']['missing' if submitted is None else
                                           'raised' if submitted['raised'] else 'within bands'] += 1
                previous, previous_low = g, is_low
    result = dict(host=host_info,guest=guest_info,low=low,high=high,gap=gap,timing=totals,
                  repeatReasons=[[*k,v] for k,v in repeats.most_common()],stalkers=sightings,episodes=episodes,
                  perLife=tracks)
    (output/'summary.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
    (output/'repeat-frames.json').write_text(json.dumps(repeated,separators=(',',':'))+'\n',encoding='utf8')
    return result


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--low',nargs=2,type=float,default=(.60,.75))
    parser.add_argument('--high',nargs=2,type=float,default=(.80,1.05))
    parser.add_argument('--gap',type=float,default=.20)
    parser.add_argument('--timing-only',action='store_true')
    args=parser.parse_args()
    if not all(map(math.isfinite,(*args.low,*args.high,args.gap))) or args.gap <= 0 or any(
            l >= h for l,h in zip(args.low,args.high)):
        parser.error('Both joints need finite, separated height bands and a positive gap.')
    res=audit(args.session,args.output,args.low,args.high,args.gap,not args.timing_only)
    print(res['guest']['build'],res['timing'],res['stalkers'],len(res['episodes']))
