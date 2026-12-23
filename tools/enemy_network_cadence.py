"""Compare enemy command traffic and visible draw clocks in two closed seat journals."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

from replay_infected_timing import batches, delta, quantiles


def ms(values):
    return quantiles(values, .001)


def gaps(values):
    return [b - a for a, b in zip(values, values[1:])]


def read_seat(folder):
    status = json.loads((recording_names.recorded(folder / 'NoReturnCoop.status.json')).read_bytes())
    journal, = folder.glob(f"*enemy-motion.{status['processId']}.{status['processCreationFiletime']}.jsonl")
    if int(journal.name.split('.')[2]) != status['processId']:
        raise ValueError('status and motion journal are from different launches')
    enemies = status['enemies']
    packets, roots, draws = defaultdict(list), defaultdict(dict), defaultdict(dict)
    clocks, frames = [], {}
    stages = Counter()
    drops = 0
    for batch in batches(journal):
        drops += batch.get('animationCommandDrops', 0)
        clocks.extend(batch['clocks'])
        for row in batch.get('animationCommands', []):
            stages[row[6]] += 1
            if row[6] in (0, 1):
                packets[tuple(row[:6])].append(tuple(row[7:11]))
        render = {r['draw']: r for r in batch.get('infectedRenderDraws', [])}
        root = {r['draw']: r for r in batch.get('hostRootDraws', [])}
        human = {r['draw']:r['animation'] for r in batch.get('humanPresentation', [])}
        for i, d in enumerate(batch['draws']):
            a = batch['actors'][d[0]]
            key = tuple(a[:6])
            frame, now = d[1:3]
            frames[frame] = min(frames.get(frame, now), now)
            h, r = root.get(i, {}), render.get(i, {})
            if h.get('sequence') and h['receiveUs']:
                roots[key][(h['hostGeneration'], h['sequence'])] = h['receiveUs']
            if not d[3] or not d[4]:
                continue
            animation = human.get(i, {})
            human_clock = None
            if animation.get('completed') and animation.get('peer') and animation.get('sequence'):
                human_clock = animation['captureUs']
                if animation['afterSequence']:
                    human_clock += round(animation['alpha']*delta(animation['afterCaptureUs'],human_clock))
            hold, bracket = r.get('holdSelection'), r.get('poseBracket')
            draws[key][frame] = (now, a[8], a[9], r.get('heldJobs', 0), r.get('clock', 0),
                r.get('arrivals'), hold, bracket, h.get('timing', {}).get('displayDelayUs'),
                h.get('pose'), h.get('owner'), d[5] is not None, r.get('hostJobs', 0),
                r.get('sourceClock',0), h.get('timing',{}).get('bodyCaptureUs'), human_clock)
    summary = dict(pid=status['processId'],role=status['role'],journal=journal.name,
        oneWayMs=status['movementOneWayMs'],blocked=enemies['guestVictimRoots']['competingHostStartsBlocked'],
        frames=status['frameCost']['paired'],motionSent=enemies['motionPacketsSent'],
        motionReceived=enemies['motionPacketsReceived'],packetStages=stages,commandTraceDrops=drops,
        movementFramesEvicted=status['movementFramesEvicted'],enemyJournalDrops=status['enemyMotion']['queueDrops'],
        hostTiming=enemies['hostMotionTiming'],clockRows=len(clocks),echoHalfRttMs=ms([(r[5]-r[4])/2 for r in clocks if not r[6]]),
        statusWorkerPeakMs=status['statusWriter']['workerBuildPeakUs']/1000,
        statusWorkerBuildMs=status['statusWriter']['workerBuildUs']/1000,
        roster={k:enemies['roster'].get(k) for k in ('seq','epoch','alive','dead','nativeDead','paired','unpaired')})
    return summary, packets, roots, draws, frames


def score(folder, host_name):
    seats = [read_seat(folder / n) for n in (host_name, 'PC1')]
    sent = seats[0][1]
    received = seats[1][1]
    out = {}
    for j, (summary, packets, roots, draws, frames) in enumerate(seats):
        details = {}
        total, holds, brackets, phases = Counter(), Counter(), Counter(), Counter()
        all_gaps, all_root, all_delays, all_jitter, all_frame_gaps = [], [], [], [], []
        send_frames = Counter()
        ordered_frames = sorted((t, f) for f, t in frames.items())
        times = [t for t, _ in ordered_frames]
        for key in sorted(set(packets) | set(draws)):
            rows = sorted(packets[key])
            arr = [r[0] for r in rows]
            intervals = gaps(arr)
            all_gaps.extend(intervals)
            root_gaps = gaps(sorted(set(roots[key].values())))
            all_root.extend(root_gaps)
            arrivals = {(seq, cap):t for t,seq,cap,_ in received[key]}
            matched = [(t,arrivals[(seq,cap)]) for t,seq,cap,_ in sorted(sent[key]) if (seq,cap) in arrivals]
            jitter = [abs((rb-ra)-(sb-sa)) for (sa,ra),(sb,rb) in zip(matched,matched[1:])]
            all_jitter.extend(jitter)
            counts, hh, bb, pp = Counter(), Counter(), Counter(), Counter()
            delays = []
            previous = None
            for frame,record in sorted(draws[key].items()):
                now, gen, kind, held, clock, fresh, hold, bracket, delay, pose, owner, body, jobs, *_ = record
                counts['visibleAlive'] += 1
                if fresh is not None:
                    counts['arrivalObserved'] += 1
                    counts['noArrival'] += fresh == 0
                counts['held'] += bool(held)
                if hold: hh[hold[0]] += 1
                if bracket: bb[bracket[0]] += 1
                if pose: pp[pose] += 1
                if delay is not None: delays.append(delay)
                if previous:
                    f, rec = previous
                    dt = now-rec[0]
                    if frame == f+1 and gen == rec[1] and 0 < dt <= 125000:
                        counts['visibleUs'] += dt
                        if record[-1] is not None and rec[-1] is not None:
                            counts['humanEndpointPairs'] += 1
                            counts['humanEndpointPairUs'] += dt
                            counts['humanEndpointRepeat'] += record[-1]==rec[-1]
                        if j and bisect_right(arr,now)==bisect_right(arr,rec[0]):
                            counts['noCommandInDrawInterval'] += 1
                        counts['drawIntervals'] += 1
                        if clock and rec[4] and (held or jobs) and (rec[3] or rec[12]):
                            counts['clockPairs'] += 1
                            counts['repeatedClock'] += clock == rec[4]
                            if clock == rec[4]:
                                counts['repeatRoot_'+str(pose)] += 1
                                counts['repeatEarlierShape'] += bool(bracket and bracket[0]==5)
                                counts['repeatMovingRootEarlierShape'] += bool(pose=='interpolated' and bracket and bracket[0]==5)
                            counts['repeatOrHeld'] += bool(held or clock == rec[4])
                            counts['clockPairUs'] += dt
                previous = frame, record
            for t, seq, cap, size in rows:
                idx = bisect_right(times,t)-1
                if 0 <= idx < len(times)-1 and times[idx+1]-times[idx]<=125000:
                    send_frames[ordered_frames[idx][1]] += 1
            counts['commands'] = len(rows)
            counts['commandBytes'] = sum(r[3] for r in rows)
            counts['matched'] = len(matched)
            total.update(counts)
            holds.update(hh)
            brackets.update(bb)
            phases.update(pp)
            all_delays.extend(delays)
            label = '/'.join(str(v) for v in key[2:])
            if label in details: raise ValueError('room reused by a different boot pair')
            details[label] = dict(kind=previous[1][2] if previous else None, counts=counts,
                commandGapMs=ms(intervals),rootGapMs=ms(root_gaps),transitVariationMs=ms(jitter),
                delayMs=ms(delays),holds=hh,brackets=bb,rootPhase=pp,
                commandsPerStreamSecond=round((len(rows)-1)*1e6/(arr[-1]-arr[0]),3) if len(rows)>1 and arr[-1]>arr[0] else None,
                heldPerVisibleSecond=round(counts['held']*1e6/counts['visibleUs'],3) if counts['visibleUs'] else None,
                repeatPerClockSecond=round(counts['repeatedClock']*1e6/counts['clockPairUs'],3) if counts['clockPairUs'] else None,
                lastVisible=previous[1] if previous else None,lastPacket=arr[-1] if arr else None)
        per_frame = []
        for (a,fa),(b,fb) in zip(ordered_frames,ordered_frames[1:]):
            if fb==fa+1 and b>a:
                all_frame_gaps.append(b-a)
                if b-a<=125000: per_frame.append(send_frames[fa])
        all_times = sorted(t for rows in packets.values() for t,*_ in rows)
        publication_gaps = []
        for start,end in zip(all_times,all_times[1:]):
            if end-start>100000 and bisect_right(times,end)-bisect_right(times,start)>=3:
                publication_gaps.append(end-start)
        wall = summary['frames']['wallMs']/1000
        summary.update(commandKbitPerPairedSecond=round(total['commandBytes']*8/(wall*1000),3),
            commandsPerPairedSecond=round(total['commands']/wall,3),multiFrameSilenceMs=ms(publication_gaps),
            counts=total,holdReasons=holds,bracketPaths=brackets,rootPhase=phases,
            commandGapMs=ms(all_gaps),rootGapMs=ms(all_root),displayDelayMs=ms(all_delays),
            transitVariationMs=ms(all_jitter),visibleFrameGapMs=ms(all_frame_gaps),
            sendsOrReceivesPerObservedFrame=quantiles(per_frame),attributedPackets=sum(per_frame),
            visibleFrameStallsOver250ms=sum(x>250000 for x in all_frame_gaps),enemies=details)
        out[['host','guest'][j]] = summary
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session',type=Path)
    parser.add_argument('host')
    parser.add_argument('output',type=Path)
    args = parser.parse_args()
    result = score(args.session,args.host)
    args.output.write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
