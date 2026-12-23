# MetaQuest3

Stream headset and controller poses from a Meta Quest 3 to a PC over UDP. The native app reads all three poses through OpenXR. The PC dashboard shows positions in meters, orientations as XYZW quaternions, motion trails, and measured receive rates.

- [QuestNative](QuestNative/README.md) covers the C++ OpenXR app, build tools, installation, and troubleshooting.
- [QuestPoseApp](QuestPoseApp/README.md) covers the Python receiver, dashboard, packet formats, and optional WebXR and Unity senders.

## Quick Start Guide

This guide takes you from a new Ubuntu x86-64 PC and a new Wi-Fi network to a live 3D view. You need a Quest 3 with Developer Mode enabled, a USB data cable for installation, and internet access for the initial downloads.

### 1. Connect the Quest and PC to the same Wi-Fi

Join the same Wi-Fi network on both devices. A PC connected by Ethernet to the same router also works if both devices can communicate. Avoid guest networks that isolate devices. The PC must be able to receive UDP packets from the Quest on port `17000`.

### 2. Find the PC's IPv4 address

Open **Terminal 1** on Ubuntu and run the following command.

```bash
ip -br -4 addr show up
```

Find the Wi-Fi interface (often `wlp…`) or Ethernet interface (often `enp…`) connected to the Quest's network. For a line such as `wlp2s0 UP 192.168.1.25/24`, use **192.168.1.25**. Drop the `/24` suffix. Ignore loopback, VPN, and Docker addresses.

| Where to use it | Example | Purpose |
|---|---|---|
| Quest APK build | `192.168.1.25` | The receiving PC's LAN address. Replace this example with your address. |
| PC browser | [http://127.0.0.1:8765/](http://127.0.0.1:8765/) | The local dashboard. Keep this URL on any Wi-Fi network. |

### 3. Download the project and start the PC receiver

In **Terminal 1**, install the tools and clone the repository into your home directory.

```bash
sudo apt update
sudo apt install -y git python3 adb unzip openssl openjdk-17-jdk ca-certificates
cd ~
git clone https://github.com/KIM-HYEDO/MetaQuest3.git
cd ~/MetaQuest3
python3 QuestPoseApp/pc_receiver.py --udp-only --quiet
```

Leave this terminal running. The startup line shows `Unity UDP 17000` and the dashboard URL. The native Quest app uses this same UDP receiver. Direct UDP mode needs only the Python standard library. Omit `--quiet` to print JSON frames.

If you see `Address already in use`, check whether the receiver is already running. Use the existing dashboard or stop the old receiver before starting another one.

### 4. Set the destination IP and build the APK

Open **Terminal 2**. If you are updating an app installed from another PC, securely copy the original `local.jks` and `local.pass` into `~/MetaQuest3/QuestNative/` **before the first build**. A fresh build generates a new signing key if none exists. Android will reject an update signed with a different key. Keep these files private and backed up.

Replace `192.168.1.25` with the PC address from step 2. The build script embeds the address in the APK. No source edits are required.

```bash
cd ~/MetaQuest3/QuestNative
python3 setup.py
bash build.sh 192.168.1.25
```

The setup script downloads the Android and OpenXR tools. Check that the final build line shows `QuestPose.apk` followed by your PC's IP and `UDP 17000`.

### 5. Install and launch the app on Quest

Connect the Quest to the PC using the USB data cable. Put on the headset and allow USB debugging for this PC. In **Terminal 2**, check the connection.

```bash
adb devices
```

Continue when the headset serial number is followed by `device`. If it says `unauthorized`, accept the prompt inside the headset and run the command again. If the list is empty, check Developer Mode and the USB cable.

```bash
./quest.sh install
```

This installs and starts the app. Version 1.2 and later request a device-wide wear detection override on launch and resume. The installation script also checks the headset power state. You can disconnect USB after installation. Keep the app in focus and move both controllers to wake them.

### 6. Open the 3D dashboard on the PC

Open **[http://127.0.0.1:8765/](http://127.0.0.1:8765/)** in a browser on the receiving PC, or run this in **Terminal 2**.

```bash
xdg-open http://127.0.0.1:8765/
```

The receiver serves the dashboard automatically. The Quest runs the installed app. No browser is needed on the headset.

- Select **3D**. Drag to orbit and scroll to zoom. Move the headset (**H**) and controllers (**L**, **R**) and check that the markers follow them.
- Select **World** for the Quest's local tracking space or **Head** for controller poses relative to the headset. This changes only the display.
- Check the PC receive rate and the valid pose rate for each device. If the page opens but the PC rate stays at zero, check the IP printed during the build, Wi-Fi isolation, UDP port 17000, and whether the Quest app is awake and focused.

### Stop and restart

Hold **left Y and right B together for two seconds** to exit. A single B press is available to subscribers. The app requests normal wear detection on clean exit. If the app is killed or the override persists, reconnect USB and run `./quest.sh restore` from `~/MetaQuest3/QuestNative`. Press **Ctrl+C** in Terminal 1 to stop the receiver.

For later sessions, restart the receiver from step 3 and open **Quest Pose UDP** from the Quest library. After a reboot, opening the app requests the override again without USB. Keep the app in focus. If the headset still sleeps, see [wear detection and sleep](QuestNative/README.md#wear-detection-and-sleep). Open the same dashboard URL.

**Changed Wi-Fi or PC address?** Repeat step 2. If the destination IP changed, rerun `bash build.sh` with the new IP and repeat step 5. You can reuse the downloaded tools and the existing checkout on the same PC.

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

### Controller inputs (native app 1.3)

The same `--ros2` option publishes `sensor_msgs/msg/Joy` on `/quest/left/joy` and `/quest/right/joy`. Use a receiver with QPS3 support. The dashboard shows button presses, touch states, stick position, trigger and grip below each controller pose.

```bash
ros2 topic echo /quest/right/joy --qos-reliability best_effort
ros2 topic hz /quest/left/joy
```

See the [Joy index map](QuestPoseApp/README.md#controller-inputs) before consuming these arrays. The right Meta system button is unavailable.
