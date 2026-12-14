"""Verify script requests and the stock NPC locomotion consumers on an archived retail image."""
import argparse
import json
import re
import struct
from pathlib import Path

from retail_witness import Image


NATIVES = {
    "npc-set-script-mode": 0x64A570,
    "npc-move-to": 0x642440,
    "npc-move-in-direction": 0x641B50,
    "npc-move-to-dynamic-speed": 0x6425B0,
    "npc-move-along-spline": 0x641580,
    "npc-set-movement-speed-scale": 0x649AA0,
    "npc-set-requested-motion-type": 0x64A480,
    "npc-face-point": 0x6372D0,
    "npc-clear-request-movement": 0x633EC0,
    "npc-move-to-post": 0x643820,
    "npc-use-closest-post": 0x64DE60,
    "npc-search-move-to": 0x646F20,
    "npc-search-move-to-post": 0x647080,
    "npc-in-cover?": 0x63E090,
    "character-is-crouched?": 0xE6BE40,
    "character-is-prone?": 0xE6C2E0,
    "set-crouch-type": 0xCAA640,
}

PRODUCERS = (
    ("AiLocomotionInterface", 0x2BC1860, 0x615E10, 0x518297C8BD8AA19B),
    ("AP/cover interface", 0x2FB9C50, 0x1F90B20, 0x73C75E7B2902CE56),
    ("NPC swim interface", 0x2BD07F0, 0x66E5A0, 0x4B41C5647DD03924),
    ("Animal interface", 0x2BBDEA0, 0x5FA980, 0x346278FB52FBD0CF),
)


def fnv(data):
    value = 0xCBF29CE484222325
    for byte in data:
        value = ((value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def registrations(image):
    # Bind each script name to its native through the same descriptor on both
    # sides of initialization. A SID in data alone is insufficient.
    _, start, size, offset = next(section for section in image.sections
                                  if section[1] <= NATIVES["npc-move-to"] < section[1] + section[2])
    image.file.seek(offset)
    code = image.file.read(size)

    def target(at):
        return start + at + 4 + struct.unpack_from("<i", code, at)[0]

    initializers = {}
    for match in re.finditer(rb"\x48\x8d\x15....\x48\x8d\x0d....\xe9....", code, re.S):
        at = match.start()
        if target(at + 15) == 0x16134C0:
            descriptor = target(at + 10)
            initializers.setdefault(descriptor, []).append(target(at + 3))

    wanted = {fnv(name.encode()): name for name in NATIVES}
    found = {}
    for match in re.finditer(rb"\x49\xb8", code):
        at = match.end()
        if at < 38 or at + 30 > size:
            continue
        name = wanted.get(struct.unpack_from("<Q", code, at)[0])
        if not name or code[at - 38:at - 35] != b"\x48\x8d\x0d":
            continue
        if code[at + 25] != 0xE8 or target(at + 26) != 0x1355A60:
            continue
        descriptor = target(at - 35)
        entries = initializers.get(descriptor)
        if entries != [NATIVES[name]] or name in found:
            raise ValueError(f"Unexpected or ambiguous registration for {name}")
        found[name] = hex(entries[0])
    if found.keys() != NATIVES.keys():
        raise ValueError(f"Unresolved registrations: {sorted(NATIVES.keys() - found.keys())}")
    return found


def verify(image):
    natives = registrations(image)
    for label, table, entry, signature in PRODUCERS:
        address, = struct.unpack("<Q", image.read(table + 0x178, 8))
        if address != 0x140000000 + entry or fnv(image.read(entry, 40)) != signature:
            raise ValueError(f"Unexpected producer for {label}")
    for caller, callee in ((0x1F790E7, 0x1F79450), (0x1F8008E, 0x1F78F50),
                           (0x1F8012B, 0x1F7E140), (0x1F80554, 0x1F75700)):
        image.call(caller, callee)
    if fnv(image.read(NATIVES["npc-move-to"], 0x167)) != 0x4A03C8840980D330:
        raise ValueError("npc-move-to body mismatch")
    return {"retailSha256": image.sha256, "scriptNatives": natives,
            "producerSlot178": {label: hex(entry) for label, _, entry, _ in PRODUCERS},
            "matcherCallSites": 4}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archived_retail", type=Path)
    args = parser.parse_args()
    image = Image(args.archived_retail)
    with image.file:
        print(json.dumps(verify(image), indent=2))
