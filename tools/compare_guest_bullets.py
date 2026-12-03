"""Compare the two saved Standalone r32 through r35 status snapshots from one encounter."""
import argparse
from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path


SCOPE = ("hostBoot", "guestBoot", "run", "encounter", "serial")
FIELDS = ("spawner", "occurrence", "guestId", "hostId", "amount", "weapon", "direction")
WORLD = ("worldPoint", "worldRay", "attackType", "reactionKind", "reactionZone")


def group(status, role):
    if status.get("build") not in {"standalone-r32", "standalone-r33", "standalone-r34", "standalone-r35"}:
        raise ValueError(f"Expected a saved r32 through r35 status for the {role} PC")
    result = defaultdict(list)
    for row in status["guestEnemyHits"]["bulletHistory"]:
        if type(row["host"]) is not bool:
            raise ValueError("Missing journal role")
        # Leaving the room may change the menu's current role. Each saved event
        # retains the role of the local PC when that event took place.
        if row["host"] != (role == "host"):
            continue
        key = tuple(row[k] for k in SCOPE)
        if any(type(v) is not int or v <= 0 for v in key):
            raise ValueError(f"Invalid {role} event identity")
        result[key].append(row)
    return result


def near(a, b, tolerance):
    return (isinstance(a, list) and isinstance(b, list) and len(a) == len(b) == 3 and
            all(math.isfinite(x) and math.isfinite(y) and abs(x - y) <= tolerance for x, y in zip(a, b)))


def normalized(vector):
    if not isinstance(vector, list) or len(vector) != 3 or not all(math.isfinite(v) for v in vector):
        return []
    length = math.sqrt(sum(v * v for v in vector))
    return [v / length for v in vector] if length > 0 else []


def compare(host, guest):
    if host.get("build") != guest.get("build"):
        raise ValueError("The host and guest snapshots must use the same build")
    a, b = group(host, "host"), group(guest, "guest")
    seen = []
    for key in sorted(a.keys() | b.keys()):
        h, g = a.get(key, []), b.get(key, [])
        entry = dict(zip(SCOPE, key))
        if not h or not g:
            entry["outcome"] = "guest journal only" if g else "host journal only"
        elif len(h) != 1 or len(g) != 1:
            entry["outcome"] = "multiple journal rows for one serial"
        else:
            h, g = h[0], g[0]
            d = h.get("dispatch", {})
            world = "worldPoint" in g or "worldPoint" in h
            fields = FIELDS + (WORLD if world else ("localPoint",))
            entry.update({k: g.get(k) for k in fields})
            entry["differentFields"] = [k for k in fields if k not in g or k not in h or h[k] != g[k]]
            entry["hostDispatch"] = d
            if entry["differentFields"] or h["result"] != "applied" or g["result"] != "applied":
                entry["outcome"] = "hit receipts differ or were refused"
            elif world and (g["attackType"] != 0 or not d.get("debitEntered") or not d.get("debitReturned")):
                entry["outcome"] = "host bullet debit unconfirmed"
            elif world and g["reactionKind"] == 0:
                proof = d.get("mirroredDeathShot")
                observed = d.get("nativeKilled") or (d.get("afterHp") is not None and 0 <= d["afterHp"] < d["beforeHp"])
                if observed and (proof is None or (type(proof) is int and proof == g["serial"] and d.get("nativeKilled"))) and not d.get("responseEntered"):
                    entry["outcome"] = "health-only bullet confirmed"
                else:
                    entry["outcome"] = "health-only bullet outcome unconfirmed"
            elif not (d.get("entered") and d.get("returned") and d.get("stockEventObserved") and (world or d.get("anonymousAtEntry"))
                      and not d.get("withheld") and d.get("stockSourceWasGuest") and d.get("stockWeapon") == g["weapon"]
                      and d.get("stockAmount") == g["amount"]):
                entry["outcome"] = "native shooter or weapon unconfirmed"
            elif world and not (d.get("responseEntered") and d.get("responseReturned") and g["reactionKind"] == d.get("responseKind") == 1
                                and g["reactionZone"] == d.get("responseZone") == 0 and
                                all(isinstance(g[k], list) and len(g[k]) == 4 and all(math.isfinite(v) for v in g[k]) and
                                    g[k] == d.get(observed) for k, observed in (("worldPoint","responsePoint"),("worldRay","responseRay")))):
                entry["outcome"] = "native world-space bullet reaction differs"
            elif not world and not (near(d.get("point"), d.get("stockPoint"), .001) and
                      near(normalized(g["direction"]), d.get("stockDirection"), .015)):
                entry["outcome"] = "native contact differs"
            elif d.get("mirroredDeathShot") is not None:
                proof = d["mirroredDeathShot"]
                if type(proof) is int and proof == g["serial"] and d.get("nativeKilled") is True:
                    entry["outcome"] = "matched with host-confirmed guest bullet death"
                else:
                    entry["outcome"] = "mirrored guest death lacks matching shot confirmation"
            elif d.get("afterHp") is not None and 0 <= d["afterHp"] < d["beforeHp"]:
                entry["outcome"] = "matched with host HP loss"
            elif d.get("nativeKilled"):
                entry["outcome"] = "matched with host native death"
            else:
                entry["outcome"] = "host health outcome unconfirmed"
        seen.append(entry)
    return {"events": seen, "matched": sum(e["outcome"].startswith("matched with") for e in seen),
            "healthOnly": sum(e["outcome"] == "health-only bullet confirmed" for e in seen),
            "hostJournalRows": sum(map(len, a.values())), "guestJournalRows": sum(map(len, b.values())),
            "coverage": "Each snapshot retains up to 16 recent bullets. Visible hit reactions and wave credit require separate evidence."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    args = parser.parse_args()
    raw = [p.read_bytes() for p in (args.host, args.guest)]
    report = compare(*(json.loads(v) for v in raw))
    report["statusSha256"] = dict(zip(("host", "guest"), [hashlib.sha256(v).hexdigest() for v in raw]))
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
