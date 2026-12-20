"""Read a copied infected-continuity file. A fresh submission is not a rendered pose."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
from struct import Struct

from infected_binding import CHECKS, HOLD, OUTCOMES

ROW, OLD = Struct('<14I'), Struct('<24Q')
CAP = 32_000_000 // ROW.size
NAMES = 'serial kind life ms op end binding stream frame seq detail layout frames seal'.split()
KINDS = 'gap reset refusal move stock fresh summary limit unknown hierarchy'.split()
PROOF = ('unchecked|passed|handle read|empty handle|conflicting identity|flags read|removed|back pointer read|generation read|'
         'ID read|look read|back pointer|generation|ID|look|dead|unknown life|final handle read|final handle|binding').split('|')
FIELDS = 'controller instance model skeleton buffers'.split()
RESETS = ['unknown', 'queue clear', 'queue identity', 'native marker', 'rig change', 'melee handback', 'deny']
DENY = {1:'missing hierarchy', 2:'waiting for peer', 3:'recycled life', 4:'local owner',
        5:'publishing', 6:'missing clock', 7:'relative clock', 10:'scope change', 11:'expired roster',
        12:'seat changed', 13:'missing from roster', 14:'death', 15:'body not followed',
        16:'peer changed', 17:'entity changed', 18:'look changed', 19:'generation changed',
        20:'gate replaced', 21:'family changed', 22:'room changed', 23:'role changed',
        24:'handle changed', 25:'peer wait changed', 26:'death phase', 27:'phase changed'}


def digest(words, old=False):
    h, prime, mask = (14695981039346656037, 1099511628211, 2**64-1) if old else (2166136261, 16777619, 2**32-1)
    for v in words:
        h = ((h ^ v) * prime) & mask
    return h


def expand(words):
    n, tag, life, ms, op, actor, binding, stream, frame, target, gen, high, frames, _ = words
    detail, tail = (tag >> 8) & 0xfffff, life >> 11
    def snapshot(serial, tick, when, bits, known, actor=actor, target=target, high=high):
        return [serial, 9, life & 2047, tick, actor, high & 65535, binding, gen, when,
                gen if known else 0, bits, target, high >> 16]
    yield snapshot(n, ms, frame, detail, tag >> 28)
    yield [n+1, 1, life & 2047, ms, op, op+1, binding, stream, 0, binding, 262 | (detail & 15) << 16, 0, frames]
    if tail:
        yield snapshot(n+2, ms+((tail >> 6) & 255), frame+1, (tail & 31) | ((tail >> 16) << 5), tail & 32,
                       target if tail & 16384 else actor, actor if tail & 32768 else target,
                       (high >> 16 if tail & 16384 else high & 65535) |
                       ((high & 65535 if tail & 32768 else high >> 16) << 16))


def read(path):
    with Path(path).open('rb') as f:
        head = f.read(OLD.size)
        f.seek(0)
        if len(head) == OLD.size and digest(OLD.unpack(head)[:-1], True) == OLD.unpack(head)[-1]:
            yield from legacy(iter(lambda: f.read(OLD.size), b''))
            return
        expected = 1
        while data := f.read(ROW.size):
            if len(data) != ROW.size:
                yield dict(kind='gap', serial=expected)
                return
            words = ROW.unpack(data)
            n, tag = words[:2]
            packed = tag & 255 == 10
            if (digest(words[:-1]) != words[-1] or n != expected or (not packed and tag >= len(KINDS))
                    or n > CAP or (n == CAP) != (tag == 7)):
                yield dict(kind='gap', serial=expected)
                expected = n + 1
                continue
            for values in expand(words) if packed else [words]:
                if packed:
                    values.append(digest(values))
                r = dict(zip(NAMES, values))
                n, tag = values[:2]
                r['kind'] = KINDS[tag]
                if tag == 6:
                    r.update(jobs=r['frame'], stock=r['seq'], host=r['detail'], refusals=r['op'], lastRefused=r['end'])
                if tag == 1:
                    r.update(assigned=r['layout'], incoming=r['frame'])
                    if r['detail'] & 65535 == 262 and 1 <= r['detail'] >> 16 <= 6:
                        r['hierarchyCode'] = r['detail'] >> 16
                if tag == 9:
                    bits = r['detail']
                    r.update(code=bits & 15, generation=r['stream'], observedGeneration=r['seq'] or None,
                             actor=(r['end'] << 32 | r['op']) or None,
                             target=(r['frames'] << 32 | r['layout']) if bits & 16 else None)
                    if 1 <= r['code'] <= 6:
                        r.update(step=('instance', 'base skeleton', 'hierarchy')[(r['code']-1)//2],
                                 failure='unreadable' if bits & 1 else 'null', scriptAgeMs=bits >> 12,
                                 roster='unknown pending bound local terminal removed absent unavailable'.split()[bits >> 5 & 7],
                                 gate='off ready unresolved awaiting'.split()[bits >> 8 & 3],
                                 rig='ready waiting different unknown'.split()[bits >> 10 & 3])
                    else:
                        r['identity'] = PROOF[bits >> 5] if bits >> 5 < len(PROOF) else 'unknown'
                yield r
            expected = n + 1


def legacy(records):
    """Recover ordering from v1 selections, never from the draw destructor alone.
    Old body rows show observed address changes only. They lack lifetime proof.
    """
    selected, bound, body = {}, {}, {}
    frames = defaultdict(set)
    for expected, raw in enumerate(records, 1):
        if len(raw) != OLD.size:
            yield dict(kind='gap', serial=expected)
            return
        values = OLD.unpack(raw)
        n, tag, frame, _, life, *p = values
        if n != expected or digest(values[:-1], True) != p[-1] or not tag or tag > 20:
            selected.clear()
            yield dict(kind='gap', serial=expected)
            continue
        if tag == 13:
            yield dict(kind='limit', serial=n)
            return
        if not life:
            continue
        r = dict(serial=n, life=life, op=n, end=n, binding=bound.get(life, 0), frame=frame,
                 stream=0, seq=0, detail=0, layout=0, frames=len(frames[life]), legacy=True)
        if tag == 1:
            bound[life] = p[1]
            body.setdefault(life, p[8])
        elif tag == 2 and p[4] and p[15]:
            if life in body and body[life] != p[4]:
                yield dict(r, kind='move', frame=p[2], verified=False)
            body[life] = p[4]
        elif tag == 4:
            selected[life, p[0]] = (n, p[1], p[16], p[15], bound.get(life))
        elif tag == 5:
            detail = p[5] | ((p[6] if p[5] == 6 else int(p[8] == 2)) << 8)
            yield dict(r, kind='reset', stream=p[3], binding=p[1], detail=detail, seq=p[7])
        elif tag == 7 and (p[13] & 0xffffffff) not in (0, 5):
            yield dict(r, kind='refusal', binding=p[2], seq=p[3], detail=(p[12] & 255) | ((p[13] & 255) << 8))
        elif tag == 3:
            selection = selected.pop((life, p[0]), None)
            r.update(binding=p[4], frame=p[2], stream=p[10] & 0xffffffff, seq=p[14])
            if p[13] >> 32:
                yield dict(r, kind='stock', detail=p[11] & 255)
                frames[life].add(p[2])
            elif p[13] == 13 and p[14]:
                if selection and selection[1:] == (p[14], r['stream'], 0, p[4]):
                    yield dict(r, kind='fresh', op=selection[0])
                else:
                    yield dict(r, kind='unknown')
    for life, seen in frames.items():
        yield dict(kind='summary', life=life, frames=len(seen), jobs=0, stock=0, host=0, legacy=True)


def cause(r):
    low, high = r['detail'] & 255, (r['detail'] >> 8) & 255
    if r['kind'] == 'reset':
        if low == 6:
            return DENY.get(high, 'deny')
        if low == 1 and high:
            return 'human queue clear'
        return RESETS[low] if low < len(RESETS) else 'unknown'
    hold = (r['detail'] >> 16) & 255
    if 0 < low < len(CHECKS):
        return CHECKS[low]
    if 0 < hold < len(HOLD):
        return HOLD[hold]
    return OUTCOMES[high] if 0 < high < len(OUTCOMES) and high != 11 else 'unknown'


def layout(bits):
    return {key: ('unknown', 'same', 'different', 'unknown')[(bits >> (2*i)) & 3]
            for i, key in enumerate(FIELDS)}


def analyze(rows):
    counts, totals, last, pending, moves = Counter(), Counter(), {}, {}, []
    recovered = {}  # Number of global gaps at the last verified recovery for each life.
    episodes, gaps, unassigned, denials, following = [], [], [], [], {}
    for r in rows:
        kind = r['kind']
        counts[kind] += 1
        if kind in ('gap', 'limit'):
            gaps.append(r)
            for s in pending.values():
                s['uncertain'] = True
            continue
        life = r['life']
        if kind == 'hierarchy':
            if 'step' in r:
                denials.append(r)
            elif r['code'] in (7, 8, 9):
                following[life, r['generation'], r['frame']] = r
            continue
        s = pending.get(life)
        missing = recovered.get(life, 0) != len(gaps)
        if kind in ('stock', 'fresh', 'refusal', 'move') and (kind == 'move' or r['layout'] >> 31):
            # A move may share its operation with another event. Never pair by proximity.
            move = dict(r, kind='move', **layout(0 if missing else r['layout']))
            moves.append(move)
            if s:
                s['moves'].append(move)
            else:
                last.setdefault(life, []).append(move)
        if kind == 'unknown':
            unassigned.append(r)
            if not r.get('end'):
                recovered[life] = -1
            if s:
                s['ambiguous'].append(r)
                if not r.get('end'):
                    s['uncertain'] = True
            continue
        if kind == 'summary':
            totals.update({k:r[k] for k in ('jobs', 'stock', 'host')})
        if s:
            s['stockFrames'] = max(s['stockFrames'], r['frames'] - s['base'])
        if kind in ('summary', 'move'):
            continue
        if kind == 'fresh':
            # A newer verified submission can cross an unrecorded stream advance.
            current = r['binding'], r['stream']
            previous = (s['binding'], s['stream']) if s else current
            if not (r['op'] > (s['barrier'] if s else 0) and r['seq'] and all(current) and
                    (current == previous or not r.get('legacy') and current > previous)):
                if s:
                    s['ambiguous'].append(r)
                continue
            if s:
                s['recovery'] = r
                del pending[life]
            recovered[life] = len(gaps)
            last.pop(life, None)
            continue
        destructive = kind == 'reset' and (r['seq'] or r['detail'] & 255 in (5, 6))
        if not s:
            if kind == 'reset' and not destructive:
                continue
            s = dict(life=life, first=None, effects=[], moves=[], firstStock=None, recovery=None,
                     base=r['frames'], stockFrames=0, barrier=0, binding=0, stream=0, ambiguous=[], uncertain=missing)
            if life in last:
                s['moves'].extend(last.pop(life))
            pending[life] = s
            episodes.append(s)
        if (not r['op'] or r['op'] <= s['barrier'] and r['op'] != s['effects'][-1]['op'] or
                s['binding'] > r['binding'] or
                r['binding'] == s['binding'] and 0 < r['stream'] < s['stream']):
            s['uncertain'] = True
        s['effects'].append(dict(r, cause=cause(r)))
        if not s['first'] and (destructive or kind == 'stock'):
            s['first'] = s['effects'][-1] if destructive else s['effects'][0]
        if kind == 'stock' and not s['firstStock']:
            s['firstStock'] = r
        s['barrier'] = max(s['barrier'], r['end'])
        s['binding'], s['stream'] = max((s['binding'], s['stream']),
                                        (r['binding'], max(r['stream'], r.get('assigned', 0))))
    table = {}
    for s in episodes:
        first = s['first'] or s['effects'][0]
        name = 'unknown' if s['uncertain'] else first['cause']
        s['first'] = dict(first, cause=name)
        # Never let a later move replace one already recorded. Multiple prior
        # candidates can describe different bodies, so their comparison is unknown.
        prior = [m for m in s['moves'] if m['serial'] <= first['serial']]
        move = prior[0] if len(prior) == 1 else None
        fields = layout(move['layout'] if move and not s['uncertain'] else 0)
        key = name, *fields.values()
        group = table.setdefault(key, dict(cause=name, count=0, stockFrames=0, **fields))
        group['count'] += 1
        group['stockFrames'] += s['stockFrames']
    for d in denials:
        after = following.get((d['life'], d['generation'], d['frame']+1)) if d['frame'] else None
        same = after and d['actor'] and after['target'] == d['actor']
        readable = after['code'] == 7 if same and after['code'] != 9 else None
        verified = (same and d['binding'] and after['identity'] == 'passed' and after['actor'] == d['actor'] == d['target']
                    and after['binding'] == d['binding'] and after['observedGeneration'] == d['generation'] == d['observedGeneration'])
        d.update(nextFrame=after, sameAddressReadable=readable, sameBodyReadable=readable if verified else None)
    return dict(rows=dict(counts), totals=dict(totals), table=list(table.values()), episodes=episodes, hierarchy=denials,
                moves=moves, gaps=gaps, unknown=unassigned, open=len(pending))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('file', type=Path)
    ap.add_argument('--detail', type=Path)
    ap.add_argument('--events', type=Path)
    args = ap.parse_args()
    if args.events:
        with args.events.open('x', encoding='utf8') as f:
            for row in read(args.file):
                print(json.dumps(row), file=f)
    doc = analyze(read(args.file))
    if args.detail:
        args.detail.write_text(json.dumps(doc, indent=2), encoding='utf8')
    print('cause | count | stock frames | ' + ' | '.join(FIELDS))
    for row in doc['table']:
        print(' | '.join(map(str, row.values())))
    print('Open intervals', doc['open'], 'gaps or cap', len(doc['gaps']), 'unknown order or owner', len(doc['unknown']))
    print('Counts cover surviving observations. An incomplete tail and missing fields are unknown.')
