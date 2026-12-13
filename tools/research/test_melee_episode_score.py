import math
import unittest

from melee_alignment_replay import eligible, follower
from melee_episode_score import classify, clock_delta, compare_landmark
from enemy_motion import SharedClock


class EpisodeScoreTests(unittest.TestCase):
    def test_transform_moves_both_roles_in_one_world_frame(self):
        identity = (0, 0, 0, 0, 0, 0, 1)
        enemy = (0, 0, 2, 0, 0, 0, 1)
        half = math.sqrt(.5)
        partner = (4, 0, 1, 0, half, 0, half)
        result = follower(identity, enemy, partner)
        for expected, actual in zip((6, 0, 1, 0, half, 0, half), result):
            self.assertAlmostEqual(expected, actual)

    def test_comparisons_require_matching_visible_samples(self):
        s = {"wireSerial":1,"move":5,"phase":0,"verdict":"signed stage received without a post-pass sample"}
        self.assertEqual(compare_landmark(s,s), {})
        self.assertEqual(compare_landmark(s,dict(s,wireSerial=2)), {})

    def test_earlier_alignment_requires_same_life_and_recent_paired_roles(self):
        rig = {"handle":3,"generation":9,"id":4}
        s = dict(wireSerial=1,move=5,phase=0,nativePairedRoles=True,sampleTick=10,
                 verdict="all three rigs resolved and visible",postPassRigs={k:rig for k in ("infected","physical","partner")})
        later = dict(s,wireSerial=2,phase=1,sampleTick=110)
        self.assertTrue(eligible(s,later,s,later))
        self.assertFalse(eligible(s,dict(later,move=6),s,later))
        self.assertFalse(eligible(s,dict(later,sampleTick=161),s,later))
        self.assertFalse(eligible(s,later,s,dict(later,nativePairedRoles=False)))
        changed = dict(later,postPassRigs=dict(later["postPassRigs"],infected=dict(rig,generation=10)))
        self.assertFalse(eligible(s,changed,s,later))

    def test_host_and_guest_clock_directions(self):
        samples = {t:{False:[(t+2000,"guest")],True:[(t+1000+500000,"host")]} for t in (100000,200000)}
        clock = SharedClock(samples)
        self.assertEqual(clock_delta(clock,"PC1",150000,670000),[20,1])
        self.assertEqual(clock_delta(clock,"LAN",630000,150000),[20,1])
        self.assertIsNone(clock_delta(clock,"PC1",90000,670000))

    def test_named_escape_shove_and_unknown_family(self):
        self.assertEqual(classify("npc-infected-standing-struggle-success-ellie",5),"shove")
        self.assertEqual(classify("",0),"unclassified")


if __name__ == "__main__":
    unittest.main()
