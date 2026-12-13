import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from cover_posture import compare


class CoverPostureReplay(unittest.TestCase):
    def seat(self, path, host):
        path.mkdir()
        status = dict(role='host' if host else 'guest', build='fixture', processId=1, processCreationFiletime=2)
        (path / 'NoReturnStandalone.status.json').write_text(json.dumps(status))
        room = [10, 20, 30, 40]
        actor = [*room, 55, 0, 6, 7, 1, 'human', int(host), 1, 2, 3, 4, 1]
        batch = dict(v=1, batch=1, actors=[actor], clocks=[], draws=[], humanPresentation=[], postureHeights=[])
        for sent in (10000, 200000):
            batch['clocks'].append([*room, sent, sent + (5000 if host else 2000), int(host), 1])
        for i in range(11):
            us = 30000 + i * 10000 + (4000 if host else 0)
            batch['draws'].append([0, i + 1, us, 1, 1, [0, 0, 0]])
            batch['humanPresentation'].append(dict(draw=i, aiSampleTick=1, localAiFlags=4,
                                                   animation=dict(outcome='native-owned')))
            if host and i == 7:
                continue
            high = not host and i in (3, 4, 7, 8)
            batch['postureHeights'].append([i, 1.0 if high else 0.6, 1.6 if high else 1.0])
            batch['humanPresentation'][-1].update(pelvisWorld=[0, 1.0 if high else 0.6, 0],
                                                   neckWorld=[0, 1.6 if high else 1.0, 0])
        (path / 'NoReturnStandalone.enemy-motion.1.2.jsonl').write_text(json.dumps(batch) + '\n')
        return batch

    def test_clock_bracket_and_duration(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            self.seat(root / 'PC1', False)
            self.seat(root / 'LAN', True)
            compare(root, root / 'out', (.7, 1.2), (.9, 1.5), .15)
            result = json.loads((root / 'out/summary.json').read_text())
            enemy, = result['enemies']
            episode, = enemy['episodes']
            self.assertEqual((episode['firstFrame'], episode['lastFrame'], episode['draws']), (4, 5, 2))
            self.assertEqual((episode['observedSpanUs'], episode['throughNextDrawUs']), (10000, 20000))
            self.assertEqual(enemy['counts']['host-bracket-incomplete'], 3)
            rows = [json.loads(s) for s in (root / 'out/draws.jsonl').read_text().splitlines()]
            self.assertEqual(len(rows), 11)
            self.assertEqual(rows[3]['guestWitness']['animation']['outcome'], 'native-owned')

    def test_rebinding_and_no_coverage(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            self.seat(root / 'PC1', False)
            host = self.seat(root / 'LAN', True)
            host['actors'].append(host['actors'][0].copy())
            host['actors'][1][12] += 100
            host['draws'][3][0] = 1
            path = root / 'LAN/NoReturnStandalone.enemy-motion.1.2.jsonl'
            path.write_text(json.dumps(host) + '\n')
            compare(root, root / 'out', (.7, 1.2), (.9, 1.5), .15)
            result = json.loads((root / 'out/summary.json').read_text())
            self.assertFalse(result['enemies'][0]['episodes'])
            host['clocks'].clear()
            path.write_text(json.dumps(host) + '\n')
            compare(root, root / 'out', (.7, 1.2), (.9, 1.5), .15)
            result = json.loads((root / 'out/summary.json').read_text())
            self.assertEqual(result['enemies'][0]['counts'], {'clock-unavailable': 11})


if __name__ == '__main__':
    unittest.main()
