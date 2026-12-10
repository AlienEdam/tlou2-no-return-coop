"""Join recorded player stages on both seats. Usage: python finisher_archive.py OUT DIR ..."""
import hashlib
import json
import math
import sys
from collections import Counter
from pathlib import Path

from archive_rows import rows

ACTION = "enemies.wholePairedActions.actions.*"
DECISION = "enemies.signedStageDecisions.*"
DEATH = "infectedLethalBlows.terminalFinishers.rows.*"
IDENTITY = ("hostBoot", "guestBoot", "run", "encounter", "hostId", "guestId", "episode")


def key(row):
    return tuple(int(row[k]) for k in IDENTITY)


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(131072), b""):
            h.update(chunk)
    return h.hexdigest()


def yaw(q):
    # Y-up quaternion, heading of the transformed forward direction.
    x, y, z, w = q[3:]
    return math.degrees(math.atan2(2*(x*z + y*w), 1-2*(x*x+y*y))) % 360


def brief_yaw(q):
    # Historical score uses the twist about Y. Preserve it for the cohort comparison.
    return math.degrees(2*math.atan2(q[4], q[6])) % 360


def delta(a, b):
    return abs((a-b+180) % 360-180)


def endpoint(row, event, player):
    sample = (row.get(event) or {}).get("sample") or {}
    out = {"tick": sample.get("tick"), "wire": (row.get(event) or {}).get("wireSerial")}
    for name, role in (("p", player), ("i", "infected")):
        item = sample.get(role) or {}
        out[name] = item.get("renderedXYZQuat")
        out[name+"Generation"] = item.get("generation")
        out[name+"Frame"] = item.get("renderFrame")
        out[name+"Visible"] = item.get("objectVisible")
    return out


def analyze(directories):
    seen = set()
    actions, decisions, kills, inputs = {}, {}, set(), []
    for root in directories:
        for side in ("LAN", "PC1"):
            for path in sorted((root/side).glob("NoReturnStandalone.status*.json")):
                sha = digest(path)
                if sha in seen:
                    continue
                seen.add(sha)
                inputs.append(dict(path=str(path), sha256=sha))
                for name, row in rows(path, [ACTION, DECISION, DEATH]):
                    if not isinstance(row, dict) or not row.get("episode"):
                        continue
                    k = key(row)
                    if name == DEATH:
                        kills.add(k)
                    elif name == DECISION:
                        decisions[k, side, row["wireSerial"]] = {
                            "branch": row.get("branch"), "case": row.get("startCase"),
                            "reason": row.get("reason"), "placement": row.get("partnerBodyPlacement"),
                            "arrival": row.get("arrival"), "decided": row.get("tick")}
                    elif row["channel"] == "player":
                        player = "physical" if row["owner"] else "partner"
                        phases = [{k: p.get(k) for k in ("wireSerial","move","phase","tick","decision","reason")}
                                  for p in row.get("phases", [])]
                        if not phases or not row.get("release"):
                            continue
                        snap = {e: endpoint(row, e, player) for e in ("first","contact","release")}
                        snap.update(side=side, spawner=row["spawner"], occurrence=row["occurrence"],
                                    phases=phases, nativeStarts=row.get("nativeStarts"), file=path.name)
                        ends = actions.setdefault(k, {})
                        # Archived snapshots repeat across collection folders. Keep the one with
                        # more drawable endpoints, resolving equal coverage consistently by input order.
                        def coverage(obj):
                            return sum(bool(obj[e][r]) for r in ("p","i") for e in ("first","contact","release"))
                        old = ends.get(player)
                        if old is None or coverage(snap) > coverage(old):
                            ends[player] = snap
    result, excluded = [], Counter()
    for identity, ends in sorted(actions.items()):
        if len(ends) != 2:
            excluded["one seat"] += 1
            continue
        owner, obs = ends["physical"], ends["partner"]
        if owner["side"] == obs["side"] or (owner["spawner"],owner["occurrence"]) != (obs["spawner"],obs["occurrence"]):
            raise ValueError("role or target mismatch")
        a, b = owner["release"], obs["release"]
        if a["wire"] != b["wire"]:
            excluded["different release wires"] += 1
            continue
        if not all((a["p"],b["p"],a["i"],b["i"])):
            excluded["incomplete release draw"] += 1
            continue
        last = obs["phases"][-1]
        placements = [decisions.get((identity,obs["side"],p["wireSerial"]),{}) for p in obs["phases"]]
        d = placements[-1]
        placement = (d.get("placement") or {}).get("outcome")
        player_error = delta(brief_yaw(a["p"]),brief_yaw(b["p"]))
        diff = delta(brief_yaw(a["p"]),brief_yaw(a["i"]))
        result.append(dict(identity=dict(zip(IDENTITY,identity)), observer=obs["side"], spawner=obs["spawner"],
                           occurrence=obs["occurrence"], terminalHealthTicket=identity in kills,
                           owner=owner, copy=obs, decisions=placements, lastDecision=last["decision"],
                           anyStarted=any(p["decision"]=="started" for p in obs["phases"]), placement=placement,
                           ownerFaceToFace=diff>135, ownerRoleAngle=diff, playerYawError=player_error,
                           forwardYawError=delta(yaw(a["p"]),yaw(b["p"])), flip=player_error>100,
                           playerMetres=math.dist(a["p"][:3],b["p"][:3]),
                           enemyMetres=math.dist(a["i"][:3],b["i"][:3]),
                           copyToOwnerVictimDegrees=delta(brief_yaw(b["p"]),brief_yaw(a["i"]))))
    groups = {}
    for row in result:
        group = (row["observer"],row["ownerFaceToFace"],row["anyStarted"],row["lastDecision"],row["placement"])
        group = "|".join(map(str,group))
        counts = groups.setdefault(group, [0,0,0])
        counts[0] += 1
        counts[1] += row["flip"]
        counts[2] += row["playerYawError"] < 15
    return dict(inputs=inputs, excluded=dict(excluded), groups=groups, rows=result)


if __name__ == "__main__":
    dst, *sources = map(Path,sys.argv[1:])
    result = analyze(sources)
    dst.write_text(json.dumps(result, separators=(",",":"), allow_nan=False), encoding="utf8")
    print(len(result["inputs"]), "status files;", len(result["rows"]), "paired release draws;", result["excluded"])
    for group, counts in sorted(result["groups"].items()):
        if group.startswith("LAN|True"):
            print(group, counts)
