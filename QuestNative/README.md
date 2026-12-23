# Quest Pose UDP

Meta Quest 3용 ARM64 NativeActivity 앱입니다. 이 빌드의 목적지는 192.168.0.106의 UDP 17000입니다. 같은 LAN에서 사용하세요.

## 설치와 실행

1. Quest 개발자 모드를 켜고 USB 데이터 케이블을 연결한 후 헤드셋에서 USB 디버깅을 허용합니다.
2. 아래 명령으로 기기 상태가 device인지 확인합니다. install은 APK 설치, 착용 감지 해제 요청, 앱 실행을 한 번에 진행합니다.

```bash
cd ~/MetaQuest3/QuestNative
adb devices
./quest.sh install
```

3. 기존 수신기가 실행 중이면 그대로 둡니다. 실행 중인 WebXR 송신은 EXIT로 종료합니다. 수신기가 꺼져 있을 때만 아래 명령을 실행합니다.

```bash
cd ~/MetaQuest3/QuestPoseApp
python3 pc_receiver.py --udp-only --quiet
```

4. 이미 설치한 앱을 다시 실행할 때는 아래 명령으로 착용 감지 해제를 함께 요청합니다. Quest 라이브러리 아이콘으로 실행하면 이 요청을 보내지 않습니다.

```bash
./quest.sh start
```

5. 앱이 포커스를 얻으면 바로 송신합니다. USB 케이블은 설치 후 분리해도 됩니다. 오른손 B로 종료합니다. PC에서 http://127.0.0.1:8765/ 를 열면 수신기가 직접 UDP 입력을 직접 UDP로 표시합니다. 터미널 JSON이 필요하면 --quiet만 빼세요.

## 동작 및 진단

- HUD의 UDP TX는 로컬 소켓에 전송한 결과입니다. 수신 확인은 PC 화면에서 합니다. TX는 최근 약 0.5초간 성공한 sendto 횟수를 경과 시간으로 나눈 값입니다. L/R/H는 이 중 왼손, 오른손, 헤드셋 자세가 유효한 전송 빈도입니다. PC는 수신 시각으로 따로 계산하며 부위별 수신률도 약 0.5초 기준입니다. 지원 목록 중 120 Hz 이하 최고 주사율을 요청합니다.
- 패킷은 QPS2 124바이트 형식입니다. XR_REFERENCE_SPACE_TYPE_LOCAL에서 표시 예정 시각의 양손 grip pose와 헤드셋 VIEW pose를 읽고, +Z 전방 좌표계에 맞춰 위치 (x,y,-z), 쿼터니언 (-x,-y,z,w)로 보냅니다. t는 앱 초기화 후 샘플을 보낼 때까지 경과한 초입니다. 위치와 회전 추적이 모두 유효할 때만 부위별 비트를 켭니다.
- 화면이 가려져 포커스를 잃거나 기기가 절전 상태가 되면 전송이 멈출 수 있습니다. APK의 화면 유지 설정과 별개로 PC 스크립트가 ADB를 통해 기기 전체에 착용 감지 해제를 요청합니다. OS 버전에 따라 적용되지 않을 수 있습니다. Broadcast completed는 명령 전달 결과입니다. 재부팅하면 다시 start를 실행하세요. B로 앱을 종료한 뒤에는 ADB 연결 상태에서 `./quest.sh restore`로 착용 감지를 복원하세요. 복원되지 않으면 기기를 재시작하세요.
- 시작 오류 로그는 `adb logcat -s QuestPose OpenXR-Loader AndroidRuntime`으로 확인합니다.

## 재빌드

Linux x86_64에서 Python 3, unzip, OpenSSL, JDK 17 이상이 필요합니다. setup.py는 Android NDK r27d, API 35 플랫폼과 빌드 도구, OpenXR 로더 1.1.65를 .tools에 준비합니다. 로컬 서명 파일 local.jks와 local.pass는 같은 앱을 업데이트할 때 필요하며 배포하지 마세요. APK만 기기에 복사합니다.

```bash
cd ~/MetaQuest3/QuestNative
python3 setup.py
bash build.sh 192.168.0.106
./quest.sh install
```
