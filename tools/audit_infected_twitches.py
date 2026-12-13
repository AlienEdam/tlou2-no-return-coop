"""Attribute archived running twitches by signed life, command identity and consecutive draw."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
from statistics import median

from melee_trace import Trace
from replay_infected_pose import job, timeline
from replay_infected_status_cadence import project_stamp
from replay_infected_timing import batches, delta


def load_host(path, status):
    draws = defaultdict(list)
    anchors = {}
    for batch in batches(path):
        for d in batch['draws']:
            actor = batch['actors'][d[0]]
            if actor[10] and d[3] and d[4]:
                draws[tuple(actor[:7])].append((d[2], d[1], batch['labels'][d[9]]))
                anchors[d[1]] = d[2]
    events = defaultdict(list)
    offsets = []
    if status:
        if str(status['processId']) != path.name.split('.')[2]:
            raise ValueError('status process does not own host journal')
        pair = status['bystanderPairFrames']
        stages = [v for p in pair['phaseEvidence']['phases'] for v in p.values()
                  if isinstance(v, dict) and v.get('postRigs')]
        for phase in [*pair['phaseEvidence']['ownerFrames'], *stages]:
            for rig in phase.get('postRigs', []):
                frame = rig.get('renderFrame')
                if frame in anchors and rig.get('postTick'):
                    offsets.append(anchors[frame] - 1000 * rig['postTick'])
        for row in status['meleeTrace']['woundObservations']['rows']:
            if row['firstFrame'] in anchors and row['firstTick']:
                offsets.append(anchors[row['firstFrame']] - 1000 * row['firstTick'])
        def record(series, row, actor, tick, end=None):
            if actor and tick:
                events[int(actor)].append((tick, end or tick, series, row.get('occurrence'), row.get('spawner'), row.get('hostBoot'), row.get('encounter')))
        for name, history in status['guestEnemyHits'].items():
            if name.endswith('History') and isinstance(history, list):
                for row in history:
                    record(name, row, row.get('hostId'), row.get('tick'))
        for row in status['hostReceivedClickerActions']['history']:
            record('guest clicker action', row, row.get('hostId'), row.get('tick'))
        for row in status['meleeTrace']['clickerWoundReactions']:
            if row['hostOrigin']:
                continue
            local = row.get('local') or {}
            record('guest wound on host', row, row['hostId'], local.get('onsetTick'), local.get('exitTick'))
            record('native stun requested' if row['nativeStunRequested'] else 'guest wound observer',
                   row, row['hostId'], row.get('observerFirstTick'), row.get('observerExitTick'))
        for row in pair['handbacks']:
            record('handback', row, row.get('body'), row.get('tick'))
        for row in pair['rows']:
            record('paired writer', row, row.get('hostId'), row.get('tick'))
        for row in pair['phaseEvidence']['phases']:
            entry, release = row.get('entry'), row.get('release')
            if isinstance(entry, dict) and isinstance(release, dict):
                record('paired phase', row, row.get('hostId'), entry.get('tick'), release.get('tick'))
            for stage in ('entry', 'firstFull', 'release', 'firstRefusal'):
                stamp = row.get(stage)
                if isinstance(stamp, dict):
                    record('paired '+stage, row, row.get('hostId'), stamp.get('tick'))
    return draws, events, offsets


class FightEvidence:
    def __init__(self, journal, seat):
        path = journal.with_name(journal.name.replace('enemy-motion', 'trace').replace('.jsonl', '.bin'))
        self.trace = Trace(path, seat) if path.is_file() else None

    def window(self, key, start, end):
        t = self.trace
        if t is None or start is None:
            return None
        lo = (start-16000)*t.freq//1000000
        hi = (end+16000)*t.freq//1000000
        edges = []
        for r in t.edges:
            if not lo <= r.q <= hi or t.rooms.get(r.scope) != key[:4]:
                continue
            if r.kind == 2 and r.v[2:5] == (key[4], key[6], key[7]):
                edges.append(dict(event='signed stage', localOwner=bool(r.flags&2), ended=bool(r.flags&4),
                                  npcAttacks=bool(r.flags&8), episode=r.v[1], wire=r.v[0]))
            elif r.kind in (11, 22) and r.v[:2] == (key[6], key[7]):
                edges.append(dict(event='wound', kind=r.kind, flags=r.flags, serial=r.call))
        poses = [s['writer'] for s in t.samples if lo <= s['q'] <= hi and s['room'] == key[:4]
                 and s['spawn'] == key[4] and s['occ'] == key[5] and s['entity'] == key[6] and s['host'] == key[6]]
        return dict(edges=edges, signedPoseWriters=poses)


def audit(guest, host, cadence, chains, status=None):
    lives = timeline(guest)
    guest_fight, host_fight = FightEvidence(guest, 'PC1'), FightEvidence(host, 'LAN')
    setters = defaultdict(list)
    for batch in batches(guest):
        states = {row[0]:row for row in batch.get('setterStates', [])}
        for index, w in enumerate(batch.get('writes', [])):
            if w[5]:
                continue
            a = batch['actors'][w[0]]
            key = (*a[:10], a[12], a[13], a[15])
            state = states.get(index)
            setters[key, w[4]].append(dict(site=batch['labels'][w[6]], endUs=w[2], changed=w[8] != w[9],
                                           nav=batch['labels'][state[1]] if state else None,
                                           owner=batch['labels'][state[4]] if state else None,
                                           replaced=bool(state[7]) if state else None))
    host_draws, contacts, offsets = load_host(host, status)
    offset = median(offsets) if offsets else None
    events = []
    for e, chain in zip(cadence['jumps'], chains, strict=True):
        frame = e['frame']
        old, new = (v[4] for v in e['window'][-2:])
        assert (frame, e['occurrence'], [old[0], new[0]]) == (chain['frame'], chain['occurrence'], chain['seq'])
        (key, frames), = [(k, f) for k, f in lives.items() if k[9] == e['kind'] and
                          k[5] == e['occurrence'] and frame in f and f[frame][2]['drawn'] == new
                          and f[frame][2]['clock'] == e['window'][-1][2]]
        first = frame - 1
        while first-1 in frames and frames[first-1][2]['clock'] == frames[frame-1][2]['clock']:
            if not 0 < frames[first][0][2] - frames[first-1][0][2] <= 125000:
                break
            first -= 1
        ledger = []
        early = []
        # Store can predate the first repeated clock. Do not cross a stream reset.
        stored = {}
        for i in sorted(i for i in frames if i <= frame):
            d, h, r = frames[i]
            if i-1 not in frames or h.get('owner') != 'ordinary' or h.get('resetMask'):
                stored.clear()
            if i >= first:
                target = h.get('timing', {}).get('bodyCaptureUs')
                for seq, (when, mark) in stored.items():
                    if (first < i < frame and target is not None and r['drawn'] == old
                            and old[0] < seq <= new[0] and 0 < delta(target, old[1]) < delta(mark[1], old[1])):
                        early.append([i, when, seq])
                        break
                residual = h.get('finalDisplacement')
                ledger.append(dict(frame=i, job=job(r), jobs=[r[n+'Jobs'] for n in ('host','held','stock')],
                                   owner=h.get('owner'), writer=h.get('writer'), renderWriter=r['writer'],
                                   pose=h.get('pose'), reset=h.get('resetMask'), handback=h.get('timing',{}).get('handbackStepM'),
                                   rootErrorM=math.hypot(*residual) if residual is not None else None,
                                   proposalChanged=h.get('proposed') != h.get('submitted') if h.get('proposed') and h.get('submitted') else None,
                                   setters=[s for s in setters[key,i] if s['endUs'] <= d[2]],
                                   clock=r['clock'], selected=r['drawn'], stored=r['stored']))
            mark = r['stored']
            if mark:
                stored[mark[0]] = i, mark
            # Smaller sequences are obsolete once the renderer passes them.
            if r['drawn']:
                stored = {s:v for s,v in stored.items() if s >= r['drawn'][0]}
        sender = not chain['unknown'] and not chain['same'] and chain['sourceGapUs'] > 50000
        reason = ('complete intervening numbers; source interval exceeds 50 ms' if sender else
                  'later endpoint stored before an interior held presentation target' if early else
                  'unseen global command numbers' if chain['unknown'] else
                  'intermediate commands witnessed without their receive times' if chain['same'] else
                  'same endpoint selected' if old == new else 'complete short interval without departure/arrival times')
        rows = host_draws[key[:7]]
        start = project_stamp(old[1], rows[len(rows)//2][0]) if rows else None
        end = start + chain['sourceGapUs'] if rows else None
        hits = []
        if rows and offset is not None:
            # Tick quantization, post-job vs draw timing, and receipt uncertainty.
            for tick, last, name, occ, spawner, boot, encounter in contacts[key[6]]:
                if (boot and boot != key[0]) or (encounter and encounter != key[3]):
                    continue
                if (occ is None or occ == key[5]) and (spawner is None or spawner == key[4]):
                    us = 1000*tick + offset
                    if us <= end+33000 and 1000*last + offset >= start-33000:
                        hits.append([name,tick])
        events.append(dict(identity=key, frame=frame, sequence=chain['seq'], sourceGapUs=chain['sourceGapUs'],
                           classification='sender gap' if sender else 'guest playback hold' if early else 'unknown',
                           reason=reason, sender=sender, earlyBracket=early, missingNumbers=chain['unknown'],
                           intermediate=chain['same'], hostWindowUs=[start,end], hostDraws=
                           [[t,f,o] for t,f,o in rows if start <= t <= end], hostEvents=hits,
                           hostHistoryClockAvailable=offset is not None, frames=ledger,
                           guestFight=guest_fight.window(key,frames[first][0][2],frames[frame][0][2]),
                           hostFight=host_fight.window(key,start,end)))
    return dict(fightTraceLoss={k:f.trace.loss if f.trace else None
                               for k,f in [('guest',guest_fight),('host',host_fight)]},
                hostTickOffsetUs=offset, calibrationAnchors=len(offsets),
                offsetRange=[min(offsets),max(offsets)] if offsets else [], events=events)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ('guest','host','cadence','chains','output'):
        p.add_argument(arg,type=Path)
    p.add_argument('--host-status',type=Path)
    a=p.parse_args()
    read=lambda p:json.loads(p.read_bytes())
    report=audit(a.guest,a.host,read(a.cadence),read(a.chains),read(a.host_status) if a.host_status else None)
    a.output.write_text(json.dumps(report,separators=(',',':'))+'\n')
    print(dict(Counter(e['classification'] for e in report['events'])))
