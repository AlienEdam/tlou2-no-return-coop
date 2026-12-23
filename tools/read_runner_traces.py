"""Compare saved r28 through r35, r37 through r42 Gas Station traces from private copies after play."""
import argparse
import csv
import json
import math
import re
import struct
from bisect import bisect_left
from collections import Counter, defaultdict
from functools import cache
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names

HEADER = struct.Struct("<5Q")
RECORD = struct.Struct("<4Q2I8f")
TYPES = {1: "room", 2: "runner", 3: "position", 4: "bodyPose", 5: "melee",
         6: "health", 7: "hostHitResult", 8: "renderSegments", 9: "clock", 10: "orientation", 11: "enemyTarget", 12: "contactReaction", 13: "nativeCommandList", 14: "meleeEligibility", 15: "pairSpacing", 16: "hostMeleeState", 17: "runnerHitPlayer", 19: "guestRunnerStun",
         20: "guestDodge", 21: "guestAttackStage", 22: "runnerMotion", 23: "victimDecision"}
WINDOWS_EPOCH = 116444736000000000


def read_capture(directory):
    receipt_path = directory / "capture.json"
    receipt = json.loads(receipt_path.read_bytes()) if receipt_path.is_file() else {}
    status_name = receipt.get("statusFile", recording_names.recorded(directory / "NoReturnCoop.status.json").name)
    if status_name not in recording_names.names("NoReturnCoop.status.json") + recording_names.names("NoReturnCoop.status.json.tmp"):
        raise ValueError("Unknown runner status snapshot")
    status = json.loads((directory / status_name).read_bytes())
    stats = status["runnerTrace"]
    stem = stats["trace"]
    if status["build"] not in {"standalone-r28", "standalone-r29", "standalone-r30", "standalone-r31", "standalone-r32", "standalone-r33", "standalone-r34", "standalone-r35", "standalone-r37", "standalone-r38", "standalone-r39", "standalone-r40", "standalone-r41", "standalone-r42"} or not stem or Path(stem).name != stem or receipt.get("trace", stem) != stem:
        raise ValueError(f"No supported practice trace recorded in {directory}")
    data = (directory / (stem + ".bin")).read_bytes()
    if len(data) < HEADER.size:
        raise ValueError("Missing practice recording header")
    magic, stride, frequency, reference, filetime = HEADER.unpack_from(data)
    if magic != 0x0033315254524E or not frequency or stride != RECORD.size:
        raise ValueError("Unsupported practice trace")
    length, tail = divmod(len(data) - HEADER.size, stride)
    events = []
    for qpc, a, b, c, kind, flags, *values in RECORD.iter_unpack(data[HEADER.size:HEADER.size + length * stride]):
        utc = (filetime - WINDOWS_EPOCH) / 10000 + (qpc - reference) * 1000 / frequency
        events.append((utc, kind, flags, a, b, c, values))
    # Producers timestamp before obtaining the short publication lock.
    events.sort(key=lambda event: event[0])
    calls = Counter()
    with (directory / (stem + "-functions.csv")).open(encoding="utf-8", newline="") as src:
        for row in csv.DictReader(src):
            calls[int(row["rva_hex"], 16)] += int(row["calls_since_previous_flush"])
    return status, stats, events, calls, tail


def symbols(paths):
    found = defaultdict(set)
    for path in paths:
        doc = json.loads(path.read_bytes())
        for group in doc.get("bindings", []):
            for binding in group.get("bindings", []):
                for candidate in binding.get("initializerCandidates", []):
                    if candidate.get("wrapperRva") and group.get("name"):
                        found[int(candidate["wrapperRva"], 16)].add(group["name"])
        for item in doc.get("objects", []):
            words = item.get("words", [])
            if len(words) >= 2 and "gameRva" in words[1] and item.get("name"):
                found[int(words[1]["gameRva"], 16)].add(item["name"])
    return found


@cache
def dodge_names():
    path = Path(__file__).resolve().parents[1] / "src/lib/method6/enemy/dodge_moves.hpp"
    if not path.is_file():
        return {}
    entries = re.findall(r"0x([a-fA-F0-9]+)ULL,?\s*// ([\w-]+)", path.read_text(encoding="utf-8"))
    return {int(sid, 16): name for sid, name in entries}


def sid_from_words(words):
    if len(words) != 4 or not all(math.isfinite(v) and 0 <= v <= 65535 and v == int(v) for v in words):
        return None
    return sum(int(word) << (16 * i) for i, word in enumerate(words))


STAGE_DECISIONS = {1: "confirmed", 2: "nativePrecursor", 3: "playerBusy", 4: "enemyBusy", 5: "outOfReach",
                   6: "processWait", 7: "submitted", 8: "stockRefused", 9: "invalidArguments", 10: "awaitingReadback",
                   11: "localGrabRequired", 12: "grabEvaded", 13: "grabEscaped"}


def timeline_row(event):
    utc, kind, flags, a, b, c, values = event
    row = {"utcEstimateMs": round(utc, 3), "event": TYPES.get(kind, str(kind)), "flags": flags,
           "a": hex(a), "b": hex(b), "c": hex(c), "values": [round(v, 5) if math.isfinite(v) else None for v in values]}
    if kind == 20 and flags in (0, 1, 2):
        attacker, defender = sid_from_words(values[:4]), sid_from_words(values[4:])
        if attacker is not None and defender is not None:
            name = dodge_names().get(c)
            animation = {0: "ended", 2: "counter"}.get(flags, "unclassified")
            if flags == 1 and name:
                if "contextual" in name:
                    animation = "contextual"
                elif re.match(r"player-(?:2h-)?(?:exhausted-)?dodge-(?:front|forward|back|left|right)-", name):
                    animation = "directionalStep"
            row["localDodge"] = {"runner": hex(a), "player": hex(b), "move": hex(c), "name": name,
                                 "animation": animation, "attacker": hex(attacker), "defender": hex(defender)}
    if kind == 21 and flags in STAGE_DECISIONS:
        player_move, npc_defender = sid_from_words(values[:4]), sid_from_words(values[4:])
        if player_move is not None and npc_defender is not None:
            row["attackStage"] = {"episode": hex(a), "signedMove": hex(b), "localEnemyMove": hex(c),
                                  "localPlayerMove": hex(player_move), "localEnemyDefender": hex(npc_defender),
                                  "decision": STAGE_DECISIONS[flags]}
    if kind == 23 and flags in (1, 3) and a and b:
        amount, verdict, age, delta, cause, ordinal = values[:6]
        if (all(math.isfinite(x) for x in values[:6]) and 0 < amount <= 1000 and
                all(x == int(x) for x in (verdict, age, delta, cause, ordinal)) and 0 <= ordinal <= 65535 and
                0 <= age <= 2000 and abs(delta) <= 1000 and (flags & 2 or delta == 0) and
                (verdict, cause) in ((1, 1), (2, 1), (3, 2), (4, 0))):
            row["victimDecision"] = {"hostEnemy": hex(a), "hitSerial": b, "episode": hex(c) if c else None,
                                     "verdict": {1: "applyHit", 2: "dodged", 3: "localGrabOwnsDamage", 4: "otherContact"}[verdict],
                                     "cause": ("other", "ordinary", "grab")[int(cause)], "amount": amount,
                                     "ordinal": int(ordinal), "contactAgeMs": int(age),
                                     "fromDodgeStartMs": int(delta) if flags & 2 else None}
    if kind == 11:
        evidence = int(values[6])
        row["targeting"] = {
            "actualTarget": {0: "none", 1: "P1", 2: "P2", 3: "other"}.get(flags, "unknown"),
            "distanceP1": round(values[0], 3), "distanceP2": round(values[1], 3),
            "seesP1": bool(int(values[2]) & 1), "seesP2": bool(int(values[2]) & 2),
            "sharedAwarenessMask": int(values[5]), "frontReachable": bool(evidence & 16),
            "ray": "blocked" if evidence & 8 else "clear" if evidence & 4 else "unconfirmed",
            "closeDecision": {0: "ordinary", 1: "prefer P2", 2: "release"}.get(int(values[7]), "unknown")}
    if kind == 16:
        parts = values[:6]
        if all(math.isfinite(x) and 0 <= x <= 65535 and int(x) == x for x in parts):
            row["nativeMelee"] = {
                "subject":{1:"host runner",2:"host partner"}.get(flags & 3, "unknown"),
                "subjectId":hex(a), "generation":int(parts[4]) | int(parts[5]) << 16,
                "readable":bool(flags & 4), "runnerInCombat":bool(flags & 16) if flags & 8 else None,
                "currentMove":hex(b), "attacker":hex(c),
                "defender":hex(sum(int(parts[i]) << (16*i) for i in range(4)))}
    if kind == 14:
        row["eligibility"] = {"stockOffGuard": bool(flags & 1), "vetoed": bool(flags & 2), "signedFresh": bool(flags & 4),
                              "hostEngaged": bool(flags & 8), "protectedAction": bool(flags & 16), "readable": bool(flags & 32),
                              "hp": values[0], "maxHp": values[1], "sampleAgeMs": values[2], "signedRemainingMs": values[3],
                              "result": {0: "stock false", 1: "unconfirmed", 2: "unaware", 3: "occupied", 4: "veto"}.get(int(values[6]), "unknown")}
        if flags & (1 << 14):
            reasons = ("nativeFinisher", "registeredPair", "stockHitReaction", "incomingAction",
                       "ordinaryP2Contact", "victimDisplayOwned", "sameOrdinaryDisplay", "compatibleOrdinaryRoles")
            row["eligibility"]["occupancyReasons"] = [name for bit, name in enumerate(reasons, 6) if flags & (1 << bit)]
    if kind == 19:
        parts = values[3:7]
        if (flags & 3) in (1, 2) and all(math.isfinite(x) and 0 <= x <= 65535 and int(x) == x for x in parts):
            row["stun"] = {"getter": "npc-is-stunned?" if (flags & 3) == 1 else "npc-is-stunned-knee?",
                           "returned": bool(flags & 4), "runner": hex(a), "player": hex(b),
                           "runnerGeneration": int(parts[0]) | int(parts[1]) << 16,
                           "playerGeneration": int(parts[2]) | int(parts[3]) << 16,
                           "hp": values[0], "maxHp": values[1], "freshSignedAwareness": bool(flags & 8),
                           "hostEngaged": bool(flags & 16) if flags & 8 else None,
                           "cachedRunnerMove": hex(c) if flags & 64 else None,
                           "cachedMoveAgeMs": values[2] if flags & 64 else None,
                           "cachedFinisher": bool(flags & 32) if flags & 64 else None,
                           "cachedOrdinaryP2Contact": bool(flags & 128) if flags & 64 else None,
                           "sampleUnavailableBeforeThisReturn": bool(flags & 256)}
    return row


def side(receipt):
    status, stats, events, calls, tail = receipt
    kinds = Counter(TYPES.get(e[1], str(e[1])) for e in events)
    residual = stats["vmDispatches"] - stats["outsideGameImage"] - stats["unindexedDispatches"] - sum(calls.values())
    return {"role": status["role"], "encounterSequence": status["encounterSequence"], "recording": stats["trace"],
            "practice": status.get("runnerPractice", {}), "frameCost": status.get("frameCost"), "lobbySettings": status.get("lobbySettings"),
            "partnerAppearance": {k: status.get("join", {}).get(k) for k in ("localLook","peerLook","assetState","assetLoaded","assetTotal","assetDetail","boundPartnerAssets")},
            "playerMovement": status.get("playerMovement"), "nativePlayerSecondary": status.get("nativePlayerSecondary"),
            "nativeEnemyCommands": status.get("enemies", {}).get("nativeEnemyCommands"),
            "spawnAppearance": status.get("enemies", {}).get("spawnAppearance"),
            "stockMelee": status.get("enemies", {}).get("stockMelee"),
            "sharedAwareness": status.get("enemies", {}).get("sharedAwareness"),
            "remoteAudio": status.get("enemies", {}).get("remoteAudio"),
            "guestMeleeEligibility": status.get("guestOffGuard"),
            "hostEnemyEvaluation": status.get("hostEnemyEvaluation"),
            "hostCandidateSearch": status.get("hostCandidateSearch"),
            "hostCandidateClips": status.get("hostCandidateClips"),
            "hostEnemyMeleeEvents": status.get("hostEnemyMeleeEvents"),
            "hostDefenderPreparation": status.get("hostDefenderPreparation"),
            "remoteMeleeCamera": status.get("remoteMeleeCamera"),
            "guestDefenseRenderRoots": status.get("enemies", {}).get("guestDefenseRenderRoots"),
            "hostPartnerMeleeProbe": status.get("hostPartnerMeleeProbe"),
            "hostCandidateLeaves": status.get("hostCandidateLeaves"),
            "combatCoordinator": status.get("combatCoordinator"),
            "guestEnemyHits": status.get("guestEnemyHits"), "meleeContacts": status.get("meleeContacts"),
            "scriptContext": {k: v for k, v in status.get("enemies", {}).items() if k.startswith("scriptWork")},
            "rootsAtNativeDrawTime": status.get("enemies", {}).get("rootsAtNativeDrawTime"),
            "p2VictimRenderRoots": status.get("enemies", {}).get("pairedRenderRoots"),
            "p2VictimRenderRootsRestored": status.get("enemies", {}).get("pairedRenderRootsRestored"),
            "r97TimelineRootDraws": status.get("enemies", {}).get("r97TimelineRootDraws"),
            "initialHostRootPlacements": status.get("enemies", {}).get("initialHostRootPlacements"),
            "eventsOnDisk": len(events), "eventsByType": kinds, "trailingPartialBytes": tail,
            "vmCallsInCsv": sum(calls.values()), "uniqueVmFunctions": len(calls), "unaccountedVmCallsAtLastStatus": residual,
            "statusCounters": stats, "badOutput": bool(tail or stats["outputError"]),
            "snapshotDifferenceEvents": len(events) - stats["eventsSaved"]}


def nearest_source_samples(source_events, display_events):
    source = defaultdict(list)
    for e in source_events:
        source[e[3], e[4]].append(e)
    for rows in source.values():
        rows.sort(key=lambda e: e[5])
    stamps = {key: [e[5] for e in rows] for key, rows in source.items()}
    for e in display_events:
        key = (e[3], e[4])
        rows = source.get(key)
        if not rows:
            continue
        index = bisect_left(stamps[key], e[5])
        def separation(row):
            return abs((row[5] - e[5] + 2**31) % 2**32 - 2**31)
        nearest = min((rows[(index - 1) % len(rows)], rows[index % len(rows)]), key=separation)
        dt = separation(nearest)
        if dt <= 25000:
            yield e, nearest, dt


def victim_contact_report(host, guest, room, poses, decisions):
    # A signed serial identifies a host offer in this encounter. Local actor IDs differ.
    bindings = defaultdict(set)
    for pose in poses:
        bindings[int(pose["hostRunner"], 16), int(pose["spawner"], 16), None].add(int(pose["guestRunner"], 16))
    roster = host[0].get("enemies", {}).get("roster", {})
    if (roster.get("seq"), roster.get("epoch"), roster.get("peerEpoch")) == (room[2] >> 32, room[2] & 0xffffffff, room[2] & 0xffffffff):
        for actor in roster.get("list", []):
            if not actor.get("friendly") and actor.get("id") and actor.get("peerId") and actor.get("spawner"):
                bindings[int(actor["id"], 16), int(actor["spawner"], 16), actor["occurrence"]].add(int(actor["peerId"], 16))

    def indexed(events, role):
        found = defaultdict(list)
        for _, kind, flags, actor, spawn, serial, lanes in events:
            if kind == 17 and flags == role and actor and spawn and serial:
                amount, before, after, ordinal, grab, ranged = lanes[:6]
                if (all(map(math.isfinite, lanes[:6])) and 0 < amount <= 1000 and
                        0 <= ordinal <= 65535 and ordinal == int(ordinal) and grab in (0, 1) and ranged in (0, 1)):
                    found[serial].append((actor, spawn, int(ordinal), amount, grab, ranged, before, after))
        return found

    offers, debits = indexed(host[2], 1), indexed(guest[2], 2)
    by_serial = defaultdict(list)
    for decision in decisions:
        by_serial[decision["hitSerial"]].append(decision)
    verified, debited, protected_debits, ambiguous, missing = Counter(), [], [], [], []
    for serial, rows in by_serial.items():
        if len(rows) != 1 or len(offers[serial]) > 1 or len(debits[serial]) > 1:
            ambiguous.append(serial)
            continue
        d = rows[0]
        if not offers[serial]:
            missing.append(serial)
            continue
        actor, spawn, ordinal, amount, grab, ranged, _, _ = offers[serial][0]
        if (actor, ordinal, amount) != (int(d["hostEnemy"], 16), d["ordinal"], d["amount"]):
            missing.append(serial)
            continue
        verified[d["verdict"]] += 1
        if debits[serial]:
            peer, peer_spawn, peer_ord, peer_amount, peer_grab, peer_ranged, before, after = debits[serial][0]
            bound = bindings.get((actor, spawn, ordinal), set()) | bindings.get((actor, spawn, None), set())
            if (bound != {peer} or (peer_spawn, peer_ord, peer_amount, peer_grab, peer_ranged) !=
                    (spawn, ordinal, amount, grab, ranged) or not before > after >= 0):
                ambiguous.append(serial)
                continue
            debited.append({"serial": serial, "before": before, "after": after, "verdict": d["verdict"]})
            if d["verdict"] in ("dodged", "localGrabOwnsDamage"):
                protected_debits.append(serial)
    return {"signedDecisions": dict(verified), "matchedMirroredDebits": debited,
            "debitSerialsWithoutDecision": sorted(s for s, events in debits.items() if events and s not in by_serial),
            "offerSerialsWithoutDecision": sorted(s for s, events in offers.items() if events and s not in by_serial),
            "protectedWithMirroredDebit": protected_debits, "ambiguousSerials": ambiguous,
            "unmatchedDecisionSerials": missing}


def pair_spacing(sender, receiver, source_flag, display_flag, display_count_name):
    source = [e for e in sender if e[1] == 15 and e[2] == source_flag and all(map(math.isfinite,e[6][:7]))]
    displays = [e for e in receiver if e[1] == 15 and e[2] == display_flag and all(map(math.isfinite,e[6][:7]))]
    matched = []
    for e, nearest, dt in nearest_source_samples(source, displays):
        key = e[3:5]
        a, b = e[6], nearest[6]
        norm = math.hypot(*a[3:7]) * math.hypot(*b[3:7])
        if norm <= 1e-8:
            continue
        angle = 2 * math.degrees(math.acos(min(1.0, abs(sum(x*y for x,y in zip(a[3:7],b[3:7]))) / norm)))
        matched.append({"spawner": hex(key[0]), "episode": hex(key[1]), "sourceTimeUs": e[5], "sampleSeparationUs": dt,
                        "relativePositionError": round(math.dist(a[:3],b[:3]),5), "relativeRotationDegrees": round(angle,4)})
    return {"sourceSamples": len(source), display_count_name: len(displays), "matchedSamples": len(matched),
            "maxPositionError": max((m["relativePositionError"] for m in matched), default=None),
            "maxRotationDegrees": max((m["relativeRotationDegrees"] for m in matched), default=None),
            "largestOffsets": sorted(matched, key=lambda m: -m["relativePositionError"])[:10]}


def displacement(a, b):
    return tuple(y-x for x, y in zip(a, b))


def runner_motion(host_events, events):
    rows, previous, intervals = [], {}, []
    for e in events:
        utc, kind, flags, spawn, episode, source_us, v = e
        if kind in (1, 2, 9):
            previous.clear()
            continue
        if kind != 22 or flags not in (1, 2, 5, 6, 9, 10, 13, 14) or not spawn or not episode:
            continue
        key = (spawn, episode)
        if not all(map(math.isfinite, v)) or v[6] < 0 or not 0 <= v[7] <= 1.0001:
            previous.pop(key, None)
            continue
        rows.append(e)
        old = previous.get(key)
        previous[key] = e
        # One source may serve multiple game jobs. Count visible movement between adjacent
        # jobs even when the same host sample is being held. Exclude long gaps and clock reversal.
        if old is None or not 0 < utc - old[0] <= 100 or (source_us - old[5]) % 2**32 > 100000:
            continue
        physical = displacement(old[6][:3], v[:3])
        joint = displacement(old[6][3:6], v[3:6])
        intervals.append({"spawner": hex(spawn), "episode": hex(episode), "sourceUs": source_us,
                          "released": bool(flags & 2), "guestElapsedMs": round(utc - old[0], 3),
                          "actorTravelM": round(math.hypot(*physical), 5), "jointTravelM": round(math.hypot(*joint), 5),
                          "travelDifferenceM": round(math.dist(physical, joint), 5)})
    source = [e for e in host_events if e[1:3] == (22, 16) and e[3] and e[4] and all(map(math.isfinite, e[6]))]
    pairs, joint_steps, prior = [], [], {}
    for guest, host, dt in nearest_source_samples(source, rows):
        key = guest[3:5]
        g, h = guest[6], host[6]
        row = {"spawner":hex(key[0]), "episode":hex(key[1]), "hostSourceUs":host[5], "guestSourceUs":guest[5],
               "sourceSeparationUs":dt, "usedHostJoint":bool(guest[2] & 8), "handoff":bool(guest[2] & 2),
               "actorWorldErrorM":round(math.dist(g[:3], h[:3]),5), "jointWorldErrorM":round(math.dist(g[3:6], h[3:6]),5),
               "worldOffsetDifferenceM":round(math.dist(displacement(g[:3],g[3:6]),displacement(h[:3],h[3:6])),5)}
        pairs.append(row)
        old = prior.get(key)
        prior[key] = guest, host
        if old and 0 < guest[0]-old[0][0] <= 100 and 0 < (guest[5]-old[0][5]) % 2**32 <= 100000 and 0 < (host[5]-old[1][5]) % 2**32 <= 100000:
            gj = displacement(old[0][6][3:6], g[3:6])
            hj = displacement(old[1][6][3:6], h[3:6])
            joint_steps.append({**row, "hostJointTravelM":round(math.hypot(*hj),5), "guestJointTravelM":round(math.hypot(*gj),5),
                                "jointTravelDifferenceM": round(math.dist(gj,hj),5)})
    return {"samples": len(rows), "hostJointSamples":len(source), "hostJointAppliedSamples":sum(bool(e[2]&8) for e in rows),
            "matchedHostGuestJoints":len(pairs), "matchedJointTravelIntervals":len(joint_steps),
            "largestJointPositionDifferences":sorted(pairs, key=lambda r: -r["jointWorldErrorM"])[:10],
            "largestHostGuestJointTravelDifferences":sorted(joint_steps, key=lambda r: -r["jointTravelDifferenceM"])[:10],
            "signedStageSamples": sum(bool(e[2] & 1) for e in rows),
            "handoffSamples": sum(bool(e[2] & 2) for e in rows), "preRootDriveSamples": sum(bool(e[2] & 4) for e in rows),
            "maxActorToHostM": round(max((e[6][6] for e in rows)), 5) if rows else None,
            "maxFacingErrorDegrees": round(max(2 * math.degrees(math.acos(min(1, e[6][7]))) for e in rows), 3) if rows else None,
            "adjacentSamples": len(intervals),
            "largestTravelDifferences": sorted(intervals, key=lambda v: -v["travelDifferenceM"])[:10]}


def command_playback(sender, receiver, reverse):
    def collect(events, host, stages):
        result = defaultdict(set)
        for _, kind, flags, spawn, episode, digest, values in events:
            if (kind != 13 or (flags & 15) not in stages or bool(flags & 16) != host
                    or bool(episode) != reverse):
                continue
            sequence = int(values[0]) | int(values[1]) << 16
            capture_us = int(values[2]) | int(values[3]) << 16
            result[spawn, flags >> 8, episode, sequence, capture_us].add(digest)
        return result
    sent = collect(sender, not reverse, (1,))
    stored = collect(receiver, reverse, (2,))
    drawn = collect(receiver, reverse, (3, 4))
    verified, mismatches = [], []
    for frame in sorted(sent.keys() & drawn.keys()):
        spawn, ordinal, episode, sequence, capture_us = frame
        identity = {"spawner": hex(spawn), "ordinal": ordinal, "episode": hex(episode),
                    "sequence": sequence, "captureUs": capture_us}
        seen = sent[frame] | stored.get(frame, set()) | drawn[frame]
        if len(seen) != 1:
            mismatches.append({**identity, "observedFingerprints": sorted(map(hex, seen))})
        elif stored.get(frame):
            verified.append({**identity, "fingerprint": hex(next(iter(seen)))})
    return {"sourceFrames": len(sent), "storedFrames": len(stored), "drawnEndpoints": len(drawn),
            "matchingSourceStoreDraw": len(verified), "matchedFrames": verified, "conflictingFrames": mismatches}


def compare(host, guest, labels):
    if host[0]["build"] != guest[0]["build"]:
        raise ValueError("The two recordings used different Standalone builds")
    if host[0]["role"] != "host" or guest[0]["role"] != "guest":
        raise ValueError("Expected a host trace and its guest trace")
    def group(events):
        rooms = defaultdict(list)
        key = None
        for e in events:
            if e[1] == 9:
                key = e[3:6]
            if key is not None:
                rooms[key].append(e)
            if e[1] == 1 and not (e[2] & 1):
                key = None
        return rooms
    host_rooms, guest_rooms = group(host[2]), group(guest[2])
    same = [k for k in host_rooms if k in guest_rooms]
    if not same:
        raise ValueError("The two traces have no common authenticated practice encounter")
    key = same[-1]
    host_file, guest_file = host, guest
    host = (*host[:2], host_rooms[key], *host[3:])
    guest = (*guest[:2], guest_rooms[key], *guest[3:])
    def pair_poses(kind, guest_flags):
        source = {(e[4], e[5]): e for e in host[2] if e[1] == kind and e[2] == 1}
        displays = {}
        for e in guest[2]:
            if e[1] == kind and e[2] in guest_flags:
                displays.setdefault((e[4], e[5]), e)
        return [{"spawner": hex(spawner), "sequence": seq, "hostRunner": hex(source[spawner, seq][3]),
                 "guestRunner": hex(displays[spawner, seq][3]), "guestPath": displays[spawner, seq][2],
                 "hostToGuestWallDeltaMs": round(displays[spawner, seq][0] - source[spawner, seq][0], 3)}
                for spawner, seq in sorted(source.keys() & displays.keys())]
    paired = pair_poses(4, (2, 3, 4))
    palette_pairs = pair_poses(8, (2,))
    palette_source = {(e[4], e[5]): e[6] for e in host[2] if e[1] == 8 and e[2] == 1}
    def sample_hash(values):
        return (int(values[7]) << 16) | int(values[6])
    render_draws = []
    for e in guest[2]:
        if e[1] != 8 or e[2] != 2:
            continue
        v = e[6]
        origin, mix = (int(v[4]) << 16) | int(v[3]), v[5]
        source_sequence = origin if mix == 0 else e[5] if mix == 1 else None
        endpoint = palette_source.get((e[4], source_sequence))
        render_draws.append({"guestRunner": hex(e[3]), "spawner": hex(e[4]), "sequence": e[5], "fromSequence": origin,
                             "blend": round(mix, 5), "verifiedSegmentMask": int(v[1]), "threeRowHash": hex(sample_hash(v)),
                             "sampledRowsEqualHostAtEndpoint": sample_hash(endpoint) == sample_hash(v) if endpoint is not None else None})
    angles = []
    for e in guest[2]:
        if e[1] != 10:
            continue
        shown, target = e[6][:4], e[6][4:8]
        magnitude = math.hypot(*shown) * math.hypot(*target)
        if magnitude > 1e-8:
            dot = abs(sum(a * b for a, b in zip(shown, target))) / magnitude
            angles.append((math.degrees(2 * math.acos(min(1.0, dot))), e))
    angles.sort(key=lambda hit: -hit[0])
    roots = [e for e in guest[2] if e[1] == 3 and not (e[2] & 4) and all(map(math.isfinite, e[6][:6]))]
    defense_roots = [e for e in roots if e[2] & 64 and not e[2] & 256]
    handoff_roots = [e for e in roots if e[2] & 64 and e[2] & 256]
    defense_gaps = sorted(((math.dist(e[6][:3], e[6][3:6]), e) for e in defense_roots),
                          key=lambda hit: -hit[0])
    gaps = sorted(((math.dist(e[6][:3], e[6][3:6]), e) for e in roots), key=lambda hit: -hit[0])
    steps, previous = [], {}
    step_by_mode = defaultdict(list)
    for e in guest[2]:
        actor = e[3:6]  # Actor ID, spawner and occurrence, within this signed room.
        if e[1] in (1, 2, 9):
            previous.clear()
        elif e[1] == 3:
            if not all(map(math.isfinite, e[6][:3])):
                previous.pop(actor, None)
                continue
            old = previous.get(actor)
            if old and 0 <= e[0] - old[0] <= 100:
                change = (math.dist(e[6][:3], old[6][:3]), e)
                steps.append(change)
                if e[2] & 64 and not e[2] & 256:
                    mode = "duringRunnerDefense" if old[2] & 64 and not old[2] & 256 else "enterRunnerDefense"
                elif old[2] & 64 and not old[2] & 256:
                    mode = "leaveRunnerDefense"
                elif old[2] & 256:
                    mode = "duringHandoff" if e[2] & 256 else "leaveHandoff"
                else:
                    mode = ("localMelee" if e[2] & 4 else "firstAfterMelee" if old[2] & 4
                            else "hostRelocation" if e[2] & 2 else "replicated")
                step_by_mode[mode].append(change)
            previous[actor] = e
    steps.sort(key=lambda hit: -hit[0])
    def worst(observed):
        return [{"units": round(value, 5), **timeline_row(e)} for value, e in observed[:10]]
    host_victim_roots = [e for e in host[2] if e[1] == 3 and e[2] == 32]
    host_victim_turns = [e for e in host[2] if e[1] == 10 and e[2] == 32]
    host_placements = sorted(((math.dist(e[6][:3], e[6][3:6]), e) for e in host_victim_roots),
                             key=lambda hit: -hit[0])
    functions = [{"rva": hex(rva), "names": sorted(labels.get(rva, ())),
                  "PC1": host[3][rva], "LAN": guest[3][rva]} for rva in sorted(host[3].keys() | guest[3].keys())]
    combat = {role: [timeline_row(e) for e in cap[2] if e[1] in (5, 6, 7, 11, 12, 14, 16, 17, 19, 20, 21) or (role == "LAN" and e[1] == 23)]
              for role, cap in (("PC1", host), ("LAN", guest))}
    return {"build": host[0]["build"], "PC1": side(host_file), "LAN": side(guest_file),
            "sharedRoomCount": len(same), "selectedSignedEncounter": [hex(value) for value in same[-1]],
            "functionCoverage": "Counts cover observed script-to-native calls across all practice rooms in each file. Each executable-relative address is listed, including addresses without a known name. The matched timelines use the selected shared room.",
            "functions": functions, "sharedPoseSequences": paired, "sharedRenderPaletteSequences": palette_pairs,
            "verifiedGuestRenderDraws": render_draws,
            "pairSpacingOnBothScreens": pair_spacing(guest[2], host[2], 0, 1, "hostSamples"),
            "runnerDefenseSpacingOnBothScreens": pair_spacing(host[2], guest[2], 3, 2, "guestSamples"),
            "hostDisplayOfP2VictimRoot": {"positionsDisplayed": len(host_victim_roots),
                                          "orientationsDisplayed": len(host_victim_turns),
                                          "largestPhysicalToRenderOffsets": worst(host_placements)},
            "nativeCommandPlayback": {"hostEnemyOnP2": command_playback(host[2], guest[2], False),
                                      "p2MeleeVictimOnP1": command_playback(guest[2], host[2], True)},
            "guestRunnerMotion": runner_motion(host[2], guest[2]),
            "guestHealthDecisions": victim_contact_report(host, guest, key, paired + palette_pairs,
                                                         [row["victimDecision"] for row in combat["LAN"] if "victimDecision" in row]),
            "guestDodgeAnimations": dict(Counter(row["localDodge"]["animation"] for row in combat["LAN"] if "localDodge" in row)),
            "guestAttackDecisions": dict(Counter(row["attackStage"]["decision"] for row in combat["LAN"] if "attackStage" in row)),
            "guestRunnerDefensePositions": {"committedDraws": len(defense_roots),
                    "authoredJointDraws": sum(bool(e[2] & 512) for e in defense_roots),
                    "physicalReadbacksDuringStage": sum(bool(e[2] & 128) for e in defense_roots),
                    "physicalHandoffReadbacks": sum(bool(e[2] & 128) for e in handoff_roots),
                    "hostTimelineDraws": sum(bool(e[2] & 16) for e in defense_roots),
                    "maxDistanceToTargetM": round(defense_gaps[0][0],5) if defense_gaps else None,
                    "largestDistancesToTarget": worst(defense_gaps)},
            "peakRemainingRootDisagreements": worst(gaps),
            "peakRemainingRotationDegrees": [{"degrees": round(degrees, 4), **timeline_row(e)} for degrees, e in angles[:10]],
            "peakSuccessiveGuestRootStepsWithin100ms": worst(steps),
            "guestRootStepsByCause": {name: {"count": len(rows), "largest": worst(sorted(rows, key=lambda hit: -hit[0]))}
                                     for name, rows in step_by_mode.items()},
            "clockInterpretation": "Match native lists by encounter, spawn, ordinal, episode, sequence, source capture time and payload fingerprint. PC clocks may differ. Records for a blended draw identify the source endpoints used by the renderer.",
            "contactReactionFlags": {1: "host measured HP drop", 2: "stock flinch invoked", 4: "later stock reaction observed", 8: "stock reaction already active",
                                     16: "paired move protected", 32: "guest hand crossing", 64: "guest opening sent", 128: "reaction observation expired"},
            "combatAndMelee": combat}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--symbols", type=Path, nargs="*", default=[])
    args = parser.parse_args()
    result = compare(read_capture(args.host), read_capture(args.guest), symbols(args.symbols))
    args.output.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(f"{len(result['functions'])} function addresses, {len(result['sharedPoseSequences'])} matched body poses, "
          f"{result['nativeCommandPlayback']['hostEnemyOnP2']['matchingSourceStoreDraw']} matched host enemy command frames, "
          f"{result['nativeCommandPlayback']['p2MeleeVictimOnP1']['matchingSourceStoreDraw']} matched P2 victim command frames")
