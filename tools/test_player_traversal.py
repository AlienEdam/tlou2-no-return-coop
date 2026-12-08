"""Exercise the compiled player root journals against independent two-seat draws."""
from collections import defaultdict
from copy import deepcopy
import json
from pathlib import Path
import sys

from player_traversal import Clocks, compare, score


def run(folder):
    # Only the clocks are synthetic here. The C++ fixture wrote the two independent
    # movement files via Journal::Open, the native-entry marker and post-attachment.
    clocks = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    for seat, host, pid in (("LAN",True,20),("PC1",False,40)):
        rows = []
        for n in range(25):
            guest, owner = 2_499_000+n*2_000_000, 1_000_000+n*2_000_000
            at = owner if host else guest+2000
            clocks[1,1][guest][host].append((at,1))
            rows.append([17,29,1,1,guest,at,int(host),1])
        (folder/seat/f"NoReturnStandalone.enemy-motion.{pid}.1234.jsonl").write_text(
            json.dumps(dict(v=1,batch=1,clocks=rows))+"\n",encoding="utf-8")
    mapping = Clocks(clocks)
    docs = {role:json.loads((folder/seat/"NoReturnStandalone.movement.json").read_bytes())
            for role,seat in (("host","LAN"),("guest","PC1"))}
    def inspect(data=docs, timing=mapping):
        return {r["owner"]:r for r in compare(data,timing)["episodes"]}
    def copied_heights(data):
        d = data["guest"]["playerTraversal"]
        return [r for r in d["spans"] if not d["subjects"][r[0]][7]]
    original = score(folder)
    cases = {r["owner"]:r for r in original["episodes"]}
    assert original["outcome"] == original["vaultOutcome"] == "fail" and original["vaultEntries"] == 1
    assert cases["host"]["outcome"] == "fail" and abs(cases["host"]["peakGapM"]-.9)<1e-5
    assert cases["host"]["blockedHigherOwnerDraws"] and cases["host"]["observerGateDraws"]["held"] == 39
    decision = cases["host"]["worst"]["observerDecision"]
    assert decision["gate"] == "held" and decision["collisionRequestedY"] == decision["collisionAfterY"] == 4.
    assert cases["guest"]["outcome"] == "pass" and abs(cases["guest"]["peakGapM"]-.025)<1e-5

    assert docs["host"]["playerTraversal"]["stockEntries"] == {"vault":1,"clamber":0,"unclassified":0}
    assert docs["guest"]["playerTraversal"]["stockEntries"] == {"vault":0,"clamber":1,"unclassified":0}
    only_climbs = deepcopy(docs)
    only_climbs["host"]["playerTraversal"]["episodes"].clear()
    assert compare(only_climbs,mapping)["outcome"] == "pass"
    assert compare(only_climbs,mapping)["vaultOutcome"] == "unmeasured"
    one_vault = only_climbs["guest"]["playerTraversal"]["episodes"][0]
    one_vault["action"] = "stock vault"
    assert compare(only_climbs,mapping)["vaultOutcome"] == "pass"
    only_climbs["guest"]["playerTraversal"]["missedCallbacks"] = 1
    assert compare(only_climbs,mapping)["vaultOutcome"] == "unmeasured"
    only_climbs["guest"]["playerTraversal"]["missedCallbackTimesUs"] = [2_500_000+40*20_000]
    assert compare(only_climbs,mapping)["vaultOutcome"] == "unmeasured"
    only_climbs["guest"]["playerTraversal"]["missedCallbackTimesUs"] = [2_500_000+2100*20_000]
    assert compare(only_climbs,mapping)["vaultOutcome"] == "pass"
    only_climbs["guest"]["playerTraversal"]["missedCallbacks"] = 0
    only_climbs["guest"]["playerTraversal"]["missedCallbackTimesUs"] = []
    one_vault["action"] = "unclassified stock traversal"
    assert compare(only_climbs,mapping)["vaultOutcome"] == "unmeasured"

    poison = deepcopy(docs)
    for doc in poison.values():
        for r in doc["playerTraversal"]["spans"]:
            r[10:13] = [600.,-400.,99.]
    for role,row in inspect(poison).items():
        assert row["outcome"] == cases[role]["outcome"] and row["peakGapM"] == cases[role]["peakGapM"]

    hidden = deepcopy(docs)
    for r in copied_heights(hidden):
        r[13] = None
    assert inspect(hidden)["host"]["outcome"] == "unmeasured"
    broken = deepcopy(docs)
    for s in broken["guest"]["playerTraversal"]["subjects"]:
        if not s[7]:
            s[4] += 1
    assert inspect(broken)["host"]["outcome"] == "unmeasured"
    assert all(r["outcome"] == "unmeasured" for r in inspect(timing=Clocks({})).values())
    gap = deepcopy(clocks)
    for sent in list(gap[1,1]):
        if 2_499_000 < sent < 10_499_000:
            del gap[1,1][sent]
    assert inspect(timing=Clocks(gap))["guest"]["outcome"] == "unmeasured"

    timing_gap = deepcopy(docs)
    d = timing_gap["host"]["playerTraversal"]
    for r in d["spans"]:
        if not d["subjects"][r[0]][7] and r[1] == 40:
            r[13] = None
    assert inspect(timing_gap)["guest"]["outcome"] == "unmeasured"
    different = deepcopy(docs)
    different["host"]["playerTraversal"]["hostBoot"] = "18"
    try:
        inspect(different)
    except ValueError:
        pass
    else:
        raise AssertionError("accepted unrelated paired sessions")
    assert compare({"host":{},"guest":{}},mapping)["outcome"] == "unmeasured"
    (folder/"scores.json").write_text(json.dumps(original,indent=2)+"\n",encoding="utf-8")
    print("PASS r333 traversal heights compare independent physical and observer draws within 0.15 m on both seats")


if __name__ == "__main__":
    run(Path(sys.argv[1]))
