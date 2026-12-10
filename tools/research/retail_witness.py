"""Bounded reads from the archived PE image. Nothing is mapped as executable."""
import hashlib
import struct


class Image:
    def __init__(self, path):
        self.file = path.open("rb")
        digest = hashlib.sha256()
        for block in iter(lambda: self.file.read(131072), b""):
            digest.update(block)
        self.sha256 = digest.hexdigest()
        if self.sha256 != "5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31":
            raise ValueError("unexpected retail image")
        self.file.seek(0x3c)
        pe = struct.unpack("<I", self.file.read(4))[0]
        self.file.seek(pe)
        assert self.file.read(4) == b"PE\0\0"
        header = self.file.read(20)
        count = struct.unpack_from("<H", header, 2)[0]
        self.file.seek(struct.unpack_from("<H", header, 16)[0], 1)
        self.sections = [struct.unpack_from("<IIII", self.file.read(40), 8) for _ in range(count)]

    def read(self, rva, count):
        for size, start, raw_size, offset in self.sections:
            if start <= rva and rva+count <= start+min(size, raw_size):
                self.file.seek(offset+rva-start)
                return self.file.read(count)
        raise ValueError(f"unmapped RVA {rva:x}")

    def verify(self, rva, pattern):
        expected = bytes.fromhex(pattern)
        if self.read(rva, len(expected)) != expected:
            raise ValueError(f"unexpected operands at +{rva:x}")

    def call(self, rva, target):
        opcode, disp = struct.unpack("<Bi", self.read(rva, 5))
        if (opcode, rva+5+disp) != (0xe8,target):
            raise ValueError(f"unexpected call at +{rva:x}")
