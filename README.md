# MetaQuest3

Stream headset and controller poses from a Meta Quest 3 to a PC over UDP. The native app reads all three poses through OpenXR. The PC dashboard shows positions in meters, orientations as XYZW quaternions, motion trails, and measured receive rates.

- [QuestNative](QuestNative/README.md) covers the C++ OpenXR app, build tools, installation, and troubleshooting.
- [QuestPoseApp](QuestPoseApp/README.md) covers the Python receiver, dashboard, packet formats, and optional WebXR and Unity senders.

## Start the PC receiver

Connect the Quest and PC to a trusted LAN that allows UDP traffic to port 17000 on the PC. Run this command from the repository root with Python 3. Direct UDP mode uses only the Python standard library.

```bash
python3 QuestPoseApp/pc_receiver.py --udp-only --quiet
```

Open the [motion dashboard](http://127.0.0.1:8765/) on the PC. Omit `--quiet` to print JSON frames in the terminal.

Choose **World** to view poses in the Quest's local tracking space. Choose **Head** to view controller poses and trails relative to the headset's position and orientation at each frame. This setting affects only the dashboard.

## Build and install the Quest app

Follow the [build prerequisites](QuestNative/README.md#build-the-apk). Enable Developer Mode, connect the Quest over USB, and allow USB debugging. In a second terminal, start at the repository root and replace the example IP with the PC's LAN IPv4 address. Rebuild and reinstall the app if the destination IP changes.

```bash
cd QuestNative
python3 setup.py
bash build.sh 192.168.0.106
./quest.sh install
```

The installation script also asks the headset to disable wear detection device-wide. Run `./quest.sh restore` with ADB connected after use. Keep the signing key and password private and backed up. You need them to update the installed app.
