"""Join recorded player stages on both seats. Usage: python finisher_archive.py OUT DIR ..."""
import hashlib
import json
import math
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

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
    out = {"tick": sample.get("tick"), "wire": (row.get(event) or {}).get("wireSerial"),
           "nativeRoles": sample.get("nativePairedRoles")}
    for name, role in (("p", player), ("i", "infected")):
        item = sample.get(role) or {}
        out[name] = item.get("renderedXYZQuat")
        out[name+"Body"] = item.get("bodyXYZQuat")
        out[name+"Generation"] = item.get("generation")
        out[name+"Frame"] = item.get("renderFrame")
        out[name+"Visible"] = item.get("objectVisible")
    return out


def analyze(directories):
    seen = set()
    actions, decisions, kills, inputs = {}, {}, set(), []
    combined_inputs = []
    for root in directories:
        for side in ("LAN", "PC1"):
            for path in sorted(recording_names.recordings(root/side, "NoReturnCoop.status*.json")):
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
                        phases = [{**{k: p.get(k) for k in ("wireSerial","move","phase","tick","decision","reason")},
                                   "draw": endpoint({"point": p}, "point", player)}
                                  for p in row.get("phases", [])]
                        if not phases or not row.get("release"):
                            continue
                        snap = {e: endpoint(row, e, player) for e in ("first","contact","release")}
                        snap["firstFree"]=endpoint(row,"firstFree",player)
                        snap.update(side=side, spawner=row["spawner"], occurrence=row["occurrence"],
                                    phases=phases, nativeStarts=row.get("nativeStarts"), file=path.name, source=str(root))
                        ends = actions.setdefault(k, {})
                        # Archived snapshots repeat across collection folders. Keep the one with
                        # more drawable endpoints, resolving equal coverage consistently by input order.
                        def coverage(obj):
                            return sum(bool(obj[e][r]) for r in ("p","i") for e in ("first","contact","release"))
                        old = ends.get(player)
                        if old is None or coverage(snap) > coverage(old):
                            ends[player] = snap
        # The collector's signed action export can retain a previous PID, including
        # when the clean copy supplied for this research has just the final status.
        path = root/"paired-actions.json"
        if not path.is_file():
            continue
        combined_inputs.append(dict(path=str(path),sha256=digest(path)))
        for _, action in rows(path, ["actions.*"]):
            if action["channel"] != "player":
                continue
            k = key(action)
            ends = actions.setdefault(k,{})
            for who,side in action.get("sides",{}).items():
                role = "physical" if who == "owner" else "partner"
                if not side.get("phases") or not side.get("release"):
                    continue
                def unpack(p):
                    s = dict(p.get("postPassRigs") or {})
                    s.update(tick=p.get("sampleTick"),nativePairedRoles=p.get("nativePairedRoles"))
                    return endpoint({"point":{"wireSerial":p.get("wireSerial"),"sample":s}}, "point", role)
                snap = {e:unpack(side.get(e) or {"wireSerial":None}) for e in ("first","contact","release")}
                old = ends.get(role)
                if old and sum(bool(old[e][r]) for e in snap for r in ("p","i")) >= sum(bool(snap[e][r]) for e in snap for r in ("p","i")):
                    continue
                phases = [{**{n:p.get(n) for n in ("wireSerial","move","phase","tick","decision","reason")},
                            "draw":unpack(p)} for p in side["phases"]]
                snap.update(side=side["pc"],spawner=action["spawner"],occurrence=action["occurrence"],
                            phases=phases,nativeStarts=side.get("recordedStarts"),file=path.name,source=str(root))
                ends[role] = snap
            if not ends:
                del actions[k]
    result, excluded = [], []
    for identity, ends in sorted(actions.items()):
        if len(ends) != 2:
            excluded.append([identity, "one seat"])
            continue
        owner, obs = ends["physical"], ends["partner"]
        if owner["side"] == obs["side"] or (owner["spawner"],owner["occurrence"]) != (obs["spawner"],obs["occurrence"]):
            raise ValueError("role or target mismatch")
        a, b = owner["release"], obs["release"]
        if a["wire"] != b["wire"]:
            excluded.append([identity, "different release wires"])
            continue
        if not all((a["p"],b["p"],a["i"])):
            excluded.append([identity, "missing player comparison or owner victim"])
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
                           enemyMetres=math.dist(a["i"][:3],b["i"][:3]) if b["i"] else None,
                           copyToOwnerVictimDegrees=delta(brief_yaw(b["p"]),brief_yaw(a["i"]))))
    groups = {}
    for row in result:
        group = (row["observer"],row["ownerFaceToFace"],row["anyStarted"],row["lastDecision"],row["placement"])
        group = "|".join(map(str,group))
        counts = groups.setdefault(group, [0,0,0])
        counts[0] += 1
        counts[1] += row["flip"]
        counts[2] += row["playerYawError"] < 15
    return dict(inputs=inputs, combinedInputs=combined_inputs, excluded=dict(Counter(reason for _,reason in excluded)),
                exclusions=excluded, groups=groups, rows=result)


if __name__ == "__main__":
    dst, *sources = map(Path,sys.argv[1:])
    result = analyze(sources)
    dst.write_text(json.dumps(result, separators=(",",":"), allow_nan=False), encoding="utf8")
    print(len(result["inputs"]), "status files;", len(result["rows"]), "paired release draws;", result["excluded"])
    for group, counts in sorted(result["groups"].items()):
        if group.startswith("LAN|True"):
            print(group, counts)
