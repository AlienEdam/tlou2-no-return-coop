"""Synthetic journals. Nothing is loaded from a game or a live session."""
import json
import tempfile
import unittest
from collections import Counter
from pathlib import Path

import human_continuity as hc


def draw(frame, source="host", y=0, **changes):
    row = dict(life=(1, 2, 1, 1, 3, 0, 4, 5, 6, 1), parts=(10, 11, 12, 13, 14),
               frame=frame, us=frame*16000, tick=frame*16, visible=True, alive=True, root=[0]*3,
               heights=[1+y, 1.6+y], source=source, seq=frame, capture=frame*16000, owner="ordinary",
               signed=None, look=(30, 30), stance=2, flags=3, shot=False, cover=None, move=None,
               hostGen=6, rootCapture=frame*16000, epoch=8, stamp=0, check="unknown", gap="none")
    return dict(row, **changes)


def report(*rows, host=()):
    return list(hc.report(rows, hc.Host(host), Counter()))


class Continuity(unittest.TestCase):
    def test_separation(self):
        stamp = (8 << 32) | 35
        local = draw(2, "local", .35, stamp=stamp, check="cache-stream")
        self.assertEqual(report(draw(1), local)[0]["classification"], "b")
        self.assertEqual(report(draw(1, stamp=stamp), {**local, "newLoss":False})[0]["classification"], "e")
        self.assertEqual(report(draw(1), draw(2, "local", .3, check="expired"))[0]["classification"], "c")
        self.assertEqual(report(draw(1), draw(2, None, .4, parts=(17,11,12,16,19)))[0]["classification"], "a")
        self.assertEqual(report(draw(1), draw(2, "local", .4))[0]["classification"], "e")
        self.assertIsNone(report(draw(1), draw(2, "local", .4, stamp=stamp+(1<<32)))[0]["after"]["reset"])

    def test_protect(self):
        for change in (dict(stance=3), dict(look=(30,31)), dict(owner="attached"), dict(flags=7),
                       dict(move=10), dict(shot=True), dict(flags=1), dict(signed="victim")):
            event = report(draw(1), draw(2, "local", -.45, check="expired", **change))[0]
            self.assertEqual(event["classification"], "d")
        host = [draw(1), draw(2, y=-.4)]
        self.assertEqual(report(draw(1), draw(2, y=-.4), host=host)[0]["classification"], "d")
        self.assertEqual(report(draw(1), draw(2, y=-.4, hostGen=7), host=host)[0]["classification"], "e")

    def test_boundaries(self):
        for row in (draw(2, y=.4, alive=False), draw(2, y=.4, visible=False), draw(4, y=.4),
                    draw(2, y=.4, life=(1,2,1,1,3,0,4,5,7,1)), draw(2, y=.4, life=(1,2,1,1,3,0,4,5,6,2))):
            self.assertEqual(report(draw(1), row), [])
        row = report(draw(1),draw(2,None,.4,check="unmatched",parts=(10,11,12,13,99)))[0]
        self.assertEqual(row["changes"],["controller"])
        self.assertIsNone(row["after"]["source"])
        self.assertEqual(row["after"]["candidate"],"unmatched")
        self.assertEqual(row["after"]["check"],"unknown")

    def test_prefix_and_join(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)/"NoReturnStandalone.enemy-motion.1.2.jsonl"
            e = Path(tmp)/"NoReturnStandalone.human-continuity.v1.1.2.bin"
            row = hc.ROW.pack(1,0,100,20,0,5,hc.CHECK.index("permit"),2,0x4843)
            tail = hc.ROW.pack(2,1,103,21,0,5,3,0,0x4843)
            for n in range(40):
                e.write_bytes(row+tail[:n])
                self.assertEqual(len(list(hc.companion(p, Counter()))),1)
            p.write_bytes(json.dumps(dict(batch=1,actors=[[1,2,1,1,3,0,4,5,6,"human",0,7,8,9,10,1]],
                draws=[[0,9,100,1,1,[1,2,3]]])).encode()+b'\n{"batch":')
            stats = Counter()
            self.assertEqual(list(hc.draws(p,False,stats))[0]["parts"][-1],20)
            self.assertEqual(stats["short motion tail"],1)
            e.write_bytes(hc.ROW.pack(1,0,200,21,0,5,3,0,0x4843))
            self.assertIsNone(list(hc.draws(p,False,stats))[0]["parts"][-1])


if __name__ == "__main__":
    unittest.main()
