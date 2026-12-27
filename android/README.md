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

`fetch-sdl.sh` checks out the SDL3 release the shared engine pins into `android/third_party/SDL`.
That checkout supplies both SDL's Java glue (`org.libsdl.app`) and the native library. The
top-level `CMakeLists.txt` builds the game as `libmain.so`, which SDL's activity loads.

Run the script again after updating, even if SDL is already checked out. For both phones and
Quest (`--xr`), the script patches SDL's Vulkan barriers to synchronize texture writes with
reads by compute shaders. On phones and tablets it also enables the Vulkan pipeline cache
(`vulkan_pipelines.cache` in the user data folder) to speed up later starts.

Gradle uses a custom checkout (`-PSDL_DIR` or `-PSDL_XR_DIR`) as supplied. If its Vulkan sampler
barriers cover only vertex and fragment shaders, apply
`engine/gt3r/cmake/patches/sdl-vulkan-compute-sampling.patch` to that checkout before building.

What the app is made of:

- The game's native code: the same sources as the desktop game.
- The shared engine's activity code (`engine/gt3r/android/app/src/main/java`, compiled from the
  submodule as it is): SDL's activity, read access to the chosen disc image kept across launches,
  the save folder through the Storage Access Framework, the user data folder in the Files app
  (a documents provider), the display's cutout and corners. The shared `GT3Activity` opens the disc picker
  and holds its answer until the game reads it, even if Android restarted the game while Files
  was open. The engine's Java reads its resources through `org.gt3revisited.gt3r.R`,
  so that is the Gradle `namespace`; the app's own identity is its application id,
  `org.gt4revisited.gt4r`, its name "GT4 Revisited" and its icon (`packaging/make_icon.py`). A
  debug build is a second app beside it: `org.gt4revisited.gt4r.debug`, "GT4R Debug" in the
  launcher and the Files app (`app/src/debug/res`), with its own storage.
- The license, the third-party notices and the licenses for the fonts, glslang and SPIRV-Cross, under `assets/licenses/`
  (`copyNotices` in `app/build.gradle`).
- The version comes from the top-level `CMakeLists.txt`: versionName `x.y.z`, versionCode
  `x*10000 + y*100 + z`.

## Using it

1. Copy your Gran Turismo 4 `.iso` or `.chd` image to the device (or an SD card or USB drive).
2. Launch the app, tap **Open disc image** and choose the image in Android's file picker.
   Android remembers the image and grants access through the Storage Access Framework.
3. In the Revisited launcher and settings, tap a row to open it. Swipe a list to scroll and tap
   once to stop it. Slide a value horizontally to adjust it. **Car database** has separate lists
   for cars and details. **Index** gives you two columns of cars on wider screens.
4. Bluetooth and USB controllers work at once. The on-screen D-pad and face buttons appear on
   the game's own menus, with driving controls in a race. They hide when a controller is used.
   On the game's menus a tap moves the focus to an item and a second tap chooses it. Drag to
   scroll lists or move the map.

The Android back button goes back (Triangle); in a race being driven it pauses (Start). The
on-screen controls' settings (steering by drag, tilt or buttons, the pedals, opacity, size, a
left-handed layout, each control's place and size in **Layout**) and phone vibration are in **Settings › Controls**. Phones and tablets start
with dynamic resolution on and 2x anti-aliasing (devices without 2x get 4x).

On Android 13 and later the game tells the system, every frame, how long the game thread's work
took against three quarters of a frame at the rate the frames are shown (`src/gt4r/app/performance_hint.h`),
so the CPU's clocks are raised when frames run late and lowered when they have time to spare.
`gt4r.log` says which: "Performance hint: … ms of the game thread's work a frame", or "not offered
by this system".

**Settings › Display › Thermal control** defaults to **Automatic** (`[video] thermal = auto`).
The 90 and 120 fps targets appear only on displays with matching modes at the current resolution.
**Unlimited** requests the fastest mode. With Automatic, it caps rendering at that mode's refresh
rate even with VSync off. Android can decline or delay a refresh request.

Automatic uses Android's thermal status and forecast when available. As the phone warms up, the
game can lower high targets in steps down to 60 fps. It tries faster rates again as the phone cools.
The 30 and 60 fps targets keep their selected limits. Choose **Off** with **Unlimited** and
**Lowest input delay** to run without a software cap or VSync. Both the performance benchmark in
Settings and `--benchmark` run without thermal control.

During active races and replays, `gt4r.log` records one `Race perf` line about every three seconds.
It reports average and worst frame time, CPU time before present, time spent presenting, and thermal
status even with thermal control off. GPU fence samples can include display pacing. Clock readings
and thermal headroom appear only when available. Benchmarks keep their own measurements.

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

To check disc selection, open the picker, cancel, then open it again and choose an image.
Check that the game opens it and remembers it on the next launch. To check a restart during
selection, leave Files in front and run `adb shell am kill org.gt4revisited.gt4r.debug`.
Check that `adb shell pidof org.gt4revisited.gt4r.debug` shows no process, then choose an image
in Files. The new game's log should show `Disc picker returned an image` once. A file containing
only text with an `.iso` extension should show a disc error and let you choose again.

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
