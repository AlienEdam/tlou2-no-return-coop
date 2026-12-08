# SPDX-License-Identifier: GPL-3.0-only
"""Score a collected two-seat session from physical inventory and post-skinning evidence."""
import argparse
import hashlib
import json
import math
from pathlib import Path


def point(sample):
    if not isinstance(sample, dict) or sample.get("loose") is not True:
        return None
    vector = sample.get("relativeM")
    if isinstance(vector, list) and len(vector) == 3 and all(
            isinstance(value, (int, float)) and math.isfinite(value) for value in vector):
        return vector
    return None


def direction(physical, observer):
    source = physical["drawnBackpack"]
    display = observer["drawnBackpack"]
    recorded = source["phases"]["Holding"]
    shown = display["phases"]["Holding"]
    matching = physical["ownerBagLook"] != 0 and physical["ownerBagLook"] == observer["observerBagLook"]
    detached = physical["capturedOpen"]
    incoming = observer["observerInventoryPhases"][3]
    opens = observer["confirmedOpen"]
    clips = display["propClipStarts"]
    lids = display["lidMotionProofs"]
    masks = observer["propDrawMaskConfirmed"]
    worn = observer["wornRowHidden"]
    opening = "missing"
    if matching and detached and incoming:
        opening = "pass" if all((opens, clips, lids, masks, worn)) else "fail"

    owner = point(shown.get("worstPairedOwner"))
    seen = point(shown.get("worstPairedObserver"))
    counts = {
        "ownerPaletteReads": source["paletteReads"][0],
        "observerPaletteReads": display["paletteReads"][1],
        "physicalFloorHeights": recorded["physicalOwnerHeightM"]["n"],
        "receivedOwnerFloorHeights": shown["ownerHeightM"]["n"],
        "observerFloorHeights": shown["observerHeightM"]["n"],
        "pairedDistances": shown["ownerObserverDrawnDistanceM"]["n"],
    }
    distance = math.dist(owner, seen) if owner is not None and seen is not None else None
    placement = "missing"
    if matching and distance is not None and all(counts.values()):
        placement = "pass" if distance <= 0.05 else "fail"
    return {"bagLook": physical["ownerBagLook"], "matchingObservedLook": matching,
            "physicalDetachedSamples": detached, "observerHoldingSamples": incoming,
            "confirmedOpen": opens, "propClipStarts": clips, "lidMotionProofs": lids,
            "visiblePropMaskReadbacks": masks, "wornRowHidden": worn, "opening": opening,
            **counts, "signedOwnerRelativeM": owner, "observerRelativeM": seen,
            "worstHoldingErrorM": distance, "holdingPlacement": placement}


def score(session):
    manifest = json.loads((session / "manifest.json").read_bytes())
    seats = {}
    hashes = {}
    for seat in ("PC1", "LAN"):
        name = "NoReturnStandalone.status.json"
        data = (session / seat / name).read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        entry, = [item for item in manifest["machines"][seat]["files"] if item["path"] == name]
        if digest != entry["sha256"].lower() or len(data) != entry["bytes"]:
            raise ValueError(f"{seat} status differs from the collection manifest")
        status = json.loads(data)
        if status["build"] != "standalone-" + manifest["revision"]:
            raise ValueError(f"{seat} build differs from the collection manifest")
        seats[seat] = status
        hashes[seat] = digest
    if {status["role"] for status in seats.values()} != {"host", "guest"}:
        raise ValueError("the two statuses must identify a host and a guest")
    bags = {k: status["partnerHeadPose"]["ownerSpecificBackpack"] for k, status in seats.items()}
    directions = {f"{owner}-to-{peer}": direction(bags[owner], bags[peer])
                  for owner, peer in (("PC1", "LAN"), ("LAN", "PC1"))}
    return {"revision": manifest["revision"], "collection": session.name,
            "limitM": 0.05, "statusSha256": hashes, "directions": directions,
            "passed": all(row["opening"] == row["holdingPlacement"] == "pass"
                          for row in directions.values())}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    args = parser.parse_args()
    result = score(args.session)
    print(json.dumps(result, indent=2, allow_nan=False))
    raise SystemExit(0 if result["passed"] else 1)
