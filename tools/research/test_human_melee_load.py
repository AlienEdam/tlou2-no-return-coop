"""Audit the serialized production hook workload against the stock fixture schedule."""
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

from read_human_melee_trace import ACTION, WRITER, DROPS, Evidence


def batches(path):
    with path.open(encoding="utf-8") as stream:
        for line in stream:
            yield json.loads(line)["humanMeleeTrace"]


def run(path):
    stats = json.loads(path.read_bytes())
    humans, frames = stats["humans"], stats["frames"]
    assert (humans, stats["producerThreads"], stats["hz"], frames) == (10, 10, 64, 3840)
    assert stats["drains"] > 1 and stats["wallSeconds"] >= 60
    assert stats["writerCalls"] == humans * frames * 4 and stats["drawCalls"] == humans * frames
    assert stats["stockSelections"] == stats["stockHits"] == stats["stockEnds"] == frames // 8
    assert 0 < stats["longestAttemptNs"] <= stats["longestHookSyncNs"] <= stats["longestWholeHookNs"]
    evidence = Evidence()
    stores, events, actions = Counter(), Counter(), defaultdict(list)
    by_frame, classes = Counter(), Counter()
    collisions = 0
    for batch in batches(Path(str(path) + ".jsonl")):
        assert batch["v"] == 2
        evidence.read_losses(batch, "host")
        collisions += batch["collisions"]
        for event in batch["events"]:
            actions[event["call"]].append(event)
            events[event["event"]] += 1
        for store in batch["stores"]:
            life = tuple(store[0])
            assert len(life) == 8 and all(life[:5] + life[6:])
            assert store[7] == store[8] and 0 < store[9] <= store[10] and store[15] != store[16]
            by_frame[life, store[7], bool(store[13])] += 1
            stores[life] += 1
    assert len(stores) == humans and all(0 < n <= 2 for n in by_frame.values())
    drops = evidence.drops["host"]
    losses = evidence.losses["host"]
    actual_stores = sum(stores.values())
    missing_stores = stats["writerCalls"] - actual_stores
    assert 0 <= missing_stores <= sum(l["count"] for l in losses if l["scope"] & WRITER), (actual_stores, drops)
    windows = [tuple(map(int,line.split())) for line in Path(str(path) + ".frames").read_text().splitlines()]
    assert len(windows) == frames and all(0 < lo <= hi for lo,hi in windows)
    available = [[l, l["count"]] for l in losses if l["scope"] & WRITER]
    for life in stores:
        for i, (lo, hi) in enumerate(windows):
            missing = 4 - by_frame[life,i+21,False] - by_frame[life,i+21,True]
            for _ in range(missing):
                for remaining in available:
                    loss, count = remaining
                    if count and loss["life"] in (life,None) and loss["firstUs"] <= hi and lo <= loss["lastUs"]:
                        remaining[1] -= 1
                        break
                else:
                    raise AssertionError(("unaccounted stock store", life, i+21))
    for call, rows in actions.items():
        assert call and len({tuple(e["life"]) for e in rows}) == 1
        life = tuple(rows[0]["life"])
        first_frame = min(e["frame"] for e in rows)
        start = ((first_frame - 21) // 8) * 8
        lo, hi = windows[start][0], windows[start + 3][1]
        expected = {"entry": 1, "return": 1, "clip": 2, "alignment": 2, "firstDraw": 2, "contact": 1, "release": 1}
        count = Counter(e["event"] for e in rows)
        assert all(count[k] <= n for k,n in expected.items()), (call, count)
        if any(count[k] < n for k,n in expected.items()):
            assert list(evidence.losses_for("host", ACTION, life, lo, hi, call)), (call, life, count)
        classes[life] += count["entry"]
    assert len(classes) == humans and all(n == 48 for n in classes.values()), classes
    assert events["entry"] == events["return"] == stats["stockSelections"]
    control = list(batches(Path(str(path) + ".ended.jsonl")))
    end_rows = [e for b in control for e in b["events"]]
    ends = [e for e in end_rows if e["event"] == "ended"]
    assert len({e["call"] for e in ends}) == 4 and {e["reason"] for e in ends} == {
        "stock controller ended the action", "actor generation retired", "actor rig retired", "roster confirmed human death"}
    assert all(e["event"] != "firstDraw" for e in end_rows) and not any(any(b["drops"]) for b in control)
    assert stats["pairedRounds"] == 9 and stats["lookupCallsPerRound"] == 400000
    assert all(v["stockNs"] > 0 and v["detourNs"] > 0 for v in stats["lookup"])
    stats["captured"] = dict(stores=actual_stores, missingStores=missing_stores, events=dict(events),
                             lives=humans, storeFrames=len({f[:2] for f in by_frame}), collisions=collisions,
                             drops={k: drops[k] for k in DROPS},
                             unattributed=sum(l["count"] for l in losses if not l["life"]),
                             expectedEndings=[e["reason"] for e in ends])
    stats["exampleFrame"] = dict(exactCalls=128, tableCalls=128,
                                 addedUs=128 * sum(v["pairedAddedNs"] for v in stats["lookup"]) / 1000)
    path.write_text(json.dumps(stats, indent=2) + "\n", encoding="utf-8")
    print("PASS r365 concurrent native hooks account for ten humans at 64 fps for 60 seconds")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
