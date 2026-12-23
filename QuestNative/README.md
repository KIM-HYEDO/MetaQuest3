# Quest Pose UDP

This ARM64 Android NativeActivity app streams Meta Quest 3 poses to a PC on the same LAN. The default destination is `192.168.0.106` on UDP port `17000`.

## Build the APK

On x86-64 Linux, install Python 3, unzip, OpenSSL, and JDK 17 or later. The setup script downloads the Android NDK r27d, Android API 35 platform and build tools, and OpenXR loader 1.1.65 into `.tools`.

From the repository root, run the following commands. Replace the example IP with the receiving PC's LAN IPv4 address.

```bash
cd QuestNative
python3 setup.py
bash build.sh 192.168.0.106
```

Keep `local.jks` and `local.pass` private. You need both to sign updates to the same app. Transfer only the APK to the headset.

## Install and run

1. Start the [PC receiver](../QuestPoseApp/README.md#direct-udp) if it is not already running. Stop any active WebXR sender with **EXIT**.
2. Enable Developer Mode on the Quest, connect a USB data cable, and allow USB debugging in the headset. Run `adb devices` and confirm that the Quest appears with the status `device`.
3. From the `QuestNative` directory, run `./quest.sh install`. This installs the APK, requests a device-wide wear detection override, and launches the app.
4. Disconnect USB after installation. Streaming starts when the app gains focus. Open the [dashboard](http://127.0.0.1:8765/) on the PC to check reception. Press **B** on the right controller to exit.
5. To launch the installed app again with the override request, reconnect ADB and run `./quest.sh start`. Launching from the Quest library skips this request.

## Wear detection and sleep

The app requests that the screen stay on. Separately, the script uses ADB to request a wear detection override. Support varies by OS version. The message `Broadcast completed` confirms delivery of the request only. Losing focus or entering sleep can still interrupt streaming.

After use, reconnect ADB and run `./quest.sh restore`. Restart the headset if wear detection does not resume. To request the override again after a reboot, run `./quest.sh start`.

## Tracking and diagnostics

- The app requests the highest supported refresh rate up to 120 Hz. The HUD estimates **UDP TX** from successful local `sendto` calls over roughly half a second. **L**, **R**, and **H** count successful sends with valid left controller, right controller, and headset poses, respectively. Check the PC dashboard for independently measured arrival rates.
- Each [QPS2 packet](../QuestPoseApp/README.md#packet-formats) contains 124 bytes. The app locates both controller grips and the headset VIEW space relative to `XR_REFERENCE_SPACE_TYPE_LOCAL` at the same predicted display time. It converts OpenXR poses to a +Z-forward basis using position `(x, y, -z)` and quaternion `(-x, -y, z, w)`.
- The timestamp `t` measures seconds from app initialization to sample transmission. A pose is valid only when the runtime tracks both position and orientation and reports both as valid.
- To inspect startup failures, run `adb logcat -s QuestPose OpenXR-Loader AndroidRuntime`.
