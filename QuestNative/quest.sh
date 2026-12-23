#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
case "${1:-start}" in
  start|install|restore) ;;
  *) echo "Usage: $0 [start|install|restore]" >&2; exit 2 ;;
esac
if ! adb get-state >/dev/null; then
  echo "Quest 3 USB 디버깅을 허용하세요. 여러 기기라면 ANDROID_SERIAL을 지정하세요." >&2
  exit 1
fi
model=$(adb shell getprop ro.product.model | tr -d '\r')
if [[ "$model" != 'Quest 3' && "$model" != 'Meta Quest 3' ]]; then
  echo "Quest 3 기기를 확인할 수 없습니다 ($model)." >&2
  exit 1
fi
sensor(){
  local action=prox_close result
  if [[ "$1" == restore ]]; then action=automation_disable; fi
  result=$(adb shell am broadcast -a "com.oculus.vrpowermanager.$action" 2>&1) || {
    echo "$result" >&2
    return 1
  }
  echo "$result"
  [[ "$result" == *"Broadcast completed"* && "$result" != *"Exception"* && "$result" != *"Permission Denial"* ]]
}
if [[ "${1:-}" == restore ]]; then
  sensor restore
  echo '착용 감지 복원 요청을 보냈습니다.'
  exit 0
fi
if [[ "${1:-}" == install ]]; then
  adb install -r QuestPose.apk
fi
if ! adb shell pm path lab.vgi.questpose | grep -q '^package:'; then
  echo '앱 설치가 필요합니다. ./quest.sh install 을 실행하세요.' >&2
  exit 1
fi
sensor disable
trap 'sensor restore || true' EXIT
adb shell input keyevent KEYCODE_WAKEUP
result=$(adb shell am start -W -n lab.vgi.questpose/android.app.NativeActivity 2>&1) || {
  echo "$result" >&2
  exit 1
}
echo "$result"
[[ "$result" == *"Status: ok"* && "$result" != *"Error:"* ]]
trap - EXIT
echo '착용 감지 해제 요청을 보냈습니다. 헤드셋을 벗고 PC 수신 Hz를 확인하세요.'
echo '앱을 닫아도 기기 설정이 유지될 수 있습니다. 복원하려면 ./quest.sh restore 를 실행하세요.'
