"""Run with python3 -m unittest test_controls from QuestPoseApp."""

import unittest
from unittest.mock import patch
from types import SimpleNamespace

import pc_receiver as receiver


def packet(seq=1, flags=7, right_mask=4087):
    return receiver.WIRE[b'QPS3'].pack(
        b'QPS3', flags, 1, seq, 0., 0., *([1., 2., 3., 0., 0., 0., 1.] * 3),
        -.5, .75, .5, .25, 511, 4095,
        .25, -.5, 0., 1., 503, right_mask)


class ControllerTest(unittest.TestCase):
    def setUp(self):
        self.source = receiver.PoseInput('Unity')
        quiet = patch.object(receiver, 'args', SimpleNamespace(quiet=True), create=True)
        quiet.start()
        self.addCleanup(quiet.stop)
        self.addCleanup(receiver.history.clear)

    def test_inputs_without_pose(self):
        self.assertEqual(len(packet()), 172)
        self.assertTrue(self.source.push(packet(flags=0)))
        frame = receiver.history[-1]
        self.assertIsNone(frame['left'])
        left, right = (frame['controls'][side] for side in ('left', 'right'))
        self.assertEqual(left['stick_x'], -.5)
        self.assertEqual(right['grip'], 1.)
        self.assertEqual(list(left['buttons'].values()), [1]*10 + [0])
        self.assertEqual(list(right['buttons'].values()), [1,1,1,None,1,1,1,1,1,0,1])
        self.assertEqual(list(right['buttons'])[:4], ['a','b','stick_click','menu'])

    def test_invalid_or_repeated(self):
        self.assertFalse(self.source.push(packet()[:-1]))
        self.assertFalse(self.source.push(packet(right_mask=4095)))
        self.assertTrue(self.source.push(packet()))
        self.assertFalse(self.source.push(packet()))

    def test_unavailable_and_released(self):
        self.assertIsNone(receiver.decode_controls([0]*6, 'left'))
        c = receiver.decode_controls([0,0,0,0,0,1], 'left')
        self.assertEqual(c['buttons']['x'], 0)
        self.assertIsNone(c['buttons']['y'])
        self.assertIsNone(c['buttons']['trigger_pressed'])

    def test_legacy(self):
        for seq, magic, count in [(1,b'QPS1',14), (2,b'QPS2',21)]:
            data = receiver.WIRE[magic].pack(magic, 3, 1, seq, 0., 0., *([0.]*count))
            self.assertTrue(self.source.push(data))
            self.assertNotIn('controls', receiver.history[-1])
