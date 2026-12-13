"""Join one closed infected running scorecard to signed ordinary animation packets."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
import csv
import gzip
import json
from pathlib import Path

from replay_infected_pose import score, timeline
from replay_infected_timing import batches, delta, file_sha256, quantiles


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf8")


def audit(host, guest, fixture, out):
    out.mkdir(exist_ok=True, parents=True)
    baseline = score(guest, fixture.resolve(), out)
    write_json(out / "running-score.json", baseline)
    lives = list(timeline(guest).items())
    rooms = {key[:4] for key, _ in lives}
    sends, polls, arrivals = defaultdict(list), defaultdict(list), {}
    retirements, host_draws = defaultdict(list), defaultdict(list)
    drops = failed = 0
    for path, stages in ((host, (0, 2, 3, 4)), (guest, (1,))):
        for batch in batches(path):
            if path == host:
                for draw in batch["draws"]:
                    actor = batch["actors"][draw[0]]
                    if actor[10] and tuple(actor[:4]) in rooms and draw[3] and draw[4] and draw[5]:
                        host_draws[tuple(actor[:7])].append(draw[2])
            drops += batch.get("animationCommandDrops", 0)
            for row in batch.get("animationCommands", []):
                key = tuple(row[:6])
                if key[:4] not in rooms:
                    continue
                stage = row[6]
                if stage not in stages:
                    raise ValueError("unexpected stage for this seat")
                if stage == 0:
                    sends[key].append(row)
                elif stage == 1:
                    tag = (key, row[8], row[9])
                    if tag in arrivals:
                        raise ValueError("duplicate authenticated receive")
                    arrivals[tag] = row
                elif stage == 2:
                    failed += 1
                elif stage == 3:
                    polls[key].append(row)
                else:
                    retirements[key].append(row)
    if drops or failed:
        raise ValueError("this replay needs complete successful transport stamps")
    indices = {}
    times = {}
    for key, rows in sends.items():
        rows.sort(key=lambda r: r[7])
        polls[key].sort(key=lambda r: r[7])
        times[key] = [r[7] for r in polls[key]]
        for i, row in enumerate(rows):
            tag = key, row[8], row[9]
            if tag in indices or tag not in arrivals or arrivals[tag][10] != row[10]:
                raise ValueError("unmatched or duplicate command")
            indices[tag] = i
    if indices.keys() != arrivals.keys():
        raise ValueError("unmatched receive")
    targets = defaultdict(set)
    events = []
    comparable = 0
    with gzip.open(out / (guest.name.split(".")[2] + "-running.csv.gz"), "rt") as stream:
        for pair in csv.DictReader(stream):
            key, frames = lives[int(pair["life"]) - 1]
            actor = key[:6]
            frame = int(pair["guestFrame"])
            prev, now = frames[frame - 1], frames[frame]
            body = prev[1].get("timing", {}).get("bodyCaptureUs")
            current_body = now[1].get("timing", {}).get("bodyCaptureUs")
            # Place a low 32-bit capture stamp on the host clock, never on the guest clock.
            anchor = sends[actor][0][7] if sends[actor] else None
            if current_body is not None and anchor is not None:
                targets[actor].add(anchor + delta(current_body, anchor))
            a, b = prev[2], now[2]
            if not a["sourceClock"] or not b["sourceClock"]:
                continue
            comparable += 1
            step = delta(b["sourceClock"], a["sourceClock"])
            elapsed = int(pair["elapsedUs"])
            if step <= elapsed + 20000:
                continue
            left, right = a["drawn"], b["drawn"]
            i, j = (indices[actor, m[0], m[1]] for m in (left, right))
            rows = sends[actor]
            # The recorded sequence is the LOWER endpoint even when the new draw blends
            # inside the following interval. A same-sequence advance can span a real gap.
            if i == j and j+1 < len(rows) and 0 < delta(b["sourceClock"], rows[j][9]) < delta(rows[j+1][9], rows[j][9]):
                j += 1
            chain = rows[i:j+1]
            receipts = [arrivals[actor, r[8], r[9]][7] for r in chain]
            intervals = [(delta(y[9], x[9]), y[7]-x[7], ry-rx)
                         for x,y,rx,ry in zip(chain,chain[1:],receipts,receipts[1:])]
            gaps = [x[8] for x, durations in zip(chain, intervals) if min(durations[:2]) > 50000]
            early = any(t < prev[0][2] and body is not None and 0 < delta(body,left[1]) <= delta(r[9],left[1])
                        for r,t in zip(chain[1:],receipts[1:]))
            wire = any(dr > 50000 and dr-dt > 20000 and rx0 <= prev[0][2] < rx1 <= now[0][2]
                       for (_,dt,dr),rx0,rx1 in zip(intervals,receipts,receipts[1:]))
            reason = ("sender gap" if gaps else "guest hold" if a["heldJobs"] == 1 and early else
                      "wire or receive" if wire else "unknown")
            events.append(dict(life=int(pair["life"]),identity=key,frame=frame,kind=key[9],
                sourceAdvanceUs=step,elapsedUs=elapsed,submittedAdvanceUs=pair["observedAdvanceUs"] or None,
                priorHoldSelection=a.get("holdSelection"),sourceClocks=[a["sourceClock"],b["sourceClock"]],bodyTargets=[body,current_body],
                drawn=[left,right],previousDrawUs=prev[0][2],guestDrawUs=now[0][2],previousHeldJobs=a["heldJobs"],
                packets=[[r[8],r[9],r[7],rx,r[10]] for r,rx in zip(chain,receipts)],
                classification=reason,senderGapStartingSequences=gaps))
    # Independently inventory every departure over the brief's 33 ms target.
    gaps = []
    for key, rows in sends.items():
        running = sorted(targets[key])
        t = times[key]
        for a,b in zip(rows,rows[1:]):
            send_interval=b[7]-a[7]
            if send_interval <= 33000:
                continue
            lo = a[7]+delta(a[9],a[7])
            hi = lo+delta(b[9],a[9])
            witness = running[bisect_right(running,lo):bisect_left(running,hi)]
            samples = polls[key][bisect_right(t,a[7]):bisect_right(t,b[7])]
            blocked = sorted({r[14] for r in samples if r[14]})
            gaps.append(dict(identity=key,start=a[8],end=b[8],sendGapUs=send_interval,
                captureGapUs=hi-lo,runningTargetCount=len(witness),gates=blocked,
                polls=[dict(us=r[7],binding=r[11],generation=r[12],consumed=r[13],
                            gate=r[14],jobs=r[15],decision=r[16],slot=r[17] if len(r)>17 else None,
                            previousBank=r[18] if len(r)>18 else None) for r in samples],
                retirements=[r[7:] for r in retirements[key] if a[7]<r[7]<=b[7]]))
    def rank(items):
        return dict(Counter("+".join(str(x) for x in row["gates"]) or "no blocked poll" for row in items))
    relevant = {(tuple(e["identity"][:6]),s) for e in events for s in e["senderGapStartingSequences"]}
    linked = [g for g in gaps if (tuple(g["identity"]),g["start"]) in relevant]
    by_gap = {(tuple(g["identity"]),g["start"]):g for g in linked}
    for event in events:
        for seq in event["senderGapStartingSequences"]:
            key = tuple(event["identity"])
            gap = by_gap[key[:6],seq]
            a,b = next((x,y) for x,y in zip(event["packets"],event["packets"][1:]) if x[0]==seq)
            gap["visibleHostDraws"] = sum(a[2] <= tick <= b[2] for tick in host_draws[key[:7]])
    tx = [r for rows in sends.values() for r in rows]
    period = (max(r[7] for r in tx)-min(r[7] for r in tx))/1e6
    summary = dict(guestJournalSHA256=file_sha256(guest),hostJournalSHA256=file_sha256(host),
        commandCount=len(tx),failedSends=failed,traceDrops=drops,bytes=sum(r[10] for r in tx),seconds=period,
        bytesPerSecond=sum(r[10] for r in tx)/period,sourceComparable=comparable,
        sourceClasses=dict(Counter(e["classification"] for e in events)),
        submitted=baseline["phase"],runningPairs=baseline["counts"]["runningPairs"],
        gapsOver33ms=len(gaps),allGateRank=rank(gaps),runningGateRank=rank(g for g in gaps if g["runningTargetCount"]),
        eventGateRank=rank(linked),eventGapUs=quantiles([g["sendGapUs"] for g in linked]))
    write_json(out/"source-advances.json",events)
    write_json(out/"departure-gaps.json",gaps)
    write_json(out/"summary.json",summary)
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("host","guest","fixture","output"):
        parser.add_argument(arg,type=Path)
    args = parser.parse_args()
    print(json.dumps(audit(args.host,args.guest,args.fixture,args.output),indent=2))
