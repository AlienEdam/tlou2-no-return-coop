"""Check the compiled option matrix and independent observers in isolated fixture processes."""
import json
import subprocess
import sys
from pathlib import Path


def main(exe, output):
    output.mkdir(exist_ok=True, parents=True)
    subprocess.run([exe, "startup-defaults", Path(__file__).resolve().parents[1]], check=True)
    matrix = {}
    # Isolate timing and lookup. Either human motion path can change the human playback clock.
    for timing in ("newest", "matched"):
        for lookup in ("strict", "stock"):
            ini = output / f"{timing}-{lookup}.ini"
            ini.write_text(f"[NoReturnCoop]\nHostMotionTiming={timing}\nHumanClipLookup={lookup}\nHumanHostMotion=0\nHumanFreeMotion=0\n", encoding="ascii")
            log = subprocess.check_output([exe, "combined-replay", str(ini)], text=True)
            assert f"combined INI {timing} {lookup}" in log
            rows = [s for s in log.splitlines() if s.startswith("combined replay ")]
            assert len(rows) == (3 if timing == "matched" else 2)
            matrix[f"{timing}-{lookup}"] = rows
    # An omitted human option is the shipped all-state mode even with legacy infected settings.
    ini = output / "human-default.ini"
    ini.write_text("[NoReturnCoop]\nHostMotionTiming=newest\nHumanClipLookup=strict\n", encoding="ascii")
    log = subprocess.check_output([exe, "combined-replay", str(ini)], text=True)
    rows = [line for line in log.splitlines() if line.startswith("combined replay ")]
    assert len(rows) == 3 and all("words 10" in line for line in rows)
    assert "matched stock human partial 1" in rows[-1]
    matrix["human-default"] = rows
    (output / "replay-matrix.json").write_text(json.dumps(matrix, indent=2) + "\n")
    print("PASS r366 compiled replay of all four timing and lookup settings with held and partial endpoints", flush=True)
    for family in ("human", "infected"):
        receipt = output / f"transform-{family}.json"
        subprocess.run([exe, "combined-writer", family, str(receipt)], check=True)
        data = json.loads(receipt.read_bytes())
        assert (data["stockCalls"], data["return"], data["lastError"]) == (1, 0x6543, 913)
        corpse, = data["corpse"]["rows"]
        assert corpse["jumpFrame"] == corpse["deadFrame"] == 21
        writes = [w for batch in data["batches"] for w in batch["writes"]]
        stores = [w for batch in data["batches"] for w in batch.get("humanMeleeTrace", {}).get("stores", [])]
        assert len(writes) == 1 and writes[0][8:10] == [[1, 0, 0], [4, 0, 0]], family
        assert corpse["firstObservedWriter"]["before"] == writes[0][8]
        assert corpse["firstObservedWriter"]["after"] == writes[0][9]
        assert len(stores) == int(family == "human"), family
        if stores:
            assert stores[0][15:17] == writes[0][8:10]
    print("PASS r366 shared transform observers record each eligible write once and preserve the stock result and last-error")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))

