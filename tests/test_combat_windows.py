"""Offline regressions for complete, interleaved combat histories."""
import json
from pathlib import Path
import tempfile
import unittest

from combat_windows import records


class ClosingCheckpoint(unittest.TestCase):
    def read(self, orders, **end):
        groups = ("action", "rescue", "sound", "bite")
        data = [{"schema": 1, "frequency": 1000}]
        data += [[n, 0, 0, 1, g, "sample", "", "field", [1]] for n, g in zip(orders, groups)]
        data.append(dict({"through": 4, "lost": 0, "ending": 1}, **end))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "history.jsonl")
            path.write_text("".join(json.dumps(row) + "\n" for row in data))
            # A partial file must fail even for a caller requesting one row.
            return next(records(path))["order"]

    def test_group_order_is_not_file_order(self):
        self.assertEqual(self.read([4, 1, 3, 2]), 4)

    def test_unfiltered_sequence(self):
        for orders in ([1], [1, 2, 3], [1, 2, 3, 2], [1, 4, 3, 5], [0, 1, 2, 3]):
            with self.subTest(orders=orders), self.assertRaises(ValueError):
                self.read(orders)

    def test_terminal_status(self):
        for case in ({"ending": 0}, {"incomplete": True}, {"lost": 1}, {"capped": True}, {"through": 3}):
            with self.subTest(case=case), self.assertRaises(ValueError):
                self.read([1, 2, 3, 4], **case)


if __name__ == "__main__":
    unittest.main()
