"""Read the guest's capped infected-continuity.v1 file. No game or live paths.

Use --events to retain individual observations and --detail to inspect moves,
episodes and recovery jobs. A submitted program and a render sample are
different observations. A same-frame join never proves interpreter completion.
--compare accepts three frozen-clock decision tapes with identical event keys,
in order control, r650, r643. Use it once per life and per scenario.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
from struct import Struct, pack, unpack
from infected_binding import CHECKS, HOLD, OUTCOMES, SITES

ROW = Struct('<24Q')
MASK = (1 << 64) - 1
CAP = (256 << 20) // ROW.size
SCHEMA = {
    'lost': '',
    'enroll': 'slot epoch scope spawner ordinal entity generation handle body control model hierarchy look',
    'body': 'op bindingSerial at registered body control instance model resource hierarchy skeleton layout joints locals models valid override visible',
    'job': 'op bindingSerial at slot epoch requested stamp post gate until versions original decision result pick route failure effects',
    'selection': 'op pick lower upper target bracket weight commands mix recovery display source node gap localDraws held stream pose',
    'reset': 'slot epoch previous stream pose reset parent last queue prior post',
    'permit': 'slot epoch post body hierarchy previous until oldBinding input first last oldHierarchy stage now',
    'receipt': 'op slot epoch seq capture before after input gate next floors rigs original result high highAfter post registered',
    'store': 'op slot spawner ordinal seq capture index replaced time skeleton layout joints table count words stream',
    'roster': 'slot epoch post age why body gate high stream pose active episode',
    'script': 'pass scope spawner ordinal entity generation old body first before after acquisition offered priorPass rigs initial why probes',
    'matcher': 'scope spawner ordinal entity generation old body protected nextScope nextSpawner nextOrdinal nextEntity nextGeneration',
    'render': 'op at scope spawner ordinal entity generation body instance model seq jobs stock held core visible us rig',
    'limit': '',
    'cache': 'op any pick last now limit revision stream old body binding wanted same timeline fresh why',
    'follow': 'post scope spawner ordinal entity generation old offered body age slot gate occupant follow epoch',
    'recheck': 'op stream pose target lower upper lowerTime upperTime newest stamp latest floor next gate until now table capacity',
    'attempt': 'op source now occupant cause strict reads retry stream pose until stamp',
    'offer': 'pass scope spawner ordinal entity generation peer handle priorEntity priorGeneration priorPeer priorHandle firstEntity firstGeneration firstPeer firstHandle failed nextPass',
    'unbound': 'op at control now stock searchSlot epoch site',
    'feed': 'op at epoch seq capture expected phase gait matched replayed'
}
KINDS = tuple(SCHEMA)
RESETS = ['', 'queue clear', 'queue identity', 'native marker', 'rig change', 'melee handback', 'deny']
DENY = {1:'missing hierarchy', 2:'waiting for peer', 3:'recycled life', 4:'local owner',
        5:'publishing', 6:'missing clock', 10:'scope change', 11:'expired roster',
        12:'seat changed', 13:'missing from roster', 14:'death', 15:'body not followed',
        16:'peer changed', 17:'entity changed', 18:'look changed', 19:'generation changed',
        20:'gate replaced', 21:'family changed', 22:'room changed', 23:'role changed',
        24:'handle changed', 25:'peer wait changed', 26:'death phase', 27:'phase changed'}
STAGES = ('unknown unmatched registration cursor route controller death movement admission participant permit '
          'hierarchy clock-owner clock-busy clock-time receive-busy rig queue-epoch scratch life revoked no-hold '
          'cache-busy no-cache cache-stream cache-body cache-epoch clock-order timeline expired held-submit '
          'held-resolve required host-program empty-queue').split()
FIELDS = 'control instance model resource hierarchy skeleton layout joints locals models visible'.split()


def digest(words):
    h = 14695981039346656037
    for word in words:
        h = ((h ^ word) * 1099511628211) & MASK
    return h


def unpack_fields(e):
    """Keep raw words alongside the first failing probe and both sides of each change."""
    def pair(name):
        return e[name] & 0xffffffff, e[name] >> 32
    if e['kind'] in ('receipt','job'):
        check, site = pair('original')
        e.update(check=value(CHECKS, check), site=value(SITES, site))
    if e['kind'] == 'job':
        stage, gap = pair('decision')
        e.update(stage=value(STAGES,stage), gap=value(HOLD,gap), outcomeName=value(OUTCOMES,e['outcome']),
                 protected=bool(e['route'] & 14 or e['effects'] & 3 or (e['route']>>8)&255 == 3),
                 melee=bool(e['effects'] & 1), thrown=bool(e['effects'] & 2), displayCleared=bool(e['effects'] & 4),
                 recheck=value(['none','human epoch','permit epoch','expired permit','stream','pose','actor','binding','hierarchy'],e['failure']))
    elif e['kind'] == 'receipt':
        result, refusal = pair('result')
        e.update(outcome=value(OUTCOMES,result), sender=pair('rigs')[0], visible=pair('rigs')[1],
                 rigInput=pair('input'), firstFresh=pair('floors'),
                 refused=value(['none','binding','owner','sequence','payload','completion','decoder','unwrap','mismatch','unreadable'],refusal))
    elif e['kind'] == 'selection':
        e.update(weightFloat=unpack('<f',pack('<I',e['weight'] & 0xffffffff))[0],
                 path=value(['unknown','snapshots','commands','local poses','single snapshot','earlier shape'],e['bracket']),
                 transformation=value(['unknown','direct','interpolated','advanced'],e['commands']),
                 gapPose=value(['normal','advance','hold','recover'],e['mix']))
    elif e['kind'] == 'permit':
        e['probe']=value(['hierarchy available','instance read failed','resource read failed','hierarchy read failed',
                          'null hierarchy','wait without renewal'],e['stage'])
    elif e['kind'] == 'script':
        e['decision']=value(['first','ordinary','rechecked','hold family','hold rig','unsupported','rig changed',
                             'unverified','unknown','identity','local owner','missed pass'],e['why'])
        e['samples']=[value(['none','missing family','missing rig','infected','other'],n)
                      for n in (e['probes'] >> 4,e['probes'] & 15) if n]
    elif e['kind'] == 'offer':
        e['admission']=value(['same','new','key','acquisition','map','rig','gate'],pair('failed')[0])
        e['verification']=value(['none','key','alive','peer alive','killed','peer killed','guest death',
            'pair','friendly','peer','scope','handle','binding read','binding','resolve','script read',
            'priority read','perception read','ordinary','foreign','local victim'],pair('failed')[1])
        e['passAfter'],e['sampledRig']=pair('nextPass')
    elif e['kind']=='follow':
        e['check']=value(['not attempted','followed','not watched','recycled','death hold','dead','gate','rig input','live body'],e['follow'])
    return e


def read(path):
    with Path(path).open('rb') as src:
        expected = 1
        while data := src.read(ROW.size):
            if len(data) != ROW.size:
                yield dict(kind='lost', reason='partial row', serial=expected)
                return
            row = ROW.unpack(data)
            serial, tag, frame, tick, life = row[:5]
            if serial != expected or tag >= len(KINDS) or digest(row[:-1]) != row[-1]:
                yield dict(kind='lost', reason='invalid row or skipped serial', serial=expected)
                expected = serial + 1
                continue
            expected += 1
            kind = KINDS[tag]
            if serial > CAP or (kind == 'limit' and serial != CAP):
                yield dict(kind='lost', reason='invalid cap', serial=serial)
                return
            fields = SCHEMA[kind].split()
            event = dict(serial=serial, kind=kind, frame=frame, tick=tick, life=life)
            event.update(zip(fields, row[5:-1]))
            if kind == 'job':
                event.update(stream=row[15] & 0xffffffff, pose=row[15] >> 32,
                             stock=bool(event['result'] >> 32), outcome=event['result'] & 0xffffffff)
            yield unpack_fields(event)


def value(names, index):
    return names[index] if 0 <= index < len(names) else 'unknown'


def job_reason(job):
    failure = job['original'] & 0xffffffff
    if failure:
        return 'worker / ' + value(CHECKS, failure)
    if job['decision'] >> 32:
        return 'worker / ' + value(HOLD, job['decision'] >> 32)
    return 'worker / ' + value(STAGES, job['decision'] & 0xffffffff)


def identity(row):
    return tuple(row[k] for k in ('scope', 'spawner', 'ordinal', 'entity', 'generation'))


def change(a, b):
    if not a or not b:
        return 'unknown'
    return 'same' if a == b else 'changed'


def analyze(records, events=None):
    table = defaultdict(lambda: dict(count=0, stock=0, proved=0))
    states, keys, last, renders, attempts = {}, {}, {}, {}, {}
    moves, episodes, losses, unpaired, script_moves = [], [], [], [], []
    queue, latest, anonymous = defaultdict(dict), {}, []
    def interval(k):
        valid = [x for x in queue[k].values() if x['stream'] == states[k]['rev']]
        if not valid:
            return None
        ends = sorted((x['capture'], x['seq']) for x in valid)
        return dict(first=ends[0], last=ends[-1], entries=len(ends))
    counts, stock_frames = Counter(), set()
    def add(label):
        table[label]['count'] += 1

    def state(k):
        return states.setdefault(k, dict(pending=None, stamp=0, lastHost=None, held=None,
                                         store=None, rev=None, motion=None, oldRead=None,
                                         roster=None, tail=None, due=None))

    def start(k, row, label):
        s = state(k)
        item = dict(life=k, first=row['serial'], cause=label, effects=[], frames=0,
                    lastHost=s['lastHost'], lastReceipt=s['store'], lastDue=s['due'],
                    firstJob=None, recovery=None, move=None, render='unknown', queue=interval(k))
        s['pending'] = item
        episodes.append(item)
        add(label)
        return item

    for row in records:
        kind, serial = row['kind'], row['serial']
        counts[kind] += 1
        if events:
            events.write(json.dumps(row, separators=(',', ':')) + '\n')
        if kind in ('lost', 'limit'):
            losses.append(row)
            states.clear()
            last.clear()
            renders.clear()
            attempts.clear()
            keys.clear()
            queue.clear()
            latest.clear()
            continue
        k = row['life']
        if kind == 'enroll':
            key = identity(row)
            if key in keys and keys[key] != k:
                keys[key] = 0
            else:
                keys[key] = k
            s = state(k)
            s['slot'] = row['slot']
            s['epoch'] = row['epoch']
            continue
        if kind in ('script', 'matcher', 'follow', 'render', 'offer'):
            k = k or keys.get(identity(row), 0)
        if kind in ('script','follow') and row['old'] and row['body'] and row['old']!=row['body']:
            script_moves.append(row)
        if not k:
            if kind == 'unbound':
                anonymous.append(row)
            if kind in ('render', 'job', 'unbound', 'reset', 'receipt'):
                unpaired.append(serial)
            continue
        s = state(k)
        pending = s['pending']
        if kind == 'attempt':
            if pending and pending['firstJob'] and pending['firstJob']['op'] == row['op']:
                pending['firstJob']['after'] = row
            continue
        if kind == 'store':
            queue[k][row['index']] = row
            s['lastWrite'] = row
        elif kind in ('offer','feed','selection','cache'):
            s[kind] = row
        elif kind == 'roster':
            s['roster'] = row
        elif kind == 'follow':
            s['follow'] = row
        elif kind == 'script':
            s['script'] = row
        elif kind == 'matcher':
            add('matcher / map reset')
            s['matcher'] = row
        elif kind == 'permit':
            s['permit'] = row
            m = s['motion']
            if m and row['body'] == m['old'] and m['read'] == 'unknown':
                m['read'] = ('hierarchy readable' if row['hierarchy'] else
                             'instance field unreadable' if row['stage']==1 else
                             'instance field readable, hierarchy unavailable' if row['stage'] in (2,3,4) else 'unknown')
                m['readSerial'] = serial
        elif kind == 'receipt':
            if row['result'] == 0:
                s['store'] = row
            if row['after'] != row['before'] or row['gate'] != row['next'] or row['input'] >> 32 != row['input'] & 0xffffffff:
                s['fence'] = row
            if row['result'] and row['original'] & 0xffffffff == 15:
                s['oldRead'] = row
            if s['motion'] and s['motion']['op']==row['op'] and s['motion']['old']==row['registered'] and (row['original'] & 0xffffffff)==15:
                s['motion']['read']='identity readable, occupant changed'
                s['motion']['readSerial']=serial
        elif kind == 'recheck':
            s['due'] = row
        elif kind == 'body':
            old = last.get(k)
            if not row['body']:
                last.pop(k, None)
                continue
            last[k] = row
            if old and row['body'] != old['body']:
                fields = {field:change(old[field], row[field]) for field in FIELDS}
                if (not old['valid'] or not row['valid'] or not old['at'] or row['at'] < old['at']
                        or (row['bindingSerial'] and old['bindingSerial'] >= row['bindingSerial'])):
                    fields = dict.fromkeys(FIELDS, 'unknown')
                proved = all(fields[x] == 'same' for x in ('control','resource','hierarchy','skeleton','layout','joints','visible'))
                m = dict(life=k, first=old['serial'], serial=serial, op=row['op'], at=row['at'],
                         old=old['body'], body=row['body'], compare=fields, proved=proved,
                         read='unknown', reset=None, priorHost=s['lastHost'], priorStore=s['store'])
                readback = s['oldRead']
                if readback and readback['op'] == row['op'] and readback['registered'] == old['body']:
                    m['read'] = 'identity readable, occupant changed'
                    m['readSerial'] = readback['serial']
                m['before'],m['after']=old,row
                moves.append(m)
                latest[k]=m
                s['motion'] = m
                if pending and pending['firstJob'] is None and pending['effects']:
                    m['reset'] = pending['first']
                    pending['move'] = serial
            elif old and row['valid'] and old['valid'] and any(row[x] != old[x] for x in FIELDS):
                add('components changed on same body')
        elif kind == 'reset':
            code = row['reset']
            consistent = row['stream'] == row['previous']+1
            if s['rev'] is not None and s.get('resetSlot') == row['slot'] and row['previous'] != s['rev']:
                consistent = False
            prior_interval=interval(k)
            s['rev'], s['resetSlot'] = row['stream'], row['slot']
            if code in (1,2,3,4) and row['queue']!=2:
                queue[k].clear()
            label = 'worker / melee handback' if code == 5 else 'network / ' + value(RESETS, code)
            if code == 6:
                label = 'network / ' + DENY.get(row['parent'], 'deny')
            if not consistent:
                label = 'unknown / revision gap'
            # One revoke can deny, clear both queues and reinitialise a slot.
            # Keep each child but never charge its frames again.
            if code in (2,4) and not row['last'] and (not pending or not pending['effects']):
                label = 'network / empty queue initialisation'
            child=False
            if pending and pending['effects'] and not pending['firstJob']:
                previous=pending['effects'][-1]
                same_post = previous['post']==row['post'] and previous['slot']==row['slot']
                child = (same_post and consistent and
                         ((code==1 and previous['reset'] in (1,6)) or
                          (code in (2,4) and not row['last'] and previous['reset'] in (1,2))))
            if not child:
                pending = start(k, row, label)
                pending['queue']=prior_interval
                for key in ('script','offer','follow','roster','permit','fence','matcher','lastWrite'):
                    if key in s:
                        pending[key] = s[key]
            pending['effects'].append(row)
            s['stamp'] = row['stream'] << 4 | code
            motion = s['motion']
            if motion and not motion['reset'] and (s['lastHost'] is None or s['lastHost']['serial'] < motion['serial']):
                motion['reset'] = pending['first']
                pending['move'] = motion['serial']
        elif kind == 'job':
            s['tail'] = row
            frame = (k, row['at'])
            if row['stock']:
                if not pending:
                    pending = start(k, row, job_reason(row))
                if not pending['firstJob']:
                    pending['firstJob'] = dict(row)
                    pending['refusal'] = job_reason(row)
                    for key in ('feed','cache','due'):
                        if s.get(key) and s[key]['op']==row['op']:
                            pending['firstJob'][key]=s[key]
                    if pending['effects']:
                        stamp = row['stamp']
                        reset = pending['effects'][-1]
                        if (not stamp or stamp != s['stamp'] or reset['slot'] != row['slot']
                                or (row['stream'] and row['stream'] != stamp >> 4)
                                or (reset['epoch'] != row['epoch'] and not row['stream'])
                                or pending['cause'].startswith('unknown')):
                            pending['attribution'] = 'unknown'
                        else:
                            pending['attribution'] = 'observed revision'
                if row['at'] and frame not in stock_frames:
                    stock_frames.add(frame)
                    pending['frames'] += 1
                    cause = pending['cause'] if pending.get('attribution') != 'unknown' else 'unknown / unverified stamp'
                    table[cause]['stock'] += 1
                elif not row['at']:
                    unpaired.append(serial)
            elif row['outcome'] == 13 and row['pick']:
                s['lastHost'] = row
                if pending:
                    pending['recovery'] = dict(row)
                    if s.get('selection',{}).get('op') == row['op']:
                        pending['recovery']['submission'] = s['selection']
                    attempts[row['op']] = pending
                    s['pending'] = None
                s['motion'] = None
            elif row['outcome'] == 14:
                s['held'] = row
        elif kind == 'render':
            prior = renders.get(k)
            if prior and row['body'] and prior['body'] and row['body'] != prior['body']:
                m=latest.get(k)
                if not (m and prior['at']<=m['at']<=row['at'] and m['body']==row['body']):
                    moves.append(dict(life=k, first=prior['serial'], serial=serial, op=row['op'], at=row['at'],
                                      old=prior['body'], body=row['body'], compare=dict.fromkeys(FIELDS, 'unknown'),
                                      proved=False, read='unknown', reset=None, renderOnly=True))
            renders[k] = row
            ep = attempts.pop(row['op'], None)
            if ep and ep['life'] == k and row['jobs'] == 1 and row['at'] == ep['recovery']['at'] and row['seq'] == ep['recovery']['pick']:
                ep['render'] = row
    by_serial = {ep['first']:ep for ep in episodes}
    for move in moves:
        linked=by_serial.get(move['reset'])
        if linked and move['proved'] and linked.get('attribution') != 'unknown':
            table[linked['cause']]['proved'] += 1
        label = 'move / observed reset' if move['reset'] else 'move / no observed reset'
        add(label)
        table[label]['proved'] += int(move['proved'])
    # The old capture omitted the alternate histories, including dropped packets.
    # Never equate an unchanged set of pointers with a successful alternate draw.
    if not counts:
        losses.append(dict(kind='unknown',reason='empty or disabled'))
    return dict(rows=dict(counts), losses=losses, unknown=len(unpaired), unbound=anonymous, table=dict(table),
                moves=moves, scriptAndRosterChanges=script_moves, episodes=episodes, stock=len(stock_frames),
                proved=sum(m['proved'] for m in moves), policy={'r650':'unknown','r643':'unknown'})


def compare(paths, recording=None):
    """Join exact events, then compare frames. A repeated job cannot save a frame twice."""
    def tape(path):
        for line in Path(path).read_text().splitlines():
            a = tuple(map(int, line.split()))
            if len(a) < 20:
                raise ValueError('short decision row')
            yield a
    stock = [set() for _ in paths]
    previous, jobs, seen = 0, 0, set()
    def observed():
        for row in read(recording):
            if row['kind'] in ('lost','limit'):
                raise ValueError('incomplete recording')
            if row['kind'] in ('unbound','job'):
                yield row
    witness=observed() if recording else None
    for group in zip(*(tape(p) for p in paths), strict=True):
        a = group[0]
        event = a[0], a[3]  # A receipt and a move can share an archive serial.
        if event in seen or a[5] < previous or any(b[:6]!=a[:6] or b[16:18]!=a[16:18] for b in group):
            raise ValueError('unmatched decision inputs')
        # Synthetic network delays can reorder the original archive serials.
        seen.add(event)
        previous = a[5]
        if a[3] != 3:
            continue
        if witness:
            row=next(witness,None)
            if (not row or row['at'] != a[1] or bool(row['stock'])==bool(a[8]) or
                    (a[8] and row.get('pick') != a[15])):
                raise ValueError('control does not match recorded job')
        jobs += 1
        for n, b in enumerate(group):
            if not b[8]:
                stock[n].add(a[1])
    if witness and next(witness,None):
        raise ValueError('more observed jobs than control jobs')
    if not jobs:
        raise ValueError('no jobs')
    return dict(jobs=jobs, stock=len(stock[0]), **{
        name:dict(saved=len(stock[0]-s), added=len(s-stock[0]), remaining=len(s))
        for name,s in zip(('r650','r643'),stock[1:])})


def report(data, comparison=None):
    print('| Cause | Count | Stock frames after | Moves with same controller and layout |')
    print('|---|---:|---:|---:|')
    for label, entry in sorted(data['table'].items()):
        print(f"| {label} | {entry['count']} | {entry['stock']} | {entry['proved']} |")
    print(f"\nMove rows describe the same intervals separately. {data['proved']} of {len(data['moves'])} observed moves have layout proof.")
    print(f"{data['stock']} distinct stock frames. {len(data['losses'])} broken or capped intervals. "
          f"{data['unknown']} unassigned observations. Missing evidence is unknown.")
    if data['losses']:
        print('Totals cover readable intervals only. Cross-gap comparisons and missing jobs are unknown.')
    if data['unbound']:
        print(f"{len(data['unbound'])} unbound jobs have no proven life. Their stock results are separate.")
    if comparison:
        for name in ('r650','r643'):
            x = comparison[name]
            print(f"{name} saved {x['saved']} of {comparison['stock']} stock frames and added {x['added']} on the paired tape.")
    else:
        print('r650 and r643 savings are unknown without matched alternate playback decisions. '
              'A matching layout alone cannot prove a safe draw.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    parser.add_argument('--detail', type=Path)
    parser.add_argument('--events', type=Path)
    parser.add_argument('--compare', type=Path, nargs=3, metavar=('CONTROL','R650','R643'))
    args = parser.parse_args()
    if args.events:
        with args.events.open('x', encoding='utf8') as sink:
            data = analyze(read(args.file), sink)
    else:
        data = analyze(read(args.file))
    comparison = compare(args.compare, args.file) if args.compare else None
    if args.detail:
        args.detail.write_text(json.dumps(dict(data, paired=comparison), indent=1), encoding='utf8')
    report(data, comparison)
