"""Reconcile the guest's human melee starts with host decisions in one archived room."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

from human_melee_actions import digest, save
from read_human_melee_trace import Evidence, summarize
import melee_trace


def identity(row):
    return tuple(int(row[k]) for k in ("hostBoot", "guestBoot", "run", "encounter",
                                       "spawner", "occurrence", "hostId", "guestId"))


def clips(events):
    returns = [r for r in events if r["event"] == "return"]
    if len(returns) != 1 or not returns[0]["allocation"] or not returns[0]["generation"]:
        return [[], []]
    action = returns[0]
    return [sorted({e["clip"] for e in events if e["event"] == "clip" and e["clip"]
                    and e["actor"] == role[0] and e["allocation"] == action["allocation"]
                    and e["generation"] == action["generation"]}) for role in action["roles"]]


def read_room(archive):
    manifest = json.loads((archive / "manifest.json").read_bytes())["machines"]
    inputs = {}
    evidence = Evidence()
    statuses = {}
    tracks = defaultdict(dict)
    binary = {}
    for seat in ("PC1", "LAN"):
        def checked(path):
            sha = digest(path)
            if not any(r["path"] == path.name and r["sha256"] == sha for r in manifest[seat]["files"]):
                raise ValueError(f"archive hash differs for {path}")
            inputs[f"{seat}/{path.name}"] = sha
            return path
        folder = archive / seat
        status = json.loads(checked(recording_names.recorded(folder / "NoReturnCoop.status.json")).read_bytes())
        statuses[seat] = status
        pid, birth = status["processId"], status["processCreationFiletime"]
        trace = melee_trace.Trace(checked(recording_names.recorded(folder / f"NoReturnCoop.trace.{pid}.{birth}.bin")), seat)
        # The protected binary ring survives rollover of the detailed JSON ring.
        # Decode its reason IDs from literal witnesses in this launch.
        labels = dict(melee_trace.OUTCOME_LABELS)
        for decision in status["enemies"]["signedStageDecisions"]:
            for reason in [decision["branch"], decision["reason"], *[w["reason"] for w in decision.get("waited", [])]]:
                code = melee_trace.checksum(reason.encode())
                if labels.setdefault(code, reason) != reason:
                    raise ValueError("ambiguous recorded decision label")
        def reason_text(label):
            if label.startswith("unmapped outcome 0x"):
                return labels.get(int(label.rsplit(" ", 1)[1], 16), label)
            return label

        for row in melee_trace.read_cases(trace):
            if row["channel"] != 1 or row["owner"] != (seat == "PC1") or row["ended"]:
                continue
            key = ((*row["room"], row["spawn"], row["occ"], row["host"], row["guest"]),
                   row["episode"], row["wire"], row["phase"], row["move"])
            if row["pair"]:
                tracks[key][seat] = (row["pair"].flags, *row["pair"].v[:4])
            if seat == "LAN":
                if key in binary:
                    raise ValueError("ambiguous host decision stream")
                changes = []
                for _, branch, reason, _ in row["outcomes"]:
                    decision = [reason_text(branch), reason_text(reason)]
                    if changes and changes[-1][:2] == decision:
                        changes[-1][2] += 1
                    else:
                        changes.append([*decision, 1])
                binary[key] = changes
        path = checked(recording_names.recorded(folder / f"NoReturnCoop.enemy-motion.{pid}.{birth}.jsonl"))
        with path.open("rb") as stream:
            for line in stream:
                evidence.batch(json.loads(line), (seat, pid, birth), seat == "LAN", {}, set())
    rooms = {tuple(s["enemies"]["waveSpawnOrder"][k] for k in ("hostBoot", "guestBoot", "run", "encounter"))
             for s in statuses.values()}
    if len(rooms) != 1 or [statuses[s]["role"] for s in ("PC1", "LAN")] != ["guest", "host"]:
        raise ValueError("expected the same encounter on PC1 guest and LAN host")
    room, = rooms
    return room, inputs, evidence, statuses["LAN"]["enemies"], tracks, binary


def replay(archive):
    room, inputs, evidence, enemy, tracks, binary = read_room(archive)
    owners, observers = [], defaultdict(list)
    owner_counts = Counter()
    for (seat, life), rows in evidence.events.items():
        if life[:4] != room:
            continue
        calls = defaultdict(list)
        for row in rows:
            if row["call"]:
                calls[row["call"]].append(row)
        for call, events in calls.items():
            action = summarize(seat, events)
            if action["actionClass"] != "P2 attacks human":
                continue
            keys = [tuple(k) for k in action["stageKeys"]]
            item = dict(call=call, life=life, move=action["move"], keys=keys, clips=clips(events),
                        route=action["route"], losses=sorted({r["cause"] for r in evidence.losses_for(
                            seat, 1, life, action["fromUs"], action["untilUs"], call, 2)}))
            if seat == "PC1" and action["physical"]:
                owners.append(item)
                owner_counts.update((life, key) for key in keys)
            if seat == "LAN" and not action["physical"] and len(keys) == 1:
                ret = next((e for e in events if e["event"] == "return"), {})
                item["victimReturn"] = ret.get("roles", [[], []])[1][5:10]
                observers[life, keys[0]].append(item)
    phases = {}
    histories = defaultdict(list)
    for action in enemy["wholePairedActions"]["actions"]:
        if action["channel"] == "player" and not action["owner"]:
            for p in action["phases"]:
                key = (identity(action), action["episode"], p["wireSerial"], p["phase"], int(p["move"]))
                sample = p.get("sample") or {}
                phases[key] = {k: p.get(k) for k in ("decision", "reason", "tick", "decisionTick")}
                phases[key]["bodyPositionsAtReceipt"] = [
                    (sample.get(role) or {}).get("bodyXYZQuat", None) for role in ("partner","infected")]
                phases[key]["sampleTick"] = sample.get("tick")
    for r in enemy["playerMeleeHistory"]:
        key = (identity(r), r["episode"], r["wireSerial"], r["phase"], int(r["move"]))
        histories[key].append((r["event"], r.get("reason")))
    decisions = defaultdict(list)
    for r in enemy["signedStageDecisions"]:
        key = tuple(int(r[k]) for k in ("hostBoot", "guestBoot", "run", "encounter","hostId","guestId",
                                         "episode","wireSerial","phase","move"))
        decisions[key].append(r)
    # The detailed decision ring omits spawn/occurrence. Require a full-life witness.
    # Later packets can describe the same physical allocation. Require both signed
    # generations as well as both role clips, not just a repeated move on this life.
    def signed_pair(life, key):
        channel, host, episode, wire, phase, move, _, _ = key
        logged = tracks.get((life, episode, wire, phase, move), {})
        pair = logged.get("PC1")
        if channel == 1 and not host and pair and pair == logged.get("LAN"):
            return (life, episode, move, pair)

    physical_calls = defaultdict(set)
    for owner in owners:
        for key in owner["keys"]:
            pair = signed_pair(owner["life"], key)
            if pair:
                physical_calls[pair].add(owner["call"])

    later_observers = defaultdict(list)
    for (life, key), candidates in observers.items():
        pair = signed_pair(life, key)
        if pair and len(candidates) == 1:
            later_observers[pair].append((key[3], candidates[0]))

    rows = []
    for a in sorted(owners, key=lambda r: r["call"]):
        matches = []
        stages = []
        for key in a.pop("keys"):
            life = a["life"]
            channel, host, episode, wire, phase, move, root, prev = key
            obs = observers[life, key]
            if len(obs) == 1 and owner_counts[life,key] == 1:
                exact = [i for i in (0,1) if set(a["clips"][i]) & set(obs[0]["clips"][i])]
                matches.append(dict(key=key, call=obs[0]["call"], roles=exact, clips=obs[0]["clips"],
                                    victimReturn=obs[0]["victimReturn"], losses=obs[0]["losses"]))
            full = (life, episode, wire, phase, move)
            joined = decisions[(*life[:4], *life[6:], episode, wire, phase, move)]
            witness = full in phases or full in histories
            detail = joined[0] if not host and channel == 1 and witness and len(joined) == 1 else {}
            later = []
            if channel == 1:
                for (other, ep, w, ph, name), last in sorted(phases.items()):
                    if other != life or episode != ep or w <= wire:
                        continue
                    if name != move:
                        break
                    later.append(dict(wire=w,phase=ph,decision=last.get("decision"),reason=last.get("reason")))
            sequence = binary.get(full, []) if channel == 1 and not host else []
            waits = [reason for branch, reason, _ in sequence if branch == "waited"]
            pair = signed_pair(life,key)
            later_matches = []
            if pair and physical_calls[pair] == {a["call"]}:
                for later_wire, observer in later_observers[pair]:
                    if later_wire <= wire:
                        continue
                    roles = [i for i in (0,1) if set(observer["clips"][i]) & set(a["clips"][i])]
                    if roles:
                        later_matches.append(dict(wire=later_wire, call=observer["call"], roles=roles))
            stages.append(dict(key=key, laterMatches=later_matches, binaryDecisions=sequence, signedRoles=tracks.get(full) if channel==1 else None, subsequentSameMove=later, observers=[o["call"] for o in obs], ownerMultiplicity=owner_counts[life,key],
                               phase=phases.get(full) if channel == 1 else None,
                               history=histories.get(full, []) if channel == 1 else [],
                               lastPredicate=detail.get("failedPredicate"),branch=detail.get("branch"), reason=detail.get("reason"),
                               waits=waits or [w["reason"] for w in detail.get("waited",[])],
                               placement=detail.get("partnerBodyPlacement"), sample=detail.get("finalStageSample"),
                               firstSample=detail.get("firstStageSample"), waitHistory=detail.get("waited", [])))
        a.update(matches=matches, stages=stages, both=all(a["clips"]),
                 exact=any(m["roles"] == [0,1] for m in matches))
        a["outcome"] = outcome(a)
        rows.append(a)
    return dict(room=room, inputs=inputs, calls=rows, counts=dict(Counter(a["outcome"] for a in rows if a["both"])),
                both=sum(a["both"] for a in rows),
                exact=sum(a["exact"] for a in rows))


ALIGN = "infected contact side or signed role alignment differs"


def outcome(call):
    if call["exact"]:
        return "both exact starts"
    if not call["both"]:
        return "owner did not witness both starts"
    stages = [s for s in call["stages"] if s["key"][0] == 1]
    if len(stages) != 1:
        return "signed stage ambiguous or missing"
    stage, = stages
    events = dict(stage["history"])
    waits = stage["waits"]
    if "copy-already-playing" in events:
        return "host confirmed already playing"
    if "debit finisher requires an infected target" in events.values():
        return "human finisher class refusal"
    if waits and waits[-1] == ALIGN:
        return "alignment"
    if waits and "bound contact reach" in waits[-1]:
        return "reach"
    if waits and "repeat" in waits[-1]:
        return "repeat"
    if waits and "exact signed native readback" in waits[-1]:
        return "native readback"
    if waits and "outside partner fight" in waits[-1]:
        return "outside performer"
    if "out of order" in events.values() or "unknown episode" in events.values():
        return "order or missing opening"
    reason = stage["reason"] or (stage["phase"] or {}).get("reason")
    if reason and "physical player" in reason:
        return "physical fight"
    if "native-refused" in events or stage["branch"] == "native-refused":
        return "native refusal"
    if (stage["phase"] or {}).get("decision") == "expired":
        return "deadline without retained blocker"
    return reason or "unresolved"


def archive_inputs(result, same_tick=False):
    # Replay the last detailed alignment observation against the separately retained
    # receipt geometry, or restrict the replay to matching recorded ticks at first wait.
    for a in result["calls"]:
        if not a["both"] or a["exact"] or a["outcome"] == "host confirmed already playing":
            continue
        candidates = [z for z in a["stages"] if z["key"][0] == 1 and ALIGN in z["waits"]]
        if len(candidates) != 1:
            continue
        s, = candidates
        signed = s["signedRoles"] or {}
        t = signed.get("LAN")
        q, c = s["sample"], s["placement"]
        phase = s["phase"] or {}
        if same_tick:
            waits = s["waitHistory"]
            c = (c or {}).get("firstMismatch")
            if (not waits or waits[0]["reason"] != ALIGN or waits[0]["firstTick"] != phase.get("sampleTick")
                    or not c or (c["relativeErrorMetres"] <= .30 and c["relativeErrorDegrees"] <= 45)):
                continue
            q = s["firstSample"]
        poses = phase.get("bodyPositionsAtReceipt", [])
        if (not t or t != signed.get("PC1") or t[0] != 0 or
                not all(t[i+1] in a["clips"][i] for i in (0,1)) or
                not q or not q["rolesVerified"] or not c or c.get("outcome", c.get("reason")) != "infected-side mismatch" or
                not c["ownerSourceUs"] or (not same_tick and not c["comparisonTickMs"]) or
                len(poses) != 2 or not all(poses)):
            continue
        yield [a["call"], a["move"], *t[1:], *[q[r]["move"] for r in ("partner","infected","physical")],
               c["ownerErrorMetres"], c["ownerErrorDegrees"], c["relativeErrorMetres"], c["relativeErrorDegrees"], *poses[0][:3], *poses[1][:3]]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fixture", type=Path)
    parser.add_argument("--same-tick-fixture", type=Path)
    args = parser.parse_args()
    result = replay(args.archive)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    save(args.output,result)
    for target, same_tick in ((args.fixture, False), (args.same_tick_fixture, True)):
        if target:
            target.write_text("".join(" ".join(map(str, row)) + "\n"
                                      for row in archive_inputs(result, same_tick)), encoding="ascii")
    print(f'{result["exact"]}/{result["both"]} exact pairs across {len(result["calls"])} owner calls')
