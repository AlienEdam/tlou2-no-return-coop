"""Replay archived, joined finisher observations. Inputs use the r361 cohort schema."""
import argparse
import json
import math
import re
from collections import Counter
from pathlib import Path


def difference(a, b):
    if not a or not b or len(a) != 7 or len(b) != 7:
        return None
    scale = math.hypot(*a[3:]) * math.hypot(*b[3:])
    if not scale:
        return None
    dot = abs(sum(x * y for x, y in zip(a[3:], b[3:]))) / scale
    return {"metres": math.dist(a[:3], b[:3]), "degrees": math.degrees(2 * math.acos(min(1, dot)))}


def landmarks(owner, copy):
    result = {}
    for name, key in (("entry", "first"), ("contact", "contact"), ("end", "release"), ("firstFree", "firstFree")):
        a, b = owner.get(key) or {}, copy.get(key) or {}
        result[name] = {role: (difference(a.get(k), b.get(k)) if a.get("wire") is not None and a["wire"] == b.get("wire") else None) for role, k in (("player", "p"), ("infected", "i"))}
        result[name]["wire"] = [a.get("wire"), b.get("wire")]
    return result


def detail_draws(row, lane):
    from archive_rows import rows
    from finisher_archive import ACTION, key
    from finisher_witness import trace_window
    side = row[lane]
    folder = Path(side["source"]) / side["side"]
    status = folder / side["file"]
    end = side["release"]
    ident = key(row["identity"])
    stage = "enemies.renderedStageReceipts.*"
    found = {}
    scope = next(r["scope"] for _, r in rows(status, [ACTION]) if r.get("episode") == ident[-1] and r.get("channel") == "player" and key(r) == ident)
    def add(d):
        if (d["generation"] == end["pGeneration"] and d["frame"] and d["pose"] and
                end["pFrame"] - 12 <= d["frame"] <= end["pFrame"] + 6):
            found[d["frame"], d["wire"]] = d
    for name, rec in rows(status, [stage]):
        if rec.get("episode") != ident[-1] or rec.get("channel") != "player" or rec.get("scope") != scope or int(rec.get("hostId", 0)) != ident[4]:
            continue
        if name == stage:
            for sample in rec.values():
                if not isinstance(sample, dict):
                    continue
                role = sample.get("physical" if lane == "owner" else "partner") or {}
                add(dict(generation=role.get("generation"), frame=role.get("renderFrame"),
                         wire=rec["wireSerial"], tick=sample.get("tick"), pose=role.get("renderedXYZQuat")))
    files = list(folder.glob("*trace*.bin"))
    if scope is not None and len(files) == 1:
        for draw in trace_window(files[0], 0, 0, ident[-1], scope)["poses"]:
            add(draw)
    return sorted(found.values(), key=lambda d: (d["frame"], d["wire"]))


def sid(name):
    value = 14695981039346656037
    for byte in name.encode("ascii"):
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return value


# These strings label evidence only. The contact rule receives measurements alone.
DISPLAY_NAMES = {sid(n): n for n in (
    "switchblade-ice-pick-neck-sync", "switchblade-charge-stab-sync", "switchblade-quick-neck-stab-sync",
    "switchblade-wall-attack-enter-right-far-hit", "switchblade-quick-left-ice-pick-sync",
    "switchblade-dodge-back-attack-1-hit-inf")}
TERMINALS = {sid(n) for n in re.findall(r'Sid\("([^"]+)"\)', (
    Path(__file__).resolve().parents[2] / "src/finishing_moves.hpp").read_text())}
TERMINALS.update(map(sid, ("meatshield-abby-pistol-whip-finisher", "switchblade-quick-left-ice-pick-sync")))


def contact(p):
    dist, angle = p.get("relativeErrorMetres"), p.get("relativeErrorDegrees")
    if dist is None or angle is None:
        return None
    corroborated = (p.get("ownerSourceUs", 0) and (p.get("comparisonTickMs") or 0) > 0 and
                    0 <= p.get("targetOwnerMetres", -1) <= .30 and 0 <= p.get("targetOwnerDegrees", -1) <= 6)
    return dist <= .30 and (angle <= 15 or (angle <= 45 and corroborated))


def stages(row):
    owner = {p["wireSerial"]: p.get("draw") or {} for p in row["owner"]["phases"]}
    phases = row["copy"]["phases"]
    if len(phases) != len(row["decisions"]):
        raise ValueError("missing stage decision")
    result = []
    held = None
    armed = False
    for phase, decision in zip(phases, row["decisions"]):
        wire, move = phase["wireSerial"], phase["move"]
        p = decision.get("placement") or {}
        original = phase["decision"]
        outcome = p.get("outcome")
        if move != held:
            held = None
        action = "unchanged"
        if original == "started" and outcome in ("infected-side mismatch", "copy changed since matched owner tick",
                "already-aligned", "owner pose unavailable at matching tick"):
            admitted = contact(p)
            if admitted is False:
                held, action = move, "contact wait"
            elif admitted is None:
                action = "unmeasured contact"
            elif held is None:
                action = "keep in-place"
        elif original == "started" and outcome == "applied":
            held = None
        if held == move and action != "contact wait":
            action = "repeat waits" if original == "started" else "stream during wait"
        if original == "started" and held is None and move in TERMINALS:
            armed = True
        draw = phase.get("draw") or {}
        src = owner.get(wire) or {}
        error = difference(src.get("p"), draw.get("p")) if src.get("wire") == draw.get("wire") == wire else None
        result.append(dict(wire=wire, phase=phase["phase"], move=move, moveName=DISPLAY_NAMES.get(move),
                           original=original, placement=outcome, routing=action, armed=armed,
                           priorDrawError=result[-1]["archivedDrawError"] if result else None, archivedDrawError=error,
                           streamBodyVsOwnerDraw=difference(src.get("pBody"), src.get("p"))))
    return result


def replay(row):
    owner, copy = row["owner"], row["copy"]
    intended = row["ownerFaceToFace"] and row["lastDecision"] == "started"
    timeline = stages(row)
    disposition = "preserve archived decision"
    if any(s["routing"] == "contact wait" for s in timeline):
        disposition = "wait for contact"
    elif intended and row["placement"] == "infected-side mismatch":
        disposition = "keep start"
    elif intended and row["placement"] == "applied":
        disposition = "keep applied start"
    phases = {p["wireSerial"]: p.get("draw") or {} for p in owner.get("phases", [])}
    previous = None
    confirmed = []
    for phase, stage in zip(copy.get("phases", []), timeline):
        if not stage["armed"]:
            continue
        a = phases.get(phase["wireSerial"]) or {}
        b = phase.get("draw") or {}
        diff = difference(a.get("p"), b.get("p"))
        if not diff or not a.get("pFrame") or not b.get("pFrame") or not b.get("tick"):
            continue
        curr = a["pFrame"], b["pFrame"], b["tick"], diff["degrees"]
        if previous:
            od, cd, ms = (curr[i] - previous[i] for i in range(3))
            if od <= 0 or cd <= 0 or ms <= 0:
                continue
            if ms <= 50 and min(curr[3], previous[3]) > 100:
                confirmed.append([previous, curr])
        previous = curr
    detail = {}
    end_error = landmarks(owner, copy)["end"]["player"]
    if timeline and timeline[-1]["armed"] and end_error and end_error["degrees"] > 100:
        detail = {lane: detail_draws(row, lane) for lane in ("owner", "copy")}
        owner_by_wire = {}
        for d in detail["owner"]:
            if d["frame"] <= owner["release"]["pFrame"]:
                owner_by_wire[d["wire"]] = d
        previous = None
        for d in sorted(detail["copy"], key=lambda x: x["frame"]):
            o = owner_by_wire.get(d["wire"])
            if not o or d["frame"] > copy["release"]["pFrame"]:
                continue
            value = difference(o["pose"], d["pose"])
            if value is None:
                continue
            curr = o["frame"], d["frame"], d["tick"], value["degrees"]
            if previous and 0 < curr[0]-previous[0] and 0 < curr[1]-previous[1] and 0 < curr[2]-previous[2] <= 50 and min(curr[3],previous[3]) > 100:
                confirmed.append([previous, curr])
            previous = curr
    end_handback = None
    if confirmed:
        at = min(pair[1][1] for pair in confirmed)
        for stage, phase in zip(timeline, copy["phases"]):
            frame = (phase.get("draw") or {}).get("pFrame")
            if stage["armed"] and frame and frame >= at:
                stage["routing"] = "hand back on draw" if frame == at else "stream after handback"
        disposition = "hand back on confirmed draws"
        end = copy["release"]
        if at == end.get("pFrame") and at > max(((p.get("draw") or {}).get("pFrame") or 0 for p in copy["phases"]), default=0):
            end_handback = dict(wire=end["wire"], phase=timeline[-1]["phase"], move=timeline[-1]["move"],
                                moveName=timeline[-1]["moveName"], original="signed END", routing="hand back on END draw",
                                priorDrawError=timeline[-1]["archivedDrawError"], archivedDrawError=end_error,
                                streamBodyVsOwnerDraw=None)
    return {"identity": row["identity"], "observer": row["observer"], "original": row["lastDecision"],
            "placement": row["placement"], "intended": intended, "flip": row["flip"], "decision": disposition,
            "stages": timeline, "endHandback": end_handback, "confirmedSignedDraws": confirmed, "detail": detail, "landmarks": landmarks(owner, copy)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cohort", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--landmarks-only", action="store_true",
                        help="join entry, contact, END and first free draws from a new finisher_archive cohort")
    args = parser.parse_args()
    data = json.loads(args.cohort.read_text(encoding="utf-8"))
    if args.landmarks_only:
        measured = [{"identity": r["identity"], "observer": r["observer"],
                     "landmarks": landmarks(r["owner"], r["copy"])} for r in data["rows"]]
        args.output.write_text(json.dumps(measured, indent=2, allow_nan=False), encoding="utf-8")
        return
    rows = [replay(r) for r in data["rows"]]
    scoped = [r for r in rows if r["intended"] and r["placement"] in
              ("applied", "infected-side mismatch", "retained-native-attachment")]
    from finisher_archive import key
    rule_file = args.cohort.with_name("rule-replay.json")
    protected = { (key(r["identity"]), r["observer"]) for r in
                  json.loads(rule_file.read_bytes())["results"] if r["protected"] }
    for r in rows:
        r["protectedFight"] = (key(r["identity"]), r["observer"]) in protected
        if r["protectedFight"] and r["decision"] != "preserve archived decision":
            raise ValueError(f"physical fight changed: {r['identity']}")
    counts = Counter((r["observer"], r["decision"]) for r in rows)
    changed = [dict(identity=r["identity"], observer=r["observer"], **stage) for r in rows for stage in r["stages"]
               if stage["routing"] not in ("unchanged", "keep in-place", "unmeasured contact")]
    changed.extend(dict(identity=r["identity"], observer=r["observer"], **r["endHandback"]) for r in rows if r["endHandback"])
    # Older projections predate pBody. Recover only changed wires from the original closed status files.
    from archive_rows import rows as archived
    from finisher_archive import ACTION
    sources = {}
    for stage in changed:
        ident = key(stage["identity"])
        original = next(r for r in data["rows"] if key(r["identity"]) == ident and r["observer"] == stage["observer"])
        side = original["owner"]
        path = Path(side["source"]) / side["side"] / side["file"]
        sources.setdefault(path, {})[ident, stage["wire"]] = stage
    for path, needed in sources.items():
        for _, rec in archived(path, [ACTION]):
            if not rec.get("owner") or rec.get("channel") != "player":
                continue
            for phase in [*rec.get("phases", []), rec.get("release") or {}]:
                stage = needed.get((key(rec), phase.get("wireSerial")))
                if stage is not None:
                    actor = (phase.get("sample") or {}).get("physical") or {}
                    stage["streamBodyVsOwnerDraw"] = difference(actor.get("bodyXYZQuat"), actor.get("renderedXYZQuat"))
    for r in rows:
        for stage in r["stages"]:
            item = next((x for x in changed if x["identity"] == r["identity"] and x["observer"] == r["observer"] and x["wire"] == stage["wire"]), None)
            if item:
                stage["streamBodyVsOwnerDraw"] = item["streamBodyVsOwnerDraw"]
    def extent(values):
        values = [v["degrees"] for v in values if v is not None]
        return [min(values), max(values)] if values else None
    good = [r for r in scoped if not r["flip"]]
    report = {"cases": len(rows), "protectedFights": len(protected), "seats": dict(Counter(r["observer"] for r in rows)),
              "decisions": {" / ".join(k): v for k, v in sorted(counts.items())},
              "eligible": len(scoped), "releaseGood": len(good), "totalStages": sum(len(r["stages"]) for r in rows),
              "goodRanges": [{"episode": r["identity"]["episode"], "observer": r["observer"],
                  "phases": extent(s["archivedDrawError"] for s in r["stages"]), "release": r["landmarks"]["end"]["player"]} for r in good],
              "goodPhaseDegrees": extent(s["archivedDrawError"] for r in good for s in r["stages"]),
              "goodReleaseDegrees": extent(r["landmarks"]["end"]["player"] for r in good),
              "changedStages": changed, "rows": rows}
    refused = {s["identity"]["episode"] for s in changed if s["routing"] == "contact wait"}
    if len(rows) != 181 or len(protected) != 17 or refused != {119,344,381,584} or report["totalStages"] != 1542:
        raise ValueError(f"stage coverage or direct wait regression: {refused}")
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k not in ("rows", "changedStages", "goodRanges")}, indent=2))


if __name__ == "__main__":
    main()

