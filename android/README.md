# Android port

A native Android build of the rewrite (NativeActivity, OpenGL ES 3.0, AAudio). The game code is the same as on Windows; this folder holds a
thin Win32 shim (`winshim.*`), the activity / EGL / input glue (`android_main.*`), the touch controls (`touchui.*`) and the packaging.

## What you need

- the game files you own: `RESOURCE.RES` and `F22.EXE` (nothing from the original game is in this repository or in the APK)
- an Android 8.0+ phone with OpenGL ES 3.0 (arm64)

## Build

Android SDK + NDK (r27), JDK, CMake and Ninja:

```
cmake -G Ninja -S . -B build-android -DCMAKE_TOOLCHAIN_FILE=<ndk>/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release
ninja -C build-android
py android/build_apk.py build-android f22native.apk
```

`build_apk.py` needs no Gradle: it links the manifest with aapt2, adds the library and the one Java class (`F22Activity`, immersive mode),
aligns and signs (a debug keystore is created next to the APK).

## Install

```
adb install -r f22native.apk
adb shell mkdir -p /sdcard/Android/data/io.github.ewing002.f22native/files
adb push RESOURCE.RES F22.EXE /sdcard/Android/data/io.github.ewing002.f22native/files/
```

## Controls

- Menus: touch = mouse.
- Flight: floating stick on the left half (pitch / roll), throttle ladder on the right edge (0, 60 .. 100, 110 %), FIRE and BRAKE are held,
  the other buttons tap (GEAR, FLAPS, CM, RADAR, VIEW, AP, LEVEL, WPN, AIR, GND, NEAR, GOALS, PAUSE). END and EJECT need a long press.
- A game controller works as on Windows (same default layout), and a hardware keyboard works too.

## Not (yet) in the Android build

MIDI music (there is no built-in synthesizer), the f22input.ini bindings, saved screenshots of the self-tests.
