"""Read human-continuity.v2 on either seat. One JSON record per sampled draw.

Transitions span the two named samples. A fresh show/hide request identifies
its caller, not the writer of a view mask. No mask setter is instrumented.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct

ROW = struct.Struct('<14Q9I8BI')
LIMIT = (64 << 20) // ROW.size * ROW.size
OWNERS = ('unknown', 'stock', 'host', 'held')
FIELDS = ('hostBoot guestBoot spawner entity peer handle body frame us drawTick requestTick '
          'requestCaller reset handbacks run encounter ordinal generation batch index epoch '
          'stream sequence owner flags mask views check gap receiver commands seal').split()


def samples(path, stats):
    previous = {}
    handbacks = {}
    last = (0, -1)
    size = Path(path).stat().st_size
    if size > LIMIT:
        raise ValueError('file exceeds recorder limit')
    if size == LIMIT:
        stats['at cap'] += 1
    with open(path, 'rb') as f:
        while data := f.read(ROW.size):
            if len(data) != ROW.size:
                stats['short tail'] += 1
                return
            r = dict(zip(FIELDS, ROW.unpack(data)))
            at = r['batch'], r['index']
            if (at <= last or r.pop('seal') != 0x32504348 or r['owner'] >= len(OWNERS)
                    or r['flags'] >= 64 or r['receiver'] > 32 or r['commands'] > 3
                    or not all(r[k] for k in ('entity','generation','handle','body','frame'))):
                raise ValueError(f'invalid sample after {last}')
            last = at
            flags = r.pop('flags')
            r.update(host=bool(flags & 1), alive=bool(flags & 2), owner=OWNERS[r['owner']])
            if flags & 32:
                r.update(visible=bool(flags & 4), objectVisible=bool(flags & 8))
            else:
                r.update(visible=None, objectVisible=None, mask=None, views=None)
            key = tuple(r[k] for k in ('hostBoot','guestBoot','run','encounter','host','spawner',
                                        'ordinal','handle','generation','entity'))
            before = previous.get(key)
            if before and (r['frame'] <= before['frame'] or r['us'] < before['us']):
                stats['unordered'] += 1
                before = None
            if r['handbacks'] == (1 << 64)-1:
                r['handbacks'] = None
            stamp = r['reset']
            handback = (stamp & 15 == 5 and r['receiver'] and r['epoch'] and stamp >> 32 == r['epoch'])
            events = []
            if before:
                r['previousFrame'] = before['frame']
                r['gapFrames'] = r['frame'] - before['frame'] - 1
                if before['body'] != r['body']:
                    events.append('move')
                    r['fromBody'] = before['body']
                if before['owner'] != r['owner']:
                    events.append('owner')
                if None not in (before['handbacks'], r['handbacks']) and r['handbacks'] > before['handbacks']:
                    events.append('root handback')
                if before['mask'] is not None and r['mask'] is not None:
                    if before['mask'] != r['mask']:
                        events.append('mask')
                        r['maskWriter'] = None
                    if before['views'] != r['views']:
                        events.append('active views')
                    if before['visible'] != r['visible'] or before['objectVisible'] != r['objectVisible']:
                        events.append('visibility')
                        r['visibilityWriter'] = None
                    if (before['drawTick'] < r['requestTick'] <= r['drawTick']
                            and r['requestTick'] != before['requestTick']):
                        events.append('visibility request')
                        r['requestedVisible'] = bool(flags & 16)
                        r['requestWriter'] = r['requestCaller'] or None
            # The receiver's last reset survives draws with no completed job.
            # A missing sample cannot make a repeated stamp a new handback.
            if handback and handbacks.get(key) != (r['receiver'], stamp):
                events.append('playback handback')
                handbacks[key] = r['receiver'], stamp
            r['events'] = events
            stats.update(events)
            stats['draws'] += 1
            stats[r['owner']] += 1
            if r['alive']:
                previous[key] = r
            else:
                previous.pop(key, None)
                handbacks.pop(key, None)
            yield r


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    parser.add_argument('--changes', action='store_true', help='only output samples with changes')
    args = parser.parse_args()
    counts = Counter()
    for sample in samples(args.file, counts):
        if not args.changes or sample['events']:
            print(json.dumps(sample))
    print(json.dumps({'summary': counts}))
