"""Build a per-hit replay from the shooter's native application journal and the sealed visual records."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path


def build(score, output):
    raw = score.read_bytes()
    summary = json.loads(raw)["summary"]
    deaths = summary["peerDeaths"]
    occurrences = {tuple(row["target"]): row for row in deaths["occurrences"]}
    hits, fixture = [], []
    for direction, data in deaths["effects"].items():
        host = direction == "hostToGuest"
        owner = "host" if host else "guest"
        if data["overwrittenContacts"] or data["overwrittenEvents"]:
            raise ValueError(f"Incomplete physical shooter journal for {direction}")
        for hit in data["contacts"]:
            key = tuple(hit["target"])
            parts = [p for p in hit["outputs"] if "origin" in p]
            stock = [p for p in parts if p["origin"] == "captured"]
            wounds = [p for p in parts if p["kind"] in (0, 3, 4)]
            # The expected count comes from events at the shooter's physical native
            # applier. A selected injury can occur twice on the same physical hit.
            applied = hit["stages"].count("native injury applied")
            empty = hit["stages"].count("selector returned without a native wound application")
            if not applied and not empty:
                raise ValueError("Physical selector outcome unavailable")
            if any(p["kind"] == 4 for p in stock):
                raise ValueError("Authored skin masks need their own shooter emitter witness")
            real = [p for p in stock if p["kind"] == 0]
            sprays = [p for p in stock if p["kind"] == 1]
            dispatch = [d for d in occurrences.get(key, {}).get(owner, {}).get("physicalKills", [])
                        if d["tick"] == hit["tick"] and (d["hpBefore"], d["hpAfter"]) == (hit["beforeHp"], hit["afterHp"])]
            evidence = dict(direction=direction, serial=hit["hitSerial"], contact=hit["id"], tick=hit["tick"],
                            target=key, hp=[hit["beforeHp"], hit["afterHp"]], expectedStockWounds=applied,
                            stockAppliedEvents=applied, selectorReturnedEmpty=empty, capturedStockWounds=len(real),
                            sourceJournalUntruncated=True, confirmedVisiblePixels=None,
                            dispatcherJoint=dispatch[0]["joint"] if len(dispatch) == 1 else None,
                            attachedComponents=wounds, blood=[p for p in parts if p["kind"] in (1, 2, 5)])
            hits.append(evidence)
            fixture.append(" ".join(map(str, [int(host),hit["hitSerial"],*key[4:],hit["beforeHp"],hit["afterHp"],
                                               len(real),len(sprays),applied])))
    counts = Counter()
    reasons = {}
    for h in hits:
        counts["physicalHits"] += 1
        counts["bloodCovered"] += any(p["presented"] == 1 for p in h["blood"])
        counts["shooterWounds"] += h["expectedStockWounds"]
        counts["noShooterWoundRecorded"] += h["expectedStockWounds"] == 0
        counts["nonlethalWithoutShooterWound"] += h["expectedStockWounds"] == 0 and h["hp"][1] > 0
        for p in h["attachedComponents"]:
            counts["attachedOffered"] += 1
            counts["attachedPresented"] += p["presented"]
            reasons.setdefault(h["direction"],Counter()).update(p["refusals"])
    output.mkdir(parents=True,exist_ok=True)
    (output/"attached-hits.tsv").write_text("\n".join(fixture)+"\n",encoding="ascii")
    (output/"attached-hits.json").write_text(json.dumps(dict(scoreSha256=sha256(raw).hexdigest(),
        source="archived shooter gunshot stages and authenticated component histories in the frozen score",
        counts=counts, refusalReasons=reasons, hits=hits),indent=2)+"\n",encoding="utf-8")
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("score",type=Path)
    parser.add_argument("output",type=Path)
    args = parser.parse_args()
    print(json.dumps(build(args.score,args.output)))
