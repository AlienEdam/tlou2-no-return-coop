"""Census of signed stages, actual camera participants and named damage in a closed human run."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import melee_trace
from replication_scorecard import target


def digest(path):
    result = hashlib.sha256()
    with path.open("rb") as stream:
        for part in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(part)
    return result.hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def launches(folder, card):
    baseline = json.loads(card.read_bytes())["summary"]["humanReplication"]
    statuses = {}
    for seat in ("PC1", "LAN"):
        path = folder / seat / "NoReturnStandalone.status.json"
        status = json.loads(path.read_bytes())
        ident = [status["processId"], status["processCreationFiletime"]]
        if ident != baseline["processes"][seat]:
            raise ValueError(f"{seat} scorecard and status refer to different processes")
        statuses[seat] = status
    if {s["role"] for s in statuses.values()} != {"host", "guest"}:
        raise ValueError("expected one physical host and one physical guest")
    if len({s["build"] for s in statuses.values()}) != 1:
        raise ValueError("status builds disagree")
    return statuses, baseline


def episode_key(row, owner_seat):
    return (*target(row), row["channel"], owner_seat, row["episode"])


def native_stage(stage):
    pair = stage["pair"]
    return dict(wire=stage["wire"], phase=stage["phase"], move=stage["move"],
                previous=stage["previous"], root=stage["root"], ended=stage["ended"],
                role=stage["role"], pairFlags=pair.flags if pair else None,
                pairWords=list(pair.v) if pair else None, local=stage["local"],
                outcomes=stage["outcomes"], route=stage["route"], censor=stage["censor"])


def census(folder, statuses, baseline):
    lives = {tuple(r["target"]) for r in baseline["identity"]}
    records = defaultdict(dict)
    receipts = {}
    camera = {}
    damage = {}
    channels = {}
    trace_limits = {}
    for seat, status in statuses.items():
        other, = set(statuses) - {seat}
        enemy = status["enemies"]
        log = enemy["wholePairedActions"]
        path = folder / seat / "NoReturnStandalone.status.json"
        receipts[f"{seat}/{path.name}"] = digest(path)
        pid, born = status["processId"], status["processCreationFiletime"]
        binary = folder / seat / f"NoReturnStandalone.trace.{pid}.{born}.bin"
        trace = melee_trace.Trace(binary, seat)
        if (trace.pid, trace.birth) != (pid, born):
            raise ValueError("status and trace refer to different processes")
        receipts[f"{seat}/{binary.name}"] = trace.digest
        trace_limits[seat] = dict(loss=trace.loss, wholeOverflow=log["overflow"],
                                  damageOverflow=log["damageOverflow"])
        local_cases = defaultdict(list)
        for stage in melee_trace.read_cases(trace):
            key = (*stage["room"], stage["spawn"], stage["occ"], stage["host"], stage["guest"])
            if key in lives:
                identity = (*key, ("infected", "player")[stage["channel"]],
                            seat if stage["owner"] else other, stage["episode"])
                local_cases[identity].append(native_stage(stage))

        for row in log["actions"]:
            if target(row) not in lives:
                continue
            ident = episode_key(row, seat if row["owner"] else other)
            if seat in records[ident]:
                raise ValueError("duplicate episode on one seat")
            stages = []
            for phase in row["phases"]:
                wire = phase["wireSerial"]
                events = [h["event"] for h in (*enemy["playerMeleeHistory"], *enemy["playerDodgeHistory"])
                          if target(h) == ident[:8] and h["episode"] == row["episode"]
                          and h["wireSerial"] == wire and int(h["move"]) == phase["move"]
                          and h["event"].startswith("owner-") == row["owner"]]
                stages.append(dict(wire=wire, phase=phase["phase"], move=phase["move"],
                                   tick=phase["tick"], history=events,
                                   decision=phase.get("decision"), reason=phase.get("reason")))
            endpoints = {}
            for name in ("first", "contact", "release"):
                point = row.get(name) or {}
                sample = point.get("sample") or {}
                endpoints[name] = dict(tick=point.get("tick"), wire=point.get("wireSerial"),
                                       nativePairedRoles=sample.get("nativePairedRoles"),
                                       mappedEnemy=bool(sample.get("mappedBody")))
            records[ident][seat] = dict(stages=stages, endpoints=endpoints,
                                        nativeStarts=row["nativeStarts"], contactBasis=row["contactBasis"],
                                        binary=local_cases.pop(ident, []))
        for ident, cases in local_cases.items():
            records[ident][seat] = dict(binary=cases, statusMissing=True)

        hits = status["guestEnemyHits"]
        damage[seat] = {k: hits[k] for k in ("relayByTarget", "measuredHitHistory", "weaponMeleeHistory",
                                             "guestNativeHitHistory", "hostWoundHistory")}
        cam = status["remoteMeleeCamera"]["meleeCameraDecisions"]
        # The camera requester may be a copy. Read ordered attacker and defender IDs separately.
        camera[seat] = dict(total=cam["total"], perBucket=cam["perBucket"], events=[
            {k: r[k] for k in ("serial", "tick", "site", "decision", "localPlayer", "role",
                                "physicalActor", "physicalGeneration", "requester", "target",
                                "attacker", "defender")} for r in cam["events"]])
        victim = enemy["guestVictimRoots"]
        channels[seat] = dict(stock=enemy["stockMelee"], paired=status["pairedMelee"],
                              victim={k: victim[k] for k in ("hostOffers", "observedGuestStarts",
                                  "observedHostStarts", "hostNativeStarts", "guestNativeStarts",
                                  "ordinaryAttackHistory", "standingGrabHistory", "history")})
    episodes = [dict(target=list(k[:8]), channel=k[8], owner=k[9], episode=k[10], seats=v)
                for k, v in sorted(records.items())]
    return dict(episodes=episodes, camera=camera, damage=damage, channels=channels,
                limits=trace_limits, inputs=receipts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("archive", "score", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    opts = parser.parse_args()
    statuses, baseline = launches(opts.archive, opts.score)
    result = census(opts.archive, statuses, baseline)
    result["scoreSHA256"] = digest(opts.score)
    opts.out.parent.mkdir(parents=True, exist_ok=True)
    save(opts.out, result)
    print("Signed episodes by owner:", dict(Counter(e["owner"] for e in result["episodes"])))


if __name__ == "__main__":
    main()
