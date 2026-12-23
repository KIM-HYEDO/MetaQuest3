#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
case "${1:-start}" in
  start|install|status|restore) ;;
  *) echo "Usage: $0 [start|install|status|restore]" >&2; exit 2 ;;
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
read_power(){
  local dump
  dump=$(adb shell dumpsys vrpowermanager) || return 1
  power=$(printf '%s\n' "$dump" | tr -d '\r' | sed '/^Event log:/,$d')
  [[ "$power" == *"Virtual proximity state:"* ]]
}
mounted(){
  grep -qx 'Virtual proximity state: CLOSE' <<< "$power" &&
    grep -qx 'State: HEADSET_MOUNTED' <<< "$power"
}
verify_power(){
  local attempt
  for attempt in {1..10}; do
    if read_power; then
      if [[ "$1" == restore ]]; then
        if grep -qx 'Virtual proximity state: DISABLED' <<< "$power"; then return 0; fi
      elif mounted; then
        return 0
      fi
    fi
    sleep 0.3
  done
  echo "Quest power state could not be verified. Run ./quest.sh status." >&2
  return 1
}
if [[ "${1:-}" == status ]]; then
  read_power || { echo 'Quest power status unavailable.' >&2; exit 1; }
  echo "$power"
  if mounted; then
    echo '착용 상태 고정 확인 (CLOSE / HEADSET_MOUNTED)'
  else
    echo '착용 상태 고정 미확인. 적용하려면 ./quest.sh start 를 실행하세요.'
  fi
  exit 0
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
  verify_power restore
  echo '착용 상태 고정 해제를 확인했습니다.'
  exit 0
fi
if [[ "${1:-}" == install ]]; then
  adb install -r QuestPose.apk
fi
if ! adb shell pm path lab.vgi.questpose | grep -q '^package:'; then
  echo '앱 설치가 필요합니다. ./quest.sh install 을 실행하세요.' >&2
  exit 1
fi
# Preserve an already active override if launching the app fails.
if ! read_power || ! mounted; then
  trap 'sensor restore || true' EXIT
  sensor disable
fi
adb shell input keyevent KEYCODE_WAKEUP
result=$(adb shell am start -W -n lab.vgi.questpose/android.app.NativeActivity 2>&1) || {
  echo "$result" >&2
  exit 1
}
echo "$result"
[[ "$result" == *"Status: ok"* && "$result" != *"Error:"* ]]
verify_power start
trap - EXIT
echo '착용 상태 고정 확인 (CLOSE / HEADSET_MOUNTED). 앱 1.2부터는 Quest에서 실행할 때도 자동 요청합니다.'
echo 'B로 정상 종료하면 착용 감지 복원을 요청합니다. 필요하면 ./quest.sh restore 를 실행하세요.'
