#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
tools=${QUEST_TOOLS:-"$PWD/.tools"}
bt="$tools/android-15"
ndk="$tools/android-ndk-r27d"
bin="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
glue="$ndk/sources/android/native_app_glue"
xr="$tools/xr"
ip=${1:-}
if [[ -n "$ip" ]]; then
  python3 -c 'import ipaddress,sys;ipaddress.IPv4Address(sys.argv[1])' "$ip"
fi
mkdir -p build/lib/arm64-v8a
"$bin/aarch64-linux-android29-clang" -O2 -fPIC -c "$glue/android_native_app_glue.c" -o build/glue.o
"$bin/aarch64-linux-android29-clang++" -std=c++17 -Wall -O2 -fPIC -shared -static-libstdc++ \
  -I"$glue" -I"$xr/prefab/modules/headers/include" -DDEST_IP="\"$ip\"" \
  main.cpp build/glue.o -L"$xr/jni/arm64-v8a" -lopenxr_loader -landroid -llog -lEGL -lGLESv3 \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s -o build/lib/arm64-v8a/libquestpose.so
cp "$xr/jni/arm64-v8a/libopenxr_loader.so" build/lib/arm64-v8a/
cp "$xr/META-INF/LICENSE" build/OpenXR-LICENSE
"$bt/aapt2" link --manifest AndroidManifest.xml -I "$tools/android-35/android.jar" -o build/base.apk
python3 - <<'PY'
from zipfile import ZipFile, ZIP_DEFLATED
from pathlib import Path
with ZipFile('build/base.apk','a',compression=ZIP_DEFLATED) as z:
    for name in ['libquestpose.so','libopenxr_loader.so']:
        p=Path('build/lib/arm64-v8a')/name
        z.write(p,str(p.relative_to('build')))
    z.write('build/OpenXR-LICENSE','assets/OpenXR-LICENSE')
PY
"$bt/zipalign" -f 4 build/base.apk build/aligned.apk
umask 077
if [ ! -f local.jks ]; then
  openssl rand -hex 24 > local.pass
  keytool -genkeypair -keystore local.jks -storepass:file local.pass -keypass:file local.pass \
    -alias questpose -keyalg RSA -keysize 3072 -validity 10000 -dname 'CN=Quest Pose Local'
fi
"$bt/apksigner" sign --ks local.jks --ks-pass file:local.pass --ks-key-alias questpose \
  --out QuestPose.apk build/aligned.apk
chmod 644 QuestPose.apk
echo "QuestPose.apk -> ${ip:-AUTO DISCOVERY} UDP 17000"
