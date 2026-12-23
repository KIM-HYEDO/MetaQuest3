# MetaQuest3

Stream headset and controller poses from a Meta Quest 3 to a PC over UDP. The native app reads all three poses through OpenXR. The PC dashboard shows positions in meters, orientations as XYZW quaternions, motion trails, and measured receive rates.

- [QuestNative](QuestNative/README.md) covers the C++ OpenXR app, build tools, installation, and troubleshooting.
- [QuestPoseApp](QuestPoseApp/README.md) covers the Python receiver, dashboard, packet formats, and optional WebXR and Unity senders.

**[Download QuestPose.apk for Quest 3 (v1.4)](https://github.com/KIM-HYEDO/MetaQuest3/releases/download/v1.4/QuestPose.apk)** · [Release notes](https://github.com/KIM-HYEDO/MetaQuest3/releases/tag/v1.4) · [Install the APK](#4-download-the-signed-apk)

## Quick Start Guide

This guide takes you from a new Ubuntu x86-64 PC and a new Wi-Fi network to a live 3D view. You need a Quest 3 with Developer Mode enabled, a USB data cable for installation, and internet access for the initial downloads.

### 1. Connect the Quest and PC to the same Wi-Fi

Join the same Wi-Fi network on both devices. A PC connected by Ethernet to the same router also works if both devices can communicate. Avoid guest networks that isolate devices. The PC must be able to receive UDP packets from the Quest on port `17000`.

### 2. Choose one PC for automatic discovery

Quest Pose 1.4 finds the receiver automatically on the local IPv4 network. Use a trusted network that allows UDP broadcasts and replies on port `17000`. Run one discoverable receiver on the same subnet as the headset. The PC can use DHCP. You do not need to enter its IP address.

**Already installed the 1.4 auto-discovery APK?** On a new PC, install Git and Python 3, clone the repository, and run step 3. Open the installed app from the Quest library and go straight to step 6. No USB, Android build tools, signing files, or APK reinstall are needed for a network change.

### 3. Download the project and start the PC receiver

In **Terminal 1**, install Git and Python 3 and clone the repository into your home directory.

```bash
sudo apt update
sudo apt install -y git python3 ca-certificates
cd ~
git clone https://github.com/KIM-HYEDO/MetaQuest3.git
cd ~/MetaQuest3
python3 QuestPoseApp/pc_receiver.py --udp-only --quiet
```

Leave this terminal running. The startup line shows `UDP 17000`, `Discovery on`, and the dashboard URL. Direct UDP mode needs only the Python standard library. Omit `--quiet` to print JSON frames.

If you see `Address already in use`, check whether the receiver is already running. Use the existing dashboard or stop the old receiver before starting another one.

### 4. Download the signed APK

Open **Terminal 2**. The prebuilt APK includes automatic PC discovery. You only need ADB and the download tools for this step. Run the following commands in the same terminal. The final command should print `QuestPose.apk: OK`.

```bash
sudo apt install -y adb curl
mkdir -p ~/Downloads/QuestPose-v1.4
cd ~/Downloads/QuestPose-v1.4
curl -fL -o QuestPose.apk https://github.com/KIM-HYEDO/MetaQuest3/releases/download/v1.4/QuestPose.apk
echo "0c4f4e06d37c80f6595a488540146ce84364b5a411b314cf84de199c9173a10d  QuestPose.apk" | sha256sum -c -
```

If verification fails, stop and download the APK again from the [v1.4 release](https://github.com/KIM-HYEDO/MetaQuest3/releases/tag/v1.4). If you prefer to compile the app, follow the [source build instructions](QuestNative/README.md#build-the-apk).

### 5. Install and launch the app on Quest

Connect the Quest to the PC using the USB data cable. Put on the headset and allow USB debugging for this PC. In **Terminal 2**, check the connection.

```bash
adb devices
```

Continue when the headset serial number is followed by `device`. If it says `unauthorized`, accept the prompt inside the headset and run the command again. If the list is empty, check Developer Mode and the USB cable.

```bash
adb install -r QuestPose.apk
adb shell am start -W -n lab.vgi.questpose/android.app.NativeActivity
```

Check for `Success` after installation and `Status: ok` after launch. If Android reports `INSTALL_FAILED_UPDATE_INCOMPATIBLE`, the installed app uses a different signing key. Use an update signed with the original key, or back up any needed app data before uninstalling the previous build. Uninstalling deletes its local data.

Quest Pose UDP requests a device-wide wear detection override on launch and resume. You can disconnect USB after installation. Keep the app in focus and move both controllers to wake them.

### 6. Open the 3D dashboard on the PC

Open **[http://127.0.0.1:8765/](http://127.0.0.1:8765/)** in a browser on the receiving PC, or run this in **Terminal 2**.

```bash
xdg-open http://127.0.0.1:8765/
```

The receiver serves the dashboard automatically. The Quest runs the installed app. No browser is needed on the headset.

- Select **3D**. Drag to orbit and scroll to zoom. Move the headset (**H**) and controllers (**L**, **R**) and check that the markers follow them.
- Select **World** for the Quest's local tracking space or **Head** for controller poses relative to the headset. This changes only the display.
- Check the PC receive rate and the valid pose rate for each device. If the page opens but the PC rate stays at zero, check the receiver IP on the Quest display, Wi-Fi isolation, UDP port 17000, and whether the Quest app is awake and focused. See [discovery troubleshooting](QuestNative/README.md#automatic-discovery).

### Stop and restart

Hold **left Y and right B together for two seconds** to exit. A single B press is available to subscribers. The app requests normal wear detection on clean exit. If the app is killed or the override persists, reconnect USB and run `./quest.sh restore` from `~/MetaQuest3/QuestNative`. Press **Ctrl+C** in Terminal 1 to stop the receiver.

For later sessions, restart the receiver from step 3 and open **Quest Pose UDP** from the Quest library. After a reboot, opening the app requests the override again without USB. Keep the app in focus. If the headset still sleeps, see [wear detection and sleep](QuestNative/README.md#wear-detection-and-sleep). Open the same dashboard URL.

**Changed Wi-Fi or PC address?** Join the new network with both devices and start the updated receiver on the target PC. The app retries automatically when replies stop. If the old receiver is still reachable, stop it first. The [PC dashboard](http://127.0.0.1:8765/) always uses the same local URL.

## Optional ROS 2 publishing

The dashboard and direct UDP receiver work without ROS. To publish poses on a ROS 2 PC, stop the existing receiver first. On Ubuntu 24.04 with [ROS 2 Jazzy](https://docs.ros.org/en/jazzy/Installation/Ubuntu-Install-Debs.html) installed, run the following commands. The Quest APK stays the same.

```bash
cd ~/MetaQuest3
source /opt/ros/jazzy/setup.bash
/usr/bin/python3 QuestPoseApp/pc_receiver.py --udp-only --quiet --ros2
```

Open the [same dashboard](http://127.0.0.1:8765/). In a second terminal, check the headset topic while tracking is active.

```bash
source /opt/ros/jazzy/setup.bash
ros2 topic echo /quest/head/pose --qos-reliability best_effort --once
ros2 topic hz /quest/head/pose
```

See [ROS 2 topics and coordinates](QuestPoseApp/README.md#ros-2-topics-and-coordinates) for the controller topics, coordinate conversion, and tracking loss behavior.

### Controller inputs (native app 1.3+)

The same `--ros2` option publishes `sensor_msgs/msg/Joy` on `/quest/left/joy` and `/quest/right/joy`. Use a receiver with QPS3 support. The dashboard shows button presses, touch states, stick position, trigger and grip below each controller pose.

```bash
ros2 topic echo /quest/right/joy --qos-reliability best_effort
ros2 topic hz /quest/left/joy
```

See the [Joy index map](QuestPoseApp/README.md#controller-inputs) before consuming these arrays. The right Meta system button is unavailable.
