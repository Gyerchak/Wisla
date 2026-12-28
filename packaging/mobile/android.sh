#!/usr/bin/env bash
set -euo pipefail
export ANDROID_SDK_ROOT="$ANDROID_HOME"
export ANDROID_NDK_ROOT="$ANDROID_HOME/ndk/27.2.12479018"
tools="$ANDROID_HOME/build-tools/36.0.0"
qt="$RUNNER_TEMP/Qt/$QT_VERSION"
"$qt/android_arm64_v8a/bin/qt-cmake" -G Ninja -S . -B build-mobile \
  -DCMAKE_BUILD_TYPE=Release -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
  -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" -DANDROID_SDK_ROOT="$ANDROID_HOME" \
  -DQT_HOST_PATH="$qt/gcc_64" -DWISLA_MOBILE_VERSION="$VERSION"
cmake --build build-mobile --target apk --parallel 3
input=$(find build-mobile -name 'wisla.apk' -print -quit)
test -s "$input"
mkdir -p out
apk="out/Wisla-$VERSION-android-arm64.apk"
# Use a per-run test identity. No credentials or private keys leave the runner.
keystore="$RUNNER_TEMP/wisla-test.jks"
export WISLA_TEMP_PASSWORD="$(openssl rand -hex 32)"
keytool -genkeypair -keystore "$keystore" -storepass:env WISLA_TEMP_PASSWORD \
  -keypass:env WISLA_TEMP_PASSWORD -alias wisla -dname "CN=Wisla test build" \
  -keyalg RSA -keysize 3072 -validity 3650
"$tools/zipalign" -P 16 -f 4 "$input" "$RUNNER_TEMP/aligned.apk"
"$tools/apksigner" sign --ks "$keystore" --ks-pass env:WISLA_TEMP_PASSWORD \
  --key-pass env:WISLA_TEMP_PASSWORD --out "$apk" "$RUNNER_TEMP/aligned.apk"
"$tools/apksigner" verify --verbose "$apk"
"$tools/aapt" dump permissions "$apk" | grep 'android.permission.INTERNET'
unzip -Z1 "$apk" > "$RUNNER_TEMP/entries"
grep -E '^lib/arm64-v8a/libwisla.*\.so$' "$RUNNER_TEMP/entries"
grep -F 'lib/arm64-v8a/libssl_3.so' "$RUNNER_TEMP/entries"
grep -F 'lib/arm64-v8a/libcrypto_3.so' "$RUNNER_TEMP/entries"
