"""UDP discovery protocol tests. Run from QuestPoseApp with python3 -m unittest."""

import unittest
from unittest.mock import Mock
from pc_receiver import handle_datagram


class DiscoveryTest(unittest.TestCase):
    def setUp(self):
        self.sock, self.poses = Mock(), Mock()
        self.address = ('192.0.2.42', 48001)
        self.probe = b'QPSFIND1' + bytes(range(8))

    def receive(self, packet, enabled=True):
        handle_datagram(self.sock, self.poses, packet, self.address, enabled)

    def test_echo_to_requester_only(self):
        self.receive(self.probe)
        self.sock.sendto.assert_called_once_with(b'QPSOFFER' + bytes(range(8)), self.address)
        self.poses.push.assert_not_called()

    def test_no_response_to_invalid_or_unsolicited_packets(self):
        for packet in (self.probe[:-1], self.probe+b'x', b'QPSOFFER'+bytes(8), b'QPS3'+bytes(168)):
            self.receive(packet)
        self.sock.sendto.assert_not_called()

    def test_disabled_still_accepts_poses(self):
        self.receive(self.probe, False)
        frame = b'QPS3'+bytes(168)
        self.receive(frame, False)
        self.sock.sendto.assert_not_called()
        self.poses.push.assert_called_once_with(frame)

    def test_send_error_does_not_interrupt_receiver(self):
        self.sock.sendto.side_effect = OSError('Network unavailable')
        self.receive(self.probe)
        self.poses.push.assert_not_called()
