# Android build

GT4 Revisited for Android phones and tablets: one APK for arm64-v8a and x86_64, Android 7.0
(API 24) and later, with a Vulkan driver.

Requirements: the Android SDK with NDK 27.0.12077973 (the version `app/build.gradle` pins) and
CMake 3.22.1 or later (install both from the SDK Manager), and **JDK 17 or 21** (the Gradle
wrapper, 8.12, does not run on JDK 24 or later).

```bash
android/fetch-sdl.sh
```
```bash
cd android && ./gradlew assembleDebug
```

The APK is written to `app/build/outputs/apk/debug/`. Install it with
`adb install -r app/build/outputs/apk/debug/app-debug.apk`: it is "GT4R Debug"
(`org.gt4revisited.gt4r.debug`), so it goes on a phone or tablet beside a release copy and never
replaces it or its saves. Its disc image is chosen once, as a new install's is. From a git worktree (no
`local.properties`), set `ANDROID_HOME` (macOS: `~/Library/Android/sdk`) first.

`fetch-sdl.sh` checks out SDL3, at the release the shared engine pins, into
`android/third_party/SDL`. That one checkout supplies both SDL's Java glue (`org.libsdl.app`)
and the native library, so the two always match. It then applies the shared engine's one change to SDL
(`engine/gt3r/android/sdl-pipeline-cache.patch`): the Vulkan device keeps the pipelines it builds in
`vulkan_pipelines.cache` in the user data folder, so later starts skip building them again. The top-level `CMakeLists.txt` builds the game
as `libmain.so`, which SDL's activity loads.

What the app is made of:

- The game's native code: the same sources as the desktop game.
- The shared engine's activity code (`engine/gt3r/android/app/src/main/java`, compiled from the
  submodule as it is): SDL's activity, read access to the chosen disc image kept across launches,
  the save folder through the Storage Access Framework, the user data folder in the Files app
  (a documents provider), the display's cutout and corners. `GT4Activity` is the app's own
  activity on top of it. The engine's Java reads its resources through `org.gt3revisited.gt3r.R`,
  so that is the Gradle `namespace`; the app's own identity is its application id,
  `org.gt4revisited.gt4r`, its name "GT4 Revisited" and its icon (`packaging/make_icon.py`). A
  debug build is a second app beside it: `org.gt4revisited.gt4r.debug`, "GT4R Debug" in the
  launcher and the Files app (`app/src/debug/res`), with its own storage.
- The license, the third-party notices and the fonts' licenses, under `assets/licenses/`
  (`copyNotices` in `app/build.gradle`).
- The version comes from the top-level `CMakeLists.txt`: versionName `x.y.z`, versionCode
  `x*10000 + y*100 + z`.

## Using it

1. Copy your Gran Turismo 4 `.iso` or `.chd` image to the device (or an SD card or USB drive).
2. Launch the app and tap **Choose a disc image**: Android's file picker opens, and the app reads
   the image through the Storage Access Framework, so no storage permission is needed. The image
   is remembered.
3. Bluetooth and USB controllers work at once. Without one, on-screen touch controls appear: a
   D-pad and face buttons over the game's menus, the driving controls in a race. They hide when
   a controller is used. The app's own pages (the home screen, Settings) are tapped, and so are the
   game's: a tap moves the focus to an item, a second tap chooses it; lists and the map follow a drag.

The Android back button goes back (Triangle); in a race being driven it pauses (Start). The
on-screen controls' settings (steering by drag, tilt or buttons, the pedals, opacity, size, a
left-handed layout, each control's place and size in **Layout**) and phone vibration are in **Settings › Controls**. Phones and tablets start
with dynamic resolution on and 2x anti-aliasing (devices without 2x get 4x).

On Android 13 and later the game tells the system, every frame, how long the game thread's work
took against three quarters of a frame at the rate the frames are shown (`src/gt4r/app/performance_hint.h`),
so the CPU's clocks are raised when frames run late and lowered when they have time to spare.
`gt4r.log` says which: "Performance hint: … ms of the game thread's work a frame", or "not offered
by this system".

The user data folder (settings, saves, mods, screenshots, `gt4r.log`) is the app's own storage;
the Files app shows it as "GT4 Revisited".

## Testing on a device or the emulator

A debug APK can be driven like the desktop game's scripted runs: `files/args.txt` in the app's
storage holds one command-line argument a line, and `--env NAME=value` sets a variable the run
reads. For example, with the disc image copied to `/data/local/tmp/gt4.iso`
(`adb push`, then `adb shell chmod 644 /data/local/tmp/gt4.iso`):

```bash
printf '/data/local/tmp/gt4.iso\n--screen\ngame\n' > args.txt
adb push args.txt /data/local/tmp/
adb shell run-as org.gt4revisited.gt4r.debug sh -c 'mkdir -p files && cp /data/local/tmp/args.txt files/'
adb shell am start -n org.gt4revisited.gt4r.debug/org.gt4revisited.gt4r.GT4Activity
```

A fresh install has no `files/` folder: make it first, as above. `adb logcat -s SDL GT4R` shows
the log (the same lines as `gt4r.log`); `adb exec-out screencap -p > shot.png` takes a picture.
Remove `files/args.txt` afterwards.

## Release signing

Release APKs are signed with the project's own key, so every release can update an installed
copy. Create it once with `android/make-release-key.sh` (the certificate names the project, not
a person) and keep the `.jks` and its password in a password manager. Then set `GT4R_KEYSTORE`
(its path) and `GT4R_KEYSTORE_PASSWORD` (and `GT4R_KEY_ALIAS` when it is not `gt4r`) before
`./gradlew assembleRelease`; without them the release APK is unsigned
(`app-release-unsigned.apk`). The release workflow signs it from the repository secrets
`ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD`, and fails without them
([docs/BUILDING.md](../docs/BUILDING.md#making-a-release) has the one-time steps). Debug builds use the
local debug key under their own application id (`org.gt4revisited.gt4r.debug`), so a debug build
installs beside a release copy instead of over it.

## Meta Quest

The Meta Quest app is the same game as an immersive OpenXR app ([docs/VR.md](../docs/VR.md)): the menus on a large virtual
screen, the races in stereo from the car's seat or behind it, the Touch controllers as a pad and a pointer.

```bash
android/fetch-sdl.sh --xr
```
```bash
cd android && ./gradlew assembleDebug -Pquest
```

`-Pquest` builds with SDL's development branch (`third_party/SDL-xr`, at the commit the shared engine pins; `-PSDL_XR_DIR=...`
for another checkout), arm64 only, `-DGT3R_XR=ON`, the Khronos OpenXR loader package
(`org.khronos.openxr:openxr_loader_for_android`) and the headset's manifest (`app/src/quest/AndroidManifest.xml`: the VR
launcher categories, head tracking, the OpenXR broker, optional hand tracking so a Bluetooth controller can start it). The APK
is `app/build/outputs/apk/debug/app-quest-debug.apk`, with the phone app's application id (`assembleRelease -Pquest`:
`app-quest-release.apk`, signed as the phone APK is; a release carries it as `gt4r-quest.apk`). It is tested the way the phone app
is (`files/args.txt`, above); the engine's docs/dev/VR.md "Testing" has the headset's own steps (keeping it awake without
wearing it, its screenshots, its frame rate in logcat).

The phone APK itself also installs on a Quest in developer mode and runs as a flat window, played with a Bluetooth
controller (not tried on a headset).
