from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import human_playback as hp


def row(frame, **overrides):
    fields = dict.fromkeys(hp.FIELDS, 0)
    fields.update(hostBoot=1, guestBoot=2, run=3, encounter=4, spawner=5, entity=6,
                  handle=7, generation=0x10001, body=8, frame=frame, us=frame*1000,
                  drawTick=frame*10, flags=46, mask=255, views=1, epoch=11,
                  receiver=1, batch=frame, owner=2, seal=0x32504348)
    fields.update(overrides)
    return hp.ROW.pack(*(fields[k] for k in hp.FIELDS))


class Playback(unittest.TestCase):
    def decode(self, *parts):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / 'history.bin'
            path.write_bytes(b''.join(parts))
            self.stats = Counter()
            return list(hp.samples(path, self.stats))

    def test_transitions(self):
        stamp = (11 << 32) | (6 << 4) | 5
        first, changed, same = self.decode(
            row(1), row(3, body=9, owner=3, flags=34, mask=0, views=2,
                        requestTick=27, requestCaller=42, reset=stamp, handbacks=2),
            row(4, body=9, owner=1, requestTick=27, requestCaller=42,
                reset=stamp, handbacks=2))
        self.assertEqual(first['events'], [])
        self.assertEqual(changed['gapFrames'], 1)
        self.assertEqual(changed['fromBody'], 8)
        self.assertEqual(changed['owner'], 'held')
        self.assertCountEqual(changed['events'], ['move', 'owner', 'mask', 'active views',
                              'visibility', 'visibility request', 'root handback', 'playback handback'])
        self.assertEqual(changed['requestWriter'], 42)
        self.assertIsNone(changed['visibilityWriter'])
        self.assertIsNone(changed['maskWriter'])
        self.assertNotIn('visibility request', same['events'])
        self.assertEqual(self.stats['playback handback'], 1)

    def test_life_scope_and_missing_samples(self):
        for changed in [dict(handle=9), dict(generation=1), dict(entity=10),
                        dict(run=5), dict(encounter=6), dict(ordinal=7), dict(flags=47)]:
            with self.subTest(changed=changed):
                records = self.decode(row(1), row(2, body=12, **changed))
                self.assertEqual(records[1]['events'], [])
        records = self.decode(row(1), row(2, flags=2, owner=0, reset=(11 << 32) | 13),
                              row(3, flags=32, reset=(12 << 32) | 5), row(4, body=19))
        self.assertIsNone(records[1]['visible'])
        self.assertEqual(records[1]['owner'], 'unknown')
        self.assertFalse(any(self.stats[k] for k in ('mask', 'visibility', 'move', 'playback handback')))

    def test_handback_survives_unsampled_draws(self):
        stamp = (11 << 32) | (6 << 4) | 5
        self.decode(row(1, reset=stamp), row(2, receiver=0, epoch=0, owner=0),
                    row(3, reset=stamp), row(4, reset=stamp + 16))
        self.assertEqual(self.stats['playback handback'], 2)

    def test_prefix_and_corruption(self):
        self.assertEqual(hp.LIMIT, 67108800)
        self.assertEqual(len(self.decode(row(1), b'x')), 1)
        self.assertEqual(self.stats['short tail'], 1)
        for bad in [row(1), row(2, seal=3), row(2, owner=4), row(2, generation=0)]:
            with self.assertRaises(ValueError):
                self.decode(row(1), bad)


if __name__ == '__main__':
    unittest.main()
