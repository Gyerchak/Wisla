# Wisła mobile build notes

The reusable workflow in `.github/workflows/mobile.yml` takes a three-component version such as `0.5.0`. It builds the same Qt Widgets executable for physical ARM64 devices. The app obtains the two core map packs at first use.

- Android 9+ uses Qt 6.10.3, NDK 27.2.12479018, SDK 36 and Java 17. The workflow aligns, signs and verifies a test APK and checks its ARM64 game and TLS libraries. Each build has an ephemeral signing key. An older APK may need to be uninstalled before installing a newer one. Uninstalling can erase local maps and saves.
- iOS 17+ uses the Xcode device SDK. The IPA is unsigned and must be signed and provisioned before installation. It is not a simulator or App Store build. The workflow checks the bundle plist and ARM64 iOS executable.

The packaging checks do not substitute for testing on phones. Qt Widgets works best here in landscape on a larger screen.

## Build references

- [Qt Android requirements](https://doc.qt.io/qt-6.10/android-getting-started.html)
- [Qt Android TLS deployment](https://doc.qt.io/qt-6.10/android-openssl-support.html) and [the pinned KDAB Android OpenSSL build](https://github.com/KDAB/android_openssl/tree/b71f1470962019bd89534a2919f5925f93bc5779)
- [Qt for iOS](https://doc.qt.io/qt-6.10/ios.html)
- [Qt Android ARM64 repository](https://download.qt.io/online/qtsdkrepository/all_os/android/qt6_6103/qt6_6103_arm64_v8a/) and [Qt iOS repository](https://download.qt.io/online/qtsdkrepository/mac_x64/ios/qt6_6103/qt6_6103/)

Build Android with the pinned Qt 6.10.3 toolchain. The Android permission helper requires Qt 6.9 or newer. Prefer prepared regional maps on mobile. Check free space before attempting a country-scale conversion.
