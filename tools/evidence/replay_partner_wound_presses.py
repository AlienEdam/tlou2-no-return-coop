"""Join signed wounds, observed receiver layers and physical inputs on each seat's clock."""
import argparse
import json
import subprocess
from pathlib import Path

from stun_strike_presses import LIFE, ROOM, key, load_status

EXITS = ("physical requester predicate", "current scene task gate", "finder enable flag",
         "controller target lookup returned empty", "physical owner query returned false")


def inspect(session, fixture, output):
    manifest = json.loads((session / "manifest.json").read_bytes())
    seats = {seat: load_status(session, manifest, seat) for seat in ("LAN", "PC1")}
    results = {}
    inputs, expected = [], []
    for seat, partner in (("LAN", "PC1"), ("PC1", "LAN")):
        status, peer = seats[seat], seats[partner]
        local_host = seat == "LAN"
        wounds = []
        owner_rows = {(key(r, LIFE), r["hostOrigin"], r["serial"]): r
                      for r in peer["meleeTrace"]["clickerWoundReactions"]}
        for r in status["meleeTrace"]["clickerWoundReactions"]:
            if bool(r["hostOrigin"]) == local_host or not r.get("witnessReceivedTick"):
                continue
            owner = owner_rows.get((key(r, LIFE), r["hostOrigin"], r["serial"]))
            witness = r["witness"]
            wounds.append(dict(life=key(r, LIFE), serial=r["serial"], thrown=r.get("thrownImpact"),
                               owner=owner and owner["local"], witness=witness, local=r["local"],
                               ownerJoined=bool(owner and witness["firstEvaluatedTick"] and all(
                                   witness[k] == owner["local"][k] for k in ("candidateSymbol", "generation",
                                                                            "firstEvaluatedTick"))),
                               received=r["witnessReceivedTick"], layer=r.get("layerBeganTick", 0),
                               evaluated=r["observerFirstTick"], ended=r["observerExitTick"],
                               reserved=r.get("nativeStunRequested"), stockResult=r.get("nativeStunResult"),
                               flags=r.get("ownerStunFlags"), remaining=r.get("ownerStunRemainingMs"),
                               drawn=r.get("observerDraw", {}).get("firstCompletedGraphWithSymbol"),
                               firstControl=r["firstWoundControl"], lastControl=r["lastWoundControl"]))
        prompt = status["stunnedRunnerPrompt"]
        choice = prompt["clickerStrikeChoice"]
        ordinals = {x["firstMs"]: x["ordinal"] for x in status["partnerGrappleRescue"]["pressSamples"]["changes"]}
        presses = []
        for r in choice["history"]:
            if r["event"] != "mapped press":
                continue
            tick = r["tick"]
            # The exit and the strike can occur in one frame. A mapped edge uses the
            # recorded finder sample, often the preceding frame, even at that boundary.
            sampled = r.get("candidateTick", 0)
            found = []
            for w in wounds:
                if w["life"][:4] != key(r, ROOM) or not w["ended"]:
                    continue
                if not (w["received"] <= sampled <= w["ended"] or w["received"] <= tick <= w["ended"]):
                    continue
                identity = w["life"][6 if local_host else 7]
                is_target = bool(r.get("candidateHadHandle") and r["candidateId"] == identity
                                 and r["candidateGeneration"] == w["local"]["generation"])
                admitted = is_target and bool(r["candidateOptions"] & 16)
                found.append(dict(serial=w["serial"], target=identity, ownerStun=w["witness"]["nativeStun"],
                                  sameTarget=is_target, option=admitted))
                early = r["finderEarlyExit"]
                edge = 0 if early == "none" else EXITS.index(early) + 2
                inputs.append((seat, tick, identity, w["local"]["generation"], r["candidateId"],
                               r["candidateGeneration"], r["candidateOptions"], edge))
                expected.append((seat, tick, identity, 5 if edge == 0 else edge - 2, int(admitted), int(admitted)))
            presses.append(dict(tick=tick, frame=r["frame"], room=key(r, ROOM), ordinal=ordinals.get(tick),
                                finder={k:v for k,v in r.items() if k.startswith(("candidate","finder"))},
                                matchingWounds=found))
        results[seat] = dict(pid=status["processId"], wounds=wounds, presses=presses,
                             searches=prompt["clickerStrikeSearch"]["continuations"],
                             contextual=[r for r in choice["history"] if r["event"] == "contextual input"],
                             hostTiming=prompt["hostStrikeTiming"]["arrivals"])
    output.parent.mkdir(parents=True, exist_ok=True)
    cases = output.with_suffix(".txt")
    cases.write_text("".join(" ".join(map(str, row)) + "\n" for row in inputs), encoding="ascii")
    stdout = subprocess.check_output([str(fixture.resolve()), "stun-strike-archive", str(cases)], text=True)
    actual = [tuple(line.split()) for line in stdout.splitlines()]
    if actual != [tuple(map(str, row)) for row in expected]:
        raise ValueError("compiled finder results differ from the recorded edges")
    results["compiledComparisons"] = len(actual)
    output.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("session", "fixture", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    inspect(args.session, args.fixture, args.output)
