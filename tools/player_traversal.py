"""Compare independently completed player rig heights in a closed two-PC session."""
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

from enemy_motion import SharedClock

LIMIT = .15
MAX_FRAME_US = 100_000


class Clocks:
    """Use the authenticated send/receive/echo exchanges of this pair and encounter."""
    def __init__(self, rooms):
        self.rooms = defaultdict(list)
        for (run, _encounter), exchanges in rooms.items():
            clock = SharedClock(exchanges)
            self.rooms[run].append((clock, [a[1] for a in clock.anchors]))

    def covers(self, run, begin, end, host_to_guest):
        cuts = {begin,end}
        for clock, host_times in self.rooms[run]:
            times = host_times if host_to_guest else clock.times
            cuts.update(times[bisect_right(times,begin):bisect_left(times,end)])
        ordered = sorted(cuts)
        probes = ordered+[(a+b)/2 for a,b in zip(ordered,ordered[1:])]
        return all(self.convert(run,t,host_to_guest) is not None for t in probes)

    def convert(self, run, us, host_to_guest):
        candidates = []
        for clock, host_times in self.rooms[run]:
            times = host_times if host_to_guest else clock.times
            if len(times) < 2 or not times[0] <= us <= times[-1]:
                continue
            i = min(bisect_right(times, us), len(times)-1)
            a, b = clock.anchors[i-1:i+1]
            if b[1] <= a[1]:
                continue
            fraction = (us-times[i-1])/(times[i]-times[i-1])
            guest_us = a[0]+fraction*(b[0]-a[0]) if host_to_guest else us
            # The shared implementation rejects resets, clock jumps, missing echoes,
            # excessive latency and wide brackets. Validate this exact interval.
            if not clock.host_time((a[0]+b[0])/2, a[3]):
                continue
            error = a[2]+fraction*(b[2]-a[2])
            if host_to_guest:
                candidates.append((guest_us, error*(b[0]-a[0])/(b[1]-a[1])))
            else:
                candidates.append((a[1]+fraction*(b[1]-a[1]), error))
        return candidates[0] if len(candidates) == 1 else None


@dataclass
class Draw:
    frame: int
    us: int
    span: int
    rig: float | None
    row: list


class Track:
    def __init__(self, rows, lost_times):
        self.lost_times = lost_times
        self.draws = []
        for index, r in enumerate(rows):
            _, first, last, begin, end, *_ = r
            if not (0 < first <= last and 0 < begin <= end and (last == first) == (end == begin)):
                raise ValueError("invalid traversal span")
            for v in r[10:14]:
                if v is not None and not math.isfinite(v):
                    raise ValueError("invalid measured height")
            self.draws.append(Draw(first, begin, index, r[13], r))
            if last != first:
                self.draws.append(Draw(last, end, index, r[13], r))
        self.times = [d.us for d in self.draws]
        self.breaks = [0]
        for a, b in zip(self.draws, self.draws[1:]):
            if b.frame <= a.frame or b.us <= a.us:
                raise ValueError("out-of-order traversal draws")
            continuous = (a.span == b.span or
                          (b.frame == a.frame+1 and b.us-a.us <= MAX_FRAME_US))
            self.breaks.append(self.breaks[-1]+int(not continuous or a.rig is None or b.rig is None))

    def covers(self, lo, hi):
        a, b = bisect_right(self.times, lo)-1, bisect_left(self.times, hi)
        if not (0 <= a <= b < len(self.times) and self.draws[a].rig is not None
                and self.draws[b].rig is not None and self.breaks[a] == self.breaks[b]):
            return False
        if self.lost_times is None:
            return False
        # A callback can race the frame boundary. Exclude one supported frame period either side.
        return (bisect_left(self.lost_times,lo-MAX_FRAME_US) ==
                bisect_right(self.lost_times,hi+MAX_FRAME_US))

    def at(self, us):
        if not self.covers(us, us):
            return None
        i = bisect_left(self.times, us)
        b = self.draws[i]
        if b.us == us:
            return b.rig
        a = self.draws[i-1]
        return a.rig+(b.rig-a.rig)*(us-a.us)/(b.us-a.us)

    def observed_row(self, us):
        i = bisect_right(self.times, us)-1
        if i >= 0 and self.draws[i].row[3] <= us <= self.draws[i].row[4]:
            return self.draws[i].row
        return None

    def bounds(self, us, uncertainty):
        lo, hi = us-uncertainty, us+uncertainty
        if not self.covers(lo, hi):
            return None
        vals = [self.at(lo), self.at(hi)]
        vals.extend(d.rig for d in self.draws[bisect_right(self.times,lo):bisect_left(self.times,hi)])
        return min(vals), max(vals)


def tracks(doc):
    rows = defaultdict(list)
    for row in doc["spans"]:
        if len(row) not in (18,21) or not 0 <= row[0] < len(doc["subjects"]):
            raise ValueError("invalid traversal subject or row")
        rows[row[0]].append(row)
    lost = sorted(doc.get("missedCallbackTimesUs", []))
    if len(lost) != doc["missedCallbacks"] or any(f <= 0 for f in lost):
        lost = None
    return {i: Track(v,lost) for i, v in rows.items()}


def episode_score(ep, owner, other, run, host, clocks):
    start, end = ep["firstUs"], ep["lastUs"]
    result = dict(action=ep["action"], ownerFirstUs=start, ownerLastUs=end, ownerFrames=ep["frames"],
                  nativeEntries=ep["nativeEntries"], outcome="unmeasured", compared=0,
                  unavailable=0, definitelyOver=0, uncertainAtLimit=0, peakGapM=None,
                  observerGateDraws={}, blockedHigherOwnerDraws=0, worst=None)
    if not owner or end <= start:
        result["reason"] = "physical draw interval unavailable"
        return result
    first, last = (clocks.convert(run, t, host) for t in (start, end))
    if not first or not last or last[0] <= first[0] or not clocks.covers(run,start,end,host):
        result["reason"] = "no continuous paired clock at traversal endpoints"
        return result
    # A relocated actor may have several leases. Never stitch across a new binding.
    candidates = [track for track in other if track.times and
                  track.times[0] <= last[0] and track.times[-1] >= first[0]]
    if len(candidates) != 1:
        result["reason"] = "missing or ambiguous observer binding"
        return result
    copy = candidates[0]
    complete = (ep.get("closed") is True and owner.covers(start, end) and
                copy.covers(first[0]-first[1], last[0]+last[1]))
    gates = Counter()

    def measure(t, own_side, record=None):
        source, reference = (owner, copy) if own_side else (copy, owner)
        direct = source.at(t)
        timing = clocks.convert(run, t, host if own_side else not host)
        bounds = reference.bounds(*timing) if timing else None
        if direct is None or bounds is None:
            result["unavailable"] += 1
            return
        nominal = reference.at(timing[0])
        own_y, copy_y = (direct, nominal) if own_side else (nominal, direct)
        gap = abs(own_y-copy_y)
        low, high = bounds
        least = max(low-direct, direct-high, 0.)
        greatest = max(abs(direct-low), abs(direct-high))
        result["compared"] += 1
        if result["peakGapM"] is None or gap > result["peakGapM"]:
            copy_row = record if record is not None else copy.observed_row(timing[0])
            decision = dict(gate=copy_row[7], fresh=bool(copy_row[8]), placed=bool(copy_row[9]),
                            receivedY=copy_row[10], submittedY=copy_row[11], bodyY=copy_row[12],
                            admitted=bool(copy_row[14]), collisionBeforeY=copy_row[15],
                            collisionRequestedY=copy_row[16], collisionAfterY=copy_row[17]) if copy_row else None
            result.update(peakGapM=gap, worst=dict(ownerRigY=own_y, copyRigY=copy_y, observerDecision=decision,
                          ownerUs=t if own_side else timing[0], copyUs=timing[0] if own_side else t,
                          clockUncertaintyUs=timing[1], minimumGapM=least, maximumGapM=greatest))
        if least > LIMIT+1e-9:
            result["definitelyOver"] += 1
        elif greatest > LIMIT+1e-9:
            result["uncertainAtLimit"] += 1
        if record is not None and record[7] in {"non-dodge hold","held","paired controller","unverified controller","attached parent"}:
            if record[8] and not record[14] and low-direct > LIMIT+1e-9:
                result["blockedHigherOwnerDraws"] += 1

    # Extrema of the observed piecewise-linear heights occur at either seat's
    # vertices. A constant observer span must not hide a brief owner excursion.
    owner_times = {start, end}
    owner_times.update(owner.times[bisect_left(owner.times,start):bisect_right(owner.times,end)])
    for t in sorted(owner_times):
        measure(t, True)
    for d in copy.draws[bisect_left(copy.times,first[0]):bisect_right(copy.times,last[0])]:
        measure(d.us, False, d.row)
    for r in (d.row for d in copy.draws if d.us == d.row[3]):
        if r[3] >= first[0] and r[4] <= last[0]:
            gates[r[7]] += r[2]-r[1]+1
    result["observerGateDraws"] = dict(gates)
    if result["definitelyOver"]:
        result["outcome"] = "fail"
    elif complete and result["compared"] and not result["unavailable"] and not result["uncertainAtLimit"]:
        result["outcome"] = "pass"
    else:
        result["reason"] = "incomplete draw coverage, open event, or clock uncertainty at limit"
    return result


def compare(documents, clocks):
    height = {role: data.get("playerTraversal") for role, data in documents.items()}
    if not all(height.values()):
        return dict(outcome="unmeasured", vaultOutcome="unmeasured", reason="paired traversal journals unavailable", episodes=[])
    pair = tuple(height["host"][k] for k in ("hostBoot","guestBoot"))
    if (not all(int(v) for v in pair) or pair[0] == pair[1] or
        any(d.get("schema") != 1 or (d["hostBoot"],d["guestBoot"]) != pair for d in height.values())):
        raise ValueError("traversal journals belong to different sessions or schemas")
    banks = {role: tracks(d) for role, d in height.items()}
    events = []
    for role, other in (("host","guest"),("guest","host")):
        for ep in height[role]["episodes"]:
            i = ep["subject"]
            subject = height[role]["subjects"][i]
            if not subject[7]:
                raise ValueError("traversal was attributed to an observer")
            peers = [banks[other][j] for j,s in enumerate(height[other]["subjects"])
                     if s[:5] == subject[:5] and not s[7] and j in banks[other]]
            row = episode_score(ep, banks[role].get(i), peers, subject[3], role == "host", clocks)
            events.append(dict(owner=role, subject=subject, **row))
    losses = {role:{k:d[k] for k in ("lost","missedNativeEntries","missedCallbacks")} for role,d in height.items()}
    outcomes = {r["outcome"] for r in events}
    all_seen = not any(v["lost"] or v["missedNativeEntries"] for v in losses.values())
    outcome = "fail" if "fail" in outcomes else ("pass" if all_seen and outcomes == {"pass"} else "unmeasured")
    vaults = [r for r in events if r["action"] == "stock vault" and r["nativeEntries"]]
    pending = sum(r["nativeEntries"] for r in events if r["action"] == "unclassified stock traversal")
    vaults_scored = {r["outcome"] for r in vaults}
    vault_outcome = ("fail" if "fail" in vaults_scored else "pass" if
                     all_seen and not pending and vaults_scored == {"pass"} else "unmeasured")
    return dict(outcome=outcome, vaultOutcome=vault_outcome, vaultEntries=len(vaults),
                unclassifiedEntries=pending, limitM=LIMIT, losses=losses, episodes=events)


class IncompleteJournal(ValueError):
    """The collection lacks enough consecutive committed batches to score this encounter."""


def read_traversal(data, pid, birth, summary):
    if not data or not data.endswith(b"\n"):
        raise IncompleteJournal("traversal journal ends before the last complete batch")
    pair = tuple(summary[k] for k in ("hostBoot","guestBoot"))
    subjects, episodes, banks, frames = [], [], defaultdict(list), [0,0]
    last = None
    for number, line in enumerate(data.splitlines(), 1):
        block = json.loads(line)
        if block.get("v") != 1 or block.get("batch") != number:
            raise IncompleteJournal("discontinuous traversal journal")
        if (block.get("processId"),str(block.get("birth"))) != (pid,str(birth)):
            raise ValueError("traversal journal process identity differs from movement snapshot")
        part = block["journal"]
        if tuple(part[k] for k in ("hostBoot","guestBoot")) != pair:
            continue
        if part["schema"] != 1 or part["subjects"][:len(subjects)] != subjects:
            raise IncompleteJournal("traversal subject history was replaced")
        subjects = part["subjects"]
        first = part["firstEpisode"]
        if not 0 <= first <= len(episodes) or first+len(part["episodes"]) != part["episodeCount"]:
            raise IncompleteJournal("missing traversal entries")
        episodes[first:] = part["episodes"]
        for row in part["spans"]:
            if len(row) not in (18,21) or not 0 <= row[0] < len(subjects) or row[2] < row[1]:
                raise ValueError("invalid traversal draw batch")
            seat = 0 if subjects[row[0]][7] else 1
            frames[seat] += row[2]-row[1]+1
            row=row[:18]  # Score the historical draw fields independently of supplementary policy counters.
            bank = banks[row[0]]
            # A writer wake can split a constant span. Restore its original endpoints
            # so scoring is independent of the disk flush cadence.
            prior = bank[-1] if bank else None
            if (prior and prior[2]+1==row[1] and 0<row[3]-prior[4]<=MAX_FRAME_US and prior[7:]==row[7:]):
                prior[2],prior[4],prior[6]=row[2],row[4],row[6]
            else:
                bank.append(row)
        if not part["lost"] and frames != part["frameCounts"]:
            raise IncompleteJournal("missing traversal draws within a batch")
        last=part
    if (not last or any(have<need for have,need in zip(last["frameCounts"],summary["frameCounts"]))
            or last["episodeCount"] < summary["episodeCount"] or last["revision"] < summary["revision"]
            or last["droppedRecords"] < summary["droppedRecords"]):
        raise IncompleteJournal("traversal journal stops before the movement snapshot")
    return dict(last,subjects=subjects,episodes=episodes,spans=[row for bank in banks.values() for row in bank])


def score(session):
    documents, rooms = {}, defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    manifest_file = session/"manifest.json"
    manifest = json.loads(manifest_file.read_bytes()) if manifest_file.exists() else {}

    def checked(seat, path):
        data = path.read_bytes()
        if manifest:
            files = manifest["machines"][seat]["files"]
            expected = next((f["sha256"] for f in files if f["path"] == path.name), None)
            if expected != hashlib.sha256(data).hexdigest():
                raise ValueError(f"{seat} {path.name} conflicts with the collection receipt")
        return data

    for seat in ("PC1","LAN"):
        folder = session/seat
        doc = json.loads(checked(seat,recording_names.recorded(folder/"NoReturnCoop.movement.json")))
        role = doc["role"]
        if role not in ("host","guest") or role in documents:
            raise ValueError("two opposite seats are required")
        documents[role] = doc
        height = doc.get("playerTraversal")
        if not height:
            continue
        if height.get("journalVersion") == 1:
            path=recording_names.recorded(folder/f"NoReturnCoop.player-traversal.{doc['processId']}.{doc['processCreationFiletime']}.jsonl")
            try:
                height=read_traversal(checked(seat,path),doc['processId'],doc['processCreationFiletime'],height)
            except (FileNotFoundError,IncompleteJournal) as problem:
                return dict(outcome="unmeasured",vaultOutcome="unmeasured",reason=f"{seat} {problem}",episodes=[])
            doc['playerTraversal']=height
        pair = [int(height[k]) for k in ("hostBoot","guestBoot")]
        trace = doc["playerMovementTrace"]
        if (trace.get("role") != role or [int(trace[k]) for k in ("hostBoot","guestBoot")] != pair):
            raise ValueError("height and movement journal identities differ")
        path = recording_names.recorded(folder/f"NoReturnCoop.enemy-motion.{doc['processId']}.{doc['processCreationFiletime']}.jsonl")
        if not path.exists():
            continue
        for i,line in enumerate(checked(seat,path).splitlines(),1):
            batch = json.loads(line)
            if batch["v"] != 1 or batch["batch"] != i:
                raise ValueError("discontinuous clock journal")
            for hb,gb,run,enc,sent,at,received,period in batch["clocks"]:
                if [hb,gb] == pair and bool(received) == (role == "host") and min(run,enc,sent,at)>0:
                    rooms[run,enc][sent][bool(received)].append((at,period))
    return compare(documents, Clocks(rooms))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    output = json.dumps(score(args.session), indent=2, allow_nan=False)+"\n"
    if args.output:
        args.output.write_text(output,encoding="utf-8")
    else:
        print(output,end="")
