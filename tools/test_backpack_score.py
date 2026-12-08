"""Per-outfit backpack scoring from separate physical and observer reports."""
import unittest

from evidence.score_backpack import outfit_directions, required_results


class BackpackScoreTests(unittest.TestCase):
    seattle = 1983854543321947411
    patrol = 12844347151929084835
    bag = 17686415713663676547

    def physical(self, outfit):
        return {"physical": True, "outfit": outfit, "bagLook": self.bag,
                "gates": {"ownerClipPresent": 3}, "holdingDraws": 2, "ownerFloors": 1}

    def observer(self, outfit, delta):
        return {"physical": False, "outfit": outfit, "bagLook": self.bag,
                "gates": {"peerClipPresent": 4, "lidMoved": 1, "layerStarted": 1, "visibleLooseAndHiddenWorn": 1},
                "pairedHolding": 1, "ownerFloors": 1, "observerFloors": 1,
                "worstOwnerRelativeM": [.2, .1, .3], "worstObserverRelativeM": [.2, .1 + delta, .3]}

    def test_two_outfits_sharing_a_bag(self):
        first = self.observer(self.seattle, 1.10)
        first["gates"]["visibleLooseAndHiddenWorn"] = 0
        second = self.observer(self.patrol, .003)
        scores = outfit_directions({"rows": [self.physical(self.seattle), self.physical(self.patrol)]},
                                   {"rows": [second, first]})
        by_outfit = {r["outfit"]: r for r in scores}
        self.assertEqual(("fail", "fail"), (by_outfit[self.seattle]["opening"], by_outfit[self.seattle]["holdingPlacement"]))
        self.assertAlmostEqual(1.10, by_outfit[self.seattle]["worstHoldingErrorM"])
        self.assertEqual(("pass", "pass"), (by_outfit[self.patrol]["opening"], by_outfit[self.patrol]["holdingPlacement"]))

    def test_fallback_requires_a_drawn_swap_and_never_implies_lid_proof(self):
        viewer = self.observer(self.patrol, .003)
        viewer["gates"] = {"peerClipPresent": 4, "visibleLooseAndHiddenWorn": 1}
        viewer.update(fallbackReveals=1, proofReveals=0, maximumLidMotionL1M=0)
        def result():
            return outfit_directions({"rows": [self.physical(self.patrol)]}, {"rows": [viewer]})[0]
        self.assertEqual(("pass", 0), (result()["opening"], result()["proofReveals"]))
        viewer["gates"]["visibleLooseAndHiddenWorn"] = 0
        self.assertEqual("fail", result()["opening"])
        viewer["gates"]["visibleLooseAndHiddenWorn"] = 5
        viewer["fallbackReveals"] = 0
        self.assertEqual("fail", result()["opening"])

    def test_wholly_missing_requested_outfit(self):
        scores = outfit_directions({"rows": [self.physical(self.patrol)]}, {"rows": [self.observer(self.patrol, .003)]})
        directions = {"PC1-to-LAN": {"outfits": scores}, "LAN-to-PC1": {"outfits": []}}
        requested = required_results(directions, [("PC1", "ellie-seattle-skin"), ("PC1", "ellie-patrol")])
        self.assertEqual(["missing", "pass"], [r["result"] for r in requested])
        self.assertEqual([[], [self.bag]], [r["observedBags"] for r in requested])
