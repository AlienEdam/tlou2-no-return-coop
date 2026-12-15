"""Verify scoreboard data sources in private retail inputs. Emit facts only."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from retail_witness import Image


def fnv(data):
    value = 0xcbf29ce484222325
    for byte in data:
        value = ((value ^ byte) * 0x100000001b3) & 0xffffffffffffffff
    return value


def sid(name):
    return fnv(name.encode())


def script_facts(path, expected, functions):
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    assert digest == expected and data[:4] == b"00CD", path
    for offset, fields in functions.items():
        code, table, kind, size, _, marker, _, count = struct.unpack_from("<6Q2I", data, offset)
        assert kind == sid("function") and marker == 0xdeadbeef1337f00d and table == code + count * 8
        words = (size - 12) // 4 - count
        constants = struct.unpack_from(f"<{words}Q", data, table)
        for name in fields:
            assert sid(name) in constants, (path.name, hex(offset), name)
    return {"bank": path.name, "sha256": digest, "functionFields": {hex(k): v for k,v in functions.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("image", "banks", "output"):
        parser.add_argument("--"+key, type=Path, required=True)
    args = parser.parse_args()
    image = Image(args.image)
    root = Path(__file__).resolve().parents[2]
    pins = (root/"src/retail_pins.hpp").read_text().split("namespace scoreboard {", 1)[1].split("\n}", 1)[0]
    verified = []
    for name, address, length, signature in re.findall(r'\{"([^"]+)",(0x[0-9a-f]+),(\d+),(0x[0-9a-f]+)ULL\}', pins):
        assert fnv(image.read(int(address,16),int(length))) == int(signature,16), name
        verified.append(name)
    assert len(verified) == 13, verified
    calls = [0xb97799,0x11900b7,0x11a0692,0x905e52,0x1156472,0x5057b1,0x505307]
    targets = [0x3409c0]*2 + [0x340ba0]*3 + [0x1b8b1d0,0x1573330]
    for call, target in zip(calls, targets):
        image.call(call,target)
    for name in ("shots-hit","shots-hit-headshot","shots-fired"):
        assert struct.pack("<Q",sid(name)) in image.read(0x33d6c3,94), name
    for address,length in ((0x505715,161),(0x505210,252)):
        assert struct.pack("<Q",sid("npc-died")) in image.read(address,length)
    manager = script_facts(next(args.banks.glob("*-ss-score-manager.bin")),
        "27e2cbd4aa70c6450e793f6717b5425f38855f80de4651d3cd0e017b87528630",
        {0xbf88:["+=i","encounter-enemy-kill-count","self"]})
    tab = script_facts(next(args.banks.glob("*-ss-score-encounter.bin")),
        "683600a9eb7cfadb91da5fd3995994abc60d68e8a62dbed85d3cb7b3dd111098",
        {0xaeb8:["set-int32","ddict-encounter-index","w-focused-title","data-source-create","data-source-mark-dirty"],
         0xabf8:["get-int32","ddict-encounter-index"]})
    assert b"focusedTitle\x00" in (args.banks/tab["bank"]).read_bytes()
    report = {"retailSha256":image.sha256,"pins":verified,
              "stockCalls":[{"caller":hex(a),"target":hex(b)} for a,b in zip(calls,targets)],
              "stockCounters":["shots-fired","shots-hit","shots-hit-headshot"],
              "stockScripts":[manager,tab],"gameplayValidation":False}
    args.output.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(f"PASS archived retail scoreboard sources, {len(verified)} fingerprints, {len(calls)} call targets and two stock scripts")


if __name__ == "__main__":
    main()
