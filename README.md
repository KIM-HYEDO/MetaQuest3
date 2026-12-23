# MetaQuest3

Quest 3의 헤드셋과 양손 컨트롤러 자세를 OpenXR에서 읽고 UDP로 PC에 보냅니다. PC에서 위치(m), 회전(쿼터니언 XYZW), 이동 궤적과 실제 수신 빈도를 확인할 수 있습니다.

- [QuestNative](QuestNative/README.md) — C++ OpenXR 앱, 빌드 및 설치 방법
- [QuestPoseApp](QuestPoseApp/README.md) — Python 수신기, 대시보드, QPS2 패킷 명세 및 선택 사항인 WebXR·Unity 송신기

## PC 수신기 실행

저장소 최상위 폴더에서 Python 3으로 실행합니다. Native 앱만 사용하면 추가 Python 패키지가 필요 없습니다.

```bash
python3 QuestPoseApp/pc_receiver.py --udp-only --quiet
```

PC에서 [모션 모니터](http://127.0.0.1:8765/)를 엽니다. 터미널에 JSON을 출력하려면 `--quiet`를 빼세요.

**World**는 Quest의 로컬 추적 좌표계를 사용합니다. **Head**는 매 프레임 헤드셋 위치와 방향을 기준으로 양손의 자세와 궤적을 표시합니다. 이 선택은 대시보드에만 적용됩니다.

## Quest 앱 빌드 및 설치

Quest와 PC가 서로 통신할 수 있는 신뢰하는 네트워크에서 사용하세요. PC가 UDP 17000을 수신할 수 있어야 합니다. 아래 예시 IP를 수신 PC의 LAN IPv4 주소로 바꾸세요. 목적지 주소가 바뀌면 다시 빌드해 설치합니다.

```bash
cd QuestNative
python3 setup.py
bash build.sh 192.168.0.106
./quest.sh install
```

설치에는 개발자 모드와 ADB 연결이 필요합니다. 설치 스크립트는 기기 전체의 착용 감지 해제도 요청합니다. 사용 후 `./quest.sh restore`로 복원하세요. 서명 키와 비밀번호는 별도 보관하세요. 같은 앱을 업데이트할 때 필요합니다.
