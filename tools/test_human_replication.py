"""Independent journal fixtures for the human scorecard."""
import unittest

import enemy_motion as motion
import human_replication as human
import replication_scorecard as sc


ROOM = [21,55,1,3]
KEY = (*ROOM,7,0,90,92)


def journal(host):
    # Host x=0, yaw +170. Guest x=0,4,8,8 at 20 ms intervals, yaw -170.
    # Time beyond 2 m is 10+20+20=50 ms. Beyond 5 m it is 15+20=35 ms.
    # Median (4+8)/2=6 m, p90=8 m, shortest yaw difference=20 degrees, two unsigned 4 m steps.
    # One extra host frame at each end brackets the 1 ms clock error.
    offset=6_000_000 if host else 0
    actor=[*KEY,19 if host else 31,"human",int(host),100,200,300,400,1]
    samples=[]; states=[]
    for i,x in enumerate([0]*6 if host else [0,4,8,8]):
        frame=i+9 if host else i+10
        us=1_000_000+(frame-10)*20_000+offset
        samples.append([0,frame,us,1,1,[x,0,0],0,0,0,0,0,None,None,None,None,0,0])
        states.append([i,170 if host else -170,us//1000,0,0,4,0])
    # A second occurrence is drawn only on this seat.
    other=actor[:];other[4]+=1 if host else 2
    samples.append([1,11,1_020_000+offset,1,1,[1,1,1],0,0,0,0,0,None,None,None,None,0,0])
    clocks=[[*ROOM,t,t+offset+1000 if host else t+2000,int(host),1] for t in (800000,1300000)]
    return dict(v=1,batch=1,draws=samples,humanDraws=states,actors=[actor,other],labels=["unknown"],
                clocks=clocks,relocations=[],glides=[] if host else [[0,12,1_040_000,[4,0,0],[8,0,0],[8,0,0]]])


class HumanReplicationTests(unittest.TestCase):
    def test_cover_posture_removes_root_translation_and_yaw(self):
        from human_presentation import cover_posture
        from types import SimpleNamespace

        def draw(root, yaw, pelvis, neck, us):
            return SimpleNamespace(rig=root, yaw=yaw, drawn=lambda: True, us=us,
                                   presentation=dict(pelvisWorld=pelvis, neckWorld=neck))
        a = draw((10, 1, 3), 0, (10, 2, 4), (10, 3, 4), 100)
        b = draw((10, 1, 3), 0, (10, 1.5, 4), (10, 2.5, 4), 200)
        g = draw((5, 4, 0), 90, (6, 4.75, 0), (6, 5.75, 0), 150)
        error, height = cover_posture(g, [a, b], 150)
        self.assertAlmostEqual(error, 0.)
        self.assertAlmostEqual(height, 0.)
        g.presentation["neckWorld"] = (6, 6.25, 0)
        self.assertAlmostEqual(cover_posture(g, [a, b], 150)[1], .5)
        del b.presentation["neckWorld"]
        self.assertIsNone(cover_posture(g, [a, b], 150))

    def score(self,h,g):
        cap=motion.Capture();cap.batch(h,("LAN",1,7),True);cap.batch(g,("PC1",2,8),False)
        return human.motion_rows(cap,cap.kinds,sc.sid,sc.quantile)

    def test_hand_calculated_geometry_coverage_and_state(self):
        s=self.score(journal(True),journal(False))
        for label in ("all","in cover"):
            r=s["rows"][label]
            self.assertEqual((r["pairedDraws"],r["positionM"]["p50"],r["positionM"]["p90"],r["yawDeg"]["p90"]),
                             (4,6,8,20))
            self.assertEqual((r["pairedMs"],r["over2Ms"],r["over5Ms"],r["unsignedStepsOver1m"],r["glideStarts"]),
                             (60,50,35,2,1))
        self.assertEqual((s["rows"]["all"]["hostOnlyDraws"],s["rows"]["all"]["guestOnlyDraws"]),(1,1))
        print("PASS r343 hand-calculated human position yaw duration steps glides and coverage")

    def test_missing_yaw_hidden_rigs_process_clock_and_recycled_generation(self):
        h,g=journal(True),journal(False)
        g["humanDraws"][1][1]=None
        other=g["actors"][0][:];other[8]+=1;g["actors"].append(other)
        for i in (2,3):g["draws"][i][0]=2
        r=self.score(h,g)["rows"]["all"]
        self.assertEqual((r["pairedMs"],r["yawDeg"]["samples"],r["unsignedStepsOver1m"]),(40,3,1))
        for d in h["draws"][:-1]:d[4]=0
        r=self.score(h,g)["rows"]["all"]
        self.assertEqual((r["guestOnlyDraws"],r["positionM"]["samples"],r["over2Ms"]),(5,0,None))
        h["actors"][0][13:15]=[0,0]  # The native visibility query failed on the peer.
        r=self.score(h,g)["rows"]["all"]
        self.assertEqual((r["guestOnlyDraws"],r["pairedDraws"]),(1,0))
        h=journal(True);h["clocks"]=[]
        r=self.score(h,g)["rows"]["all"]
        self.assertEqual((r["pairedDraws"],r["guestOnlyDraws"],r["over5Ms"]),(0,1,None))

    def test_state_families_and_signed_step(self):
        h,g=journal(True),journal(False)
        for d in g["draws"][2:4]:d[5]=[0,0,0]
        g["labels"].append("signed birth")
        g["relocations"]=[[0,12,1_040_000,1,0,[4,0,0],[0,0,0],[0,0,0],0]]
        r=self.score(h,g)["rows"]["all"]
        self.assertEqual((r["unsignedStepsOver1m"],r["signedStepsOver1m"]),(1,1))
        cap=motion.Capture();cap.batch(g,("PC1",2,8),False)
        first,second=cap.draws[KEY][False][:2]
        ref=human.Reference([first,second])
        for flags,move,fire,expected in [(0,0,0,"idle or patrol"),(1,0,0,"alert or search"),
                (2,0,0,"combat moving"),(4,0,0,"in cover"),(16,9,0,"melee"),(8,0,0,"hit reaction"),(0,0,1,"shooting"),
                (32,0,0,"unknown"),(33,0,0,"unknown"),(36,0,0,"in cover")]:
            second.human_state=(1000,0,move,flags,fire)
            self.assertEqual(human.state(second,first,ref,{}),expected)
        second.alive=False
        self.assertEqual(human.state(second,first,ref,{}),"death")

    def test_cover_posture_score_keeps_missing_draws_in_denominator(self):
        import human_presentation
        cap = motion.Capture()
        for host in (True, False):
            batch = journal(host)
            batch["humanPresentation"] = []
            for i, values in enumerate(batch["draws"][:-1]):
                x = values[5][0]
                batch["humanPresentation"].append(dict(draw=i, pelvisWorld=[x, 1, 0],
                    neckWorld=[x, 1.5 if host else 2, 0] if host or i else None))
            cap.batch(batch, ("LAN" if host else "PC1", int(host)+1, 7), host)
        def result():
            return human_presentation.score(cap, [KEY], {})["occurrences"][0]
        measured = result()["coverPosture"]
        self.assertEqual((measured["draws"], measured["comparableCoverDraws"]), (3, 4))
        self.assertEqual(measured["guestMinusHostNeckHeightMedianM"], .5)
        for draw in cap.draws[KEY][False]:
            draw.presentation["pelvisWorld"] = None
        self.assertEqual(result()["coverPosture"]["draws"], 0)
        for draw in cap.draws[KEY][False]:
            del draw.presentation["pelvisWorld"]
        self.assertNotIn("coverPosture", result())

    def test_finisher_interval_joins_signed_occurrence_and_guest_uptime(self):
        history = dict(zip(sc.FIELDS, KEY), event="copy-end-received", episode=3, wireSerial=7)
        measured = dict(scope=8, episode=3, endWire=7, frame=840, generation=19, placementSucceeded=True)
        started = dict(scope=8, action=3, signedWire=7, event="started", tick=999, bodyGeneration=19)
        ended = dict(started, event="complete", tick=1041)
        status = dict(enemies=dict(playerMeleeHistory=[history]), bystanderPairFrames=dict(
            finisherRelease=dict(rows=[measured]), handbacks=[started, ended]))
        windows = human.finisher_returns(status)
        self.assertEqual(windows[KEY], [(999,1041)])
        cap=motion.Capture();cap.batch(journal(True),("LAN",1,7),True);cap.batch(journal(False),("PC1",2,8),False)
        after=human.motion_rows(cap,cap.kinds,sc.sid,sc.quantile,windows)["driftClasses"]["after signed finisher"]
        self.assertEqual(after["guestDraws"],2)
        started["bodyGeneration"] += 1
        self.assertFalse(human.finisher_returns(status))

    def test_partial_native_sample_survives_journal_decode(self):
        h,g=journal(True),journal(False)
        for row in g["humanDraws"]:
            row[5]=32
        # Four partial draws plus the guest-only occurrence that has no state sample.
        self.assertEqual(self.score(h,g)["rows"]["unknown"]["guestDraws"],5)
        g["humanDraws"][0][5]=64
        with self.assertRaisesRegex(ValueError,"invalid human draw observation"):
            self.score(h,g)

    def test_human_opponent_role_in_signed_action_output(self):
        births=sc.Births({})
        births.human_evidence[KEY]="proven: occurrence native class"
        sheet=sc.Sheet(births)
        row=sheet.rows["human","finisher or execution"]
        self.assertEqual(sheet.geometry(row,"release","infected",None),"human")
        self.assertEqual(set(row["windows"]["release"]),{"human"})
        self.assertEqual(sheet.geometry(row,"release","player",None),"player")

    def test_both_relays_lethal_detail_and_corpse_clip(self):
        a=dict(zip(sc.FIELDS,KEY));other=dict(a,occurrence=1)
        def gun(r,stage,n=1):return dict(target=list(r.values()),targetPlayer=1,events={stage:n})
        def hits(host,events):return dict(target=list(KEY),attack="melee",host=host,events=events)
        g=dict(role="guest",enemyGunfire=dict(byTarget=[gun(a,"guest-received",3),gun(a,"guest-emitted",2),
             gun(a,"projectile-hp-applied"),gun(other,"guest-emitted",30)]),
             guestEnemyHits=dict(relayByTarget=dict(rows=[hits(False,{"sent":3})])))
        h=dict(role="host",enemyGunfire=dict(byTarget=[gun(a,"host-emitted",2),gun(a,"host-fired-without-relay")]),
             guestEnemyHits=dict(relayByTarget=dict(rows=[hits(True,{"received":3,"applied":2,"victim retired":1})])),
             infectedLethalBlows=dict(dispatches=dict(total=2,rows=[dict(a,generation=19,cause=2,joint=123,zeroHp=1),
                                                                     dict(a,generation=19,cause=1,joint=0,zeroHp=0)])),
             enemyDeathDraws=dict(rows=[dict(a,generation=19,draws=2,clip=55,renderedXYZQuat=[0,0,0,0,0,0,1])]))
        c=human.combat({"host":h,"guest":g},{KEY},sc.target)
        self.assertEqual([c["hostShotsAtGuest"][k] for k in ("fired","received","presented","impactApplied")],[3,3,2,1])
        missing=human.combat({}, {KEY}, sc.target)["hostShotsAtGuest"]
        self.assertTrue(all(missing[k] is None for k in ("fired","received","presented","impactApplied")))
        m=c["guestHits"]["melee"]
        self.assertEqual((m["sent"],m["received"],m["applied"],m["refusedByReason"]),(3,3,2,{"victim retired":1}))
        self.assertEqual([(d["headshot"],d["joint"]) for d in c["dispatches"] if d["zeroHp"]],[(True,123)])
        self.assertEqual(c["corpsePresentations"][0]["clip"],55)

    def test_shot_service_is_optional_and_scoped_to_the_human_and_target_seat(self):
        statuses={"guest": dict(role="guest", enemyGunfire={})}
        def score():
            return human.combat(statuses,{KEY},sc.target)["hostShotsAtGuest"]
        self.assertNotIn("shotService",score())
        row=dict(target=list(KEY),targetPlayer=1,shot=7,headAtAcceptance=6,blockedByHead=6,
                 blockingPredicate="held versus expected weapon",firstServiceTick=None,terminalReason="shot-expired")
        statuses["guest"]["enemyGunfire"]["shotService"]=dict(dropped=2,rows=[
            row,dict(row,targetPlayer=0),dict(row,target=[*KEY[:-1],99])])
        self.assertEqual(score()["shotService"],[row])
        self.assertEqual(score()["serviceRowsDroppedAllTargets"],2)
