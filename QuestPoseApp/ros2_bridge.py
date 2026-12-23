"""Optional ROS 2 output for the Quest pose receiver."""

import math
from threading import Condition, Thread


def ros_pose(values, source):
    """Express a tracked pose in forward-left-up axes, with XYZW rotation."""
    x, y, z, qx, qy, qz, qw = values
    norm = math.hypot(qx, qy, qz, qw)
    if norm < 1e-8:
        return None
    # WebXR uses -Z forward. The direct UDP basis is left-handed, so the
    # quaternion vector part also needs the sign of the basis determinant.
    forward = -z if source == 'WebXR' else z
    sign = -1 if source == 'WebXR' else 1
    return (forward, -x, y, -qz / norm, sign * qx / norm, -sign * qy / norm, qw / norm)


class PoseBridge:
    def __init__(self):
        import rclpy
        from geometry_msgs.msg import PoseStamped
        from sensor_msgs.msg import Joy
        from rclpy.qos import QoSProfile, ReliabilityPolicy
        from rclpy.signals import SignalHandlerOptions

        self.ros = rclpy
        self.message_type = PoseStamped
        rclpy.init(args=[], signal_handler_options=SignalHandlerOptions.NO)
        self.node = rclpy.create_node('quest_pose_bridge')
        qos = QoSProfile(depth=1, reliability=ReliabilityPolicy.BEST_EFFORT)
        self.publishers = {
            part: self.node.create_publisher(PoseStamped, f'/quest/{part}/pose', qos)
            for part in ('left', 'right', 'head')
        }
        self.joy_type = Joy
        self.joys = {hand: self.node.create_publisher(Joy, f'/quest/{hand}/joy', qos)
                     for hand in ('left', 'right')}
        self.ready = Condition()
        self.pending = None
        self.stopped = False
        self.worker = Thread(target=self.run, daemon=True)
        self.worker.start()

    def submit(self, frame):
        # Keep only the latest pending frame if DDS falls behind.
        with self.ready:
            if not self.stopped:
                self.pending = (frame, self.node.get_clock().now().to_msg())
                self.ready.notify()

    def run(self):
        while True:
            with self.ready:
                self.ready.wait_for(lambda: self.stopped or self.pending is not None)
                if self.stopped:
                    return
                frame, stamp = self.pending
                self.pending = None
            for part, publisher in self.publishers.items():
                if frame[part] is None:
                    continue
                pose = ros_pose(frame[part], frame['source'])
                if pose is None:
                    continue
                msg = self.message_type()
                msg.header.frame_id = 'quest_world'
                msg.header.stamp = stamp
                p, q = msg.pose.position, msg.pose.orientation
                p.x, p.y, p.z, q.x, q.y, q.z, q.w = pose
                publisher.publish(msg)

            for hand, publisher in self.joys.items():
                controls = frame.get('controls', {}).get(hand)
                if controls is None:
                    continue
                msg = self.joy_type()
                msg.header.stamp = stamp
                msg.header.frame_id = 'quest_' + hand
                msg.axes = [float(controls[key] or 0.0) for key in ('stick_x', 'stick_y', 'trigger', 'grip')]
                # Keep the same order as the decoder. Unavailable is distinct from released.
                msg.buttons = [-1 if v is None else v for v in controls['buttons'].values()]
                publisher.publish(msg)

    def close(self):
        with self.ready:
            self.stopped = True
            self.ready.notify()
        self.worker.join()
        self.node.destroy_node()
        self.ros.shutdown()
