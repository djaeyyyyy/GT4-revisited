<img src="packaging/icon.png" align="right" width="96" alt="">

# GT4 Revisited

[**Download**](https://github.com/matt-pulsipher/GT4-revisited/releases/latest) ·
[Supported discs](#discs) · [Player guide](docs/PLAYING.md) · [Publish your mod](docs/MODDING.md#publish-your-mod) · [How it works](#how-it-works) ·
[Build from source](#building) · [Discord](https://discord.gg/BaxPA5DRA7) ·
[Discussions](https://github.com/matt-pulsipher/GT4-revisited/discussions)

**Mods on GameBanana** · [GT4 Revisited](https://gamebanana.com/games/26837) ·
[GT3 Revisited](https://gamebanana.com/games/26834) · [TT Revisited](https://gamebanana.com/games/26838)

**Made a mod?** [Package it for GT4 Revisited](docs/MODDING.md#publish-your-mod) and
[upload it to GameBanana](https://gamebanana.com/mods/add?gameid=26837) so players can find it in **Browse Mods**.

GT4 Revisited is an open-source, native reimplementation of *Gran Turismo 4* for Windows,
macOS, Linux, Android and iOS, with optional VR support for Quest and PC VR.

**You'll need an ISO or CHD of your own [supported disc](#discs).** GT4 Revisited reads the game assets
directly from that file. No original game code or assets are included.

## Getting started

1. [Download the package for your device](https://github.com/matt-pulsipher/GT4-revisited/releases/latest) and launch GT4 Revisited.
2. Choose **Open disc image** and select your ISO or CHD, or drop it on the desktop app.
   Keep the file accessible so the app can reopen it on startup.
3. To open the **GT4R menu**, press **Select** (**Tab** on a keyboard) at the title screen
   or click or tap the menu button there or on the GT Mode map.

**Have a PS2 save?** Choose **Saved games → Import from a PS2 memory card image**
in the GT4R menu. You can keep multiple careers and export a save back to a card image.

<details>
<summary>Which package do I need?</summary>

| Platform | Package | First launch |
| --- | --- | --- |
| Windows x64 | `gt4r-windows-x64.zip` | Extract and run `gt4r.exe`. |
| macOS 12+ on Apple Silicon | `gt4r-macos-arm64.zip` | Move `gt4r.app` to Applications. If blocked, choose **Privacy & Security → Open Anyway** in System Settings. |
| Linux x86-64 | `gt4r-linux-x86_64.AppImage` or `gt4r-linux-x86_64.tar.gz` | Make the AppImage executable or extract the archive and run `bin/gt4r`. Requires Vulkan or OpenGL ES 3.0. |
| Android 7+ with Vulkan | `gt4r-android.apk` | Open the APK in Files to install it. |
| iPhone and iPad, iOS 16+ | [Build with Xcode](docs/BUILDING.md#ios) | Sign with your Apple ID on a Mac. |
| Meta Quest | `gt4r-quest.apk` | Sideload in developer mode. |
| Windows PC VR | `gt4r-windows-x64-vr.zip` | Start your OpenXR runtime and run `gt4r.exe`. |
| ARM64 Linux and Steam Frame | `gt4r-linux-arm64-vr.AppImage` | Make the AppImage executable and run it. |

[VR setup and limitations](docs/VR.md) · [Nightly builds](https://github.com/matt-pulsipher/GT4-revisited/releases/tag/nightly)

</details>

## What Revisited adds

- **[Built-in GameBanana browser](docs/PLAYING.md#gamebanana-mods)** — Find, install and update mods
  in GT4 or [install them locally](docs/PLAYING.md#mods). Add [cars](docs/CAR_TEXTURES.md), wheels, liveries, courses, events,
  texture packs, shaders and [your own music](docs/PLAYING.md#your-music).
- **[RetroAchievements](docs/PLAYING.md#retroachievements)** — Earn Casual Mode achievements on US and European GT4 discs and Spec II 1.10.
- **Display** — Widescreen, high refresh rates, a graphics benchmark and optional enhanced
  lighting and ray tracing on supported hardware.
- **[Controls](docs/PLAYING.md#controls)** — Remappable gamepad, keyboard and touch controls,
  force-feedback wheels, clutch pedals and H-pattern shifters.
- **Custom races** — Browse the car database, build a grid or create a championship.
  Quick race lets you try any car or event without affecting your save.
- **[Online battle](docs/PLAYING.md#racing-others-online-battle)** — Up to six players can race
  over LAN or by session code using retail GT4 discs. The host can arrange drivers and
  CPU cars by hand, shuffle the grid or use the last race's results in either order.
  Set entry rules and tune garage cars in the lobby. Players can download mod cars, custom wheels
  and the host's selected mod course there.
- **[GT Mode campaigns](docs/design/campaigns.md)** — Build a career from disc events or
  your own races. Choose opponent liveries, dealer stock, rewards and unlocks. Each
  campaign keeps its own saves.
- **Saves** — Suspend and resume single-player GT4 races or edit an original save with the
  [save editor](docs/SAVE_EDITOR.md). Finish suspended races before updating.
- **[Replays](docs/PLAYING.md#watching-a-replay)** — Scrub through a lap, set up
  [custom cameras](docs/PLAYING.md#your-own-cameras), take free-camera photos or export video up to 4K.

[Settings](docs/PLAYING.md#settings) · [Known issues](docs/PLAYING.md#known-problems)

## Discs

| Game | Region | Disc ID | Tested versions |
| --- | --- | --- | --- |
| Gran Turismo 4 | US | `SCUS-97328` | 1.01 and 2.00 |
| Gran Turismo 4 | Europe | `SCES-51719` | 1.00 |
| Gran Turismo 4 | Japan | `SCPS-17001` | 1.05 |
| Gran Turismo 4 | Korea | `SCKA-30001` | 1.00 |
| Gran Turismo 4 | China, Simplified Chinese | `SCCS-60002` | 1.00 |
| Gran Turismo 4 | Asia, Traditional Chinese | `SCAJ-30007` | 1.01 |
| Gran Turismo 4 Prologue | Japan | `SCPS-15055` | 1.01 |
| Gran Turismo 4 Prologue | Asia, Traditional Chinese | `SCAJ-20066` | 1.00 |
| Gran Turismo 4 Online Public Test | US | `SCUS-97436` | 1.00 |

To play **[Gran Turismo 4 Spec II 1.10](docs/PLAYING.md#gran-turismo-4-spec-ii)**, apply the
Spec II patch to your own US Online Public Test image. Spec II was created by
TheAdmiester and the Spec II Mod contributors. Report issues with this adaptation to
[GT4 Revisited](https://github.com/matt-pulsipher/GT4-revisited/issues).

## How it works

GT4 Revisited shares a [C++ engine](docs/ARCHITECTURE.md) with
[GT3 Revisited](https://github.com/matt-pulsipher/GT3-revisited). It recreates GT4's physics,
AI and race rules, and reads the cars, tracks, menu scripts and media from your disc image.
The simulation runs at 60 Hz regardless of display refresh rate, including on PAL discs.

We [test the physics](docs/specs/physics.md) against individual routines in the PS2 program
and compare license demonstration times with the recordings on the disc.

## Building

You'll need CMake 3.21+ and a C++20 compiler. On Linux, install the libcurl
development package. CMake fetches rcheevos and SDL 3.4 if needed.
On macOS or Linux, run these commands from the repository root.

```sh
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
```

[Platform build instructions](docs/BUILDING.md) · [Android](android/README.md) · [Running tests](docs/BUILDING.md#tests)

## Contributing

[Report a bug](https://github.com/matt-pulsipher/GT4-revisited/issues/new?template=bug_report.yml)
with your build version, device, disc ID and steps to reproduce it. For gameplay differences,
include the event, car and course.

Keep original game code, disc files and extracted assets out of issues and pull requests.

## License

[MIT License](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.md)
