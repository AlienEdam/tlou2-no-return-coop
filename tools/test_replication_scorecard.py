"""Offline binary and journal fixtures for the replication scorecard."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import replication_scorecard as sc
from test_enemy_motion import EnemyMotionTests
from test_human_replication import HumanReplicationTests
from test_backpack_score import BackpackScoreTests
from melee_trace_fixture import Mapping


VICTIM = (9, 7, 14, 29, 55, 4, 59, 61)
TARGET = dict(zip(sc.FIELDS, VICTIM))
ROOM = dict(zip(sc.FIELDS[:4], VICTIM[:4]))


def status(host):
    births = dict(ROOM, records=[dict(TARGET, archetype=sc.sid("infected-runner"))])
    return dict(role="host" if host else "guest", build="standalone-r225",
        enemies=dict(waveSpawnOrder=births, roster=dict(deathHistoryTotal=0, deathHistory=[])),
        encounterOutcome=dict(encounters=[]))


def sheet():
    return sc.Sheet(sc.Births({"PC1": status(False), "LAN": status(True)}))


def pose(x, yaw=0):
    radians = math.radians(yaw) / 2
    return [x, 0, 0, 0, math.sin(radians), 0, math.cos(radians)]


def sample(frame, phase, time, generation=1):
    return dict(render=frame, phase=phase, uptime=time, generation=generation, entity=59,
                ticket=4, clip=23, mask=2, rig=pose(frame*.1))


class Grab(Mapping):
    def __init__(self, host, mirrored=False):
        super().__init__(host)
        self.mirrored = mirrored

    def pose(self, wire, ep, move, role, render, mask, x, phase, clip):
        if self.host and self.mirrored and role:
            x = -x
        super().pose(wire, ep, move, role, render, mask, x, phase, clip)


def check_fixture_acls(root):
    if os.name != "nt":
        return
    count = 0
    for f in sorted(root.rglob("*")):
        if not f.is_file():
            continue
        result = subprocess.run(["icacls", str(f)], capture_output=True, check=True)
        entries = [line for line in result.stdout.decode(errors="replace").splitlines() if ":(" in line]
        if not entries or not all("(I)" in line for line in entries):
            raise AssertionError(f"fixture ACL not fully inherited: {f}")
        count += 1
    print(f"icacls verified {count} temporary fixture files")


class ScorecardTests(unittest.TestCase):
    def test_terminal_wound_requires_one_owner_process_ordered_pair_and_exact_end(self):
        from types import SimpleNamespace
        tr = SimpleNamespace(seat="PC1", identity=("PC1", 12, 34))
        clips = (7387224604796272716, 4653507054518988033)
        stage = dict(trace=tr, channel=1, issuer=2, owner=True, ended=False,
                     room=VICTIM[:4], spawn=VICTIM[4], occ=VICTIM[5], host=VICTIM[6], guest=VICTIM[7],
                     episode=46, phase=1, wire=47, move=42, role=0, pair=SimpleNamespace(v=clips))
        k = (*stage["room"], stage["host"], stage["guest"], 8)
        wound = dict(source=[(tr.identity, 5, 10, 0)], bindings=[(46, 1, 47, 0, "PC1")])
        def found(stages, source=wound):
            return sc.terminal_stages(stages, {k: source})
        valid = found([stage])
        self.assertIn(sc.stage_signature(stage), valid)
        self.assertIn(sc.stage_signature(dict(stage, wire=48, ended=True)), valid)
        for change in (dict(wire=46), dict(issuer=1), dict(occ=3), dict(move=43), dict(phase=0),
                       dict(wire=48), dict(wire=49, ended=True)):
            self.assertNotIn(sc.stage_signature(dict(stage, **change)), valid)
        self.assertFalse(found([stage, dict(stage, occ=3)]))
        self.assertFalse(found([dict(stage, role=1)]))
        self.assertFalse(found([dict(stage, pair=SimpleNamespace(v=clips[::-1]))]))
        self.assertFalse(found([dict(stage, pair=SimpleNamespace(v=(clips[0], 14277101488118004634)))]))
        self.assertFalse(found([stage], dict(wound, source=[(("PC1", 13, 34), 5, 10, 0)])))
        self.assertFalse(found([stage], dict(wound, source=[(tr.identity, 5, 10, 1)])))

    def test_geometry_threshold_percentiles_and_body_windows(self):
        s = sheet()
        row = s.row(VICTIM, "grab entry")
        for delta, yaw in ((.30, 10), (.31, 10), (.1, 16)):
            s.geometry(row, "entry", "player", [pose(0), pose(delta, yaw)])
        s.geometry(row, "entry", "player", None)
        s.finish()
        self.assertEqual(row["metrics"]["geometry"], dict(passed=1, eligible=3, missing=1))
        self.assertAlmostEqual(row["errors"]["position_m"]["p50"], .30)
        self.assertAlmostEqual(row["windows"]["entry"]["player"]["errors"]["yaw_deg"]["p90"], 14.8)
        self.assertTrue(sc.mt.metric(pose(0, 179), pose(0, -179))[2])

    def test_finisher_side_keeps_endpoint_and_independent_draw(self):
        # Episode 93. The signed endpoint and the first paired-writer draw occurred at different times.
        source = ([-115.987442, 4.16667986, 180.620163, 0, -.0327652059, 0, .999463081],
                  [-116.247963, 4.23859739, 181.47525, 0, .999552846, 0, .0299014971])
        endpoint = ([-115.873177, 4.1635766, 179.380325, 0, -.174506068, 0, .984656096],
                    [-116.247963, 4.23859739, 181.47525, 0, .984656096, 0, .174506173])
        drawn_owner = ([-115.990715, 4.17506742, 180.714676, 0, -.0299015455, 0, .999552846],
                       [-116.212967, 4.21663761, 181.544662, 0, .999552846, 0, .0299014971])
        after = ([-115.987442, 4.16667986, 180.620163, 0, -.0327652432, 0, .999463081],
                 [-116.247963, 4.23859644, 181.47525, 0, .999552846, 0, .0299015176])
        roles = list(zip(source, endpoint))
        self.assertFalse(sc.lateral(roles))
        self.assertAlmostEqual(sc.lateral_offsets(roles)[1], .36797573, places=5)
        point = dict(signedWire=1346, playerWire=93, comparison={"ownerPostRigs": [{"renderFrame": 35457}]},
                     postRigs=[{"renderFrame": 38414}])
        detail = sc.finisher_side_detail("signed endpoint", roles, point, dict(zip(sc.BODIES, zip(drawn_owner, after))), 1)
        self.assertAlmostEqual(detail["roles"]["player"]["metres"], 1.2450961, places=5)
        self.assertAlmostEqual(detail["postJob"]["roles"]["player"]["metres"], .094941, places=4)
        self.assertEqual(detail["postJob"]["playerWire"], 93)
        self.assertGreater(detail["postJob"]["owner_m"] * detail["postJob"]["observer_m"], 0)
        self.assertNotIn("terminalDrawPass", detail["postJob"])
        self.assertNotIn("postJob", sc.finisher_side_detail("signed endpoint", roles, None, {}, 8))

    def test_mirrored_side_and_ambiguous_side(self):
        self.assertTrue(sc.lateral([(pose(0), pose(8)), (pose(1), pose(9))]))
        self.assertFalse(sc.lateral([(pose(0), pose(0)), (pose(1), pose(-1))]))
        self.assertEqual(sc.lateral([(pose(0), pose(0)), (pose(0), pose(1))]), "centred")
        self.assertEqual(sc.lateral([(pose(0), pose(0)), (pose(.1499), pose(-.9))]), "centred")
        self.assertIs(sc.lateral([(pose(0), pose(0)), (pose(.15), pose(-.001))]), False)
        self.assertIs(sc.lateral([(pose(0), pose(0)), (pose(-.15), pose(-.001))]), True)
        self.assertIsNone(sc.lateral([None, None]))

    def test_motion_rate_includes_signed_corrections_and_preserves_unknowns(self):
        guest = status(False)
        counts = {k: dict(relocations=0, glides=0, signedBirths=0) for k in sc.MOTION_KINDS}
        counts["stalker"].update(relocations=2, glides=6, signedBirths=3)
        guest["enemies"].update(hostRelocations=2, ordinaryJumpGlides=6, signedBirthCorrections=3,
            motionCorrections=dict(guestActiveMs=120000, byArchetype=counts))
        calculated = sc.motion_counts({"LAN": guest})["byArchetype"]["stalker"]
        self.assertEqual((calculated["relocationsPerMinute"], calculated["glidesPerMinute"]), (2.5,3))
        del guest["enemies"]["motionCorrections"]
        self.assertIsNone(sc.motion_counts({"LAN": guest})["byArchetype"]["stalker"]["relocations"])

    def test_local_wound_layer_and_terminal_evidence(self):
        owner = dict(state="evaluated", generation=4, firstFrame=9, clip=5)
        self.assertIs(sc.observed_reaction(owner, dict(owner, generation=19)), True)
        self.assertIs(sc.observed_reaction(owner, dict(owner, clip=6)), False)
        self.assertIs(sc.observed_reaction(owner, dict(owner, state="never evaluated")), False)
        self.assertIsNone(sc.observed_reaction(owner, dict(owner, state="incomplete")))

    def test_pose_run_rejects_recycled_bodies_and_unrelated_tickets(self):
        obs = dict(scope=16, channel=0, wire=2, move=3, spawn=55, occ=4, host=59, guest=61,
                   samples=[dict(role=1, ticket=9, stage=7, entity=61, generation=11, clip=23)])
        r = dict(ticket=9, stage=7, actorId=61, generation=11, clip=23, firstTick=400,
                 lastTick=650, firstRender=4, lastRender=19, firstPose=1, lastPose=1, longestHeldMs=250)
        k = (16,0,2,3,55,4,59,61,1)
        self.assertIs(sc.pose_run_verdict(obs,1,{k:[r]}),False)
        self.assertIs(sc.pose_run_verdict(obs,1,{k:[dict(r,longestHeldMs=90)]}),True)
        self.assertIsNone(sc.pose_run_verdict(obs,1,{k:[dict(r,generation=12),dict(r,ticket=22)]}))

    def test_evaluated_pose_requires_continuity(self):
        self.assertFalse(sc.frozen([sample(1,.2,0), sample(2,.2,100), sample(3,.2,201)]))
        self.assertTrue(sc.frozen([sample(1,.2,0), sample(2,.2,100), sample(3,.2,200)]))
        self.assertTrue(sc.frozen([sample(1,.2,0), sample(2,.4,101), sample(3,.6,201)]))
        self.assertIsNone(sc.frozen([sample(1,.2,0), sample(3,.2,201)]))
        self.assertIsNone(sc.frozen([sample(1,.2,0), sample(2,.2,210,2)]))
        self.assertIsNone(sc.frozen([dict(sample(1,.2,0), mask=1), dict(sample(2,.2,220), mask=1)]))

    def test_consecutive_render_and_signed_relocation(self):
        s = sheet()
        st = status(False)
        birth = st["enemies"]["waveSpawnOrder"]["records"][0]
        birth.update(signedBirthVerifiedTick=20, signedBirthCorrected=True, signedBirthObserved=[2,0,0])
        st["enemies"]["assaultWaveMembers"] = dict(ROOM, members=[dict(TARGET, generation=3)])
        def point(f, x):
            return dict(frame=f, owner="host ordinary", postRigXYZ=[x,0,0])
        gap = dict(writer="world BoundFrame", callerReturnRva=0xd5b945, bodyBefore=[0,0,0], bodyAfter=[2,0,0])
        step = {"from": point(1,0), "to": dict(point(2,2), gapWriters=dict(largestMeasured=gap)),
                "toTick": 20, "generation": 3, "metres": 2}
        occurrence = dict(TARGET, scope=1, admissions={}, largestRigStep=step)
        st["enemies"]["infectedPlaybackTrace"] = dict(transitions=dict(leaseOccurrences=[occurrence]))
        sc.score_motion(s, {"PC1": st}, sc.defaultdict(set), {}, set())
        r = s.row(VICTIM, "ordinary motion")
        self.assertEqual(r["metrics"]["step"], dict(passed=0, eligible=1, missing=0))
        self.assertTrue(r["evidence"][-1]["signed_relocation"])
        step["toTick"] += 1
        sc.score_motion(s, {"PC1": st}, sc.defaultdict(set), {}, set())
        self.assertEqual(r["metrics"]["step"]["passed"], 0)
        self.assertEqual(r["metrics"]["step"]["eligible"], 2)
        self.assertIn("0xd5b945", r["evidence"][-1]["writer"])
        step["to"]["frame"] = 4
        sc.score_motion(s, {"PC1": st}, sc.defaultdict(set), {}, set())
        self.assertEqual(r["metrics"]["step"]["eligible"], 2)

    def test_reaction_presence_and_clock_uncertainty(self):
        witness = dict(candidateSymbol=81, generation=100, onsetTick=95, firstEvaluatedTick=100, firstEvaluatedFrame=4)
        owner = dict(local=witness)
        observer = dict(localWoundBound=True, witness=witness, observerFirstFrame=9, observerFirstTick=88)
        self.assertEqual(sc.reaction_verdict(owner, observer), (True, 88))
        observer.update(observerFirstFrame=0, observerFirstTick=0, presentationState=5)
        self.assertEqual(sc.reaction_verdict(owner, observer), (False, None))
        self.assertEqual(sc.reaction_verdict(owner, dict(observer, presentationState=0)), (None, None))
        self.assertEqual(sc.reaction_verdict(owner, dict(observer, witness=dict(witness, generation=99))), (None,None))
        self.assertTrue(sc.delay_verdict((100,25)))
        self.assertFalse(sc.delay_verdict((151,25)))
        self.assertIsNone(sc.delay_verdict((120,15)))
        self.assertIsNone(sc.delay_verdict(None))
        # A script-phase read is weaker than the resolved output of the animation job.
        draw = {"firstEligible": {"frame": 8, "contributes": False}, "lastFrame": 9, "incomplete": False}
        observer.update(observerDraw=draw, observerFirstFrame=9, observerFirstTick=88,
                        sameEvaluatedNativeTrack=True, local=witness, layerBeganFrame=7, layerExitFrame=10)
        self.assertEqual(sc.reaction_verdict(owner, observer), (False, None))
        self.assertEqual(sc.reaction_verdict(owner, dict(observer, layerExitFrame=12)), (None, None))
        draw["incomplete"] = True
        self.assertEqual(sc.reaction_verdict(owner, observer), (None, None))
        draw["firstContribution"] = {"frame": 10, "tick": 107, "contributes": True}
        self.assertEqual(sc.reaction_verdict(owner, observer), (True, 107))

    def test_host_debit_zero_double_once_and_absent_receipt(self):
        h, g = status(True), status(False)
        g["guestEnemyHits"] = dict(measuredHitHistory=[dict(TARGET, serial=i, result="applied",
            guestBeforeHp=20, guestAfterHp=10) for i in range(1,5)])
        h["enemies"]["wholePairedActions"] = dict(damage=[dict(TARGET, hitSerial=i, writes=n)
                                                          for i, n in [(1,0), (2,2), (3,1)]])
        results, _, _ = sc.health_evidence({"PC1":g, "LAN":h}, {}, {}, {})
        self.assertEqual([results[VICTIM,"guest",i] for i in range(1,5)], [0, 2, 1, None])

    def test_death_clip_and_observed_rest(self):
        h, g = status(True), status(False)
        for state, actor, gen, x in ((h,59,3,0), (g,61,9,0.29)):
            state["enemies"]["roster"]["deathHistory"] = [dict(TARGET, event="dead", victimGeneration=gen, tick=100)]
            state["enemyDeathDraws"] = dict(rows=[dict(TARGET, id=actor, generation=gen, firstTick=110,
                lastTick=1500, stillSince=1000, draws=70, clip=4, clipFrame=20, clipTick=150, renderedXYZQuat=pose(x))])
        def verdicts():
            result = sheet()
            sc.score_death_draws(result, {"LAN":h, "PC1":g}, {VICTIM})
            return [e["passed"] for e in result.row(VICTIM, "death")["evidence"]]
        self.assertEqual(verdicts(), [True, True])
        draw = g["enemyDeathDraws"]["rows"][0]
        draw.update(clip=7, renderedXYZQuat=pose(.31, 16))
        self.assertEqual(verdicts(), [False, False])
        draw.update(stillSince=1490, clipTick=410)
        self.assertEqual(verdicts(), [None, None])
        draw.update(clipTick=150, stillSince=1000, generation=10)
        self.assertEqual(verdicts(), [None, None])
        draw.update(generation=9, precedingLiveTick=95)
        del g["enemies"]["roster"]["deathHistory"][0]["victimGeneration"]
        self.assertEqual(verdicts(), [False, False])
        draw.update(precedingLiveTick=0)
        self.assertEqual(verdicts(), [None, None])
        draw.update(precedingLiveTick=95)
        g["enemyDeathDraws"]["rows"].append(draw)
        self.assertEqual(verdicts(), [None, None])
        del g["enemyDeathDraws"]
        self.assertEqual(verdicts(), [None, None])
        print("PASS r316 paired death clip and resting rig scoring with independent body generations")

    def test_death_credit_and_guest_hold(self):
        h = status(True)
        death = dict(TARGET, authority="host npc-died", victim=59, peerVictim=61, bodyGeneration=8)
        h["meleeTrace"] = dict(clickerNativeDeaths=[death])
        key = sheet()
        for killer in (dict(nativeKiller=9, nativeKillerSeat=1), dict(nativeKiller=59, nativeKillerSeat=None),
                       dict(nativeKiller=None, nativeKillerSeat=None, orderedAttackerSeat=1)):
            death.update(killer)
            sc.score_outcomes(key, {"LAN":h}, {}, set(), {})
        self.assertEqual(key.row(VICTIM,"death")["metrics"]["cause"], dict(passed=1,eligible=2,missing=1))
        for duration, expected in ((1000, True), (4000, True), (4001, False)):
            ev = [dict(tick=10,event="infected_death_held_physical_action"),
                  dict(tick=10+duration,event="dead")]
            self.assertEqual(sc.death_hold(ev,True), (expected,duration))
        self.assertEqual(sc.death_hold([dict(tick=2000,event="dead")],False),(None,None))
        self.assertEqual(sc.death_hold([dict(tick=20,event="kill_held_local_pair"),
            dict(tick=200,event="kill_ordered")],True),(None,None))

    def test_guest_only_kill_needs_independent_host_life(self):
        import death_outcomes as death
        guest = dict(nativeDeathTicks=[200], physicalKills=[{}], firstCorpse={"generation":3})
        binding = dict(authority=True,bound=True,registeredHostId=VICTIM[-2],boundGuestId=VICTIM[-1],
                       observedGeneration=18,registeredGeneration=18)
        host = dict(nativeDeathTicks=[],firstCorpse=None,guestNotices=[dict(bulletSerial=13,received=900,
                    firstTick=1000,first=binding)])
        blow = dict(generation=18,returned=True,hpBefore=100,hpAfter=100,tick=6000)
        check = lambda rows: death.guest_kill_outcome(VICTIM,guest,host,rows,4000)
        self.assertEqual((check([blow])["passed"],check([blow])["msAfterNotice"]),(False,5000))
        for changes in ({"tick":5000},{"hpAfter":0},{"returned":False},{"generation":19}):
            self.assertIsNone(check([dict(blow,**changes)])["passed"])
        self.assertIsNone(check([])["passed"])
        binding["boundGuestId"] += 1
        self.assertIsNone(check([blow])["passed"])
        host["nativeDeathTicks"] = [1200]
        self.assertTrue(check([])["passed"])
        self.assertFalse(check([])["hostCorpse"])

    def test_rendered_peer_death_with_no_guest_death_or_hold(self):
        from types import SimpleNamespace as NS
        import death_outcomes as death
        seg = (1, 2, 3, 1)
        def draw(t, gen, address):
            return NS(us=t, gen=gen, segment=seg, binding=(address, 62, 0, 0),
                      drawn=lambda: True, frame=t//1000, rig=(0, 0, 0))
        clocks = NS(from_tick=lambda seat, room, tick: (NS(pid=2, birth=3, freq=1_000_000), tick*1000))
        shared = NS(host_time=lambda us, period: (us, 1000, seg))
        host = dict(firstCorpse=dict(firstTick=1000, generation=71))
        guest = dict(firstCorpse=None, settlements=[], events=[],
                     hostTerminalHits=[dict(receiverService=dict(receivedTick=1000))])
        statuses = {s:dict(processId=2,processCreationFiletime=3) for s in ("PC1","LAN")}
        samples = {True:[draw(998000,71,60)], False:[draw(1100000,8,50),draw(5120000,8,51)]}
        def measure():
            return death.compare_draws(VICTIM,host,guest,samples,shared,clocks,
                {"host":"LAN","guest":"PC1"},statuses,4000)
        self.assertIs(measure()["passed"], False)
        self.assertEqual(measure()["lastGuestLive"]["frame"],5120)
        samples[False].append(draw(5200000,9,52))
        self.assertIsNone(measure()["passed"])

    def test_episode_family_without_move_catalog(self):
        c = dict(room=VICTIM[:4], spawn=55, occ=4, host=59, guest=61, episode=1, channel=1,
                 issuer=2, phase=0, ended=False, rescue=[], grab_held=False, family=5,
                 local={}, pair=None, role=1)
        key=(VICTIM,1,2,1)
        for family, phase, ended, expected in ((5,0,False,"grab entry"),(5,2,False,"grab struggle"),
                (5,2,True,"grab release or escape"),(3,2,False,"finisher or execution"),
                (1,0,False,"knife hit"),(1,1,False,"knife chain"),(4,0,False,"infected swing")):
            self.assertEqual(sc.stage_family(dict(c,family=family,phase=phase,ended=ended),
                                             {key:{0,1}},{key},set()),expected)

    def test_packet_clock_bounds_and_disconnect_direction(self):
        # All uptime and QPC values below are local to the named process.
        from types import SimpleNamespace
        c = object.__new__(sc.Clocks)
        a = SimpleNamespace(identity=("PC1",10,20), seat="PC1", freq=1000, plugin="same", image="same",
                            rooms={1:VICTIM[:4]}, clock_anchors=[(1000,100), (4000,3100)])
        b = SimpleNamespace(identity=("LAN",11,21), seat="LAN", freq=1000, plugin="same", image="same",
                            rooms={2:VICTIM[:4]}, clock_anchors=[(11000,400), (14000,3400)])
        c.traces = {a.identity:a, b.identity:b}
        c.starts = {a.identity:[], b.identity:[]}
        c.fits = {(VICTIM[:2],(a.identity,0),(b.identity,0)):sc.mt.fit_clock([(11,1,.002),(14,4,.002)])}
        interval = c.onset(VICTIM[:4],"PC1",1100,"LAN",1450)
        self.assertAlmostEqual(interval[0],50)
        self.assertTrue(sc.delay_verdict(interval))
        self.assertIsNone(c.onset(VICTIM[:4],"PC1",1100,"LAN",9999))
        def event(t, kind, q, serial, flags=1):
            return dict(peer=t.seat, pid=t.identity[1], birth=t.identity[2], interval=0, room=VICTIM[:4],
                        event=kind, detail="state" if kind in ("accepted","send") else "", qpc=q, flags=flags,
                        a=serial,c=0)
        c.timeline = [event(a,"accepted",2000,30), event(b,"send",11999,30), event(b,"accepted",12200,80),
                      event(a,"send",2199,80), event(a,"timeout",3000,0)]
        self.assertEqual(sc.disconnects(c)[0]["first_stopped_receiving"], "PC1")
        c.timeline[-1]["flags"] = 0
        self.assertEqual(sc.disconnects(c), [])
        c.starts[b.identity] = [11500]
        self.assertIsNone(c.onset(VICTIM[:4],"PC1",1100,"LAN",1450))

    def test_archetype_scope_and_missing_evidence_regression(self):
        s = sheet()
        self.assertIsNone(s.row((*VICTIM[:2],99,*VICTIM[3:]), "death"))
        st = status(True)
        st["enemies"]["waveSpawnOrder"]["records"][0]["archetype"] = sc.sid("infected-bloater")
        self.assertEqual(sc.Births({"LAN":st}).get(VICTIM), "other")
        st["enemies"]["waveSpawnOrder"]["records"][0]["archetype"] = sc.sid("infected-shambler-wave-manager")
        self.assertEqual(sc.Births({"LAN":st}).get(VICTIM), "shambler")
        st["encounterOutcome"]["encounters"] = [dict(sequence=1,attempt=1,events={"encounter complete":{"count":1}}),
                                                dict(sequence=2,attempt=1,events={"encounter":{"count":1}})]
        self.assertEqual([x["outcome"] for x in sc.encounter_summary({"LAN":st})["LAN"]], ["completed","unobserved"])
        import copy
        base = dict(scorecard_version=sc.VERSION,build="fixture",session="base",limits=sc.LIMITS,rows=s.finish())
        r = next(r for r in base["rows"] if r["family"] == "death")
        sc.record(r["metrics"]["hold"], True)
        changed = copy.deepcopy(base)
        r = next(r for r in changed["rows"] if r["family"] == "death")
        sc.record(r["metrics"]["hold"], None)
        sc.apply_baseline(changed,base)
        self.assertEqual(r["metrics"]["hold"], dict(passed=1,eligible=1,missing=1))
        self.assertIn("hold coverage",r["delta"]["reasons"])

    def test_historical_birth_needs_two_roles_matching_both_ids_and_room(self):
        host, guest = status(True), status(False)
        entity = int(sc.sid("npc-infected-clicker-1-2"))
        key = (9, 7, 1, 11, int(sc.sid("npc-infected-clicker-1")), 2, entity, entity)
        stage = dict(zip(sc.FIELDS, key))
        stage["first"] = {"sample": {"infected": dict(id=entity, generation=8, rig=17, resolvedBody=14)}}
        for seat in host, guest:
            seat["enemies"]["wholePairedActions"] = {"actions": [stage.copy()]}
        self.assertEqual(sc.Births({"H": host, "G": guest}).get(key), "clicker")
        self.assertIsNone(sc.Births({"H": host, "H2": host}).get(key))
        guest["enemies"]["wholePairedActions"]["actions"][0]["encounter"] = 12
        self.assertIsNone(sc.Births({"H": host, "G": guest}).get(key))
        host["enemies"]["waveSpawnOrder"]["history"] = [dict(stage, archetype=sc.sid("infected-stalker"))]
        self.assertEqual(sc.Births({"H": host}).get(key), "stalker")
        self.assertIsNone(sc.Births({"H": host}).get((*key[:-1], entity+1)))

    def test_binary_cli_baseline_and_inheritance(self):
        temp = Path(tempfile.gettempdir())
        temp.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="replication-fixture-", dir=temp) as work:
            root = Path(work)
            try:
                for tag, mirrored in (("base", False), ("changed", True)):
                    folder = root / tag
                    for seat, host in (("PC1", False), ("LAN", True)):
                        m = Grab(host, mirrored)
                        m.stage(44,501,0,family=5,route=1)
                        m.save(folder/seat)
                        (folder/seat/"NoReturnStandalone.status.json").write_text(json.dumps(status(host)),encoding="utf-8")
                    (folder/"paired-actions.json").write_text(json.dumps(dict(build="standalone-r225",actions=[])))
                    command = [sys.executable, "-B", str(Path(sc.__file__)), "--session", str(folder)]
                    if mirrored:
                        command += ["--baseline", str(root/"base"/"scorecard.json")]
                    subprocess.run(command, check=True, capture_output=True)
                    card = sc.read_json(folder/"scorecard.json")
                    self.assertEqual(len(card["rows"]),50)
                    row = next(r for r in card["rows"] if (r["archetype"],r["family"]) == ("runner","grab entry"))
                    self.assertGreater(row["metrics"]["side"]["eligible"],0)
                    if mirrored:
                        self.assertLess(row["metrics"]["side"]["passed"],row["metrics"]["side"]["eligible"])
                        self.assertTrue(row["delta"]["regression"])
                        self.assertIn("**REGRESSION**",(folder/"scorecard.md").read_text(encoding="utf-8"))
                    else:
                        self.assertEqual(row["metrics"]["side"]["passed"],row["metrics"]["side"]["eligible"])
            finally:
                check_fixture_acls(root)


if __name__ == "__main__":
    unittest.main(verbosity=2)

