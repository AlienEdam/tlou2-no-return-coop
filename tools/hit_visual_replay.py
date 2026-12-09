"""Replay physical r348 contacts through the r356 owner, authenticated wire and presentation callback."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
import math
from pathlib import Path
import subprocess

LEDGER = "336b19ff39a3c6b96557af7a3c063acf6bc8f6e0ea21dee6b56d05f305ba5e63"


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def scope(row):
    return tuple(row[k] for k in ("hostBoot", "guestBoot", "run", "encounter", "spawner", "occurrence", "hostEnemy", "guestEnemy"))


def component(out):
    f = out["fields"]
    if out["kind"] == "blood":
        assert f["kind"] == "blood-emitter" and f["parameters"] is None and f["face"] is None
        return [1, f["group"], f["material"], f["mesh"], f["effectClass"], f["noMesh"], f["amount"], f["scale"], *f["point"], *f["rotation"]]
    return [0, f["woundResource"], f["woundTable"], f["weapon"], f["regionJoint"], f["regionPlan"],
            f["changedRegions"], f["result"], int(f["secondary"]), int(f["relativePoint"] is not None), *f["regionLevels"],
            *(f["relativePoint"] or []), *(f["relativeDirection"] or [])]


def close(a, b, tolerance=0.000002):
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(close(a[k], b[k], tolerance) for k in a)
    if isinstance(a, list):
        return len(a) == len(b) and all(close(x, y, tolerance) for x, y in zip(a, b))
    if isinstance(a, float) or isinstance(b, float):
        return math.isclose(a, b, rel_tol=0, abs_tol=tolerance)
    return a == b


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("ledger", "sessions", "exe", "out"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    assert digest(args.ledger) == LEDGER
    ledger = json.loads(args.ledger.read_bytes())
    history, physical = {}, {}
    for launch in ledger["launches"]:
        for seat in ("host", "guest"):
            m = launch[seat]
            source = args.sessions / launch["session"] / m["seat"] / m["status"]
            assert digest(source) == m["statusSha256"]
            status = json.loads(source.read_bytes())
            history[launch["launch"], seat] = status["enemyWoundEffects"]["history"]
            physical[launch["launch"], seat] = status["gunshotTrace"]["contacts"]
    args.out.mkdir(parents=True, exist_ok=True)
    src, dest = args.out / "physical-hits.tsv", args.out / "presented.jsonl"
    lines = []
    for n, c in enumerate(ledger["contacts"]):
        h = c["contact"]
        same = [x for x in physical[c["launch"], c["shooter"]] if x["id"] == h["id"] and
                x["generation"] == h["generation"] and x["tick"] == h["tick"]]
        assert len(same) == 1
        hp = c["observerHealth"]
        if hp is not None:
            assert hp["serial"] == h["hitSerial"]
            prefix = c["shooter"]
            assert (hp[prefix + "BeforeHp"], hp[prefix + "AfterHp"]) == (h["beforeHp"], h["afterHp"])
        elif c["hpClass"] != "unknown":
            dispatch = c["physicalDispatch"]
            assert dispatch and dispatch["tick"] == h["tick"] and dispatch["generation"] == h["generation"]
            assert (dispatch["hpBefore"], dispatch["hpAfter"]) == (h["beforeHp"], h["afterHp"]) and h["hitSerial"]
        else:
            assert not h.get("hitSerial") and not c["outputs"]
        fields = [n, *c["target"], int(c["shooter"] == "host"), h["generation"], h.get("hitSerial", 0), h["id"], h["tick"],
                  h["shooter"], h["shooterGeneration"], 2 if c["launch"] == "humans" else 1, h["weapon"],
                  (c["physicalDispatch"] or {}).get("joint", 0), h.get("beforeHp") or 0, h.get("afterHp") or 0, *h["point"], *h["ray"],
                  len(c["outputs"])]
        for out in c["outputs"]:
            fields.extend(component(out))
        lines.append(" ".join(map(str, fields)))
    src.write_text("\n".join(lines) + "\n", encoding="ascii")
    subprocess.run([str(args.exe.resolve()), "hit-visual-replay", str(src), str(dest)], check=True)
    observed = defaultdict(list)
    calls = {}
    for line in dest.read_text().splitlines():
        row = json.loads(line)
        if "issued" in row:
            assert row["index"] not in calls
            calls[row["index"]] = row["issued"]
        else:
            observed[row["index"]].append(row)
    sources = set()
    counts, classes = Counter(), defaultdict(Counter)
    named, details = [], []
    for n, c in enumerate(ledger["contacts"]):
        h = c["contact"]
        bucket = c["hpClass"]
        partner = "host" if c["shooter"] == "guest" else "guest"
        remote = history[c["launch"], partner]
        rows = sorted(observed[n], key=lambda r: r["ordinal"])
        assert [r["ordinal"] for r in rows] == list(range(len(rows))) and calls[n] == len(rows)
        expected = []
        for out in c["outputs"]:
            hits = [r for r in remote if r["stage"] == "presented" and r["serial"] == out["serial"]
                    and r["hostShot"] == (c["shooter"] == "host") and tuple(c["target"]) == scope(r)
                    and r["hash"] == out["hash"] and r["kind"] == int(out["kind"] == "blood")]
            assert len(hits) == 1 and hits[0]["localGeneration"] == out["observerGeneration"]
            token = c["launch"], partner, scope(hits[0]), out["serial"], out["hash"]
            assert token not in sources
            sources.add(token)
            expected.append((hits[0]["kind"], hits[0]["effect"]))
        if bucket != "unknown" and not any(kind == 1 for kind, _ in expected):
            expected.append((2, None))
        assert [r["kind"] for r in rows] == [k for k, _ in expected], (n, expected, rows)
        stratum = f"{c['shooter']}-{'human' if c['launch']=='humans' else 'infected'}-{bucket}"
        counts[bucket] += 1
        for r, (kind, fields) in zip(rows, expected):
            assert close(fields, r["fields"])
            assert r["hpBefore"] == r["hpAfter"] == h["afterHp"] and r["weapon"] == h["weapon"]
            assert r["serial"] == h["hitSerial"] and r["family"] == (2 if c["launch"] == "humans" else 1)
            assert close(r["point"], h["point"], .00003) and close(r["ray"], h["ray"], .000002)
            label = ("stockInjury", "stockBlood", "burstRequest", "maskRequest")[kind]
            counts[label] += 1
            classes[stratum][label] += 1
        if c["launch"] == "long-host" and c["shooter"] == "guest" and (c["target"][2], h["hitSerial"]) in ((1, 11), (1, 26), (2, 22)):
            assert bucket == "lethal" and [x["kind"] for x in rows] == [2]
            named.append([c["target"][2], h["hitSerial"]])
        if bucket == "nonlethal":
            assert [x["kind"] for x in rows] == [2]
        classes[stratum]["contacts"] += 1
        details.append(dict(index=n, launch=c["launch"], shooter=c["shooter"], target=c["target"], serial=h["hitSerial"],
                            hpClass=bucket, presentedKinds=[r["kind"] for r in rows], originalObserverHashes=[o["hash"] for o in c["outputs"]]))
    assert len(calls) == len(ledger["contacts"]) == 64 and counts["nonlethal"] == 24 and counts["unknown"] == 6
    assert counts["stockInjury"] == counts["stockBlood"] == 35 and len(sources) == 70
    assert counts["burstRequest"] == 33 and counts["maskRequest"] == 0 and sorted(named) == [[1,11],[1,26],[2,22]]
    expected_issues = len(sources) + counts["burstRequest"]
    assert sum(calls.values()) == expected_issues
    result = dict(passed=True, gameplayMeasured=False, ledgerSha256=LEDGER, executableSha256=digest(args.exe),
                  fixtureSha256=digest(src), outputSha256=digest(dest), summaries=counts, strata=classes, namedLethals=named,
                  peerStockComponents=len(sources), extraIssues=sum(calls.values())-expected_issues, numericHpChanges=0,
                  damageEntrypointsAvailableToPresenter=0, contacts=details,
                  placement="World contact projected through a translated identity-pose fixture. Historical joint pose and GPU pixels are unavailable.",
                  stockComparison="All peer-journal fields compared; original unlogged native bits and sub-decimal float precision are unavailable.")
    (args.out / "hit-visual-replay.json").write_text(json.dumps(result, indent=2) + "\n")
    print("PASS r356 64 physical contacts, 70 peer-witnessed stock components, 33 burst requests, zero unwitnessed masks, 24 survivors, three named lethal misses, zero extra issues or HP changes")


if __name__ == "__main__":
    main()
