import tempfile
import unittest
from pathlib import Path

from infected_continuity import ROW, OLD, CAP, analyze, digest, legacy, read


def record(n, kind, binding=3, stream=7, seq=0, detail=0, frames=0, layout=0, start=None):
    values = [n, kind, 1, 123, start or 2*n, 2*n+1, binding, stream, 80+n,
              seq, detail, layout, frames]
    return ROW.pack(*values, digest(values))


def run(*rows):
    with tempfile.TemporaryDirectory() as folder:
        f = Path(folder)/'test.bin'
        f.write_bytes(b''.join(rows))
        return analyze(read(f))


class Reader(unittest.TestCase):
    def test_hierarchy(self):
        before = record(1, 9, seq=7, detail=6+16+64+256, layout=5)
        after = record(2, 9, seq=7, detail=23, layout=2, frames=3)
        doc = run(before, after)
        d, = doc['hierarchy']
        self.assertEqual((d['step'], d['failure'], d['roster'], d['gate']), ('hierarchy', 'null', 'bound', 'ready'))
        self.assertTrue(d['sameAddressReadable'])
        self.assertIsNone(d['sameBodyReadable'])
        self.assertFalse(doc['episodes'])
        self.assertIsNone(run(before, after[:-1])['hierarchy'][0]['nextFrame'])
        self.assertTrue(run(before, record(2, 9, seq=8, detail=23, layout=2, frames=3))['hierarchy'][0]['sameAddressReadable'])

    def test_packed_hierarchy(self):
        head = 10 | (18 << 8)
        tail = (23 << 11) | (1 << 16) | (16 << 17) | (1 << 25) | (1 << 26)
        data = [1, head, 1 | tail, 123, 9, 55, 3, 7, 80, 66, 101, 3 | (4 << 16), 8]
        packed = ROW.pack(*data, digest(data))
        doc = run(packed, record(4, 5, seq=10, start=12))
        d, = doc['hierarchy']
        self.assertEqual(d['actor'], 3 << 32 | 55)
        self.assertEqual(d['target'], 4 << 32 | 66)
        self.assertEqual(d['nextFrame']['target'], d['actor'])
        self.assertEqual(d['nextFrame']['actor'], d['target'])
        self.assertEqual(d['nextFrame']['ms'], 139)
        self.assertEqual(doc['episodes'][0]['first']['hierarchyCode'], 2)
        self.assertEqual(doc['episodes'][0]['recovery']['serial'], 4)
        self.assertFalse(doc['gaps'])
        self.assertTrue(run(packed[:-1] + bytes([packed[-1] ^ 1]))['gaps'])

    def test_first_cause(self):
        doc = run(record(1, 3, layout=1+4+32+64),
                  record(2, 1, seq=3, detail=6 | 15 << 8),
                  record(3, 1, stream=8, seq=374, detail=1),
                  record(4, 3, binding=4, stream=9, layout=2),
                  record(5, 1, binding=4, stream=10, detail=1),
                  record(6, 4, binding=5, stream=12),
                  record(7, 1, binding=5, stream=13, detail=2, frames=1),
                  record(8, 5, binding=5, stream=13, seq=48, frames=16))
        s, = doc['episodes']
        self.assertEqual([r['serial'] for r in s['moves']], [1, 4])
        self.assertEqual([r['serial'] for r in s['effects']], [2, 3, 5, 6, 7])
        self.assertEqual(s['first']['serial'], 2)
        self.assertEqual(s['recovery']['serial'], 8)
        self.assertEqual(doc['table'], [dict(cause='body not followed', count=1, stockFrames=16,
                         controller='same', instance='same', model='different', skeleton='same', buffers='unknown')])

    def test_late_and_mismatched(self):
        doc = run(record(1, 1, detail=6), record(2, 5, start=1, seq=7),
                  record(3, 4), record(4, 5, seq=12, stream=6), record(5, 5, seq=13, binding=2),
                  record(6, 5, seq=0), record(7, 5, seq=21, frames=1))
        s, = doc['episodes']
        self.assertEqual([r['serial'] for r in s['ambiguous']], [2, 4, 5, 6])
        self.assertEqual(s['recovery']['seq'], 21)

    def test_unknown_gap_and_tail(self):
        doc = run(record(1, 1, detail=6), record(2, 4), record(3, 0),
                  record(4, 6, frames=8), b'ab')
        self.assertEqual(doc['open'], 1)
        self.assertEqual(len(doc['gaps']), 2)
        self.assertEqual(doc['table'][0]['cause'], 'unknown')
        self.assertEqual(doc['table'][0]['stockFrames'], 8)

    def test_gap_before_loss(self):
        doc = run(record(1, 0), record(2, 3, layout=65), record(3, 1, detail=6),
                  record(4, 5, seq=24, stream=8), record(5, 1, detail=1, seq=24, stream=8))
        self.assertEqual([r['cause'] for r in doc['table']], ['unknown', 'queue clear'])
        self.assertEqual(doc['moves'][0]['skeleton'], 'unknown')

    def test_overlap(self):
        doc = run(record(1, 1, detail=6), record(2, 1, detail=1, start=1),
                  record(3, 4), record(4, 8), record(5, 5, seq=24, frames=1))
        self.assertEqual(doc['table'][0]['cause'], 'unknown')
        self.assertEqual(doc['episodes'][0]['recovery']['seq'], 24)

    def test_seal_cap_and_summary(self):
        self.assertLessEqual(CAP * ROW.size, 32_000_000)
        self.assertEqual(len(run(record(1, 7))['gaps']), 1)
        self.assertEqual(len(run(record(1, 5)[:-4]+bytes(4))['gaps']), 1)
        self.assertEqual(run(record(1, 6, seq=19, detail=62))['totals'], dict(jobs=81, stock=19, host=62))

    def test_move_shares_a_row_with_refusal(self):
        doc = run(record(1, 2, seq=3, detail=7, layout=(1 << 31) + 4 + 32),
                  record(2, 4), record(3, 5, seq=12, frames=1))
        self.assertEqual(len(doc['moves']), 1)
        self.assertEqual(doc['table'][0]['instance'], 'same')
        self.assertEqual(doc['table'][0]['model'], 'different')
        self.assertEqual(doc['table'][0]['buffers'], 'unknown')

    def test_old_selection(self):
        rows = []
        def add(kind, **kwargs):
            values = [len(rows)+1, kind, 90, 1, 1] + [0]*18
            for key, val in kwargs.items():
                values[5+int(key[1:])] = val
            rows.append(OLD.pack(*values, digest(values, True)))
        add(1, p1=3)
        add(4, p0=100, p1=1, p16=6)
        add(5, p1=3, p3=7, p5=6)
        add(3, p0=100, p2=2, p4=3, p10=6, p13=13, p14=1)
        add(3, p2=3, p4=3, p10=7, p13=(1 << 32) | 11)
        add(4, p0=101, p1=4, p16=7)
        add(3, p0=101, p2=4, p4=3, p10=7, p13=13, p14=4)
        s, = analyze(legacy(rows))['episodes']
        self.assertEqual(s['recovery']['seq'], 4)
        self.assertEqual(s['stockFrames'], 1)


if __name__ == '__main__':
    unittest.main()
