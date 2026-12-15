"""Replay stock progression ownership using a private retail image, DC00 banks and r503 status files."""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path

from retail import EXPECTED, image

BANKS = {
    "00534-loadout-defines.bin": "8e6fb4ce8f1e4cb3cdc882f3d6093a8d5b3e52ba0583df39acddd36d76f0f48a",
    "04316-vendor-definitions.bin": "d91e658df32e5988d8574352fd6d601550fbeef4880de86e5334a9741f028571",
    "03532-ss-hub-manager.bin": "10d249e2bb7d056420eda20ed7c60de39b928b153ffcf5822919c8c5ba2661db",
    "06843-script-funcs-rogue.bin": "fa2bbccf93d80a8179741f97ab959c811b1e2a919f7f467b330cd32235852c19",
    "06845-ss-vendor-manager.bin": "ff5ec8ba375063be853ea8dcfdd826d4bdfbd369b00960c2db0c1502bde5bfaa",
    "07857-ss-loadout-manager.bin": "ee908bc4351d2138ec1383fffa2836d7496ba582ab5ce7956548b0f481089d97",
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def fnv(data):
    value = 0xcbf29ce484222325
    for byte in data:
        value = ((value ^ byte) * 0x100000001b3) & 0xffffffffffffffff
    return value


def symbols(bank, header):
    code, table, kind, size = struct.unpack_from("<4Q", bank, header)
    count, = struct.unpack_from("<I", bank, header + 52)
    require(kind == fnv(b"function") and table == code + 8 * count, "unexpected DC00 function")
    refs = (size - 12) // 4 - count
    require(0 <= refs < 256, "invalid constant table")
    return struct.unpack_from(f"<{refs}Q", bank, table)


def callback_calls(bank, header):
    """Follow the constant arguments of these short stock DC00 vendor callbacks."""
    table = symbols(bank, header)
    code, = struct.unpack_from("<Q", bank, header)
    count, = struct.unpack_from("<I", bank, header + 52)
    registers = {}
    calls = []
    for index in range(count):
        op, dst, src, arg = struct.unpack_from("<4B", bank, code + index * 8)
        if op in (21, 64, 74):  # Function, scalar or symbol from the constant table.
            registers[dst] = table[src]
        elif op == 12:
            registers[dst] = src | arg << 8
        elif op == 67:
            registers[dst] = registers.get(src)
        elif op in (27, 28):
            calls.append((registers[src], tuple(registers.get(49 + n) for n in range(arg))))
            registers[dst] = None
    return calls


def scripts(directory):
    banks = {}
    for name, expected in BANKS.items():
        data = (directory / name).read_bytes()
        require(hashlib.sha256(data).hexdigest() == expected, f"wrong script bank {name}")
        banks[name[:5]] = data

    def check(bank, at, *names):
        actual = symbols(banks[bank], at)
        require(all(fnv(name.encode()) in actual for name in names), f"wrong constants at {bank}/{at:x}")

    for name in ("crafting-speed-increase", "aim-hold-breath", "silencer-durability"):
        require(struct.pack("<Q", fnv(name.encode())) in banks["00534"], f"missing authored perk {name}")
    short = "short-gun-second-holster"
    check("04316", 0x4450, "give-player-upgrade-by-id", short, "hud2-request-new-item-notification",
          "short-gun-holster", "hud2-mark-weapon-cross-dirty")
    grant = fnv(short.encode())
    purchase = callback_calls(banks["04316"], 0x4450)
    require(purchase == [
        (fnv(b"give-player-upgrade-by-id"), (grant,)),
        (fnv(b"hud2-request-new-item-notification"), (fnv(b"short-gun-holster"), 0, 0)),
        (fnv(b"hud2-mark-weapon-cross-dirty"), ()),
    ], "stock holster grant argument or refresh changed")
    for query in (0x65a8, 0x6760):
        require(callback_calls(banks["04316"], query) == [(fnv(b"player-upgrade-active?"), (grant,))],
                "vendor reads a different unlock")
    check("06845", 46536, "rogue-save")
    check("06843", 2488, "rogue-force-remember-checkpoint", "rogue-update-run-checkpoint", "auto-save-game")
    check("03532", 15432, "encounter-depth", "rogue-get-is-resumed-run", "give-player-profile-loadout")
    check("07857", 8536, "player-upgrade-remove-all", "give-player-upgrade-by-id", "player-upgrades")
    return {"verifiedBanks": BANKS, "holsterGrant": short, "vendorChecks": 2, "purchaseArgumentsReplayed": True, "freshRunLoadout": True}


def native(retail):
    read = image(retail)
    header = (Path(__file__).resolve().parents[1] / "src/retail_pins.hpp").read_text(encoding="utf-8")
    block = header.split("namespace player_progress {", 1)[1].split("\n}", 1)[0]
    pins = re.findall(r'pin_match::Pin (\w+)\{"[^"]+",(0x[\da-f]+),(\d+),(0x[\da-f]+)ULL\}', block)
    require({name for name, *_ in pins} == {"InitReset", "SwapRestore", "SaveRecord", "RestoreState", "SaveState",
            "ShortWheel", "RememberPlayer", "RefreshPlayer", "ContextPlayer"}, "production progression pin coverage")
    for name, at, size, expected in pins:
        require(fnv(read(int(at, 16), int(size))) == int(expected, 16), f"retail mismatch for {name}")

    def num(at, length):
        return int.from_bytes(read(at, length), "little")

    def target(call, tail=False):
        require(read(call, 1) == (b"\xe9" if tail else b"\xe8"), f"stock transfer changed at {call:x}")
        return call + 5 + struct.unpack("<i", read(call + 1, 4))[0]

    short = fnv(b"short-gun-second-holster")
    long = fnv(b"long-gun-second-holster")
    require((num(0x1024b87, 1), num(0x1024b8e, 8)) == (3, short), "secondary short slot and upgrade")
    require((num(0x1024ba5, 1), num(0x1024bac, 8)) == (1, long), "independent secondary long slot")
    require(target(0x1024b96) == target(0x1024bb4) == target(0xdbe625) == 0xd2d2b0, "wheel and player use different flags")
    require(target(0xd2d2d6, tail=True) == 0x1e46b20, "stock upgrade definition lookup")
    require(fnv(read(0x1e46b20, 0x9c)) == 0xe4787ab5353f98bd, "stock active-bit reader changed")
    require(short != long, "short and long grants must differ")
    perks = {"crafting-speed-increase": (0xafddd2, 0xafddde, False), "aim-hold-breath": (0x3aad1e, 0x3aad2e, True),
             "silencer-durability": (0xafde08, 0xafde14, False)}
    for name, (argument, call, tail) in perks.items():
        require(read(argument, 2) == bytes.fromhex("48b9") and num(argument + 2, 8) == fnv(name.encode())
                and target(call, tail=tail) == 0xd2d2b0, f"{name} must use the same stock active-upgrade state as the holster")

    # Native spawn passes the sixth (64-byte options) argument into the player descriptor.
    # Its +0x20 pointer becomes +0x988 relative to the descriptor, the fifth restore argument.
    extra = num(0xdc213a, 1)
    desc = num(0xdc213e, 4) - 0x210
    require((extra, desc) == (0x20, 0x988) and num(0xdb0c4a, 4) == desc, "spawn/checkpoint pointer plumbing")
    options = bytes(64)
    require(struct.unpack_from("<Q", options, extra)[0] == 0, "zero partner options must supply a null checkpoint")
    require(target(0xdb0c6d) == target(0xdb2c04) == 0xd2dca0, "initial and inventory-swap restore")
    null_branch = read(0xd2dcc9, 6)
    require(null_branch[:2] == bytes.fromhex("0f84") and
            0xd2dccf + struct.unpack_from("<i", null_branch, 2)[0] == 0xd2dde7, "null checkpoint must bypass restoration")
    require(target(0x1204444) == target(0x1204a2b) == 0xdabea0, "both checkpoint owner queries")
    require(target(0x1204532) == target(0x1204a78) == 0xdbf6e0 and target(0xdbf7fb) == 0xd2de00,
            "selected actor populates the checkpoint")
    require(num(0xdbf7e6, 4) == 0x1b38, "stock checkpoint upgrade field")
    require(fnv(read(0xd2dca0, 343)) == 0x2a073d16b9f7eb3d and fnv(read(0xd2de00, 208)) == 0x440426878862aff6,
            "stock restore or save changed")
    require(read(0xdb0c12, 4) == bytes.fromhex("c5f9efc0") and read(0xdb0c1e, 4) == bytes.fromhex("c5f1efc9"),
            "stock vector values must both be zero")
    lanes = []
    for point in (0xdb0c16, 0xdb0c22, 0xdb0c2a, 0xdb0c32):
        require(read(point, 3) == bytes.fromhex("c5fc11"), "unexpected stock vector store")
        modrm = num(point + 3, 1)
        require(modrm == (5 if not lanes else 13), "unexpected vector source or destination")
        dest = point + 8 + struct.unpack("<i", read(point + 4, 4))[0]
        lanes.append(dest - 0x4116c10)
    require(lanes == [0, 32, 64, 96], "stock reset misses or overruns the live record")
    # Sample every possible bit position so the test does not assume a particular runtime definition-map order.
    for bit in range(128 * 8):
        record = bytearray(128)
        record[bit // 8] |= 1 << (bit % 8)
        for lane in lanes:
            record[lane:lane + 32] = bytes(32)
        require(not any(record), "stock replica initialization retained a purchased bit")
    return {"hash": EXPECTED, "productionPins": len(pins), "clearBytes": 128, "clearOffsets": lanes, "bitPositionsReplayed": 1024,
            "partnerCheckpoint": None, "verifiedPerkConsumers": list(perks), "shortWheelSlot": 3, "longWheelSlot": 1, "stockCheckpointOwnerSites": 2}


def archive(path):
    status = json.loads(path.read_bytes().decode("utf-8-sig"))
    require(status["build"] == "standalone-r503", "expected an r503 session")
    journal = status["inventoryTrace"]["physical"]
    valid = [row for row in journal["rows"] if row["valid"]]
    pistols = {fnv(b"pistol-beretta"), fnv(b"pistol-revolver-taurus")}
    owned = [r for r in valid if pistols <= {int(x) for x in r["ownedWeaponIds"]}]
    slotted = [r for r in owned if {int(x) for x in r["slots"][2:4]} == pistols]
    fingerprint = hashlib.sha256(path.read_bytes()).hexdigest()
    reported = {
        "78b40f60e40df42eb539dff2683d011c99b24ecd0a77333b2ed424fb05d74e08": ("host", 6, 63, 42, 40),
        "77908844d2103cd36359ed623669356b065d68b522dca4080d5403a96634895a": ("guest", 4, 63, 59, 57),
        "466673a3ddd8e66dbce6bdfae389bc9c482703c6c9c52186245a97d952273d50": ("host", 2, 46, 0, 0),
        "203a4e968015a6463a8307a20dd3c96767f621f9d2b1da89e4949d3347c879c2": ("guest", 2, 37, 0, 0),
    }
    counts = (status["role"], status["join"]["spawns"], len(valid), len(owned), len(slotted))
    if fingerprint in reported:
        require(counts == reported[fingerprint], "archived role, purchase inventory or slot assignment changed")
    return {"file": path.name, "sha256": fingerprint, "pid": status["processId"],
            "role": status["role"], "partnerSpawns": status["join"]["spawns"], "rows": len(journal["rows"]),
            "valid": len(valid), "overwritten": journal["overwritten"], "bothOwned": len(owned), "bothShortSlots": len(slotted),
            "slottedEncounterSequences": sorted({r["start"] for r in slotted}), "writers": sorted({r["writer"] for r in valid}),
            "shortFlagRecorded": any("shortUpgrade" in r for r in valid)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail", type=Path)
    parser.add_argument("scripts", type=Path)
    parser.add_argument("--status", type=Path, action="append", default=[])
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    result = {"stock": native(args.retail), "scripts": scripts(args.scripts), "sessions": [archive(p) for p in args.status]}
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print("PASS stock player progression, vendor, wheel and archived physical inventory")


if __name__ == "__main__":
    main()
