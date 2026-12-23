# Quest 컨트롤러 UDP 전송

현재 PC에는 aiortc 1.18.0을 프로젝트 내부 .rtc에 설치했습니다. 새 PC에서는 프로젝트 폴더에서 `python3 -m pip install --target .rtc aiortc==1.18.0`을 실행하세요. Unity 단독 모드는 Python 표준 라이브러리만 필요합니다.

기존 수신기를 Ctrl+C로 종료한 뒤 실행합니다.

```bash
cd ~/MetaQuest3/QuestPoseApp
python3 pc_receiver.py --quiet
```

- Quest 브라우저에서 http://192.168.0.106:8000/ 을 새로고침합니다. WebRTC / UDP 표시를 확인하고 Start VR tracking을 누르세요. 기존 WebXR 보안 출처 설정이 필요합니다.
- PC에서 http://127.0.0.1:8765/ 를 새로고침합니다. 실제 수신 Hz와 세션 내 프레임 번호, 번호 누락 합계를 표시합니다. 대시보드는 최대 약 60회/초로 갱신합니다. 원본 JSON 출력을 보려면 --quiet를 빼세요.
- 브라우저는 HTTP 8000으로 페이지와 연결 정보, 세션 상태만 교환합니다. 자세는 LAN에서 WebRTC 데이터 채널(UDP, DTLS, SCTP)로 보냅니다. 순서를 강제하지 않고 데이터 재전송 횟수는 0입니다. 별도 STUN/TURN 없이 양쪽에 LAN UDP 통신이 가능해야 합니다. 포트는 동적으로 협상합니다. WebSocket으로 자동 전환하지 않습니다.
- Unity 전용 앱은 로봇 PC 192.168.0.106의 UDP 17000으로 직접 전송합니다. Unity만 쓰면 `python3 pc_receiver.py --udp-only --quiet`로 실행합니다. 다른 PC 주소는 빌드 전에 Inspector에서 변경합니다. 한 번에 한 송신기만 사용하세요.
- 두 방식 모두 추적 입력만 수집합니다. 대시보드의 누락 수는 같은 연결에서 seq가 건너뛴 개수이며 송신 생략과 순서 역전을 포함합니다. 실제 네트워크 유실률이나 지연시간은 별도 측정이 필요합니다.

## QPS2 패킷 (Native 1.1 및 WebXR)

QPS2는 124바이트이고 Python 형식은 `<4sIQQdd21f`입니다. 기존 양손 뒤의 바이트 96부터 헤드셋 XYZ(m)와 회전 XYZW가 float32로 추가됩니다. flags의 4 비트가 1이면 유효합니다. JSON에서는 head 배열이며 추적할 수 없으면 null입니다. PC 수신률은 약 0.5초간 PC 수신 성공 횟수를 실제 경과 시간으로 나눕니다. 부위별로 유효한 자세만 셉니다. 기존 QPS1도 입력할 수 있습니다.

## QPS1 패킷

프레임당 96바이트, little endian. Python struct 형식은 `<4sIQQdd14f`입니다. Unity는 데이터그램 하나, WebRTC는 바이너리 메시지 하나입니다.

| 바이트 위치 | 자료형 | 내용 |
|---|---|---|
| 0 | 4 bytes | QPS1 |
| 4 | uint32 | 왼손 유효 1, 오른손 유효 2, 양손 3 |
| 8 | uint64 | 세션 ID |
| 16 | uint64 | 프레임 번호 |
| 24 | float64 | 송신기 프레임 시간(초), PC 시계와 독립 |
| 32 | float64 | WebXR 상태 이벤트 정렬용 시간(ms), Unity는 0 |
| 40 | float32 × 7 | 왼손 x,y,z(m), qx,qy,qz,qw |
| 68 | float32 × 7 | 오른손 동일 |

유효 비트가 없는 손은 사용하지 않습니다. 터미널에서는 해당 손을 null로 출력합니다. 로봇 PC의 Python 코드에서 PoseInput.push가 디코딩과 순서 검사를 수행합니다. 유효한 프레임은 history에 저장합니다. 같은 세션에서 이미 받은 번호 이하의 데이터는 무시합니다. LAN 내 신뢰할 수 있는 장치에서 사용하세요.

## 3D 보기

마우스로 드래그해 시점을 회전하고 휠로 확대합니다. 양손 중심은 누른 순간의 유효한 위치 평균을 화면 중앙에 고정합니다. 더블클릭 또는 시점 초기화로 돌아갑니다.
O는 추적 원점이고 격자는 Y=0 기준면입니다. 각 손의 쿼터니언으로 회전한 빨강 X, 초록 Y, 파랑 Z 축의 길이는 22cm입니다. 점선은 기준면으로 내린 수선입니다. Unity만 표시 시 Z를 반전하여 전방을 맞춥니다. 실제 로봇 도구 끝의 자세를 얻으려면 별도로 컨트롤러와 도구 사이의 변환을 보정해야 합니다.

## Requirements

- Unity 6.0 with Android Build Support, Android SDK/NDK, and OpenJDK modules.
- Quest 3 with Developer Mode enabled for APK installation.
- Quest and PC on the same Wi-Fi/LAN.

## Configure in Unity

1. Open this folder in Unity Hub. Let Package Manager resolve the packages.
2. In **Project Settings → XR Plug-in Management → Android**, enable **OpenXR**.
3. In **Project Settings → XR Plug-in Management → OpenXR**, enable the **Meta Quest** feature group.
4. Switch the build target to Android. Set a unique package identifier and make sure Internet access is enabled.
5. Create a scene with a Camera and an empty GameObject. Attach `Assets/Scripts/QuestPoseStreamer.cs` to the empty GameObject and save the scene.
6. Add that scene to Build Profiles, build an APK, and install it on Quest.
7. If the PC address is not `192.168.0.106`, select the streamer GameObject and change **Pc Address** in the Inspector before building.

## Run

On Ubuntu, from this folder:

```bash
python3 pc_receiver.py
```

Launch the APK on Quest. The terminal prints decoded poses unless --quiet is set. Position values are in meters in the XR tracking space; quaternion order is x, y, z, w. The app requests 120 FPS, but actual sample rate depends on the Quest runtime and app performance. `Screen.sleepTimeout` discourages normal inactivity sleep; Quest can still pause tracking when the headset is removed.

This source has not been built here because Unity/Android Build Support are not installed in the workspace environment.

## Quest 메뉴와 절전

WebXR 세션이 가려지거나 포커스를 잃으면 미전송 데이터를 비우고 일시정지합니다. 다시 착용하고 메뉴를 닫으면 살아 있는 세션에서 새 프레임부터 전송합니다. 세션이 종료되면 Quest에서 Start VR tracking을 다시 누르세요. OS가 이벤트 전송 전에 브라우저를 정지하면 PC에서는 마지막 수신 후 경과 시간만 알 수 있습니다. 누락된 자세는 보간하지 않습니다.
