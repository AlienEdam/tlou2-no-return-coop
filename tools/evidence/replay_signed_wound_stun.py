"""Replay r441 receiver windows with explicit assumptions and verify the retail call chain."""
import argparse
import hashlib
import json
import struct
import subprocess
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names


def retail_proof(path):
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest != "5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31":
        raise ValueError("unexpected retail executable")
    pe = struct.unpack_from("<I", data, 60)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    size = struct.unpack_from("<H", data, pe + 20)[0]
    sections = [struct.unpack_from("<8sIIII", data, pe + 24 + size + 40*i) for i in range(count)]

    def at(rva, length):
        for _, _, start, rawsize, offset in sections:
            if start <= rva and rva + length <= start + rawsize:
                return data[offset + rva - start:offset + rva - start + length]
        raise ValueError(f"unmapped RVA {rva:x}")

    slots = {
        "physical selector": (0x2d20ff8, 0x1f0, 0xec6aa0),
        "participant cache": (0x2d20ff8, 0xb0, 0xec5de0),
        "infected ordinary heap eligibility": (0x2b9e658, 0xbb8, 0x1d53dd0),
        "infected authored action": (0x2b9e658, 0xe98, 0x4d1cc0),
        "infected scene targetability": (0x2b9e658, 0x1728, 0x59acf0),
        "native stun query": (0x2bbe690, 0x128, 0x601ca0),
        "descriptor timing": (0x2bbe690, 0x170, 0x601b00),
        "native stun operation": (0x2bbe690, 0x1c0, 0x605d50),
    }
    for name, (table, slot, routine) in slots.items():
        if struct.unpack("<Q", at(table + slot, 8))[0] != 0x140000000 + routine:
            raise ValueError(name)
    calls = {
        "validate cached participants": (0xec5e17, 0xedcb90),
        "cached action event veto": (0xec6af3, 0xedc400),
        "read prepared winner": (0xec6b54, 0xebec40),
        "copy winner descriptor": (0xec6b7a, 0xe36eb0),
        "produce ranked result": (0xebcf57, 0xebd160),
        "heap authored role count": (0xebe358, 0xef0d20),
        "evaluate local target record": (0xebe56b, 0xebed00),
        "relation table": (0xebede5, 0x95e8c0),
        "team fallback": (0xebee60, 0x1c8f750),
        "segment obstruction": (0xebf368, 0x1254120),
        "native stun subtype": (0x605df5, 0x1d53e30),
    }
    for name, (site, routine) in calls.items():
        code = at(site, 5)
        if code[0] != 0xe8 or site + 5 + struct.unpack_from("<i", code, 1)[0] != routine:
            raise ValueError(name)
    windows = {
        "Npc class filter": (0x4fb010, 45),
        "query-ready publication": (0xebcf3a, 62),
        "subtype and prioritized target rules": (0xebeedb, 81),
        "targetability producer": (0x4ed160, 0x13e),
        "authored action and local relationship vetoes": (0xebef2c, 0x2cc),
        "rank and winner copy": (0xebe56b, 0x239),
        "registered npc-stun wrapper": (0x64c570, 0x10e),
        "stock NPC stun operation": (0x605d50, 373),
        "wound chooser writes infinite sentinel and authored flags": (0x606b4d, 0x42b),
        "stock deadline expiry": (0x607510, 0x52),
        "final native timing and range": (0xec54b4, 0x55),
    }
    return {"sha256": digest, "virtualSlots": slots, "directCalls": calls,
            "regions": {name: {"rva": hex(rva), "bytes": length, "sha256": hashlib.sha256(at(rva, length)).hexdigest()}
                        for name, (rva, length) in windows.items()}}


def wound_rows(value):
    if isinstance(value, dict):
        if "firstWoundControl" in value and "witness" in value:
            yield value
        else:
            for nested in value.values():
                yield from wound_rows(nested)
    elif isinstance(value, list):
        for nested in value:
            yield from wound_rows(nested)


def replay(args):
    proof = retail_proof(args.retail)
    presses = json.loads(args.presses.read_bytes())
    cases, fields = [], []
    for seat, ordinals in (("LAN", range(207, 212)), ("PC1", (437, 438))):
        status = json.loads((recording_names.recorded(args.session / seat / "NoReturnCoop.status.json")).read_bytes())
        wounds = list(wound_rows(status))
        for ordinal in ordinals:
            press, = (row for row in presses[seat]["presses"] if row["ordinal"] == ordinal)
            ref, = press["witnesses"] or press["afterWoundInSameFinderSpan"]
            life = ref["life"]
            row, = (w for w in wounds if all(w.get(k) == v for k, v in life.items()) and
                    w["serial"] == ref["wound"] and w["hostSeat"] == (seat == "LAN") and
                    w["witness"]["nativeStun"] == 2 and w["local"]["generation"] == ref["generation"])
            w = row["witness"]
            start, end = ref["observerWindow"]
            if press["finder"]["finderEarlyExit"] != "controller target lookup returned empty":
                raise ValueError("unexpected baseline finder outcome")
            if row["firstWoundControl"] not in ("ordinary", "single infected performer"):
                raise ValueError("archive native request would yield to occupied actor")
            fields.append((int(seat == "LAN"), ordinal, press["tick"], row["witnessReceivedTick"],
                           row["layerBeganTick"], end, w["firstEvaluatedTick"], w["onsetTick"], w["firstEvaluatedFrame"],
                           w["candidateSymbol"], life["hostId"], life["spawner"], life["hostBoot"], life["guestBoot"],
                           w["generation"], ref["generation"], row["serial"], w["candidateIndex"], w["candidates"],
                           int(row["startedOnSolo"]), w["firstPhase"]))
            cases.append({"seat": seat, "ordinal": ordinal, "tick": press["tick"], "receipt": row["witnessReceivedTick"],
                          "window": [start, end], "exitReason": row["lastWoundControl"], "wound": row["serial"],
                          "copyAtPress": ref.get("signedStunCopy"), "baselineStockOption": False,
                          "actualPostFixStockOption": None, "withinVisualWindow": start <= press["tick"] < end})
    args.output.mkdir(parents=True, exist_ok=True)
    fixture = args.output / "native-window-input.txt"
    fixture.write_text("".join(" ".join(map(str, row)) + "\n" for row in fields))
    lines = subprocess.check_output([args.fixture, "stun-native-window-archive", fixture], text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("fixture omitted a press")
    for case, line in zip(cases, lines):
        ordinal, classes, active = map(int, line.split())
        if ordinal != case["ordinal"] or classes != bin(0x181e00).count("1") or active != classes * case["withinVisualWindow"]:
            raise ValueError(f"unexpected signed window result for {ordinal}")
        case["testedOneBitStunClasses"] = classes
        case["nativeWindowInScenario"] = bool(active)
    result = {"retail": proof, "fixtureSha256": hashlib.sha256(args.fixture.read_bytes()).hexdigest(),
              "scenario": "Use observed visual window as native duration, clear receiver, zero transit and accepting NPC. Raw owner flags, native deadline and search scene were not archived.",
              "cases": cases}
    (args.output / "native-replay.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"PASS {len(cases)} recorded presses, four conditional native windows, three post-window controls")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("session", "presses", "fixture", "retail", "output"):
        parser.add_argument(arg, type=Path)
    replay(parser.parse_args())
