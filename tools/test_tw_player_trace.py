# SPDX-License-Identifier: GPL-3.0-only
import copy
import math
import unittest

import tw_player_trace as trace


BOOTS = ["18364758544493064720", "17361641481138401951"]


def at(x, y, z, yaw, sign=1):
    half = math.radians(yaw) / 2
    return [x, y, z, 0, sign*math.sin(half), 0, sign*math.cos(half)]


def relative_to_body(x, y, z, yaw, offset, extra, sign=1):
    # Independent planar world construction for the fixture's Y-up turns.
    a = math.radians(yaw)
    dx, dy, dz = offset
    return at(x+math.cos(a)*dx+math.sin(a)*dz, y+dy,
              z-math.sin(a)*dx+math.cos(a)*dz, yaw+extra, sign)


def source(t, path):
    x, y, z, yaw = path(t)
    return (at(x, y, z, yaw, -1 if int(t) % 2 else 1),
            relative_to_body(x, y, z, yaw, (.035, .01, -.04), 1.5),
            relative_to_body(x, y, z, yaw, (.48, .62, -.16), 73, -1))


def documents(still=False, schema=1):
    host_scope = [*BOOTS, "9876", "5678", "1111", 1, 7]
    guest_scope = [*BOOTS, "9876", "5678", "2222", 1, 9]
    host_path = lambda t: (6-t*.42, .4, .8+t*.31, -28*t)
    guest_path = lambda t: (-7+t*.9, -.3, 2+t*.44, 27*t+17)
    if still:
        guest_path = lambda _: (-7, -.3, 2, 17)
    def tape(role, own_scope, remote_scope, own_path, remote_path):
        owners, receivers = [], []
        for batch in range(6):
            lo, hi = 3+batch*32, 4+batch*32
            for seq, t in ((lo, batch), (hi, batch+.5)):
                sent, post, render = source(t, own_path)
                owners.append([0, seq, 120+seq, 1, sent, post, render])
                if schema == 2:
                    # Own locomotion advances at both phases. Each rig has its
                    # own offset relative to the body observed in that same phase.
                    x, y, z, yaw = own_path(t)
                    early = (x-.8, y+.08, z+.4, yaw-23)
                    owners[-1][5:7] = [at(*early), relative_to_body(*early, (.48, .62, -.16), 73)]
                    late = (x+1.3, y+.15, z-.7, yaw+32)
                    owners[-1].extend([at(*late), relative_to_body(*late, (-.2, .73, .31), -19)])
            # Frame and wall clocks do not match between different PCs. Match
            # just the authenticated source brackets; sample also has native
            # post-body offset and a translated/rotated appearance-specific rig.
            target, post, visible = source(batch+.125, remote_path)
            receivers.append([1, lo, hi, .25, 4700+batch*23, 1, 1, target, target, post, visible, post])
            if schema == 2:
                receivers[-1][9] = target
                receivers[-1][11] = target
                receivers[-1].append(relative_to_body(*remote_path(batch+.125), (-.2, .73, .31), -19))
        return {"build": "standalone-r46" if schema == 2 else "standalone-r38", "role": role, "playerMovementTrace": {
            "schema": schema, "role": role, "owners": owners, "receivers": receivers,
            "scopes": [own_scope, remote_scope], "setFailures": [], "unscopedSetFailures": 0}}
    return (tape("host", host_scope, guest_scope, host_path, guest_path),
            tape("guest", guest_scope, host_scope, guest_path, host_path))


def rig(document):
    return document["playerMovementTrace"]


class PairedMovement(unittest.TestCase):
    def test_late_rig_uses_same_phase_owner_offset_at_the_selected_remote_body(self):
        host, guest = documents(schema=2)
        answer = trace.analyze(host, guest)
        self.assertEqual(answer["status"], "matched", answer)
        for direction in ("guestOnHost", "hostOnGuest"):
            stages = answer[direction]["streams"][0]["stages"]
            self.assertLess(stages["visibleRoot"]["maxDistance"], .001)
            self.assertLess(stages["visibleRoot"]["maxDegrees"], .001)
            self.assertEqual(stages["nextBeforeSet"]["samples"], 6)
            self.assertLess(stages["nextVisibleRootBeforeSet"]["maxDegrees"], .001)
            self.assertLess(stages["nextVisibleRootBeforeSet"]["maxDistance"], .001)

    def test_transient_post_body_drift_survives_a_correct_next_tick(self):
        host, guest = documents(schema=2)
        row = rig(host)["receivers"][2]
        row[9] = at(row[7][0]-.8, row[7][1]+.08, row[7][2]+.4, 22)
        answer = trace.analyze(host, guest)
        self.assertEqual(answer["status"], "mismatch", answer)
        self.assertEqual(answer["guestOnHost"]["streams"][0]["mismatchesByStage"], {"postBody": 1})
        self.assertEqual(answer["hostOnGuest"]["status"], "matched")

    def test_only_one_late_rig_drifts_after_clean_attachments_and_logical_position(self):
        for host_is_bad in (True, False):
            host, guest = documents(schema=2)
            affected, healthy = ("guestOnHost", "hostOnGuest") if host_is_bad else ("hostOnGuest", "guestOnHost")
            row = rig(host if host_is_bad else guest)["receivers"][2]
            row[12] = at(row[12][0]+.8, row[12][1], row[12][2], -131)
            answer = trace.analyze(host, guest)
            self.assertEqual(answer["status"], "mismatch", answer)
            self.assertEqual(answer[affected]["streams"][0]["mismatchesByStage"], {"nextVisibleRootBeforeSet": 1})
            self.assertEqual(answer[healthy]["status"], "matched")

    def test_absent_late_owner_or_receiver_sample_withholds_schema2_match(self):
        for owner, field in ((True, 7), (True, 8), (False, 11), (False, 12)):
            with self.subTest(owner=owner, field=field):
                host, guest = documents(schema=2)
                rows = rig(guest)["owners"] if owner else rig(host)["receivers"]
                for row in rows:
                    row[field] = None
                answer = trace.analyze(host, guest)
                self.assertEqual(answer["status"], "insufficient", answer)
                self.assertEqual(answer["hostOnGuest"]["status"], "matched")

    def test_archived_schema1_can_be_compared_but_cannot_confirm_an_r46_session(self):
        host, guest = documents()
        for revision in range(38, 46):
            host["build"] = guest["build"] = f"standalone-r{revision}"
            self.assertEqual(trace.analyze(host, guest)["status"], "matched")
        host["build"] = guest["build"] = "standalone-r46"
        self.assertEqual(trace.analyze(host, guest)["status"], "insufficient")
        self.assertEqual(trace.analyze(rig(host), rig(documents(schema=2)[1]))["status"], "insufficient")
        clean_host, clean_guest = documents(schema=2)
        rig(clean_host)["receivers"][0].pop()
        self.assertEqual(trace.analyze(clean_host, clean_guest)["status"], "insufficient")

    def test_matching_motion_including_distinct_skin_offsets_and_quaternion_signs(self):
        host, guest = documents()
        r = trace.analyze(host, guest)
        self.assertEqual(r["status"], "matched", r)
        self.assertEqual(len(r["matchedSharedScenes"]), 1)
        for name in ("guestOnHost", "hostOnGuest"):
            s = r[name]["streams"][0]
            self.assertEqual(s["completeDistinctFrames"], 6)
            self.assertLess(s["stages"]["visibleRoot"]["maxDistance"], .001)
            self.assertLess(s["stages"]["postBody"]["maxDegrees"], .001)
            self.assertGreater(s["observedHorizontalTravel"], 1)
            self.assertGreater(s["observedFacingChangeDegrees"], 70)

    def test_only_host_displays_drifting_client_after_matching_immediate_set(self):
        host, guest = documents()
        for row in rig(host)["receivers"]:
            target = row[7]
            for stage in (9, 10, 11):
                row[stage] = at(target[0]+1.5, target[1], target[2]-.9, 175)
        r = trace.analyze(host, guest)
        self.assertEqual(r["status"], "mismatch")
        self.assertEqual(r["hostOnGuest"]["status"], "matched")
        broken = r["guestOnHost"]["streams"][0]
        self.assertEqual(broken["mismatchesByStage"], {"postBody": 6, "visibleRoot": 6, "nextBeforeSet": 6})
        self.assertEqual(broken["stages"]["immediate"]["maxDistance"], 0.0)
        self.assertEqual(broken["stages"]["ownerToTimeline"]["maxDistance"], 0.0)

    def test_detects_wrong_authoritative_source_with_consistent_peer_writes(self):
        host, guest = documents()
        for row in rig(host)["receivers"]:
            # Alter target + every downstream stage in world space while retaining
            # all of the peer's internally consistent stage offsets and orientations.
            for i in (7, 8, 9, 10, 11):
                row[i] = list(row[i])
                row[i][0] += .75
        r = trace.analyze(host, guest)
        self.assertEqual(r["guestOnHost"]["streams"][0]["mismatchesByStage"], {"ownerToTimeline": 6})

    def test_missing_owner_freshness_or_visible_geometry_is_insufficient(self):
        for cause in ("ownerCaptureRepeated", "ownerVisibleRootAbsent", "remoteVisibleRootAbsent", "nextPreSetAbsent"):
            with self.subTest(cause=cause):
                host, guest = documents()
                if cause == "ownerCaptureRepeated":
                    for row in rig(guest)["owners"]:
                        row[3] = 0
                elif cause == "ownerVisibleRootAbsent":
                    for row in rig(guest)["owners"]:
                        row[6] = None
                else:
                    for row in rig(host)["receivers"]:
                        row[10 if cause == "remoteVisibleRootAbsent" else 11] = None
                r = trace.analyze(host, guest)
                self.assertEqual(r["status"], "insufficient", r)
                self.assertEqual(r["guestOnHost"]["streams"][0]["excluded"][cause], 6)
                self.assertEqual(r["hostOnGuest"]["status"], "matched")

    def test_predicted_and_corrected_output_uses_exact_draw_without_false_mismatch(self):
        host, guest = documents()
        for row in rig(host)["receivers"]:
            row[6] = 0
            row[7] = at(22.5, 3, 4, -70)
            row[8] = list(row[7])
        r = trace.analyze(host, guest)
        s = r["guestOnHost"]["streams"][0]
        self.assertEqual(s["status"], "insufficient")
        self.assertEqual(s["excluded"]["predictionHoldOrCorrection"], 6)
        self.assertEqual(s["receiverDisplacementFromSelectedTarget"]["immediateFromSet"]["maxDegrees"], 0)

    def test_one_contradictory_predicted_draw_cannot_hide_among_clean_interpolations(self):
        host, guest = documents()
        row = rig(host)["receivers"][0]
        row[6] = 0
        row[8] = at(50, 10, 20, -30)
        r = trace.analyze(host, guest)
        self.assertEqual(r["status"], "mismatch")
        self.assertEqual(r["guestOnHost"]["streams"][0]["mismatchesByStage"], {"immediate": 1})
        row[8] = list(row[7])
        row[10] = at(50, 10, 20, -30)
        r = trace.analyze(host, guest)
        self.assertEqual(r["status"], "insufficient")
        s = r["guestOnHost"]["streams"][0]
        self.assertEqual(s["unresolvedLateDriftDuringPredictionOrCorrection"], {"visibleRoot": 1})
        self.assertEqual(s["completeDistinctFrames"], 5)

    def test_empty_new_session_and_stale_rows_cannot_validate_an_older_attempt(self):
        host, guest = documents()
        for document in (host, guest):
            rig(document).update(hostBoot=BOOTS[0], guestBoot=BOOTS[1])
        self.assertEqual(trace.analyze(host, guest)["status"], "matched")
        rig(host)["hostBoot"] = "12345"
        self.assertIn("outside its paired session", trace.analyze(host, guest)["reason"])
        rig(host).update(owners=[], receivers=[], scopes=[])
        self.assertIn("different paired sessions", trace.analyze(host, guest)["reason"])

    def test_unsampled_failed_native_placement_blocks_a_clean_direction(self):
        host, guest = documents()
        rig(host)["setFailures"] = [[1, 1, 21, 4712]]
        r = trace.analyze(host, guest)
        self.assertEqual(r["status"], "mismatch")
        self.assertEqual(r["hostOnGuest"]["status"], "matched")
        stream = r["guestOnHost"]["streams"][0]
        self.assertEqual(stream["completeDistinctFrames"], 6)
        self.assertEqual(stream["nativeSetFailures"], {"count": 1, "lastLowerSequence": 21,
                                                      "lastReceiverTick": 4712})
        rig(host)["setFailures"] = []
        rig(host)["unscopedSetFailures"] = 1
        self.assertEqual(trace.analyze(host, guest)["status"], "insufficient")

    def test_mismatched_room_outfit_stream_and_public_boot_are_never_combined(self):
        for field in range(7):
            with self.subTest(field=field):
                host, guest = documents()
                owner = rig(guest)["scopes"][0]
                # Scopes are distinct JSON documents like the real two-PC files.
                rig(guest)["scopes"][0] = list(owner)
                new = rig(guest)["scopes"][0]
                new[field] = str(int(new[field])-1) if field < 5 else int(new[field])+1
                r = trace.analyze(host, guest)
                self.assertEqual(r["guestOnHost"]["status"], "insufficient")
                self.assertEqual(r["guestOnHost"]["streams"][0]["excluded"]["ownerEndpointAbsent"], 6)

    def test_roles_idle_and_two_independently_matched_scenes(self):
        host, guest = documents(still=True)
        self.assertEqual(trace.analyze(host, guest)["status"], "insufficient")
        self.assertEqual(trace.analyze(guest, host)["status"], "insufficient")
        host, guest = documents()
        wrong_role = copy.deepcopy(host)
        rig(wrong_role)["role"] = "guest"
        self.assertIn("role", trace.analyze(wrong_role, guest)["reason"])
        self.assertEqual(trace.analyze(rig(host), rig(guest))["status"], "matched")
        host_scope_in_both = [*BOOTS, "7777", "4444", "1111", 1, 7]
        rig(host)["scopes"][0] = host_scope_in_both
        rig(guest)["scopes"][1] = host_scope_in_both
        r = trace.analyze(host, guest)
        self.assertEqual(r["guestOnHost"]["status"], "matched")
        self.assertEqual(r["hostOnGuest"]["status"], "matched")
        self.assertEqual(r["status"], "insufficient")

    def test_pure_visual_turn_is_detected_without_translation_error(self):
        host, guest = documents()
        row = rig(host)["receivers"][0]
        row[10] = row[10][:3]+[0, 1, 0, 0]
        r = trace.analyze(host, guest)
        s = r["guestOnHost"]["streams"][0]
        self.assertEqual(s["mismatchesByStage"], {"visibleRoot": 1})
        self.assertLess(s["stages"]["visibleRoot"]["maxDistance"], .001)
        self.assertGreater(s["stages"]["visibleRoot"]["maxDegrees"], 35)

    def test_coverage_does_not_join_teleports_or_unrelated_seqs(self):
        a, b = trace.pose(at(0, 0, 0, 0)), trace.pose(at(8, 0, 0, 90))
        self.assertEqual(trace.motion_coverage([(1, 3, a), (2, 35, b)]), (0, 0))
        c = trace.pose(at(1, 0, 0, 40))
        self.assertEqual(trace.motion_coverage([(1, 3, a), (2, 1003, c)]), (0, 0))
        travel, turn = trace.motion_coverage([(1, (1 << 32)-10, a), (2, 22, c)])
        self.assertAlmostEqual(travel, 1)
        self.assertAlmostEqual(turn, 40)


if __name__ == "__main__":
    unittest.main(verbosity=2)

