import io
import tempfile
import unittest
from pathlib import Path

import infected_continuity as ic


def event(kind, serial, life=1, **values):
    fields = ic.SCHEMA[kind].split()
    assert set(values) <= set(fields), set(values)-set(fields)
    words = [serial, ic.KINDS.index(kind), 100, 1000+serial, life]
    words += [values.get(f, 0) for f in fields]
    words += [0]*(23-len(words))
    return ic.ROW.pack(*words, ic.digest(words))


class Reader(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name)/'capture.bin'

    def scan(self, *rows):
        self.path.write_bytes(b''.join(rows))
        return ic.analyze(ic.read(self.path), io.StringIO())

    @staticmethod
    def body(n, pointer, ac, rig=20, valid=1):
        return event('body', n, at=100+n, body=pointer, control=ac, op=10+n, registered=50,
                     instance=7, model=pointer+100, resource=rig, hierarchy=9, skeleton=4, layout=16,
                     joints=80, locals=55, models=56, valid=valid, visible=4)

    def test_immediate_baseline_not_enrolment(self):
        data = self.scan(self.body(1, 50, 10), self.body(2, 51, 11), self.body(3, 52, 11),
                         self.body(4, 52, 11, 22), self.body(5, 53, 11, 22, valid=0))
        a,b,c = data['moves']
        self.assertFalse(a['proved'])
        self.assertTrue(b['proved'])
        self.assertEqual(b['compare']['model'], 'changed')
        self.assertEqual(c['compare']['resource'], 'unknown')
        self.assertEqual(data['proved'], 1)
        self.assertEqual(data['table']['move / no observed reset']['count'], 3)
        self.assertEqual(data['policy']['r643'], 'unknown')

    def test_revoke_and_first_fresh_job(self):
        stamp = 6*16+1
        data = self.scan(event('job',1,op=1,at=100,pick=11,result=13),
            event('reset',2,reset=6,parent=11,previous=3,stream=4),
            event('reset',3,reset=1,previous=4,stream=5,queue=1,last=11),
            event('reset',4,reset=1,previous=5,stream=6,queue=2),
            event('job',5,op=2,at=101,result=2**32+11,versions=6,stamp=stamp),
            event('job',6,op=3,at=101,result=2**32+11,versions=6,stamp=stamp),
            event('job',7,op=4,at=102,result=14,pick=11),
            event('job',8,op=5,at=103,result=13,pick=14),
            event('render',9,op=5,at=103,jobs=1,seq=14))
        self.assertEqual(data['stock'],1)
        ep,=data['episodes']
        self.assertEqual((ep['cause'],len(ep['effects'])), ('network / expired roster',3))
        self.assertEqual(ep['recovery']['op'],5)
        self.assertEqual(ep['render']['seq'],14)
        self.assertEqual(data['moves'],[])

    def test_unknown_unbound_and_stale_stamp(self):
        data = self.scan(event('reset',1,reset=5,previous=8,stream=9),
                         event('unbound',2,life=0,at=8,control=12,stock=1),
                         event('job',3,at=9,stamp=2,versions=9,result=2**32+11))
        self.assertEqual(data['unknown'],1)
        self.assertEqual(data['episodes'][0]['attribution'],'unknown')
        self.assertEqual(data['table']['unknown / unverified stamp']['stock'],1)

    def test_corruption_gaps_and_partial_tail(self):
        invalid=bytearray(self.body(2,45,3))
        invalid[60]^=1
        data=self.scan(self.body(1,50,3),invalid,self.body(3,51,3),event('lost',4),self.body(5,52,3),b'end')
        self.assertEqual(len(data['losses']),3)
        self.assertFalse(data['moves'])

    def test_old_body_and_distinct_lives(self):
        data=self.scan(self.body(1,50,3),self.body(2,51,3),event('permit',3,body=50,stage=2),
                       event('reset',4,life=2,previous=2,stream=3,reset=3))
        self.assertEqual(data['moves'][0]['read'],'instance field readable, hierarchy unavailable')
        self.assertIsNone(data['moves'][0]['reset'])
        self.assertEqual(data['episodes'][0]['cause'],'network / native marker')

    def test_alternate_tapes(self):
        paths=[self.path.with_suffix('.'+str(i)) for i in range(3)]
        for path, decisions in zip(paths,[(0,0,1),(0,1,1),(1,1,0)]):
            rows=[]
            for serial, host in enumerate(decisions,1):
                row=[serial,7 if serial<3 else 8,0,3,0,0,0,0,host]+[0]*11
                rows.append(' '.join(map(str,row)))
            path.write_text('\n'.join(rows))
        result=ic.compare(paths)
        self.assertEqual(result['r650']['saved'],0)
        self.assertEqual(result['r643'],dict(saved=1,added=1,remaining=1))
        for path in paths:
            lines=path.read_text().splitlines()
            path.write_text('\n'.join([lines[1],lines[0],lines[2]]))
        self.assertEqual(ic.compare(paths),result)
        for path in paths:
            packet = path.read_text().splitlines()[0].split()
            packet[3] = '1'
            path.write_text(' '.join(packet)+'\n'+path.read_text())
        self.assertEqual(ic.compare(paths),result)
        for path in paths:
            path.write_text(path.read_text().splitlines()[0]+'\n'+path.read_text())
        with self.assertRaises(ValueError):
            ic.compare(paths)
        paths[-1].write_text('')
        with self.assertRaises(ValueError):
            ic.compare(paths)


if __name__ == '__main__':
    unittest.main()
