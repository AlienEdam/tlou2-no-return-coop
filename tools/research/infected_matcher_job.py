"""Verify the r494 stock job ownership audit against an archived, non-executable file view."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from retail_witness import Image


# Reviewed field/call regions. The verifier emits ownership facts, never instruction listings.
REGIONS = (
    ("stock writer and layer dispatch", 0x14427A0, 0x329, "ce9200086a685cb5ddc94d351264391dd3c5514782e8dd2835a2dc601ee13ee0"),
    ("foreground work record lookup", 0x16977A0, 0x70, "e1f7ff92660c1e9b9b2bdff819f5e2933e00d94ea784a83d898a79febd3596b7"),
    ("foreground builder return ignored", 0x17B8BDD, 0x63, "75b12dc369d0a8469aa93340e1bf1a739b35429bd25250954514ff3e5adc8d83"),
    ("snapshot encoder return ignored", 0x9E2140, 0x50, "7fc4c597424d5be1d4be684de5c544463971685d0ba2e3d724aac2cee36850aa"),
    ("persistent simple-layer reset", 0x15F6FC0, 0x2B, "96f69f43dd161743951d32aaede96d38a2e8fdd3ab7481e39546233361783964"),
    ("simple before callback", 0x15F7421, 0x40, "86454f087854442dd4ecee1455b7f93dbddbd1c76a69131fac043f2726fa4f48"),
    ("simple after callback", 0x15F74B0, 0x3F, "6a2f4eb1c0b51ea43c4df6e054bbdd69514daa08ab9fda1160d48f6710a9a8a9"),
    ("state callback before", 0x160149F, 0x38, "65daa2d987c9b7a02d50afd2912820ebefd1466d858d1e7abe19c3cbcf08119b"),
    ("state callback during", 0x1601584, 0x3E, "c00fd3956ae7efb46a73ec873065445b71fe73b654f29070e51bfbda1e9e8625"),
    ("state callback after", 0x16016CC, 0x3D, "c7d8f5670f88d8a100aecfaa4fcd59cd490606f36d2541ec5fabf0332597b006"),
    ("oldest-to-newest state track sampling", 0x161451A, 0x10B, "9f017494cfdd8f6a5f3f1966cb2ea0f1da304ed2fd03e7d72cfe915413518458"),
    ("state blend fade", 0x1614870, 0x32, "5f6dbffd4e5160aa44eb37516a4d4f592401d5cab81f27aa54279c24242dd9f8"),
)
BUILDER = 0x14427A0
CALLERS = (0x9E2159, 0x17B8C04)


# The ancillary layer checks use the engine's eligibility query. Every reachable
# callee was checked for writes and every indirect successor is bound below.
PREDICATES = (
    (0x15F8430, 29, 0x3D880E4FC5EDB2DD), (0x1603FF0, 52, 0x44EC9EEF16CA517C),
    (0x1614AE0, 17, 0x7F7F71560B8EF10C), (0x16B4240, 26, 0x44FF95512642BFE1),
    (0x16B4210, 45, 0x99240D1A5C8D1EEF), (0x15F6C40, 11, 0x40371E47EED6A19B),
)
SAMPLERS = (
    (0x15FA520, 112, 0x0D05EEA6E8326308),  # state selects sampler
    (0x14D0380, 48, 0x66AC7942C8F2AD5D),  # sampler bank lookup
    (0x12A0800, 192, 0x89FBB8B1EE312FF8),  # indexed sampler row
    (0x166B350, 384, 0xD14ABB4A338B0DCA),  # plain clip emission
    (0x1FB8F20, 432, 0x358DF8596D83378D),  # direct motion clip emission
    (0x1574BC0, 64, 0x657E756BEF3589D0),  # cached motion frame
)

VTABLES = (
    (0x2E6A308, 0x70, 0x166B350), (0x2FBC0A0, 0x70, 0x1FB8F20), (0x2EB0528, 0x70, 0x185CF30),
    (0x2E595A8, 0x20, 0x15F8430), (0x2E5AB70, 0x20, 0x1603FF0),
    (0x2E78750, 0x20, 0x16B4240), (0x2E78750, 0x28, 0x16B4210), (0x2E78750, 0x30, 0x15F6C40),
)


def direct_references(image):
    _, start, size, offset = next(section for section in image.sections if section[1] == 0x1000)
    image.file.seek(offset)
    code = image.file.read(size)
    found = []
    position = code.find(bytes([0xe8]))
    while 0 <= position <= len(code) - 5:
        displacement, = struct.unpack_from("<i", code, position + 1)
        if start + position + 5 + displacement == BUILDER:
            found.append(start + position)
        position = code.find(bytes([0xe8]), position + 1)
    return tuple(found)


def verify(image):
    for name, start, size, digest in REGIONS:
        if hashlib.sha256(image.read(start, size)).hexdigest() != digest:
            raise ValueError(name)
    if direct_references(image) != CALLERS:
        raise ValueError("stock builder direct references")
    for target, size, expected in PREDICATES + SAMPLERS:
        value = 0xCBF29CE484222325
        for byte in image.read(target, size):
            value = ((value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
        if value != expected:
            raise ValueError("ancillary layer eligibility")
    for table, slot, target in VTABLES:
        address, = struct.unpack("<Q", image.read(table + slot, 8))
        if address != 0x140000000 + target:
            raise ValueError("eligibility method table")
    image.call(0x15FA55B, 0x14D0380)
    image.call(0x14D0399, 0x12A08B0)
    image.call(0x1FB8FA7, 0x1574BC0)
    image.call(0x1604014, 0x1614AE0)
    for caller in CALLERS:
        image.call(caller, BUILDER)
    image.call(0x17B91A4, 0x16977A0)
    image.call(0x17B93A9, 0x17B8B80)
    image.call(0x160147D, 0x16144C0)
    return {
        "imageSha256": image.sha256,
        "verifiedRegions": len(REGIONS),
        "verifiedReadOnlyPredicateBodies": len(PREDICATES),
        "verifiedVirtualTargets": len(VTABLES),
        "verifiedSamplerRegions": len(SAMPLERS),
        "foregroundOperands": {
            "ordinary": "resident direct asset, normalized player phase times frame count minus one; ceil for quantized clip data",
            "motion": "direct resident motion asset, ready frame cache with matching generation, absolute sampled frame",
            "empty": "default sampler emits reference pose even when state metadata still names an animation",
        },
        "directCallers": ["foreground work record", "snapshot encoder"],
        "return": "address of pose count, data + 4 * (entryCursor + 1)",
        "allocation": "indexed engine work record exists before the foreground call; encoder has a separate writer",
        "builderWrites": ["pose count in caller buffer", "clears writer temporary header and slot count"],
        "layerSideEffects": ["simple layer resets persistent +0xc8", "live writer passed to simple +0xb0/+0xb8 and state +0x680/+0x688/+0x690 callbacks"],
        "conclusion": "No separate top-level registration found. Callback non-escape and per-frame-only lifetime are unproved.",
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    print(json.dumps(verify(Image(parser.parse_args().archive)), indent=2))
