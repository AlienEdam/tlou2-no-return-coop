"""Write one numbered animation in a raw PSARC for the offline playback checks."""
import hashlib
import struct
import sys
from pathlib import Path


def make_member():
    page = bytearray(832)
    header = bytearray(0xb0)
    descriptor = 0x110
    fields = {0: 0xa79, 4: 0xa8, 12: 0x50 + 0x38, 16: 1, 20: 0x2c, 24: 8,
              28: 0x38, 44: len(header), 48: len(page), 60: 0xa0, 64: 1,
              0xa4: descriptor + 0x38}
    for offset, value in fields.items():
        struct.pack_into("<I", header, offset, value)
    struct.pack_into("<H", page, 0x12, 3)
    struct.pack_into("<III", page, 0x50, 0x41430102, 23, 0x38)
    struct.pack_into("<H", page, 0x72, 31)
    struct.pack_into("<I", page, fields[12] + 0x30, 1)
    struct.pack_into("<I", page, fields[12] + 0x3c, descriptor)
    text = 0x230
    names = [(b"fixture-melee-chunk-1", b"ANIM"), (b"login", b"PAK_LOGIN_TABLE"),
             (b"vram", b"VRAM_DESC_TABLE")]
    for index, ((name, kind), offset) in enumerate(zip(names, (0, 104, 168))):
        item = descriptor + offset
        struct.pack_into("<QI", page, 0x14 + 16 * index, text, item)
        struct.pack_into("<QQ", page, item, text, text + len(name) + 1)
        struct.pack_into("<QQ", page, item + 0x18, *([0x1234500012345] * 2))
        for value in (name, kind):
            page[text:text + len(value)] = value
            text += len(value) + 1
    struct.pack_into("<Q", page, descriptor + 0x38, 0x50)
    struct.pack_into("<I", page, descriptor + 0x50, 17)
    return bytes(4) + b"ANIMMAGICSTR" + header + page


def main(root):
    member = make_member()
    name = b"animstream97/anim-melee-fixture.fixture-melee.stm"
    header = struct.pack(">4sI4sIIIII", b"PSAR", 0x10004, b"zlib", 64, 30, 1, 65536, 0)
    entry = hashlib.md5(name).digest() + bytes(4) + len(member).to_bytes(5, "big") + (64).to_bytes(5, "big")
    output = root / "build/pc/main/sp-common.psarc"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(header + entry + struct.pack(">H", len(member)) + member)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
