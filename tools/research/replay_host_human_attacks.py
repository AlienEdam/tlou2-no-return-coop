"""Recover constructor inputs and allocation-matched role starts from each closed run."""
import argparse
import hashlib
import json
import subprocess
from collections import Counter, defaultdict
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

def verified(path, manifest):
    expected = next(f["sha256"] for f in manifest["files"] if f["path"] == path.name)
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1048576), b""):
            digest.update(block)
    assert digest.hexdigest() == expected
    return path


def replay(root, score_path, output, executable):
    manifest = json.loads((root / "manifest.json").read_bytes())["machines"]
    score = json.loads(score_path.read_bytes())
    records, summary = [], {}
    for seat, action in (("LAN", "human attacks P1"), ("PC1", "human attacks P2")):
        status = json.loads(verified(recording_names.recorded(root / seat / "NoReturnCoop.status.json"), manifest[seat]).read_bytes())
        file = verified(recording_names.recorded(root / seat / ("NoReturnCoop.enemy-motion.%s.%s.jsonl" %
                        (status["processId"], status["processCreationFiletime"]))), manifest[seat])
        calls = {r["call"]: r for r in score["proof"] if r["cls"] == action}
        events = defaultdict(list)
        observer_calls = set()
        with file.open("rb") as stream:
            for line in stream:
                for e in json.loads(line).get("humanMeleeTrace", {}).get("events", []):
                    if e["life"][:4] == score["room"] and e["seat"] == 1 and e["playerRole"] == 1 and e["event"] == "entry":
                        observer_calls.add(e["call"])
                    if e["call"] in calls and e["life"] == calls[e["call"]]["life"]:
                        events[e["call"]].append(e)
        counts = Counter()
        for call, scored in calls.items():
            entries = events[call]
            start = next(e for e in entries if e["event"] == "entry")
            end = next(e for e in entries if e["event"] == "return")
            assert start["seat"] == 0 and start["playerRole"] == 1 and end["move"] == scored["move"]
            counts["calls"] += 1
            counts[end["reason"]] += 1
            counts["callsWithSignedStage"] += any(any(e["wire"]) for e in entries)
            if 0 not in scored["roles"]:
                continue
            same = [e for e in entries if e["event"] == "clip" and
                    (e["generation"], e["allocation"]) == (end["generation"], end["allocation"])]
            clips = [next((e["clip"] for e in same if e["actor"] == role[0]), 0) for role in end["roles"]]
            assert clips[0] and bool(clips[1]) == (1 in scored["roles"])
            witness = end["roles"][0][5:8] == [end["allocation"], end["generation"], scored["move"]]
            counts["sameOwnerController"] += witness
            counts["bothOwnerRoles"] += bool(clips[1])
            previous = any(0 in roles for roles in scored["matched"])
            counts["matchedBefore"] += previous
            poses = [start["reference"], start["locator"], start["roles"][0][11], start["roles"][1][11]]
            assert all(len(p) == 7 for p in poses)
            row = [int(seat == "LAN"), call, *scored["life"][4:], scored["move"], *clips, int(previous),
                   int(witness), *(v for pose in poses for v in pose)]
            records.append(" ".join(map(str, row)))
        roots = status["enemies"]["guestVictimRoots"]
        summary[seat] = dict(counts, observerHumanAttackCalls=len(observer_calls), pid=status["processId"],
                             rootCounters={k: v for k, v in roots.items() if
                                           k in ("observedHostStarts", "observedGuestStarts", "hostNativeStarts")
                                           or k.startswith("guestCopy") and isinstance(v, int)},
                             baseline=score["actions"][action]["count"])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(records) + "\n", encoding="ascii")
    host = summary["LAN"]["baseline"]
    guest = summary["PC1"]["baseline"]
    assert host["exactAttacker"] == 0 and not summary["LAN"]["callsWithSignedStage"]
    assert summary["PC1"]["observerHumanAttackCalls"] == 0
    subprocess.run([str(executable.resolve()), "host-human-archive", str(output.resolve()),
                    str(host["attacker"]), str(guest["attacker"]), str(guest["exactAttacker"])], check=True)
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path, help="two-seat archive with its SHA-256 manifest")
    parser.add_argument("score", type=Path, help="r430 both-seats score for the same room")
    parser.add_argument("output", type=Path, help="path for the derived private constructor fixture")
    parser.add_argument("executable", type=Path, help="compiled standalone-tests.exe")
    args = parser.parse_args()
    replay(args.session, args.score, args.output, args.executable)
