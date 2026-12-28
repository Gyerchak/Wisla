#!/usr/bin/env bash
set -euo pipefail
qt="$RUNNER_TEMP/Qt/$QT_VERSION"
"$qt/ios/bin/qt-cmake" -G Xcode -S . -B build-mobile \
  -DQT_HOST_PATH="$qt/macos" -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED=NO \
  -DWISLA_MOBILE_VERSION="$VERSION"
cmake --build build-mobile --config Release --target wisla --parallel 3 -- \
  -sdk iphoneos CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO
app=$(find build-mobile -type d -iname 'wisla.app' -print -quit)
test -d "$app"
plutil -replace NSLocalNetworkUsageDescription -string 'Join or host a Wisła multiplayer room with players on your local network.' "$app/Info.plist"
plutil -lint "$app/Info.plist"
binary=$(plutil -extract CFBundleExecutable raw "$app/Info.plist")
xcrun lipo "$app/$binary" -verify_arch arm64
xcrun vtool -show-build "$app/$binary" | grep -E 'platform IOS$'
mkdir -p out Payload
ditto "$app" Payload/Wisla.app
ipa="out/Wisla-$VERSION-ios-unsigned.ipa"
ditto -c -k --keepParent Payload "$ipa"
unzip -tq "$ipa"
