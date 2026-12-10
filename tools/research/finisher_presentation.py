"""Replay archived, joined finisher observations. Inputs use the r361 cohort schema."""
import argparse
import json
import math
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
        result[name] = {role: difference(a.get(k), b.get(k)) for role, k in (("player", "p"), ("infected", "i"))}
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


def replay(row):
    owner, copy = row["owner"], row["copy"]
    disposition = "preserve archived decision"
    intended = row["ownerFaceToFace"] and row["lastDecision"] == "started"
    if intended and row["placement"] == "infected-side mismatch":
        p = next(d["placement"] for d in reversed(row["decisions"]) if d.get("placement"))
        dist, angle = p.get("relativeErrorMetres"), p.get("relativeErrorDegrees")
        if dist is not None and angle is not None:
            disposition = "wait for contact" if dist > .30 or angle > 15 else "keep start"
    elif intended and row["placement"] == "applied":
        disposition = "keep applied start"
    phases = {p["wireSerial"]: p.get("draw") or {} for p in owner.get("phases", [])}
    previous = None
    confirmed = []
    for phase in copy.get("phases", []):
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
            if cd <= 3 and ms <= 50 and min(curr[3], previous[3]) > 100:
                confirmed.append([previous, curr])
        previous = curr
    detail = {}
    if intended and row["placement"] == "retained-native-attachment" and row["flip"]:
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
            if previous and 0 < curr[0]-previous[0] and 0 < curr[1]-previous[1] <= 3 and 0 < curr[2]-previous[2] <= 50 and min(curr[3],previous[3]) > 100:
                confirmed.append([previous, curr])
            previous = curr
    if intended and row["placement"] == "retained-native-attachment" and confirmed:
        disposition = "hand back on confirmed draws"
    return {"identity": row["identity"], "observer": row["observer"], "original": row["lastDecision"],
            "placement": row["placement"], "intended": intended, "flip": row["flip"], "decision": disposition,
            "confirmedSignedDraws": confirmed, "detail": detail, "landmarks": landmarks(owner, copy)}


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
    report = {"cases": len(rows), "protectedFights": len(protected), "seats": dict(Counter(r["observer"] for r in rows)),
              "decisions": {" / ".join(k): v for k, v in sorted(counts.items())},
              "eligible": len(scoped), "historicallyGood": sum(not r["flip"] for r in scoped),
              "goodCasesChanged": [r["identity"] for r in scoped if not r["flip"] and
                                   (r["decision"].startswith("wait") or r["confirmedSignedDraws"])],
              "rows": rows}
    decisions = {d: {r["identity"]["episode"] for r in rows if r["decision"] == d}
                 for d in ("wait for contact", "keep start", "hand back on confirmed draws")}
    if (len(rows) != 181 or len(protected) != 17 or report["goodCasesChanged"] or
            sum(r["decision"] == "keep applied start" for r in rows) != 8 or
            decisions["wait for contact"] != {119, 344, 584} or decisions["keep start"] != {101, 125} or
            decisions["hand back on confirmed draws"] != {371}):
        raise ValueError("r361 finisher control cohort changed")
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "rows"}, indent=2))


if __name__ == "__main__":
    main()

