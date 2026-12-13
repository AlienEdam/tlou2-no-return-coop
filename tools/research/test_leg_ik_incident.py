"""Controls for recovering the leg-IK operand from an archived AMD64 worker stack."""
import math
import struct
import unittest

from leg_ik_incident import checked_world, finite_world


class CheckedWorldTests(unittest.TestCase):
    def test_translation_and_rotation(self):
        valid = list(struct.unpack("<8I", struct.pack("<8f", 1097, -9.75, 184, 1, 0, 0, 0, 1)))
        self.assertTrue(finite_world(valid))
        for index in range(8):
            for value in (math.inf, -math.inf, math.nan):
                bits = valid.copy()
                bits[index] = struct.unpack("<I", struct.pack("<f", value))[0]
                self.assertEqual(finite_world(bits), index == 3, (index, value))

    def test_context_requires_the_same_pc_and_stack(self):
        base, pc = 0x1000, 0x2000
        stack = bytearray(2048)
        frame = {"pc": pc, "sp": base + 704}
        struct.pack_into("<I", stack, 48, 0x10000b)
        struct.pack_into("<QQ", stack, 152, frame["sp"], base + 800)
        struct.pack_into("<Q", stack, 248, pc)
        bits = (0x7fc00000, 0x7fc00000, 0x7fc00000, 0, 0, 0, 0, 0x3f800000)
        struct.pack_into("<8I", stack, 800 + 0x1e0, *bits)
        self.assertEqual(checked_world(base, stack, frame), bits)
        with self.assertRaises(ValueError):
            checked_world(base, stack, {"pc": pc, "sp": frame["sp"] + 8})
        with self.assertRaises(ValueError):
            checked_world(base, stack, {"pc": pc + 1, "sp": frame["sp"]})
        stack[320:576] = stack[0:256]
        with self.assertRaises(ValueError):
            checked_world(base, stack, frame)

    def test_partial_operand_is_rejected(self):
        stack = bytearray(512)
        struct.pack_into("<I", stack, 48, 0x10000b)
        struct.pack_into("<QQ", stack, 152, 0x1080, 0x1100)
        struct.pack_into("<Q", stack, 248, 0x2000)
        with self.assertRaises(ValueError):
            checked_world(0x1000, stack, {"sp": 0x1080, "pc": 0x2000})


if __name__ == "__main__":
    unittest.main()
