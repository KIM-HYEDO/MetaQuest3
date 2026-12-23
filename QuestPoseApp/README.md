# Quest pose receiver and dashboard

Use one sender at a time on a trusted LAN. The receiver accepts direct UDP from the [native OpenXR app](../QuestNative/README.md) or Unity. It also supports an optional WebXR sender over WebRTC. These components collect tracking data only.

## Direct UDP

From the `QuestPoseApp` directory, start the receiver with Python 3. No third-party packages are required for direct UDP.

```bash
python3 pc_receiver.py --udp-only --quiet
```

The receiver listens on UDP 17000. Native 1.4 finds it automatically on a trusted local IPv4 network. Use [one discoverable receiver](../QuestNative/README.md#automatic-discovery) and one sender per network segment. To opt out, add `--no-discovery`. Direct packets from older or fixed-IP senders still work.

The same socket answers each 16-byte `QPSFIND1` probe with `QPSOFFER` followed by the same eight request bytes. Discovery traffic never enters pose history, receive rates, or ROS topics. This request ID correlates replies and provides no peer authentication.

Open the [dashboard](http://127.0.0.1:8765/) on the PC. Omit `--quiet` to print decoded JSON frames. Stop the receiver with Ctrl+C before switching modes.

## WebXR over WebRTC

Install the WebRTC dependency in this directory and start the receiver with browser support.

```bash
python3 -m pip install --target .rtc aiortc==1.18.0
python3 pc_receiver.py --quiet
```

Open `http://192.168.0.106:8000/` in the Quest browser, replacing the example IP with the PC's LAN address. The browser must treat this origin as secure for WebXR. Confirm that the page shows **WebRTC / UDP** and select **Start VR tracking**.

HTTP port 8000 serves the page, signaling, and session status. Pose packets travel over an unordered WebRTC data channel using SCTP, DTLS, and UDP with zero retransmissions. Both devices must allow direct LAN traffic on dynamically negotiated UDP ports. The sender uses no external STUN or TURN service and has no WebSocket fallback.

When the VR session loses focus or becomes hidden, the sender discards pending data and pauses. Put the headset back on and close the menu to resume with fresh frames. If the session ended, select **Start VR tracking** again. If the OS suspends the browser before it sends a status event, the PC can report only the time since the last frame. The receiver does not interpolate missing poses.

## Dashboard

The dashboard updates up to about 60 times per second. It shows the current sequence number, cumulative sequence gaps, and receive rates calculated from PC arrival times over roughly 0.5 seconds. Each device's rate counts only frames with a valid pose. A sequence gap can also result from skipped sends or reordered packets. Measure network loss and latency separately.

- **World** shows the sender's tracking coordinates. **Head** places the headset at the origin with identity rotation and transforms each controller pose into that frame. Head mode waits for a valid headset pose. Switching frames clears trails and leaves incoming data unchanged.
- Drag to orbit and use the wheel to zoom. The center control targets the mean of all valid positions at the moment you click. Double-click or use the reset control to restore the default view.
- **O** marks the origin. The grid lies on the Y = 0 plane. Dashed lines project poses onto that plane. The red X, green Y, and blue Z axes show orientation. Each device axis is 22 cm long.
- Direct UDP uses +Z forward and WebXR uses −Z forward. The 3D renderer reflects the direct UDP Z axis for display. To obtain a robot tool pose, calibrate the transform between the controller and the tool separately.

## Packet formats

Each frame occupies one UDP datagram or one binary WebRTC message. Both formats use little-endian byte order. Positions are in meters and quaternions use XYZW order.

| Format | Sender | Bytes | Python struct |
|---|---|---:|---|
| QPS1 | Unity | 96 | `<4sIQQdd14f` |
| QPS2 | Native 1.1–1.2 and WebXR | 124 | `<4sIQQdd21f` |
| QPS3 | Native 1.3+ | 172 | `<4sIQQdd21f4fII4fII` |

| Byte offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | Magic identifier, `QPS1`, `QPS2`, or `QPS3` |
| 4 | uint32 | Validity mask. Left = 1, right = 2, headset = 4 (QPS2 and QPS3). Combine flags with bitwise OR. |
| 8 | uint64 | Session ID |
| 16 | uint64 | Frame sequence number |
| 24 | float64 | Sender time in seconds, independent of the PC clock |
| 32 | float64 | WebXR status ordering timestamp in milliseconds, zero for direct UDP |
| 40 | float32 × 7 | Left grip, x, y, z, qx, qy, qz, qw |
| 68 | float32 × 7 | Right grip in the same order |
| 96 | float32 × 7 | Headset in the same order (QPS2 and QPS3) |

`PoseInput.push` decodes packets, checks sequence numbers, and stores accepted frames in `history`. Within a session it ignores sequence numbers at or below the last accepted number. Ignore pose fields whose validity bits are clear. The receiver reports unavailable poses as `null` in the JSON fields `left`, `right`, and `head`.

QPS3 appends one 24-byte block per controller at offsets 124 (left) and 148 (right). Each block contains four float32 axes in Joy order, a uint32 button mask, and a uint32 availability mask. Bits 0–8 correspond to the first nine Joy button indices below. Availability bits 9, 10, and 11 represent the stick, trigger, and grip. Button indices 9 and 10 are derived on the PC. The terminal JSON includes `controls.left` and `controls.right` with named fields and a `buttons` object. Unavailable values are null.

## Optional Unity sender

Use Unity 6.0 with Android Build Support, Android SDK/NDK, and OpenJDK. Enable Developer Mode on the Quest for APK installation.

1. Open this directory in Unity Hub and let Package Manager resolve dependencies.
2. In **Project Settings → XR Plug-in Management → Android**, enable **OpenXR**.
3. In **Project Settings → XR Plug-in Management → OpenXR**, enable the **Meta Quest** feature group.
4. Select Android as the build target, set a unique package identifier, and enable Internet access.
5. Create a scene with a Camera and an empty GameObject. Attach `Assets/Scripts/QuestPoseStreamer.cs` to the GameObject.
6. In the Inspector, set **Pc Address** to the receiver's LAN address. The default is `192.168.0.106`.
7. Save the scene, add it to Build Profiles, build the APK, and install it on the Quest. Start the direct UDP receiver and launch the app.

The Unity app requests 120 FPS. Actual sampling depends on the runtime and app performance. `Screen.sleepTimeout` discourages inactivity sleep, but removing the headset can still pause tracking. The Unity build has not been verified in this workspace because Unity and Android Build Support were unavailable.

## ROS 2 topics and coordinates

Use the [ROS 2 startup commands](../README.md#optional-ros-2-publishing) to enable the publisher inside the receiver. Only the PC needs ROS 2. The bridge uses the system Python packages `rclpy`, `geometry_msgs`, and `sensor_msgs`. It requires no custom message build or colcon workspace. On a new Ubuntu 24.04 PC, follow the [Jazzy deb installation guide](https://docs.ros.org/en/jazzy/Installation/Ubuntu-Install-Debs.html) to configure the ROS repository. The ROS-Base installation is sufficient with `ros-jazzy-geometry-msgs` and `ros-jazzy-sensor-msgs` installed.

The node `quest_pose_bridge` publishes `geometry_msgs/msg/PoseStamped` on three topics.

| Topic | Tracked object |
|---|---|
| `/quest/left/pose` | Left controller grip |
| `/quest/right/pose` | Right controller grip |
| `/quest/head/pose` | Headset (QPS2 and QPS3) |

- **Frame.** All messages use `quest_world`, the sender's local tracking origin expressed in [REP 103](https://www.ros.org/reps/rep-0103.html) axes (X forward, Y left, Z up). The bridge applies the basis change to both position and orientation. Direct UDP positions map to `(z, -x, y)`, and WebXR positions map to `(-z, -x, y)`. Positions use meters and orientations use normalized XYZW quaternions. The dashboard's Head view has no effect on these topics. No robot-base calibration or TF transform is provided.
- **Time.** All valid poses from one frame share the PC ROS clock timestamp taken when the receiver accepts the frame. The timestamp does not measure the original sensor capture time.
- **Delivery.** Use a best-effort subscriber. The publisher keeps one sample per topic and retains only the latest pending frame if publishing falls behind. Check the observed subscriber rate with `ros2 topic hz`.
- **Tracking loss.** An unavailable pose produces no message for that device. Check timestamp freshness in subscribers and discard stale poses. The receiver never repeats the last pose to fill a gap.

## Controller inputs

The native app samples controls after the same OpenXR action sync as the poses. With `--ros2`, each active controller publishes `sensor_msgs/msg/Joy` on `/quest/left/joy` or `/quest/right/joy` with the same timestamp as that frame's poses. Use best-effort QoS. Controller inputs can remain active without optical pose tracking.

| Index | Left | Right |
|---|---|---|
| axes[0] | Stick X (right positive) | Same |
| axes[1] | Stick Y (up positive) | Same |
| axes[2] | Index trigger | Same |
| axes[3] | Grip squeeze | Same |
| buttons[0] | X | A |
| buttons[1] | Y | B |
| buttons[2] | Stick click | Stick click |
| buttons[3] | Menu | Unavailable (system button) |
| buttons[4] | X touch | A touch |
| buttons[5] | Y touch | B touch |
| buttons[6] | Stick touch | Stick touch |
| buttons[7] | Trigger touch | Trigger touch |
| buttons[8] | Thumb rest touch | Thumb rest touch |
| buttons[9] | Trigger ≥ 0.5 | Same |
| buttons[10] | Grip ≥ 0.5 | Same |

Stick axes range from −1 to 1. Trigger and grip range from 0 to 1. Unavailable Joy axes use zero. Button values are 1 for active, 0 for inactive, and −1 for unavailable. Compare explicitly with 1. These messages report sampled states, so short transitions can be missed. If all inputs are unavailable or streaming stops, no Joy message is sent for that hand. Reject stale samples. Hold Y and B together for two seconds to exit the app.
