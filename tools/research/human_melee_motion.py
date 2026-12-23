"""Audit human controller spans and same-life root writers against an independent paired scorecard."""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
from contextlib import ExitStack
import hashlib
import json
from math import dist, isclose
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names
import tempfile

from human_melee_actions import digest, launches, save
import enemy_motion as motion
from enemy_motion_writers import WriterIntervals, same
import human_replication as human
from replication_scorecard import quantile, sid


BEHAVIORS = {int(sid(n)): state for n, state in (
    ("npc-patrol", "idle or patrol"), ("npc-search-move-to", "alert or search"),
    ("npc-search-move-to-post", "alert or search"), ("npc-shoot", "shooting"))}
SETTER = "UpdateRootLocator local pose"


def spool(folder, statuses, keys, scratch, trace=None):
    """Decode each original JSONL once. Keep one life in memory for subsequent clock joins."""
    clocks = motion.Capture()
    paths = {}
    hashes = {}
    manifest = folder / "manifest.json"
    machines = json.loads(manifest.read_bytes())["machines"] if manifest.exists() else {}
    with ExitStack() as opened:
        streams = {}
        for seat, status in statuses.items():
            pid, birth = status["processId"], status["processCreationFiletime"]
            source = (seat, pid, birth)
            host = status["role"] == "host"
            path = recording_names.recorded(folder / seat / f"NoReturnCoop.enemy-motion.{pid}.{birth}.jsonl")
            sha = hashlib.sha256()
            with path.open("rb") as stream:
                for batch_no, line in enumerate(stream, 1):
                    sha.update(line)
                    batch = json.loads(line)
                    if not line.endswith(b"\n") or batch["v"] != 1 or batch["batch"] != batch_no:
                        raise ValueError(f"incomplete or discontinuous motion journal: {path.name}")
                    batch["humanPresentation"] = [
                        {k: p[k] for k in ("draw", "bodyFrame", "bodyWriter", "matrixFrame", "visualWriter") if k in p}
                        for p in batch.get("humanPresentation", [])]
                    part = motion.Capture()
                    part.batch(batch, source, host)
                    for room, exchanges in part.clocks.items():
                        for sent, sides in exchanges.items():
                            clocks.clocks[room][sent][host].extend(sides[host])
                    writers = part.host_writers if host else part.writers
                    if trace is not None:
                        trace.batch(batch, source, host, writers, keys)
                    for key in (part.draws.keys() | writers.keys()) & keys:
                        tag = (seat, key)
                        if tag not in streams:
                            path_out = scratch / f"{seat}-{len(paths)}.jsonl"
                            paths[tag] = path_out
                            streams[tag] = opened.enter_context(path_out.open("w", encoding="ascii"))
                        draws = [[getattr(d, k) for k in motion.Draw.__slots__] for d in part.draws[key][host]]
                        print(json.dumps([draws, writers[key]], separators=(",", ":")), file=streams[tag])
            hashes[f"{seat}/{path.name}"] = sha.hexdigest()
            if machines:
                expected = [r["sha256"] for r in machines[seat]["files"] if r["path"] == path.name]
                if expected != [sha.hexdigest()]:
                    raise ValueError(f"motion journal does not match the collector: {path.name}")
    return paths, clocks, hashes


def read_life(path):
    draws, writers = [], []
    if path:
        with path.open(encoding="ascii") as stream:
            for line in stream:
                rows, calls = json.loads(line)
                for packed in rows:
                    d = motion.Draw(*packed)
                    d.segment, d.binding = tuple(d.segment), tuple(d.binding)
                    draws.append(d)
                for c in calls:
                    c["segment"], c["binding"] = tuple(c["segment"]), tuple(c["binding"])
                    writers.append(c)
    return human.Reference(motion.latest(draws)), writers


def action(draw):
    if not draw.alive or not draw.human_state:
        return 0
    tick, _, move, flags, _ = draw.human_state
    return move if tick and flags & 16 else 0


def adjacent(a, b):
    return (a and a.frame + 1 == b.frame and a.gen == b.gen and a.segment == b.segment
            and a.binding == b.binding and 0 < b.us - a.us <= motion.MAX_DRAW_US)


def bracket(reference, labels, timing):
    i = bisect_left(reference.times, timing[0])
    left = i if reference.times[i] == timing[0] else i - 1
    return [(labels[j], action(reference.rows[j])) for j in range(left, i + 1)]


def offset(a, b):
    return [x - y for x, y in zip(a, b)]


def sample(d, state, peer, gap):
    return dict(frame=d.frame, us=d.us, state=state, move=action(d), peer=peer, gapM=gap)


def new_span(d, prev):
    prior_tick = prev.human_state[0] if adjacent(prev, d) and prev.human_state else None
    return dict(move=action(d), generation=d.gen, segment=d.segment, firstFrame=d.frame, firstUs=d.us,
                priorSampleTick=prior_tick, firstSampleTick=d.human_state[0],
                observations=0, scoredMeleeDraws=0, peerActions=Counter(), writerMs=Counter(),
                pairedMs=0., over2Ms=0., strictMs=0., over2Intervals=[])


def add_period(span, lo, hi):
    ranges = span["over2Intervals"]
    if ranges and abs(ranges[-1][1] - lo) < .01:
        ranges[-1][1] = hi
    else:
        ranges.append([lo, hi])


def ordered_stores(prev, draw, calls):
    """Replay all measured stores in order, including repeated matrix writes on the same binding."""
    body, matrix = prev.body, prev.rig
    if not same(body, matrix) or same(prev.rig, draw.rig) or not same(draw.body, draw.rig):
        return False
    last = prev.us
    changed_body = changed_matrix = 0
    for c in sorted(calls, key=lambda c: c["beginUs"]):
        if (not last < c["beginUs"] <= c["endUs"] < draw.us or c["binding"] != draw.binding
                or not prev.frame <= c["firstFrame"] <= c["lastFrame"] <= draw.frame
                or not c["submittedInWorld"] or not same(c["submitted"], c["after"])):
            return False
        last = c["endUs"]
        if c["matrix"]:
            if not same(c["before"], matrix) or not same(c["otherAtEntry"], body) or not same(c["after"], body):
                return False
            changed_matrix += not same(matrix, c["after"])
            matrix = c["after"]
        else:
            if not same(c["before"], body) or not same(c["otherAtEntry"], matrix):
                return False
            if not same(body, c["after"]):
                if c["site"] != SETTER:
                    return False
                changed_body += 1
            body = c["after"]
    return changed_body == changed_matrix == 1 and same(body, draw.body) and same(matrix, draw.rig)


def protected_chain(previous, current, calls):
    """Attribute a changed drawn root to the measured stores on its full binding."""
    if (not calls or not all(c.get("protected") for c in calls) or
            previous.binding!=current.binding or same(previous.rig,current.rig) or not previous.body or not current.body):
        return None
    body, matrix, end = previous.body, previous.rig, previous.us
    changed=[]
    for c in sorted(calls,key=lambda r:r["beginUs"]):
        old,other=(matrix,body) if c["matrix"] else (body,matrix)
        if (not end<c["beginUs"]<=c["endUs"]<current.us or c["binding"]!=current.binding or
                c["generation"]!=current.gen or c["segment"]!=current.segment or
                not previous.frame<=c["firstFrame"]<=c["lastFrame"]<=current.frame or
                not same(c["before"],old) or not same(c["otherAtEntry"],other)):
            return None
        end=c["endUs"]
        if not same(old,c["after"]):
            if not c["submittedInWorld"] or not same(c["submitted"],c["after"]) or not c["callerRva"]:
                return None
            if c["origin"] not in ("native local","signed action","host stream"):
                return None
            changed.append(f"{c['origin']} / {c['site']} +0x{c['callerRva']:x}")
        if c["matrix"]:matrix=c["after"]
        else:body=c["after"]
    if not changed or not same(body,current.body) or not same(matrix,current.rig):return None
    return " -> ".join(changed)


def analyze_side(reference, peer_ref, labels, peer_labels, fit, writers, writer_steps=None):
    spans, totals = [], Counter()
    corpses, steps = {}, []
    both_dead_gaps = []
    previous_both_dead = False
    handles = {}
    prev = matched_before = span = None
    for d, state in zip(reference.rows, labels):
        if d.binding[1] and d.gen:
            life = handles.setdefault((d.binding[1], d.gen), [d.us, d.us])
            life[1] = d.us
        move = action(d)
        if move and (span is None or span["move"] != move or not adjacent(prev, d)):
            span = new_span(d, prev)
            spans.append(span)
        elif not move:
            span = None
        if span is not None:
            span.update(lastFrame=d.frame, lastUs=d.us, lastSampleTick=d.human_state[0])
            span["observations"] += 1
            span["scoredMeleeDraws"] += state == "melee" and reference.visible(d)
        timing = fit.host_time(d.us, d.segment) if fit and reference.visible(d) else None
        matched = peer_ref.at(*timing) if timing else None
        row = None
        both_dead = False
        if matched:
            peer = bracket(peer_ref, peer_labels, timing)
            gap = dist(d.rig, matched[0])
            row = sample(d, state, peer, gap)
            if d.alive and all(s != "death" for s, _ in peer):
                corpses["lastBothAlive"] = row
            both_dead = state == "death" and all(s == "death" for s, _ in peer)
            if both_dead:
                corpses.setdefault("firstBothDead", row)
                both_dead_gaps.append(gap)
            if span is not None:
                span.setdefault("firstPaired", row)
                span["lastPaired"] = row
                span["maxGapM"] = max(span.get("maxGapM", 0.), gap)
                for item in set(peer):
                    span["peerActions"][f"{item[0]} / {item[1]}"] += 1
        continuous = prev and reference.continuous(prev, d)
        if not d.alive and reference.visible(d) and "firstDead" not in corpses:
            before = bool(adjacent(prev, d) and prev.alive and reference.visible(prev))
            corpses["firstDead"] = dict(frame=d.frame, us=d.us, rig=d.rig, paired=row,
                                        priorLiveFrame=prev.frame if before else None,
                                        priorLiveRig=prev.rig if before else None,
                                        localStepM=dist(prev.rig, d.rig) if before else None)
        if continuous and not prev.alive and not d.alive and dist(prev.rig, d.rig) > 1:
            chain = writers.between(prev, d)
            writer=chain["result"]
            if writer_steps is not None:
                writer=protected_chain(prev,d,chain["calls"]) or " / ".join(filter(None,(writer,chain.get("bodySite"))))
            steps.append(dict(frame=d.frame, us=d.us, stepM=dist(prev.rig, d.rig), writer=writer))
        if matched and matched_before and continuous and matched_before[1:] == matched[1:]:
            dt = (d.us - prev.us) / 1000
            first, last = offset(prev.rig, matched_before[0]), offset(d.rig, matched[0])
            periods = motion.outside(first, last, 2)
            over = dt * sum(b - a for a, b in periods)
            over5 = dt * sum(b - a for a, b in motion.outside(first, last, 5))
            if previous_both_dead and both_dead:
                totals["bothDeathMs"] += dt
                totals["bothDeathOver2Ms"] += over
                totals["bothDeathOver5Ms"] += over5
            if state in ("melee", "death"):
                totals[state + "Ms"] += dt
                totals[state + "Over2Ms"] += over
                totals[state + "Over5Ms"] += over5
            if span is not None and state == "melee":
                span["pairedMs"] += dt
                span["over2Ms"] += over
                if over:
                    p = d.presentation or {}
                    body = p.get("bodyWriter") if p.get("bodyFrame") == d.frame else None
                    chain = writers.between(prev, d)
                    site = chain.get("bodySite")
                    reason = chain["result"] + (" / " + site if site else "")
                    if same(prev.rig, d.rig):
                        reason += " / unchanged drawn root"
                    protected = protected_chain(prev,d,chain["calls"]) if writer_steps is not None else None
                    if protected:reason=protected
                    span["writerMs"][reason] += over
                    strict = (body == "native local" and site == SETTER and not same(prev.rig, d.rig))
                    ordered = not strict and (bool(protected) or (body == "native local" and ordered_stores(prev, d, chain["calls"])))
                    if writer_steps is not None:
                        writer_steps.append(dict(frame=d.frame, previousFrame=prev.frame, previousUs=prev.us, us=d.us, move=move,
                            generation=d.gen, binding=d.binding, overMs=over, separationM=gap,
                            writer=reason, proved=bool(strict or ordered), ordered=bool(ordered)))
                    if strict:
                        span["strictMs"] += over
                        totals["strictMs"] += over
                    elif ordered:
                        totals["additionalOrderedMs"] += over
                        span["additionalOrderedMs"] = span.get("additionalOrderedMs", 0.) + over
                    if dist(prev.rig, matched_before[0]) <= 2 < dist(d.rig, matched[0]):
                        span.setdefault("entriesOver2", []).append(dict(
                            frame=d.frame, us=d.us, beforeM=dist(prev.rig, matched_before[0]),
                            afterM=dist(d.rig, matched[0]), gapHoldingGuestStillM=dist(prev.rig, matched[0]),
                            writer=reason, strict=strict))
                    totals["currentNativeMs"] += over if body == "native local" else 0
                    for a, b in periods:
                        add_period(span, prev.us + a * dt * 1000, prev.us + b * dt * 1000)
        prev, matched_before, previous_both_dead = d, matched, both_dead
    corpses["laterLocalStepsOver1m"] = steps
    return dict(spans=spans, totals=totals, corpses=corpses, bothDeadGaps=both_dead_gaps,
                handles=[[h, g, *t] for (h, g), t in handles.items()])


def measure(folder, statuses, baseline, scratch, trace=None):
    keys = {tuple(r["target"]) for r in baseline["identity"]}
    paths, clocks, hashes = spool(folder, statuses, keys, scratch, trace)
    lives = []
    guest, = [s for s in statuses if statuses[s]["role"] == "guest"]
    host, = set(statuses) - {guest}
    totals = Counter()
    both_dead_gaps = []
    for key in sorted(keys):
        references, indexes, labels = {}, {}, {}
        for seat in (guest, host):
            reference, calls = read_life(paths.get((seat, key)))
            if trace is not None:
                calls = trace.distinct_stores(calls)
            references[seat] = reference
            indexes[seat] = WriterIntervals(calls, {r.segment[:-1] for r in reference.rows})
            labels[seat] = [human.state(d, reference.rows[i-1] if i else None, reference, BEHAVIORS)
                            for i, d in enumerate(reference.rows)]
        clock = motion.SharedClock(clocks.clocks[key[:4]]) if all(key[6:]) else None
        seats = {}
        for seat, other, fit in ((guest, host, clock), (host, guest, human.inverse(clock) if clock else None)):
            steps = [] if trace is not None else None
            seats[seat] = analyze_side(references[seat], references[other], labels[seat], labels[other],
                                       fit, indexes[seat], steps)
            if trace is not None:
                trace.motion(seat, key, references[seat], references[other], fit, steps, seats[seat]["corpses"])
            gaps = seats[seat].pop("bothDeadGaps")
            if seat == guest:
                both_dead_gaps.extend(gaps)
        totals.update(seats[guest]["totals"])
        lives.append(dict(target=key, seats=seats))
    for state in ("melee", "death"):
        expected = baseline["rows"][state]
        for suffix, field in (("Ms", "pairedMs"), ("Over2Ms", "over2Ms"), ("Over5Ms", "over5Ms")):
            if not isclose(totals[state+suffix], expected[field], rel_tol=0., abs_tol=.005):
                raise ValueError(f"{state} {field} differs from independently scored rigs")
    return dict(lives=lives, guestTotals=totals, inputs=hashes, bothDead=dict(
        draws=len(both_dead_gaps), p50M=quantile(both_dead_gaps,.5), p90M=quantile(both_dead_gaps,.9)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("archive", "score", "scratch", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    opts = parser.parse_args()
    statuses, baseline = launches(opts.archive, opts.score)
    with tempfile.TemporaryDirectory(dir=opts.scratch) as scratch:
        result = measure(opts.archive, statuses, baseline, Path(scratch))
    result["scoreSHA256"] = digest(opts.score)
    opts.out.parent.mkdir(parents=True, exist_ok=True)
    save(opts.out, result)
    print(json.dumps(result["guestTotals"]))


if __name__ == "__main__":
    main()
