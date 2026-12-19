# worktime

A Qt6/QML desktop time-tracking app. Uses a system tray icon when one is
available on the current desktop, falling back to a normal always-visible
window otherwise. Tracks time with a Start/Stop button and configures a
small settings table (server credentials, post interval, screenshot
capture options).

## Tech stack

- Qt 6.5+
- C++17
- CMake 3.16+
- QML for UI, C++ for business logic

## Documentation

The project has Doxygen support: `CMakeLists.txt` exposes a `docs` target
that generates HTML API docs from Doxygen comments in the source.

## Build & run

Two build types must be supported: **Debug** and **Release**. Always pass
`CMAKE_BUILD_TYPE` explicitly (single-config generators like Makefiles/Ninja
don't default to one) — don't leave it unset or assume Debug. Build trees
go under `build/Debug` and `build/Release`.

```bash
# Debug
cmake -S . -B build/Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Debug

# Release
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release
```

### Android (APK)

Cross-compiled with a Qt for Android kit whose version matches the host Qt
(`QT_HOST_PATH`), plus the Android SDK, the NDK that kit was built with and a
JDK. The APK comes out of `build/Android-Release/src/android-build/build/outputs/apk/`
unsigned; sign it with `apksigner` before installing.

```bash
export JAVA_HOME=~/Android/jdk-21 ANDROID_HOME=~/Android/Sdk
cmake -S . -B build/Android-Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=~/Qt/6.11.2/android_arm64_v8a/lib/cmake/Qt6/qt.toolchain.cmake \
  -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib64/cmake \
  -DANDROID_SDK_ROOT=$ANDROID_HOME -DANDROID_NDK_ROOT=$ANDROID_HOME/ndk/27.2.12479018
cmake --build build/Android-Release
```

Android-specific code lives in `*_android.cpp`, `qml/controller/androidintegration.*`
and `resource/android/` (manifest, Java helpers, resources). Note that Qt defines
`Q_OS_LINUX` on Android too: desktop-Linux code must be guarded with
`defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)`.

### FreeBSD

Treated as a second desktop-Unix target alongside Linux: the D-Bus-based code
(Secret Service credential storage, GNOME/KDE idle monitors, the freedesktop
portal autostart, KWin scripting, notifications) is shared verbatim, so those
guards are spelled `(defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) &&
!defined(Q_OS_ANDROID)`. The one place real Linux-kernel API is involved is
the `/dev/input` fallback in `activitymonitor.cpp`, which uses FreeBSD's
`evdev` compatibility layer (`<dev/evdev/input.h>`, in the base system since
11.x) in place of `<linux/input.h>`; device enumeration still goes through
`libudev`, provided on FreeBSD by the `libudev-devd` port/package. Qt, X11,
and `kf6-kidletime` are all packaged for FreeBSD (`pkg install qt6
kf6-kidletime libudev-devd`).

There's no FreeBSD box to build or test on locally — this support is
exercised only in CI (`.github/workflows/ci.yml`'s `freebsd` job) and release
packaging (`.github/workflows/release.yml`'s `freebsd` job), both of which run
inside a FreeBSD VM via `vmactions/freebsd-vm` on an `ubuntu-latest` runner.
Treat the first real signal on any FreeBSD-touching change as that CI job's
result, not a local build.
