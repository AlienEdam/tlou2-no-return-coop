"""Paired drawn-root and capture continuity controls."""
import hashlib
import json
import math
import os
from pathlib import Path
import tempfile
import unittest

import enemy_motion as motion


ROOM = [14, 23, 4, 1]
HOST, GUEST = 110, 220
OFFSET = 7_000_000
START = 1_000_000
STEP = 20_000
KEY = (*ROOM, 55, 0, HOST, GUEST)


def batch(host, samples=None):
    # The owner writes a physical display observation in an independent clock
    # domain. Deliberately give both sides the same (wrong) command and body.
    labels = ["stock navigation", "between evaluated jobs", "no ordinary root observed", "host native",
              "signed birth", "corroborated ordinary gap"]
    actor = [*KEY, 19 if host else 71, "stalker", int(host), 120, 44, 56, 73, 8 if host else 3]
    draws = []
    for i,x in (samples if samples is not None else
                ([(j,3.) for j in range(-2,9)] if host else list(enumerate((3,3,9,9,9,3,3))))):
        rig = [x,1,2]
        draws.append([0,i+100,START+i*STEP+(OFFSET if host else 0),1,1,rig,0,1,2,3,5,
                      [80,1,2],[80,1,2],None,rig,i+100,0])
    clocks = [[*ROOM, t, t+OFFSET+1000 if host else t+2000, int(host),actor[-1]] for t in (500000,2500000)]
    return dict(v=1,batch=1,draws=draws,relocations=[],actors=[actor],labels=labels,clocks=clocks)


def results(host=None,guest=None):
    c=motion.Capture()
    c.batch(host if host is not None else batch(True),("LAN",1,90),True)
    c.batch(guest if guest is not None else batch(False),("PC1",2,40),False)
    return motion.score_capture(c)


class EnemyMotionTests(unittest.TestCase):
    def test_time_thresholds_and_actual_rigs_on_both_seats(self):
        for reversed_roles in (False,True):
            c=motion.Capture()
            for host,who in ((True,"PC1" if reversed_roles else "LAN"),(False,"LAN" if reversed_roles else "PC1")):
                c.batch(batch(host),(who,1,100),host)
            report=motion.score_capture(c)
            r=report["byArchetype"]["stalker"]
            self.assertEqual((r["matchedDraws"],r["pairedMs"],r["guestConsecutiveSteps"]),(7,120,6))
            self.assertAlmostEqual(r["over2Ms"],200/3)
            self.assertAlmostEqual(r["over5Ms"],140/3)
            self.assertEqual(r["unsignedStepsOver1m"],2)
            episode,=report["episodes"]
            self.assertEqual((episode["hostGeneration"],episode["guestGeneration"],episode["maxGapM"]),(19,71,6))
            self.assertAlmostEqual(episode["startGuestUs"],START+STEP*(1+1/3))
            self.assertAlmostEqual(episode["endGuestUs"],START+STEP*(4+2/3))
            self.assertEqual(episode["evidence"]["navigation"],"stock navigation")
            self.assertEqual(episode["hostRig"],(3.,1,2))
            self.assertEqual(episode["cause"],"unresolved")

    def test_missing_clock_draw_visibility_and_binding_split_time(self):
        h,g=batch(True),batch(False)
        g["clocks"][1][5]+=200000
        r=results(h,g)["byArchetype"]["stalker"]
        self.assertEqual((r["matchedDraws"],r["pairedMs"],r["unmeasuredMs"]),(0,0,120))
        h,g=batch(True),batch(False)
        g["draws"][3][4]=0
        del g["draws"][4]
        g["actors"].append([*g["actors"][0]])
        g["actors"][1][8]+=1
        g["draws"][-1][0]=1
        v=results(h,g)
        self.assertEqual(v["byArchetype"]["stalker"]["pairedMs"],40)
        self.assertEqual(v["byArchetype"]["stalker"]["guestConsecutiveSteps"],2)
        h["actors"][0][7]+=1
        v=results(h,g)
        self.assertEqual(v["byArchetype"]["stalker"]["matchedDraws"],0)
        self.assertEqual(len(v["missingOccurrences"]),2)

    def test_host_gap_cannot_be_filled_with_guest_command(self):
        h,g=batch(True),batch(False)
        h["clocks"][1][-1]+=1
        self.assertEqual(results(h,g)["byArchetype"]["stalker"]["matchedDraws"],0)
        h,g=batch(True),batch(False)
        h["draws"]=[d for d in h["draws"] if d[1] != 103]
        r=results(h,g)["byArchetype"]["stalker"]
        self.assertGreater(r["unmeasuredMs"],0)
        self.assertLess(r["pairedMs"],120)
        h=batch(True)
        h["actors"].append(list(h["actors"][0]))
        h["actors"][1][8]+=1
        for d in h["draws"]:
            if d[1]>=103:
                d[0]=1
        v=results(h,g)
        self.assertTrue(all(e["startGuestUs"]>=START+3*STEP or e["endGuestUs"]<=START+3*STEP
                            for e in v["episodes"]))

    def test_two_live_handles_for_one_frame_are_unscored(self):
        g=batch(False)
        g["actors"].append(list(g["actors"][0]))
        g["actors"][1][12]+=1
        duplicate=list(g["draws"][3])
        duplicate[0]=1
        duplicate[2]+=2
        g["draws"].append(duplicate)
        row=results(batch(True),g)["byArchetype"]["stalker"]
        self.assertEqual(row["matchedDraws"],6)
        self.assertEqual(row["pairedMs"],80)

    def test_signed_exemption_needs_matching_frame_generation_and_host_draw(self):
        for label,gen,target,expected in ((4,71,3,1),(5,71,3,0),(4,72,3,0),(4,71,8,0)):
            g=batch(False)
            g["actors"].append(list(g["actors"][0]))
            g["actors"][1][8]=gen
            g["relocations"]=[[1,105,START+5*STEP-2,label,0,[9,1,2],[target,1,2],[target,1,2],105]]
            self.assertEqual(results(batch(True),g)["byArchetype"]["stalker"]["signedStepsOver1m"],expected)
        g=batch(False)
        g["relocations"]=[[0,102,START+2*STEP-2,4,0,[3,1,2],[9,1,2],[9,1,2],102]]
        self.assertEqual(results(batch(True),g)["byArchetype"]["stalker"]["signedStepsOver1m"],0)

    def test_journal_manifest_crash_tail_and_unobserved_occurrence(self):
        with tempfile.TemporaryDirectory() as temp:
            folder=Path(temp);statuses={};manifest={"machines":{}}
            for seat,host in (("LAN",True),("PC1",False)):
                (folder/seat).mkdir()
                s=statuses[seat]=dict(role="host" if host else "guest",build="local",processId=7,
                                      processCreationFiletime=15)
                path=folder/seat/"NoReturnStandalone.enemy-motion.7.15.jsonl"
                path.write_bytes(json.dumps(batch(host)).encode()+b'\n{"v":')
                manifest["machines"][seat]={"files":[dict(path=path.name,kind="enemyMotion",
                    sha256=hashlib.sha256(path.read_bytes()).hexdigest())]}
                (folder/seat/"NoReturnStandalone.status.json").write_text(json.dumps(s))
            (folder/"manifest.json").write_text(json.dumps(manifest))
            res=motion.score_session(folder,{"LAN":"LAN","PC1":"PC1"},statuses,lambda _:None)
            self.assertEqual(len(res["files"]),2)
            self.assertEqual(len(res["issues"]),2)
            self.assertEqual(res["byArchetype"]["stalker"]["matchedDraws"],7)
            manifest["machines"]["LAN"]["files"][0]["sha256"]="0"*64
            (folder/"manifest.json").write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError,"SHA-256"):
                motion.score_session(folder,{"LAN":"LAN","PC1":"PC1"},statuses,lambda _:None)

    def test_compiled_archived_rig_readback(self):
        name=os.environ.get("NR_ENEMY_MOTION_FIXTURE")
        if not name:
            self.skipTest("compiled paired capture fixture is supplied by the feature guard")
        c=motion.Capture()
        for seat,host in (("LAN",True),("PC1",False)):
            p,=(Path(name)/seat).glob("*.jsonl")
            c.read(p,(seat,1,100),host,None)
        r=motion.score_capture(c)
        episode,=r["episodes"]
        jump,=r["guestStepsOver1m"]
        # Independent archived LAN rig 49419 and PC1 rig 43643.
        expected=math.dist((-2.589462757,1.577406406,-238.325134277),(-12.0363302,1.58840573,-247.643616))
        self.assertAlmostEqual(episode["maxGapM"],expected,places=4)
        self.assertAlmostEqual(jump["metres"],13.4744091,places=4)
        self.assertEqual(r["byArchetype"]["stalker"]["unsignedStepsOver1m"],1)
        self.assertGreater(r["byArchetype"]["stalker"]["over5Ms"],0)
        self.assertEqual(len(r["captureCoverage"]),2)
        self.assertTrue(all(s["closedAndDrained"] for s in r["captureCoverage"]))
        (Path(name)/"paired-measurement.json").write_text(json.dumps(r,indent=2)+"\n")


if __name__=="__main__":
    unittest.main(verbosity=2)
