"""Compare recorded human torso heights across authenticated host and guest draw clocks."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

from enemy_motion import MAX_DRAW_US, SharedClock


@dataclass(slots=True)
class Sample:
    frame: int
    us: int
    binding: tuple
    visible: bool
    heights: tuple | None
    cover: bool
    witness: dict | None


def read_seat(folder, host, exchanges, source):
    status = json.loads((recording_names.recorded(folder / 'NoReturnCoop.status.json')).read_bytes())
    if status['role'] != ('host' if host else 'guest'):
        raise ValueError(f'Unexpected role in {folder}')
    journal = recording_names.recorded(folder / ('NoReturnCoop.enemy-motion.'
                        f"{status['processId']}.{status['processCreationFiletime']}.jsonl"))
    tracks = defaultdict(list)
    digest = hashlib.sha256()
    count = 0
    measured = 0
    drops = 0
    with journal.open('rb') as stream:
        for count, line in enumerate(stream, 1):
            digest.update(line)
            b = json.loads(line)
            if b['v'] != 1 or b['batch'] != count or not line.endswith(b'\n'):
                raise ValueError(f'Incomplete or discontinuous journal at {journal}:{count}')
            for hb, gb, run, enc, sent, at, side, seg in b['clocks']:
                if bool(side) != host:
                    raise ValueError('Clock role mismatch')
                exchanges[(hb, gb, run, enc)][sent][host].append((at, seg))
            drops += sum(room[6] for room in b.get('rooms', ()) if not room[4])
            heights = {}
            field = 'postureHeights' if source == 'hierarchy-root' else 'rigPostureHeights'
            for idx, pelvis, neck in b.get(field, ()):
                if idx in heights or not 0 <= idx < len(b['draws']) or not all(map(math.isfinite, (pelvis, neck))):
                    raise ValueError('Invalid posture measurement')
                heights[idx] = (pelvis, neck)
            presentations = {p['draw']: p for p in b.get('humanPresentation', ())}
            roots = {p['draw']: p for p in b.get('hostRootDraws', ())}
            for idx, d in enumerate(b['draws']):
                a = b['actors'][d[0]]
                if a[9] != 'human':
                    continue
                if bool(a[10]) != host:
                    raise ValueError('Human draw role mismatch')
                if not all(a[:5]) or not all(a[6:9]):
                    continue
                p = presentations.get(idx, {})
                root = roots.get(idx, {})
                visible = bool(d[3] and d[4] and d[5] is not None and all(a[11:15]))
                if source != 'world':
                    h = heights.get(idx)
                else:
                    pelvis, neck = p.get('pelvisWorld'), p.get('neckWorld')
                    h = ((pelvis[1] - d[5][1], neck[1] - d[5][1])
                         if visible and pelvis and neck else None)
                measured += int(visible and h is not None)
                witness = None
                if not host and visible and h is not None:
                    witness = dict(animation=p.get('animation'), rootOwner=root.get('owner'),
                                   rootWriter=root.get('writer'), pose=root.get('pose'),
                                   localRule=root.get('signedBy'), visualWriter=p.get('visualWriter'),
                                   aiFlags=p.get('localAiFlags'))
                tracks[tuple(a[:8])].append(Sample(
                    d[1], d[2], (a[8], *a[11:16]), visible, h,
                    bool(p.get('aiSampleTick') and p.get('localAiFlags', 0) & 4), witness))
    return tracks, dict(file=journal.name, sha256=digest.hexdigest(), batches=count,
                        build=status['build'], measuredVisibleHumanDraws=measured, reportedRoomDrops=drops)


def consecutive(a, b):
    return a.binding == b.binding and b.frame == a.frame + 1 and 0 < b.us - a.us <= MAX_DRAW_US


def assess(g, host, times, clock, low, high, gap):
    if not g.visible or not g.heights:
        return 'guest-hidden-or-unmeasured', []
    fit = clock.host_time(g.us, g.binding[-1]) if clock else None
    if not fit:
        return 'clock-unavailable', []
    center, error, segment = fit
    lo, hi = bisect_right(times, center - error) - 1, bisect_left(times, center + error)
    if lo < 0 or hi >= len(host):
        return 'host-time-outside-recording', []
    bracket = host[lo:hi + 1]
    if (not all(h.visible and h.heights and h.binding[-1] == segment for h in bracket)
            or not all(consecutive(a, b) for a, b in zip(bracket, bracket[1:]))):
        return 'host-bracket-incomplete', []
    if not all(h.cover or all(x <= limit for x, limit in zip(h.heights, low)) for h in bracket):
        return 'host-outside-cover-range', bracket
    if all(x >= limit for x, limit in zip(g.heights, high)) and all(
            all(x - y >= gap for x, y in zip(g.heights, h.heights)) for h in bracket):
        return 'guest-high', bracket
    return 'guest-within-comparison-range', bracket


def compare(folder, directory, low, high, gap, source='world'):
    exchanges = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    hosts, host_info = read_seat(folder / 'LAN', True, exchanges, source)
    guests, guest_info = read_seat(folder / 'PC1', False, exchanges, source)
    if host_info['build'] != guest_info['build']:
        raise ValueError('Seat builds differ')
    clocks = {room: SharedClock(rows) for room, rows in exchanges.items()}
    directory.mkdir(parents=True, exist_ok=True)
    summary = []
    with (directory / 'draws.jsonl').open('w', encoding='utf-8') as ledger:
        for life, rows in sorted(guests.items()):
            host = sorted(hosts.get(life, ()), key=lambda r: r.us)
            times = [h.us for h in host]
            counts = Counter()
            episodes = []
            episode = None
            last = None
            comparable_us = 0
            previous_state = None
            for g in sorted(rows, key=lambda r: (r.us, r.frame)):
                state, bracket = assess(g, host, times, clocks.get(life[:4]), low, high, gap)
                counts[state] += 1
                contiguous = last is not None and consecutive(last, g)
                comparable = ('guest-high', 'guest-within-comparison-range')
                if contiguous and previous_state in comparable and state in comparable:
                    comparable_us += g.us - last.us
                if episode and (not contiguous or state != 'guest-high'):
                    episode['throughNextDrawUs'] = (
                        g.us - episode['startUs'] if contiguous and state in comparable else None)
                    episode = None
                if state == 'guest-high':
                    if episode is None:
                        episode = dict(firstFrame=g.frame, startUs=g.us, throughNextDrawUs=None,
                                       observedSpanUs=0, draws=0)
                        episodes.append(episode)
                    episode.update(lastFrame=g.frame, observedSpanUs=g.us - episode['startUs'],
                                   draws=episode['draws'] + 1)
                record = dict(life=life, frame=g.frame, us=g.us, state=state, heights=g.heights)
                if bracket:
                    record['host'] = [[h.frame, h.us, *h.heights, h.cover] for h in bracket]
                if state == 'guest-high':
                    record['guestWitness'] = g.witness
                ledger.write(json.dumps(record, separators=(',', ':')) + '\n')
                last, previous_state = g, state
            summary.append(dict(life=life, counts=counts, episodes=episodes, comparableUs=comparable_us,
                                episodesPerComparableMinute=len(episodes) * 60_000_000 / comparable_us
                                if comparable_us else None))
    result = dict(host=host_info, guest=guest_info, heightSource=source, hostLow=low, guestHigh=high,
                  minimumDifference=gap, enemies=summary)
    (directory / 'summary.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--height-source', choices=('world', 'projected', 'hierarchy-root'), default='world',
                        help='Select active world rows, projected locals, or legacy hierarchy coordinates')
    parser.add_argument('--host-low', nargs=2, type=float, required=True, metavar=('PELVIS', 'NECK'))
    parser.add_argument('--guest-high', nargs=2, type=float, required=True, metavar=('PELVIS', 'NECK'))
    parser.add_argument('--gap', type=float, required=True, help='Minimum height difference for each joint in metres')
    args = parser.parse_args()
    if not all(map(math.isfinite, (*args.host_low, *args.guest_high, args.gap))) or args.gap <= 0 or any(
            l >= h for l, h in zip(args.host_low, args.guest_high)):
        parser.error('Use finite, separated height bands and a positive minimum difference')
    compare(args.session, args.output, args.host_low, args.guest_high, args.gap, args.height_source)
