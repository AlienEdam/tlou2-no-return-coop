"""Index the paired killing tracks from the pinned retail symbol dictionary."""
import argparse
from collections import defaultdict
from hashlib import sha256
from itertools import combinations
from pathlib import Path
import re
import struct

DICTIONARY = "c2d983bfb5afbfc51591a2d9c003e2e801abe841042768107dc0bd91ce5ceb94"


def paired_tracks(path):
    data = path.read_bytes()
    if sha256(data).hexdigest() != DICTIONARY:
        raise ValueError("Unexpected retail symbol dictionary")
    count, = struct.unpack_from("<Q", data)
    groups = defaultdict(set)
    for symbol, offset in struct.iter_unpack("<QQ", memoryview(data)[8:8 + count * 16]):
        end = data.find(b"\0", offset, offset + 4096)
        name = data[offset:end] if end >= 0 else b""
        if b"-kill-" not in name and b"-execution-" not in name:
            continue
        match = re.fullmatch(rb"([a-z0-9-]+)--([a-z0-9-]+)", name)
        if match:
            groups[match[1]].add(symbol)
    return sorted(pair for roles in groups.values() for pair in combinations(sorted(roles), 2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dictionary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.output.open("w", encoding="ascii", newline="\n") as out:
        for first, second in paired_tracks(args.dictionary):
            out.write(f"    {{0x{first:016x}ULL, 0x{second:016x}ULL}},\n")
