"""Offline row format, archive frame pairs and receipt/draw ordering."""
from io import BytesIO
from itertools import permutations
import unittest

import infected_binding as ib


def event(name, serial, frame, life=1):
    kind = {"failure": ib.REFUSED, "placement": ib.WRITE, "terminal": ib.TERMINAL,
            "removed": ib.REMOVED, "component": ib.COMPONENT}.get(name, ib.DRAW)
    outcome = {"stock": 11, "return": ib.HOST, "held": ib.HELD}.get(name, 1)
    failure = int(name == "failure")
    return ib.Fact(serial, frame, 100 - serial, 3, 4, 5, life, 0, 7, 0, 0, 0,
                   kind, outcome, 15 * failure, 0, failure, failure, 0,
                   int(name == "stock"), serial ^ ib.MASK)


def encode(events):
    return b"".join(ib.ROW.pack(*row) for row in events)


class BindingTests(unittest.TestCase):
    def test_checksum_limit_and_cache(self):
        def pack(row):
            return ib.ROW.pack(*row._replace(seal=ib.seal(ib.ROW.pack(*row))))

        refusal = event("stock", 1, 7)._replace(check=27, outcome=9, flags=33)
        payload = pack(refusal) + pack(event("stock", 2, 8)._replace(kind=ib.LIMIT))
        report = ib.analyze(BytesIO(payload))
        g, = report["causes"]
        self.assertEqual((g["reason"], g["holdReason"]), ("joint count", "permit"))
        self.assertEqual(report["rows"]["coverageLostFromSerial"], 2)
        self.assertTrue(report["rows"]["capped"])
        for i in range(ib.ROW.size):
            damaged = bytearray(payload)
            damaged[i] ^= 1
            report = ib.analyze(BytesIO(damaged))
            self.assertEqual(report["rows"]["invalid"], 1)
            self.assertFalse(report["causes"])

    def test_orders(self):
        for order in permutations(("stock", "failure", "placement", "return")):
            with self.subTest(order=order):
                # Compare all serial orders, including a placement after return.
                pos = order.index
                for same_frame in (True, False):
                    rows = [event(k, i, 10 if same_frame else i)
                            for i, k in enumerate(order, 1)]
                    f, stock, placed, delay, ambiguous = next(ib.observations(rows[::-1]))
                    before_return = not pos("failure") < pos("return") < pos("stock")
                    self.assertEqual(stock, not same_frame and pos("failure") < pos("stock") and before_return)
                    self.assertFalse(placed)
                    self.assertEqual(ambiguous, same_frame)
                    distance = pos("return") - pos("failure")
                    self.assertEqual(delay, distance if distance > 0 and not same_frame else None)
                    self.assertEqual(f.strict, 1)

    def test_review_and_two_failures(self):
        for order in permutations(("stock", "failure", "placement", "return")):
            rows = [event(k, i, 11 if k == "return" else 10) for i, k in enumerate(order, 1)]
            g, = ib.analyze(BytesIO(encode(rows)))["causes"]
            self.assertEqual((g["followedByStock"], g["stockWithHostRoot"], g["ambiguous"]), (0, 0, 1))
        rows = [event(k, i, frame) for i, (k, frame) in enumerate([
            ("failure", 9), ("stock", 10), ("failure", 10), ("placement", 10), ("return", 11)], 1)]
        late, early = ib.observations(rows)
        self.assertEqual(late[1:], (False, False, 1, True))
        self.assertEqual(early[1:], (True, True, 2, False))

    def test_play1_first_mismatches(self):
        # Recorded change and first mismatch frames. Synthetic reads and return.
        for change, stock in ((12814, 12818), (12815, 12819), (12823, 12825),
                              (12823, 12825), (12791, 12799), (12815, 12818)):
            for a, b in (("placement", "stock"), ("stock", "placement")):
                rows = [event("failure", 1, change), event(a, 2, stock), event(b, 3, stock),
                        event("held", 4, stock + 1), event("return", 5, stock + 2)]
                g, = ib.analyze(BytesIO(encode(rows)))["causes"]
                self.assertEqual((g["followedByStock"], g["stockWithHostRoot"], g["wouldAllow"]), (1, 1, 1))
                self.assertEqual(g["returnFrames"], {stock + 2 - change: 1})

    def test_loss_and_life_boundaries(self):
        for barrier in (event("removed", 2, 2), event("terminal", 2, 2),
                        event("stock", 2, 2)._replace(kind=0),
                        event("stock", 2, 2)._replace(seal=0)):
            data = encode([event("failure", 1, 1), barrier, event("stock", 3, 3),
                           event("return", 4, 4)]) + b"partial"
            report = ib.analyze(BytesIO(data))
            self.assertEqual(report["rows"]["partialBytes"], 7)
            g, = report["causes"]
            self.assertEqual(g["followedByStock"], 0)
            self.assertEqual(g["returnFrames"], {})
        rows = [event("failure", 1, 1), event("component", 2, 2), event("stock", 3, 3, 2),
                event("placement", 4, 3), event("return", 5, 4, 2)]
        g, = ib.analyze(BytesIO(encode(rows)))["causes"]
        self.assertEqual((g["followedByStock"], g["stockWithHostRoot"], g["returnFrames"]), (0, 0, {}))

    def test_later_definite_stock(self):
        rows = [event("failure", 1, 9), event("stock", 2, 9), event("placement", 3, 9),
                event("stock", 4, 10), event("placement", 5, 10), event("return", 6, 11)]
        self.assertEqual(next(ib.observations(rows))[1:], (True, True, 2, True))


if __name__ == "__main__":
    unittest.main()
