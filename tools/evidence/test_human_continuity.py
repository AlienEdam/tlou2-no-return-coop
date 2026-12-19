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
               commands="direct", fallback=False, hostGen=6, rootCapture=frame*16000, epoch=8, receiver=1, stream=1, stamp=0, check="unknown", gap="none")
    return dict(row, **changes)


def report(*rows, host=()):
    return list(hc.report(rows, hc.Host(host), Counter()))


class Continuity(unittest.TestCase):
    def test_separation(self):
        stamp = (8 << 32) | 35
        local = draw(2, "local", .35, stamp=stamp, stream=2, check="cache-stream", gap="empty")
        self.assertEqual(report(draw(1), local)[0]["classification"], "b")
        self.assertEqual(report(draw(1, stamp=stamp), {**local, "newLoss":False})[0]["classification"], "e")
        self.assertEqual(report(draw(1), draw(2, "local", .3, check="expired"))[0]["classification"], "c")
        self.assertEqual(report(draw(1), draw(2, None, .4, parts=(17,11,12,16,19)))[0]["classification"], "a")
        self.assertEqual(report(draw(1), draw(2, "local", .4))[0]["classification"], "e")
        self.assertIsNone(report(draw(1), draw(2, "local", .4, stamp=stamp+(1<<32)))[0]["after"]["reset"])

    def test_protect(self):
        for change in (dict(stance=3), dict(flags=7),
                       dict(move=10), dict(shot=True), dict(flags=1), dict(signed="victim")):
            event = report(draw(1), draw(2, "local", -.45, check="expired", **change))[0]
            self.assertEqual(event["classification"], "d")
        host = [draw(1), draw(2, y=-.4)]
        self.assertEqual(report(draw(1), draw(2, y=-.4), host=host)[0]["classification"], "d")
        self.assertEqual(report(draw(1), draw(2, y=-.4, hostGen=7), host=host)[0]["classification"], "e")

    def test_binding_revision_and_gap(self):
        marker = (8 << 32) | 35
        local = draw(3, "local", .4, stamp=marker, stream=2, gap="empty", check="cache-stream")
        old = report(draw(1, stamp=marker), draw(2, epoch=9),
                     dict(local, epoch=10, gap="none", check="rig"))[0]
        self.assertEqual(old["classification"], "e")
        self.assertEqual(old["after"]["otherBindingReset"], ["native-marker", 8, 2])
        self.assertIsNone(old["after"]["reset"])
        for modification in (dict(epoch=10), dict(receiver=2), dict(stream=3), dict(stream=None),
                             dict(stamp=marker | 8), dict(stamp=marker+2), dict(gap="receive-busy"),
                             dict(gap="permit"), dict(gap="none", check="rig"), dict(gap="future-only")):
            row = report(draw(2), dict(local, **modification))[0]
            self.assertEqual(row["classification"], "e", modification)
            self.assertIsNone(row["observations"]["loss"])
        for host in (draw(2, stream=2), draw(2, stream=3), draw(2, stream=None), draw(2, stamp=8),
                     draw(2, stamp=marker), draw(2, epoch=9), draw(2, receiver=2)):
            self.assertEqual(report(host, local)[0]["classification"], "e")
        self.assertEqual(report(draw(2), dict(local, gap="none", check="empty-queue"))[0]["classification"], "b")
        self.assertEqual(report(draw(2), local, draw(4, epoch=9))[-1]["classification"], "e")

    def test_queries_and_overlap(self):
        for changes in (dict(flags=32), dict(flags=None), dict(stance=1), dict(look=(30, 31)),
                        dict(flags=32, cover=21), dict(owner="attached")):
            row = report(draw(1, cover=20), draw(2, "local", .4, **changes))[0]
            self.assertIsNone(row["observations"]["action"])
            self.assertEqual(row["classification"], "e")
        row = report(draw(1, flags=7), draw(2, "local", .4, flags=32))[0]
        self.assertIsNone(row["after"]["combat"])
        self.assertIsNone(row["after"]["inCover"])
        self.assertIsNone(row["observations"]["action"])
        self.assertTrue(report(draw(1), draw(2, y=.4, flags=36))[0]["after"]["inCover"])
        stats = Counter()
        local = draw(2, "local", .4, flags=19, stamp=(8 << 32) | 35, stream=2,
                     gap="empty", check="cache-stream", parts=(20,11,12,23,14))
        row = list(hc.report([draw(1),local], hc.Host([]), stats))[0]
        self.assertEqual(row["classification"], "d")
        self.assertTrue(all(row["observations"].values()))
        self.assertEqual(stats["overlap component+history+action"], 1)
        self.assertEqual(stats["body overlap body+history+action"], 1)
        stats = Counter()
        controller = dict(local, parts=(10,11,12,13,99))
        list(hc.report([draw(1),controller], hc.Host([]), stats))
        self.assertEqual(stats["body overlap history+action"], 1)
        self.assertEqual(stats["body overlap body+history+action"], 0)
        self.assertEqual(stats["overlap component+history+action"], 1)
        for check in ("held-submit", "held-resolve"):
            event = report(draw(1), draw(2, "local", .4, check=check, gap="receive-busy"))[0]
            self.assertEqual((event["after"]["gap"], event["after"]["check"]), ("receive-busy", check))
            self.assertIsNone(event["observations"]["loss"])

    def test_blend_endpoint(self):
        host = [draw(1), draw(2, y=-.4)]
        for variant in (dict(afterSequence=3, afterCaptureUs=48000, alpha=.25),
                        dict(seq=9, afterSequence=2, afterCaptureUs=32000, alpha=.25),
                        dict(fallbacks=["held pose"]), dict(fallbacks=["recovery blend"])):
            row = report(draw(1), draw(2, y=-.4, **variant), host=host)[0]
            self.assertEqual(row["classification"], "e")
            self.assertIn("approximate", row["host"][1][0])
            for field, value in variant.items():
                self.assertEqual(row["after"][field], value)
        both = draw(2, y=-.4, afterSequence=3, afterCaptureUs=48000, alpha=.3)
        row = report(draw(1), both, host=host+[draw(3)])[0]
        self.assertEqual(row["endpointFrames"][1], [2,3])
        self.assertEqual(row["classification"], "e")

    def test_submitted_commands_and_generation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"NoReturnStandalone.enemy-motion.1.2.jsonl"
            ext = Path(tmp)/"NoReturnStandalone.human-continuity.v1.1.2.bin"
            def sample(host=False, generation=6, **variant):
                batch = dict(batch=1, actors=[[1,2,1,1,3,0,4,5,6,"human",int(host),7,8,9,10,1]],
                             draws=[], rigPostureHeights=[], humanPresentation=[], hostRootDraws=[])
                for i in range(3 if host else 2):
                    time = (i+1)*16000
                    batch["draws"].append([0,i+1,time,1,1,[0,0,0]])
                    batch["rigPostureHeights"].append([i,1+.35*i,1.6+.35*i])
                    anim = dict(completed=True, peer=not host, sequence=i+1, captureUs=time,
                                afterSequence=0, afterCaptureUs=0, alpha=0, fallback=False, fallbacks=[])
                    if i == 1:
                        anim.update(variant)
                    batch["humanPresentation"].append(dict(draw=i, animation=anim))
                    batch["hostRootDraws"].append(dict(draw=i,hostGeneration=generation if i else 6))
                path.write_bytes(json.dumps(batch).encode()+b"\n")
                return list(hc.draws(path, host, Counter()))

            def record(i, commands, reset=False, legacy=False):
                stamp = ((8 << 32) | 35) if reset else 0
                row = hc.ROW.pack(1,i,(i+1)*16000,20,stamp,8,hc.CHECK.index("empty-queue") if reset else 0,
                                  0,0x4843 if legacy else 0x4844)
                return row if legacy else row+hc.EXT.pack(2 if reset else 1,1,commands,0x4843)

            host = sample(True)
            for code, variant, label in (
                    (1, {}, "command"), (2, {}, "approximate command"), (3, {}, "approximate command"),
                    (1, dict(fallback=True), "approximate command"),
                    (1, dict(fallbacks=["held pose"]), "approximate command"),
                    (1, dict(fallbacks=["recovery blend"]), "approximate command"),
                    (1, dict(afterSequence=3,afterCaptureUs=48000,alpha=.5), "approximate blend endpoint"),
                    (0, {}, "unknown")):
                ext.write_bytes(record(0,1)+record(1,code))
                row = report(*sample(**variant), host=host)[0]
                self.assertEqual(row["host"][1][0], label)
                self.assertEqual(row["after"]["commands"], hc.COMMANDS[code])
                self.assertEqual(row["classification"], "d" if label == "command" else "e")
                self.assertEqual(row["hostStep"], "corresponding host step" if label == "command"
                                 else "possible host step")
            for old in (b"", record(0,0,legacy=True)+record(1,0,legacy=True), record(0,0)+record(1,0)):
                ext.write_bytes(old)
                row = report(*sample(), host=host)[0]
                self.assertEqual([match[0] for match in row["host"]], ["unknown"]*2)
                self.assertEqual(row["classification"], "e")
            ext.write_bytes(record(0,1)+record(1,4))
            stats = Counter()
            self.assertEqual(len(list(hc.companion(path, stats))), 1)
            self.assertEqual(stats["invalid tail"], 1)
            ext.write_bytes(record(0,1)+record(1,0,reset=True))
            self.assertEqual(report(*sample(peer=False))[0]["classification"], "b")
            row = report(*sample(generation=7,peer=False))[0]
            self.assertEqual(row["classification"], "e")
            self.assertIn("same-life attribution unknown", row["evidence"])
            self.assertEqual(row["after"]["reset"], ["native-marker",8,2])
            self.assertTrue(row["observations"]["reset"])
            self.assertIsNone(row["observations"]["loss"])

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
            extended = hc.ROW.pack(2,1,103,21,0,5,hc.CHECK.index("held-submit"),4,0x4844)
            extended += hc.EXT.pack(3,1,0,0x4843)
            for n in range(48):
                e.write_bytes(row+extended[:n])
                self.assertEqual(len(list(hc.companion(p, Counter()))),1)
            e.write_bytes(row+extended)
            self.assertEqual(list(hc.companion(p, Counter()))[-1][-5:],("held-submit","receive-busy",3,1,"unknown"))
            e.write_bytes(hc.ROW.pack(1,0,100,20,0,5,hc.CHECK.index("required"),2,0x4843))
            self.assertEqual(list(hc.companion(p, Counter()))[0][5], "legacy-retry-unknown")
            p.write_bytes(json.dumps(dict(batch=1,actors=[[1,2,1,1,3,0,4,5,6,"human",0,7,8,9,10,1]],
                draws=[[0,9,100,1,1,[1,2,3]]])).encode()+b'\n{"batch":')
            stats = Counter()
            self.assertEqual(list(hc.draws(p,False,stats))[0]["parts"][-1],20)
            self.assertEqual(stats["short motion tail"],1)
            e.write_bytes(hc.ROW.pack(1,0,200,21,0,5,3,0,0x4843))
            self.assertIsNone(list(hc.draws(p,False,stats))[0]["parts"][-1])


if __name__ == "__main__":
    unittest.main()
