"""Replay measured finder admissions for the physical seats in a collected session."""
import argparse
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names


ROOM = ("hostBoot", "guestBoot", "run", "encounter")
LIFE = (*ROOM, "spawner", "occurrence", "hostId", "guestId")


def key(row, fields):
    return tuple(row[field] for field in fields)


def load_status(session, manifest, seat):
    filename = recording_names.recorded(session / seat / "NoReturnCoop.status.json").name
    receipt, = [row for row in manifest["machines"][seat]["files"] if row["path"] == filename]
    raw = (session / seat / filename).read_bytes()
    if hashlib.sha256(raw).hexdigest() != receipt["sha256"]:
        raise ValueError(f"{seat} status does not match collector manifest")
    return json.loads(raw)


def finder_span(choice, frame, tick):
    return next((span for span in choice.get("physicalFinderSpans", [])
                 if span["firstFrame"] <= frame <= span["lastFrame"]
                 and span["firstTick"] <= tick <= span["lastTick"]), None)


def replay(seat, status, peer):
    prompt = status["stunnedRunnerPrompt"]
    choice = prompt["clickerStrikeChoice"]
    history = choice["history"]
    searches = prompt["clickerStrikeSearch"]["continuations"]
    helpers = status["partnerGrappleRescue"]["pressSamples"]["changes"]
    wounds = status["meleeTrace"]["clickerWoundReactions"]
    peer_wounds = {(key(row, LIFE), row["hostOrigin"], row["serial"]): row
                   for row in peer["meleeTrace"]["clickerWoundReactions"]}
    presses = []
    for row in history:
        if row["event"] != "mapped press":
            continue
        tick = row["tick"]
        local_id = "hostId" if seat == "LAN" else "guestId"
        targets = []
        for wound in wounds:
            if wound["hostOrigin"] == (seat == "LAN") or key(wound, ROOM) != key(row, ROOM):
                continue
            shooter = peer_wounds.get((key(wound, LIFE), wound["hostOrigin"], wound["serial"]))
            if not shooter or not shooter["local"]["firstEvaluatedTick"]:
                continue
            start = wound["observerFirstTick"]
            stop = wound["observerExitTick"]
            if not start or not stop or not start <= tick < stop:
                continue
            targets.append((wound, shooter))
        observations = []
        for wound, shooter in targets:
            identity = wound[local_id]
            generation = wound["local"]["generation"]
            copy = next((c for c in row.get("hostStunnedCopies", [])
                         if key(c, LIFE[4:]) == key(wound, LIFE[4:])
                         and c["generation"] == generation), None)
            found = row.get("candidateHadHandle")
            same = None if found is None else bool(found and row["candidateId"] == identity
                                                   and row["candidateGeneration"] == generation)
            source = wound["witness"]
            owner_stun = (source["nativeStun"] == 2 and source["candidateSymbol"] != 0
                          and source["candidateSymbol"] == shooter["local"]["candidateSymbol"]
                          and source["generation"] == shooter["local"]["generation"]
                          and source["firstEvaluatedTick"] == shooter["local"]["firstEvaluatedTick"])
            observations.append({
                "life": dict(zip(LIFE, key(wound, LIFE))), "generation": generation,
                "wound": wound["serial"], "ownerClip": shooter["local"]["candidateSymbol"],
                "ownerFirstEvaluation": shooter["local"]["firstEvaluatedTick"],
                "observerWindow": [wound["observerFirstTick"], wound["observerExitTick"]],
                "shooterFinderAtFirstEvaluation": finder_span(
                    peer["stunnedRunnerPrompt"]["clickerStrikeChoice"],
                    shooter["local"]["firstEvaluatedFrame"], shooter["local"]["firstEvaluatedTick"]),
                "signedStunCopy": copy, "ownerStunAtOnset": owner_stun, "stockSelectedThisLife": same,
                "stockStrikeOption": (None if same is None else bool(same and row["candidateOptions"] & 0x10)),
            })
        for copy in row.get("hostStunnedCopies", []):
            if any(w["signedStunCopy"] == copy for w in observations):
                continue
            life = {**{field: row[field] for field in ROOM}, **{field: copy[field] for field in LIFE[4:]}}
            found = row.get("candidateHadHandle")
            same = None if found is None else bool(found and row["candidateId"] == life[local_id]
                                                   and row["candidateGeneration"] == copy["generation"])
            observations.append({"life": life, "generation": copy["generation"], "wound": None,
                                 "observerWindow": None, "signedStunCopy": copy, "ownerStunAtOnset": None,
                                 "stockSelectedThisLife": same, "stockStrikeOption": None if same is None
                                 else bool(same and row["candidateOptions"] & 0x10)})
        presses.append({
            "tick": tick, "room": key(row, ROOM), "frame": row["frame"],
            "ordinal": next((h["ordinal"] for h in helpers if h["firstMs"] == tick), None),
            "controller": row.get("physicalMeleeController"), "finder": {
                k: v for k, v in row.items() if k.startswith(("candidate", "finder"))},
            "finderSpan": finder_span(choice, row.get("candidateFrame", 0), row.get("candidateTick", 0)),
            "witnesses": observations,
            "searches": [s for s in searches if s["press"] == tick and key(s, ROOM) == key(row, ROOM)],
        })
    # Report follow-up presses in the very same uninterrupted empty finder span.
    # They measure the lookup only; the recorded peer wound has already ended.
    for press in presses:
        span = press["finderSpan"]
        if not span or span["earlyExit"] != "controller target lookup returned empty":
            continue
        previous = {}
        for earlier in presses:
            if earlier["tick"] >= press["tick"] or earlier["room"] != press["room"] or earlier["finderSpan"] != span:
                continue
            for witness in earlier["witnesses"]:
                if witness["ownerStunAtOnset"] and witness["observerWindow"][1] <= press["tick"]:
                    previous[key(witness["life"], LIFE), witness["wound"]] = {
                        field: witness[field] for field in ("life", "generation", "wound", "observerWindow")}
        press["afterWoundInSameFinderSpan"] = list(previous.values())
    return {"pid": status["processId"], "build": status["build"],
            "historyTotal": choice["total"], "historyRetained": len(history), "presses": presses}


def replay_fixture(result, fixture, directory):
    """Compare stock and traced branches on the same recorded candidate and options."""
    lines = []
    cases = {}
    expected_stops = {}
    for seat, record in result.items():
        for press in record["presses"]:
            finder = press["finder"]
            observed = [w for w in press["witnesses"]
                        if w["signedStunCopy"] or (seat == "LAN" and w["ownerStunAtOnset"])]
            for wound in observed + press.get("afterWoundInSameFinderSpan", []):
                if "finderRangeMeters" not in finder:
                    continue
                target = wound["life"]["hostId" if seat == "LAN" else "guestId"]
                identity = (seat, press["tick"], target)
                if identity in cases:
                    cases[identity].append(wound)
                    continue
                cases[identity] = [wound]
                early = (not finder["candidateHadHandle"] and finder["finderFacingCosts"] is None
                         and finder["finderRangeMeters"] is None)
                # A legacy empty return has five compatible paths. A recorded
                # edge runs exactly that adapter (fixture codes 2 through 6).
                edge = int(early)
                if early and "finderEarlyExit" in finder:
                    names = ("physical requester predicate", "current scene task gate", "finder enable flag",
                             "controller target lookup returned empty", "physical owner query returned false")
                    label = finder["finderEarlyExit"]
                    edge = 0 if label == "none" else 2 + names.index(label)
                expected_stops[identity] = list(range(5)) if edge == 1 else [edge - 2 if edge else None]
                values = (*identity, wound["generation"], finder["candidateId"],
                          finder["candidateGeneration"], finder["candidateOptions"], edge)
                lines.append(" ".join(map(str, values)))
    with tempfile.TemporaryDirectory(dir=directory) as scratch:
        inputs = Path(scratch) / "presses.txt"
        inputs.write_text("\n".join(lines) + "\n", encoding="ascii")
        output = subprocess.check_output([str(fixture.resolve()), "stun-strike-archive", str(inputs)], text=True)
    for line in output.splitlines():
        seat, tick, target, stop, before, after = line.split()
        for wound in cases[(seat, int(tick), int(target))]:
            wound.setdefault("replay", []).append({"earlyExitIndex": None if stop == "5" else int(stop),
                                               "stockOptionAdmitted": bool(int(before)),
                                               "tracedOptionAdmitted": bool(int(after))})
    for identity, group in cases.items():
        for wound in group:
            stops = [row["earlyExitIndex"] for row in wound.get("replay", [])]
            if stops != expected_stops[identity]:
                raise ValueError(f"native replay returned different finder edges for {identity}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fixture", type=Path, help="built standalone-tests.exe for the branch comparison")
    args = parser.parse_args()
    manifest = json.loads((args.session / "manifest.json").read_bytes())
    seats = {s: load_status(args.session, manifest, s) for s in ("LAN", "PC1")}
    result = {s: replay(s, seats[s], seats[p]) for s, p in (("LAN", "PC1"), ("PC1", "LAN"))}
    if args.fixture:
        replay_fixture(result, args.fixture, args.output.parent)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
