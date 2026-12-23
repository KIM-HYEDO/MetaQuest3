# Quest Pose UDP

This ARM64 Android NativeActivity app streams Meta Quest 3 poses to a PC on the same LAN. Version 1.4 discovers the PC on UDP port `17000` by default.

## Build the APK

On x86-64 Linux, install Python 3, unzip, OpenSSL, and JDK 17 or later. The setup script downloads the Android NDK r27d, Android API 35 platform and build tools, and OpenXR loader 1.1.65 into `.tools`.

From the repository root, run the following commands.

```bash
cd QuestNative
python3 setup.py
bash build.sh
```

Keep `local.jks` and `local.pass` private. You need both to sign updates to the same app. Transfer only the APK to the headset.

## Automatic discovery

Use a trusted IPv4 LAN with a single discoverable receiver. Discovery does not authenticate peers. The app sends a 16-byte probe to `255.255.255.255:17000` once a second while searching. It collects replies for 500 ms and uses the responding IP and port for direct QPS3 packets. Only discovery probes are broadcast. Pose, button and touch data use unicast.

| Quest display | What to do |
|---|---|
| `SEARCHING FOR PC` | Start the updated PC receiver. Check that both devices share a broadcast domain, Wi-Fi client isolation is off, and UDP 17000 and replies are allowed. |
| `MULTIPLE PCS / KEEP ONE RECEIVER` | Stop extra receivers or restart them with `--no-discovery`. The Quest keeps searching without sending poses until one PC answers in a probe window. |
| IPv4 address and port | Check that the address belongs to the intended PC. The app keeps this peer while it responds. |

After selection, a unicast probe runs once per second. Three seconds without a matching response clear the destination and restart discovery. This also handles a receiver restart or DHCP address change. If a network blocks broadcasts, an explicit build such as `bash build.sh 192.168.1.25` still supports a fixed destination. This optional mode skips discovery and requires rebuilding if the address changes.

## Install and run

1. Start the [PC receiver](../QuestPoseApp/README.md#direct-udp) if it is not already running. Stop any active WebXR sender with **EXIT**.
2. Enable Developer Mode on the Quest, connect a USB data cable, and allow USB debugging in the headset. Run `adb devices` and confirm that the Quest appears with the status `device`.
3. From the `QuestNative` directory, run `./quest.sh install`. This installs the APK, requests a device-wide wear detection override, and launches the app.
4. Disconnect USB after installation. Streaming starts when the app gains focus. Open the [dashboard](http://127.0.0.1:8765/) on the PC to check reception. Hold **left Y and right B together for two seconds** to exit. A single B press is available to subscribers.
5. For later sessions, including after a reboot, open **Quest Pose UDP** from the headset library. No USB connection is required for the app to request the override.

## Wear detection and sleep

Version 1.2 and later request a device-wide virtual proximity override on Android activity resume, including a cold launch. The override treats the headset as worn. It does not change the auto-sleep timer. The app requests normal wear detection on clean exit. A force stop or crash can leave the override active. Avoid leaving the display on unattended.

Horizon OS may ignore the request on some versions. If streaming stops after removal, connect ADB and run these commands from `QuestNative` as needed.

- `./quest.sh status` reads the VR power manager. Look for `Virtual proximity state: CLOSE` and `State: HEADSET_MOUNTED`. The script checks these values after launch because a successful broadcast alone does not confirm the override.
- `./quest.sh start` requests the override through ADB and launches the app as a fallback.
- `./quest.sh restore` clears the override. Close the app first to avoid another request on resume. Restart the headset if wear detection does not resume.

Losing OpenXR focus or entering sleep can still interrupt streaming. If only controller rates fall to zero, wake the controllers and move them in view of the headset cameras.

## Tracking and diagnostics

- The app requests the highest supported refresh rate up to 120 Hz. The HUD estimates **UDP TX** from successful local `sendto` calls over roughly half a second. **L**, **R**, and **H** count successful sends with valid left controller, right controller, and headset poses, respectively. Check the PC dashboard for independently measured arrival rates.
- Each [QPS3 packet](../QuestPoseApp/README.md#packet-formats) contains 172 bytes, including both controllers’ analog inputs, buttons, and touch states. The app locates both controller grips and the headset VIEW space relative to `XR_REFERENCE_SPACE_TYPE_LOCAL` at the same predicted display time. It converts OpenXR poses to a +Z-forward basis using position `(x, y, -z)` and quaternion `(-x, -y, z, w)`.
- The timestamp `t` measures seconds from app initialization to sample transmission. A pose is valid only when the runtime tracks both position and orientation and reports both as valid.
- To inspect startup failures, run `adb logcat -s QuestPose OpenXR-Loader AndroidRuntime`.
