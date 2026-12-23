"""Paired drawn-root and capture continuity controls."""
import hashlib
import json
import math
import os
from pathlib import Path
import tempfile
import struct
import subprocess
import unittest

import enemy_motion as motion
import enemy_puppet_replay as puppet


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
    def test_dog_rejection_is_not_an_invisible_draw(self):
        guest = batch(False, [(0, 1.)])
        guest["actors"][0][9] = "dog"
        guest["draws"][0][4] = 0
        c = motion.Capture()
        c.batch(guest, ("PC1", 2, 40), False)
        self.assertEqual(c.kinds[KEY], {"dog"})
        self.assertEqual(len(c.draws[KEY][False]), 1)
        self.assertFalse(c.draws[KEY][False][0].drawn())
        sample = motion.dog_summary(dict(received=4, stored=3, applied=1, rejectedJobs=2))
        self.assertEqual([sample[k] for k in ("received", "stored", "applied", "rejectedJobs")], [4,3,1,2])
        self.assertIsNone(sample["visibleRigs"])
        self.assertEqual(len(c.draws[KEY][False]), 1)

    def test_infected_glide_requires_measured_jobs_and_resolves_writers(self):
        guest=batch(False,[(i,.02*i) for i in range(13)])
        guest["hostRootDraws"]=[dict(draw=i,owner="ordinary",pose="fresh",submitted=row[5],sequence=i+1)
                                for i,row in enumerate(guest["draws"])]
        guest["infectedRenderDraws"]=[dict(draw=i,yaw=0,writer="host stream",owner="ordinary",stockJobs=1)
                                      for i in range(13)]
        def measure():
            return results(guest=guest)["infectedRender"]
        r=measure()
        self.assertEqual(r["archetypes"]["stalker"]["glideUs"],240000)
        self.assertEqual(len(r["streaks"][0]["frames"]),12)
        guest["infectedRenderDraws"][6].update(stockJobs=0,yaw=None)
        row=measure()["archetypes"]["stalker"]
        self.assertEqual((row["glideUs"],row["unknownMovementUs"]),(0,240000))
        self.assertIsNone(row["fullPerMinute"])
        guest["hostRootDraws"][7].update(submitted=[.21,1,2],resetMask=32)
        result=measure()
        self.assertAlmostEqual(result["contrary"][0]["metres"],.07)
        guest["hostRootDraws"][0]["submitted"]=[1.,1,2]
        self.assertEqual([r["frame"] for r in measure()["contrary"]],[100,107])
        self.assertEqual(result["resets"][0]["reason"],"signed or physical handback")

    def test_far_time_uses_the_ending_decision_and_fractional_crossings(self):
        c=motion.Capture()
        c.batch(batch(True),("LAN",1,90),True)
        c.batch(batch(False),("PC1",2,40),False)
        rows=motion.latest(c.draws[KEY][False])
        labels={102:"signed action trace",105:"hold stale host packet"}
        strata={(KEY,d.segment,d.frame,d.us,d.gen):("stalker",labels.get(d.frame,"stream")) for d in rows}
        buckets=puppet.FarTime(strata)
        result=motion.score_capture(c,observe_interval=buckets.interval)
        buckets.reconcile(result["byArchetype"])
        for edge in labels.values():
            row=buckets.rows["stalker"][edge]
            self.assertEqual((row["intervals"],row["pairedMs"]),(1,20))
            self.assertAlmostEqual(row["over2Ms"],40/3)
            self.assertAlmostEqual(row["over5Ms"],10/3)
        self.assertEqual(buckets.rows["stalker"]["stream"]["over5Ms"],40)
        rows[2].visible=False
        hidden=puppet.FarTime(strata)
        result=motion.score_capture(c,observe_interval=hidden.interval)
        hidden.reconcile(result["byArchetype"])
        self.assertNotIn("signed action trace",hidden.rows["stalker"])
        self.assertEqual(result["byArchetype"]["stalker"]["unmeasuredMs"],40)

    def test_puppet_reason_uses_current_owner_and_packet_evidence(self):
        c=motion.Capture()
        c.batch(batch(False),("PC1",2,40),False)
        prev,d=motion.latest(c.draws[KEY][False])[:2]
        d.nav="native participant navigation"
        d.owner="unobserved"
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),"committed native participant")
        d.nav_frame-=1
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),"owner unobserved")
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,"signed action trace"),"signed action trace")
        d.owner="host ordinary"
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),puppet.ORDINARY)
        d.binding=(*d.binding[:3],d.binding[3]+1)
        self.assertTrue(puppet.same_drawn_rig(prev,d))
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),puppet.SAME_RIG_REBIND)
        d.binding=(d.binding[0],d.binding[1],d.binding[2]+1,d.binding[3])
        self.assertFalse(puppet.same_drawn_rig(prev,d))
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),puppet.REBIND)
        d.binding=(d.binding[0],0,d.binding[2],d.binding[3])
        self.assertEqual(puppet.frame_reason("runner",prev,d,False,None),puppet.UNBOUND_RIG)
        self.assertEqual(puppet.frame_reason("runner",prev,d,True,None),puppet.SPATIAL)
        d.age=151
        self.assertEqual(puppet.decision_label("hold displayed",puppet.ORDINARY,d),"hold stale host packet")
        d.wire=None
        self.assertEqual(puppet.decision_label("hold displayed",puppet.ORDINARY,d),"hold missing host position")

    def test_positive_stun_needs_a_matching_clear_and_local_clock_witnesses(self):
        fields=("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId")
        identity=dict(zip(fields,KEY),generation=71)
        events=[dict(identity,tick=1010,event="guest-stun-readback"),dict(identity,tick=1050,event="guest-clear-readback")]
        anchors=[(tick,(tick+250)*1000) for tick in (1000,1020,1040,1060)]
        windows=puppet.stun_windows(events,anchors)[KEY,71]
        self.assertEqual(puppet.stun_at(windows,1280000),"guest stun between clock witnesses")
        self.assertEqual(puppet.stun_at(windows,1265000),"guest stun in calibrated readback window")
        self.assertEqual(puppet.stun_at(windows,1260000),"stun transition timing uncertain")
        self.assertIsNone(puppet.stun_at(windows,1305000))
        self.assertFalse(puppet.stun_windows(events,[]))
        events[-1]["generation"]+=1
        self.assertFalse(puppet.stun_windows(events,anchors))

    def test_native_yield_displacement_reentry_and_anchor_boundaries(self):
        if not os.environ.get("NR_ENEMY_MOTION_FIXTURE"):
            self.skipTest("compiled enemy replay supplied by the feature guard")
        exe=Path(__file__).resolve().parents[1]/"build/standalone-tests.exe"
        # Track, frame, consecutive, ordinary, signed landing, recorded XYZ.
        rows=[(1,1,0,0,0,(0,0,0)),(1,2,1,1,0,(0,0,0)),(1,3,1,1,0,(10,0,0)),
              (1,4,1,0,0,(10.25,-.25,.5)),(1,5,1,0,0,(10.5,.1,.4)),
              (1,6,1,1,0,(11,0,0)),(1,7,1,1,0,(12,0,0)),(1,8,1,0,1,(80,10,5)),
              (1,11,0,0,0,(-10,2,-1)),(2,12,1,0,0,(100,2,9))]
        with tempfile.TemporaryDirectory() as folder:
            src=Path(folder)/"input.tsv"
            with src.open("w",encoding="ascii") as stream:
                for track,f,cont,ordinary,signed,xyz in rows:
                    print(track,f,100+16*f,cont,ordinary,1,signed,1,100,*xyz,20,0,0,file=stream)
            def run(command):
                dst=Path(folder)/command
                subprocess.run([str(exe),command,str(src),str(dst)],check=True,capture_output=True)
                return [tuple(map(float,line.split()[4:])) for line in dst.read_text().splitlines()]
            legacy,relative=run("enemy-puppet-replay"),run("enemy-puppet-displacement")
        self.assertGreater(relative[2][0],0)
        self.assertEqual(legacy[2],relative[2])
        self.assertEqual(legacy[3],rows[3][-1])
        for i in (3,4):
            native=tuple(y-x for x,y in zip(rows[i-1][-1],rows[i][-1]))
            actual=tuple(y-x for x,y in zip(relative[i-1],relative[i]))
            self.assertLess(math.dist(actual,native),1e-6)
        self.assertEqual(relative[5],relative[4])
        self.assertGreater(relative[6][0],relative[5][0])
        self.assertEqual(relative[7:],[r[-1] for r in rows[7:]])

    def test_stalker_limits_keep_encounters_and_missing_draws_separate(self):
        capture = motion.Capture()
        for index in range(3):
            for host, seat in ((True,"LAN"),(False,"PC1")):
                poses = [(j,3.) for j in range(-2,20)] if host else [
                    (j,3.+(6 if index==1 and j%2 else 0)) for j in range(11)]
                b = batch(host,poses)
                room = [14+index,23,4,1]
                b["actors"][0][:4] = room
                segment = b["actors"][0][-1]
                for anchor in b["clocks"]:
                    anchor[:4] = room
                b["rooms"] = [[*room,1,0,0,segment]]
                if index!=2:
                    b["rooms"].append([*room,0,len(poses),0,segment])
                else:
                    b["clocks"] = []
                capture.batch(b,(seat,1+index,90),host)
        good, bad, partial = motion.score_capture(capture)["stalkerEncounters"]
        self.assertEqual((good["over2Percent"],good["unsignedStepsUnder10"],good["pairedTimeUnder5Percent"]),(0,True,True))
        self.assertEqual((bad["unsignedStepsOver1m"],bad["unsignedStepsUnder10"],bad["pairedTimeUnder5Percent"]),(10,False,False))
        self.assertAlmostEqual(bad["over2Percent"],100*2/3)
        self.assertIsNone(partial["over2Percent"])
        self.assertIsNone(partial["unsignedStepsUnder10"])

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

    def test_solo_launch_snapshot_cannot_replace_the_role_that_recorded_motion(self):
        for host in (True, False):
            role = "host" if host else "guest"
            other = "guest" if host else "host"
            with self.subTest(role=role), tempfile.TemporaryDirectory() as temp:
                folder = Path(temp)
                seat = folder/"PC1"
                seat.mkdir()
                launch = dict(build="local", processId=7, processCreationFiletime=15)
                played = dict(launch, role=role, enemyMotion=dict(observations=7, writerCalls={"body": 18}))
                idle = dict(launch, role=other, enemyMotion=dict(observations=0, writerCalls={"body": 0}))
                pinned = seat/"NoReturnStandalone.status.7.15.json"
                journal = seat/"NoReturnStandalone.enemy-motion.7.15.jsonl"
                journal.write_text(json.dumps(batch(host))+"\n")
                def score(current, older):
                    pinned.write_text(json.dumps(older))
                    return motion.score_session(folder, {"PC1":"PC1"}, {"PC1":current}, lambda _: None)
                for current, older in ((played,idle), (idle,played)):
                    result = score(current, older)
                    self.assertEqual((len(result["files"]),result["issues"]), (1,[]))
                    if host:
                        self.assertEqual(result["writerCoverage"], [])
                    else:
                        self.assertEqual(result["writerCoverage"][0]["body"],18)
                conflict = dict(played, role=other)
                result = score(played, conflict)
                self.assertEqual(result["files"], [])
                self.assertIn("conflicting launch roles", result["issues"][0])
                journal.write_text(json.dumps(batch(not host))+"\n")
                with self.assertRaisesRegex(ValueError, "invalid motion actor or role"):
                    score(played, idle)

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

    def test_retail_body_and_matrix_writer_routes(self):
        name=os.environ.get("NR_R225_RETAIL")
        if not name:
            self.skipTest("verified offline retail file supplied by the feature guard")
        import retail
        functions={}
        read=retail.image(Path(name),functions)
        def branch(address, opcode=0xe8):
            data=read(address,5)
            self.assertEqual(data[0],opcode)
            return address+5+struct.unpack_from("<i",data,1)[0]
        # The original solver result and the later submitted local pose are separate inputs.
        self.assertEqual(branch(0x1d59828),0x1d4ed90)
        self.assertEqual(read(0x1d5982d,17),bytes.fromhex("48 8d bb 60 1d 00 00 c5 fc 10 44 24 70 c5 fc 11 07"))
        self.assertEqual(branch(0x1d5a89a),0x1dc93f0)
        self.assertEqual(branch(0x1d5a95d),0x1dc9450)
        # The tail jump passes instance+0x40 and preserves the animation job's return address.
        self.assertEqual(branch(0x17b9a53),0x133db30)
        self.assertEqual(branch(0x17b9a63),0x15745d0)
        self.assertEqual(branch(0x17b88b1),0x133db30)
        self.assertEqual(branch(0x17b88c1),0x15745d0)
        self.assertEqual(read(0x15746f2,4),bytes.fromhex("48 83 c1 40"))
        self.assertEqual(branch(0x15747bc,0xe9),0x1354f50)
        self.assertEqual([functions[rva] for rva in (0x1354f50,0x1354f86,0x1354fee)],
                         [0x1354f86,0x1354fee,0x135501f])
        self.assertEqual(read(0x135500a,10),bytes.fromhex("c5 f8 10 4f 30 c5 f8 11 4b 30"))

    def test_retail_ragdoll_motion_state(self):
        name=os.environ.get("NR_R225_RETAIL")
        if not name:
            self.skipTest("verified offline retail file supplied by the feature guard")
        import retail
        functions={}
        read=retail.image(Path(name),functions)
        physicalize=0x1ceb020
        code=read(physicalize,functions[physicalize]-physicalize)
        self.assertEqual(hashlib.sha256(code).hexdigest(),"e1a0ba96de248e494eb4bab6dd2b11cc34d2d0ad1e164a7ff6b4d8b893ccf2e4")
        # This retail routine tests the motion enum on the very composite loaded from the actor.
        self.assertEqual(struct.unpack("<I",read(0x1ceb09a+3,4))[0],0x898)
        self.assertEqual(tuple(read(0x1ceb0c7+2,2)),(0x68,3))

    def test_writer_rows_are_validated_and_attributed_to_the_recording_role(self):
        c = motion.Capture()
        for host in (False, True):
            b = batch(host)
            pos = [3, 1, 2]
            b["writes"] = [[0, START, START+1, 100, 100, 1, 0, 7, pos, pos, pos, pos, None, 1]]
            source = ("seat", 4 if host else 2, 20)
            c.batch(b, source, host)
            for field, bad in ((0, -1), (1, START+2), (3, 101), (5, 2), (8, None), (13, -1)):
                with self.subTest(host=host, field=field), self.assertRaises(ValueError):
                    row = b["writes"][0].copy()
                    row[field] = bad
                    motion.Capture().batch(dict(b, writes=[row]), source, host)
            with self.assertRaisesRegex(ValueError, "role"):
                motion.Capture().batch(b, source, not host)
            b["actors"][0][12] = 0
            with self.assertRaisesRegex(ValueError, "identity or interval"):
                motion.Capture().batch(b, source, host)
        self.assertEqual([w["segment"][1] for w in c.writers[KEY]], [2])
        self.assertEqual([w["segment"][1] for w in c.host_writers[KEY]], [4])
        self.assertEqual(motion.score_capture(c)["hostWriterCoverage"], [
            dict(seat="seat", process=[4,20], role="host", recordedRows=1,
                 occurrences=[dict(target=KEY, generation=19, segment=8, bodyRows=0, matrixRows=1)])])

    def test_writer_path_needs_the_body_and_submitted_matrix_through_the_draw(self):
        def example():
            g=batch(False)
            ibody=len(g["labels"])
            g["labels"].extend(["UpdateRootLocator local pose","animation job 0x40 matrix commit"])
            t=START+STEP
            before,after=[3,1,2],[9,1,2]
            g["writes"]=[
                [0,t+500,t+600,102,102,0,ibody,0x1d5a89f,before,after,after,before,before,1],
                [0,t+800,t+900,102,102,1,ibody+1,0x17b9a68,before,after,after,after,None,1]]
            return g
        def jump(g, h=None):
            return results(batch(True) if h is None else h,g)["guestStepsOver1m"][0]
        good=jump(example())
        self.assertEqual(good["writerPath"]["bodyCallerRva"],0x1d5a89f)
        self.assertEqual(good["peerDraw"]["gapAfterM"],6)
        self.assertEqual(good["peerDraw"]["direction"],"farther")
        self.assertEqual(results(batch(True),example())["episodes"][0]["cause"],
                         "UpdateRootLocator local pose followed by animation job 0x40 matrix commit at departure")
        # The guest actually moves toward the host. Host travel alone crosses 2 m.
        # Both observed setters still match the guest draw in this interval.
        h=batch(True,[(j,1.2 if j<=1 else .4) for j in range(-2,9)])
        g=example()
        for draw in g["draws"]:
            if draw[5][0]==9:
                draw[5]=[2.85,1,2]
        for call in g["writes"]:
            call[9]=call[10]=[2.85,1,2]
        g["writes"][1][11]=[2.85,1,2]
        episode=results(h,g)["episodes"][0]
        entry=episode["entry"]
        self.assertEqual(entry["writerPath"]["result"],"body setter and matrix store match drawn step")
        self.assertEqual(entry["peerDraw"]["direction"],"farther")
        self.assertAlmostEqual(entry["peerDraw"]["gapHoldingGuestStillM"],2.6)
        self.assertAlmostEqual(entry["peerDraw"]["guestStepContributionM"],-.15)
        self.assertEqual(episode["cause"],"unresolved")
        for field,value in ((10,[7,1,2]),(8,[7,1,2]),(9,[7,1,2]),(1,START),(4,105)):
            g=example()
            g["writes"][1][field]=value
            self.assertNotIn("matrixSite",jump(g)["writerPath"])
        for field,value in ((2,START+STEP+850),(9,[7,1,2]),(10,[6,1,2]),(11,[7,1,2]),(13,0)):
            g=example()
            g["writes"][0][field]=value
            self.assertNotIn("bodySite",jump(g)["writerPath"])
        g=example()
        g["writes"].append(list(g["writes"][1]))
        self.assertEqual(jump(g)["writerPath"]["result"],"multiple matrix stores")
        for index in (8,12,13,15):  # generation, handle, rig, pairing interval
            g=example()
            g["actors"].append(list(g["actors"][0]))
            g["actors"][1][index]+=1
            g["writes"][0][0]=g["writes"][1][0]=1
            self.assertFalse(jump(g)["writerPath"]["calls"])
        h=batch(True)
        h["draws"]=[d for d in h["draws"] if d[1]!=102]
        self.assertEqual(jump(example(),h)["peerDraw"]["direction"],"host draw unavailable")
        self.assertEqual(jump(batch(False))["writerPath"]["result"],"writer capture unavailable")

    def test_setter_attribution_keeps_matrix_draw_and_missing_evidence_distinct(self):
        guest = batch(False)
        t = START+STEP
        a, b = [3,1,2], [9,1,2]
        guest["labels"].extend(["local pose","matrix","Swing","Committed","signed action","owner retained stock",
                                "Chase","Free","ordinary AI","observed stock writer","Unknown","unreadable controller"])
        guest["writes"] = [[0,t+50,t+60,102,102,0,6,0x1d5a89f,a,a,a,a,a,1],
                           [0,t+71,t+80,102,102,0,6,0x1d5a89f,a,b,b,a,a,1],
                           [0,t+90,t+99,102,102,1,7,0x17b88c6,a,b,b,b,None,1]]
        guest["setterStates"] = [[0,12,0,13,14,0,0,0,15],[1,8,192,9,10,0,0,0,11],[2,12,0,13,14,0,0,0,15]]
        guest["drawStates"] = [[2,12,0,16,17,0,0]]
        def step():
            return results(batch(True),guest)["guestStepsOver1m"][0]["setterAttribution"]
        record=step()
        self.assertEqual(record["atSetter"]["state"]["navigationMove"],192)
        self.assertEqual(record["atSetter"]["state"]["ownerState"],"Committed")
        self.assertEqual(record["atMatrix"]["state"]["ownerState"],"Free")
        self.assertEqual(record["atDraw"]["ownerState"],"Unknown")
        guest["writes"][0][9]=b
        self.assertIsNone(step()["atSetter"])
        guest["writes"]=guest["writes"][-1:]
        guest["setterStates"]=[[0,12,0,13,14,0,0,0,15]]
        self.assertEqual(step()["coverage"],"matrix matched, no body setter observed")
        self.assertIsNone(step()["atSetter"])
        guest["writes"][0][1]=t
        self.assertEqual(step()["coverage"],"call crosses a draw boundary")
        guest["actors"].append(list(guest["actors"][0]))
        guest["actors"][1][8]+=1
        guest["writes"][0][0]=1
        self.assertEqual(step()["coverage"],"no matching setter")
        guest["writes"].clear()
        with self.assertRaises(ValueError):
            step()

    def test_root_authority_journal_references_the_actual_setter(self):
        folder = os.environ.get("NR_ENEMY_MOTION_FIXTURE")
        if not folder:
            self.skipTest("compiled root authority journal supplied by the feature guard")
        path = Path(folder)/"root-decisions-stalker.jsonl"
        capture = motion.Capture()
        capture.read(path, ("PC1",1,100), False, None)
        calls = [w for group in capture.writers.values() for w in group if "rootAuthority" in w]
        self.assertTrue(any(w["rootAuthority"]=="ordinary AI" and w["before"]==w["after"] and
                            math.dist(w["stockProposal"],w["after"])>27 for w in calls))
        for reason in ("unreadable controller","committed performer","combat controller","native participant or selected target"):
            self.assertTrue(any(w["rootAuthority"]==reason and w["stockProposal"]==w["after"] for w in calls),reason)
        self.assertTrue(any(w["rootAuthority"]=="independent solo controller" and w["nativeMove"]==902 for w in calls))

        all_calls=[w for group in capture.writers.values() for w in group]
        measured=[w["setterState"] for w in all_calls if w["callerRva"]==0x1d5a89f]
        self.assertTrue(measured)
        for state in measured:
            if state["disposition"] == "unmapped or unsupported":
                self.assertEqual(state["ownerState"],"Unknown")
            else:
                self.assertEqual((state["navigationAction"],state["navigationMove"]),("Swing",903))
        for disposition in ("stock already matched","owner retained stock","no fresh host pair","invalid binding or parent",
                            "history busy","owner changed before submission","replaced translation"):
            self.assertTrue(any(s["disposition"]==disposition for s in measured),disposition)
        self.assertTrue(any(w["matrix"] and "setterState" in w for w in all_calls))
        for kind in ("runner","stalker","clicker","shambler","bloater"):
            fixture=motion.Capture()
            fixture.read(Path(folder)/f"root-decisions-{kind}.jsonl",("PC1",1,100),False,None)
            observed=[w for group in fixture.writers.values() for w in group if w.get("setterState",{}).get("replaced")]
            summary=json.loads((Path(folder)/f"root-frames-{kind}.json").read_bytes())
            self.assertEqual(summary["replacedFramesByOwner"],dict(Free=len({w["firstFrame"] for w in observed}),
                                                                    Committed=0,Unknown=0))
            self.assertGreater(summary["translationsReplaced"],summary["replacedFramesByOwner"]["Free"])
            default=[w for group in fixture.writers.values() for w in group
                     if w.get("setterState",{}).get("disposition")=="disabled by configuration"]
            self.assertEqual(bool(default),kind!="stalker")
            calls=[w for group in fixture.writers.values() for w in group if w.get("setterState")]
            reasons=summary["copyMotionFrames"]["setter"]
            for decision in ("puppet host stream","puppet hold displayed","puppet hold while history busy",
                             "signed action","native hit reaction","signed host stun","dead or unreadable life",
                             "physics-driven ragdoll","unreadable ragdoll state","changed before write"):
                frames={w["firstFrame"] for w in calls if w["setterState"]["disposition"]==decision}
                self.assertTrue(frames,(kind,decision))
                self.assertEqual(reasons[decision],len(frames),(kind,decision))
            for site in ("navigation","presenter"):
                self.assertGreater(summary["copyMotionFrames"][site]["puppet host stream"],0)

    def test_compiled_body_then_matrix_against_independent_lan_draws(self):
        name=os.environ.get("NR_ENEMY_MOTION_FIXTURE")
        if not name:
            self.skipTest("compiled writer fixture supplied by the feature guard")
        c=motion.Capture()
        for seat,host in (("LAN",True),("PC1",False)):
            path,=(Path(name)/"writers"/seat).glob("*.jsonl")
            c.read(path,(seat,1,100),host,None)
        r=motion.score_capture(c)
        jump,=r["guestStepsOver1m"]
        expected=math.dist((-89.4583206,3.73300624,187.001465),(-83.881897,3.73299694,207.854294))
        self.assertAlmostEqual(jump["peerDraw"]["gapAfterM"],expected,places=4)
        self.assertAlmostEqual(jump["peerDraw"]["gapBeforeM"],0,places=4)
        self.assertEqual(jump["writerPath"]["bodyCallerRva"],0x1d5a89f)
        self.assertEqual(jump["writerPath"]["matrixCallerRva"],0x17b9a68)
        self.assertEqual(jump["writerPath"]["calls"][0]["navigationResult"],jump["previousRig"])
        self.assertFalse(jump["signedRelocation"])
        (Path(name)/"writers"/"paired-measurement.json").write_text(json.dumps(r,indent=2)+"\n")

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
