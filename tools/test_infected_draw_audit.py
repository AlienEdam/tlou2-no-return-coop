import unittest

from infected_draw_audit import Draw, consecutive, discrepancy, host_bracket


def draw(frame, heights, binding=(1,2,3,4,5,1)):
    return Draw(frame, frame*10000, binding, [0,0,0], heights, {}, {}, None)


class PostureTests(unittest.TestCase):
    def test_low_on_either_joint_and_separate_high_band(self):
        g=draw(5,(.85,1.15))
        self.assertEqual(discrepancy(g,[draw(1,(.55,.80))],(.60,.75),(.80,1.05),.2)['raised'],[0])
        self.assertEqual(discrepancy(g,[draw(1,(.70,.70))],(.60,.75),(.80,1.05),.2)['raised'],[1])

    def test_every_host_draw_in_clock_error_bracket(self):
        host=[draw(i,(.5,.6)) for i in (1,2,3,4)]
        host[1].heights=(.9,1.2)
        times=[h.us for h in host]
        bracket=host_bracket(host,times,25000,6000,1)
        self.assertEqual(len(bracket),4)
        self.assertFalse(discrepancy(draw(6,(.85,1.15)),bracket,(.60,.75),(.80,1.05),.2)['low'])
        host[2].binding=(2,2,3,4,5,1)
        self.assertFalse(host_bracket(host,times,25000,6000,1))
        self.assertFalse(consecutive(host[1],host[2]))

    def test_no_clock_or_absent_pose_does_not_count_as_equal(self):
        host=[draw(1,(.4,.6)),draw(2,None)]
        self.assertFalse(host_bracket(host,[10000,20000],15000,0,1))
        self.assertIsNone(discrepancy(host[0],[],(.60,.75),(.80,1.05),.2))


if __name__=='__main__':
    unittest.main()
