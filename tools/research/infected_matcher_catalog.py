"""Generate the named ordinary infected clip catalogue from the private retail SID index."""
import argparse
import re
import struct
from pathlib import Path

PREFIXES = tuple(x.encode() + b"-mm-" for x in ("runr", "stlkr", "clkr", "sha", "bloater"))
NAME = re.compile(r"(runr|stlkr|clkr|sha|bloater)-mm-(aggr|ambi|search|srch)-[a-z0-9^_-]+")
EXCLUDE = re.compile(r"vault|jump|hit|stun|react|attack|death|finisher|previz|travers|melee|grab|dodge|fall|climb|stumble")


def gait(name):
    if not NAME.fullmatch(name) or EXCLUDE.search(name) or name.endswith("-crawl"):
        return None
    verbs = set(re.split(r"[-^_]+", name))
    low = bool(verbs & {"crawl", "crouch", "creep", "prone"})
    moving = bool(verbs & {"walk", "run", "jog", "move", "sprint", "repositions", "strafe", "crawl", "creep"})
    if not moving and not verbs & {"idle", "stand", "turns", "turning", "listen", "crouch", "prone"}:
        return None
    if low and ("crawl-turns-" in name or ("crawl-idle" in name and "^" not in name)):
        moving = False
    return ("Low" if low else "") + ("Travel" if moving else "Idle")


def generate(index):
    raw = index.read_bytes()
    count, = struct.unpack_from("<Q", raw)
    lines = ["// Retail SID names for ordinary infected locomotion. Sorted by SID for lower_bound."]
    last = 0
    for sid, offset in struct.iter_unpack("<QQ", memoryview(raw)[8:8 + count * 16]):
        if not raw.startswith(PREFIXES, offset):
            continue
        name = raw[offset:raw.index(b"\0", offset)].decode("ascii")
        kind = gait(name)
        if kind:
            if sid <= last:
                raise ValueError("Unordered retail SID index")
            lines.append(f"    {{0x{sid:016x}ULL,Gait::{kind}}}, // {name}")
            last = sid
    if len(lines) == 1:
        raise ValueError("No ordinary infected clips in this index")
    return ("\n".join(lines) + "\n").encode("ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("index", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = generate(args.index)
    if args.check:
        if args.output.read_bytes() != data:
            raise SystemExit("Catalogue differs")
        print(f"PASS {data.count(bytes([10])) - 1} named infected clips")
    else:
        args.output.write_bytes(data)
