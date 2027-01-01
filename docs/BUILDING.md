# Building GT4 Revisited

The general steps are in the [README](../README.md#building): CMake 3.21+, a C++20 compiler, SDL 3.4+
(found on the system, else fetched and built from source), the `engine/gt3r` submodule checked out.
On Linux, install the libcurl development package. CMake fetches rcheevos.
This page has the platform details. See [desktop build measurements](BUILD_PERFORMANCE.md) for ccache, worktree reuse and build timings.

| Platform | Compiler | State |
|---|---|---|
| macOS arm64 | Apple Clang | the development platform: builds, all tests pass on both discs |
| Linux x86_64 (Ubuntu 24.04) | GCC 13 | builds; all tests pass on both discs, with the macOS results ([what differs](#linux-and-macos-side-by-side)) |
| Linux arm64 (Ubuntu 24.04) | GCC 13 | builds; all tests pass on both discs |
| Linux x86_64 (Ubuntu 22.04) | GCC 11, GCC 12 | builds (the release package's distribution, for its older glibc) |
| Linux arm64 (Ubuntu 24.04) | Clang 18 | builds; all tests pass on both discs (x86_64 with Clang ❓ not built) |
| Windows x64 | MSVC 2022 | builds, no-disc tests pass; package starts; see [Windows](#windows) |
| Android arm64-v8a + x86_64 | NDK 27 Clang (Gradle) | the APK builds, debug and signed release; see [android/README.md](../android/README.md) |
| iOS arm64 (iPhone, iPad; and the Simulator) | Apple Clang (Xcode generator) | the app builds unsigned for devices and the Simulator (a signed build ❓ not made here); runs in the Simulator (2D only); see [iOS](#ios) |
| Meta Quest (Android arm64-v8a, `-Pquest`) | NDK 27 Clang (Gradle), SDL's development branch | the APK builds, debug and signed release; not run on a headset; see [docs/VR.md](VR.md) |

## Engine checkout

Clone the project with its engine. The submodule points to the GT3 Revisited commit this build uses.

```sh
git clone --recurse-submodules https://github.com/matt-pulsipher/GT4-revisited.git
```

In an existing checkout, run `git submodule sync --recursive` followed by
`git submodule update --init --recursive` after switching branches. Use the pinned
engine for [online play](specs/net.md#the-cars-state), including course downloads and wheel offers.

## Cached desktop builds

For a fresh worktree, the optional `dev` preset builds the Release app, `gt4tool`
and `gt4r_tests`. Install Ninja and a recent ccache (tested with 4.14.4) on
your PATH, and initialize the engine submodule.
If you reached the checkout through a symbolic link such as `/tmp` on macOS,
run `cd -P .` first. This keeps CMake and ccache on the same physical path.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Configure once per worktree. For subsequent edits, build only the target you
need, for example `cmake --build build --target gt4r_tests`. If `build/`
already uses a different generator or build type, keep using its existing
configuration. Give each worktree its own build directory.

The preset sets ccache's base directory to this checkout in the compiler
commands, so later builds can reuse matching objects across worktrees even
in a new shell. Keep the same compiler, flags and ccache directory. The first
build fills the cache. Fetching dependencies and linking still take time.
See the [build measurements](BUILD_PERFORMANCE.md) for details.

## Build information

The log starts with what the app was built from, and `gt4r --version` prints the same: the source repository, commit,
branch and tag of this checkout, then the engine's repository and commit (and the commit the submodule records, when
another one is checked out), the build, the compiler and the time. What each line means:
[the engine's page](../engine/gt3r/docs/dev/PLATFORMS.md#build-information).

```text
GT4 Revisited 0.2.2
Copyright (c) 2026 Matthew Pulsipher and the GT4 Revisited contributors

Source:          github.com/matt-pulsipher/GT4-revisited
Revision:        ea223642964ffaf8df40ea18befab9ba37153730
Branch:          master
Tag:             v0.2.2
Engine:          github.com/matt-pulsipher/GT3-revisited
Engine revision: 8a882f3700000000000000000000000000000000-dirty
Engine changes:  sha256 9bcbbfb20778b13c
Build:           Release, Linux x86_64
Compiler:        Clang 21.1.0
Built:           2026-12-19 23:42:00 UTC
Started:         2026-12-20 10:15:02 on Linux
```

A fork's log also shows its own copyright lines and, as *Upstream*, this repository. The build needs the project's copyright
line in `LICENSE`, here and in the engine; a change to it, or to `GT4R_UPSTREAM`, means a new `GT4R_NOTICE_SHA256`
(`CMakeLists.txt`).

Without git (a source archive) the fields are Unknown unless the packager gives them, as CMake variables or in the
environment: `GT4R_SOURCE_REPOSITORY`, `GT4R_SOURCE_REVISION`, `GT4R_SOURCE_BRANCH` and `GT4R_SOURCE_TAG` for this tree,
`GT3R_SOURCE_REPOSITORY` and `GT3R_SOURCE_REVISION` for the engine.

### Reading slow-frame warnings

When a frame spends over 250 ms before presentation, `gt4r.log` breaks that time down by phase.
The race timings give more detail within those phases. Race steps include sound
updates, and feedback measures sending commands to the controller. Scene setup and drawing measure
time on the game thread, including any waits for the graphics driver.

The disc read count and time cover calls from that thread to the ISO or CHD reader. They include
waiting for another reader and decoding CHD hunks. Background reads and unpacking volume files are excluded.
Presentation and long gaps between frames have their own warnings.

### Verifying attribution

The build preserves original authorship when a distribution changes its name or repository. It regenerates missing
build metadata from each project's copyright notice and upstream address. If a notice fails verification, restore the
original line in that project's `LICENSE` and keep additional credits on separate lines. Rebuild to refresh the record.

Include `base/build_info.h` to verify the application and engine independently.

```cpp
const auto& b = gt3r::build_info();
bool app_ok = b.attribution.project == "GT4R" && b.attribution.verifies(b.source);
bool engine_ok = b.has_engine && b.engine_attribution.project == "GT3R"
                 && b.engine_attribution.verifies(b.engine);
```

The [engine API](../engine/gt3r/docs/dev/PLATFORMS.md#verifying-attribution) describes the fields and checks.

## Sharing a machine

After configuring a checkout, use the engine's Python 3 helper on macOS or
Linux to coordinate concurrent builds and tests across worktrees.

```sh
python3 engine/gt3r/tools/with_jobs.py cmake --build build --target gt4r_tests -j @jobs
GT4R_DISC="<gt4 iso>;<prologue iso>" python3 engine/gt3r/tools/with_jobs.py build/gt4r_tests -j @jobs
```

The helper replaces `@jobs` with the available worker count and waits when
all slots are in use. A serial command without the placeholder takes one
slot. Only wrapped commands participate. Use the same `REVISITED_JOBS` in
all shells to override the CPU and RAM estimate, or put `--max-jobs 4`
before a command to limit just that run. Each checkout keeps its own build
directory. See the [worker pool details](../engine/gt3r/docs/dev/TESTING.md#sharing-a-machine).

## Tests

`gt4r_tests` runs the unit tests; with `GT4R_DISC` (disc images separated by `;`) also the ones that read a disc:

```bash
build/gt4r_tests -j auto                                          # no disc: every test that needs one skips
GT4R_DISC="<gt4 iso>;<prologue iso>;<japan iso>" build/gt4r_tests -j auto   # with the discs, in parallel
GT4R_DISC="..." build/gt4r_tests ai_pits race_entry               # tests whose name holds "ai_pits" or "race_entry"
build/gt4r_tests --list ai_                                       # the names those would run
```

A name is a substring of the tests' names, and a run takes several. `-j N` (`-j auto`: one per processor) runs the
tests in N processes at a time, each on a batch of them, and prints a batch's lines as it ends (so not in the usual
order); the last line sums up the whole run (`N run, M skipped, K failed checks`). The whole suite with the three discs
takes about 18 minutes in one process on the development Mac and about 3½ with `-j auto`. `--shard K/N` runs only
every N-th of the chosen tests from the K-th, to split a run between machines. Each process works in a folder of its
own under the system's temporary folder, so runs can go at once. `ctest --test-dir build` runs `gt4r_tests -j auto`.

Spec II and the US online public test share a serial. Check each image with `build/gt4tool info <iso>` and
include both in `GT4R_DISC` to cover the differences between them. To check the first-use notice on desktop
and in the touch layout, run the app test with three disc images. It uses temporary settings.

```bash
python3 tests/spec_ii_notice.py "<Spec II 1.10 iso>" "<US online public test iso>" "<US retail iso>"
```

To compare starting grid moves and cancellation using directional controls, clicks and drags in the
desktop and touch layouts, run the local lobby test with a US retail disc and a built `gt4r`.

```bash
python3 engine/gt3r/tools/with_jobs.py python3 tests/online_grid.py "<US retail iso>"
```

To check that Lua HUD mods get the player's own car and no other, run the car data test with a retail disc.
It selects another car and the player's again in B-Spec, then races two local copies with **Player only** and
**Full** race display mods.

```bash
python3 engine/gt3r/tools/with_jobs.py python3 tests/lua_car_data.py "<retail iso>"
```

To check the course they get, run the course data test. It reads the table on a circuit, its reverse, a course without
pits and an open road, then sends the player's car through the pit lane in B-Spec. `--mod` and `--course` add a mod's course.

```bash
python3 engine/gt3r/tools/with_jobs.py python3 tests/lua_course_data.py "<retail iso>"
```

To check the B-spec opening cameras, the Display toggle and car selection in a 32-car Race Monitor,
run both app tests with a retail disc and a built `gt4r`.

```bash
python3 engine/gt3r/tools/with_jobs.py python3 tests/bspec_start.py "<US retail iso>"
python3 engine/gt3r/tools/with_jobs.py python3 tests/bspec_display.py "<US retail iso>"
```

## Linux

### What runs where

The window, input, sound, file dialog and the GPU device are SDL 3's (through the shared engine's
platform layer: Vulkan, else OpenGL ES 3.0, else the 2D screens alone); the data folder is SDL's
preference folder. Ours on Linux: the process's resident memory for the app's statistics
(`/proc/self/statm`, `app.cpp`); the LAN discovery uses the same POSIX sockets as on macOS (the engine's `net/discovery.cpp`). The game's code is
the same on every one.

### On a Linux machine

Install a compiler, CMake and the libraries SDL's Linux backends build against (Debian and Ubuntu
names; the shared engine's list, `engine/gt3r/docs/dev/PLATFORMS.md`):

```bash
sudo apt-get install build-essential git cmake ninja-build pkg-config \
  libasound2-dev libpulse-dev libpipewire-0.3-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libwayland-dev libdecor-0-dev libxkbcommon-dev libegl1-mesa-dev libdrm-dev libgbm-dev \
  libudev-dev libdbus-1-dev zlib1g-dev libcurl4-openssl-dev
```

Without the X11, Wayland or sound packages SDL leaves those backends out without saying so (the
game then has no window or no sound on that system). Then:

```bash
tools/linux/build.sh --native                # or: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

`--native` builds into `build-linux-<arch>-<compiler>`. Distributions without an SDL 3.4 package
(Ubuntu 24.04 and older) get SDL fetched and built with the rest (network access on the first
configure); libchdr and Speex are always fetched.

### In Docker (from macOS or Linux)

`tools/linux/build.sh` without `--native` builds an image from `tools/linux/Dockerfile` (Ubuntu with
GCC, Clang and the packages above), mounts the source tree read-only and builds into
`build-linux-<arch>-<compiler>-<base>` inside it:

```bash
tools/linux/build.sh                                   # the host's architecture, GCC, ubuntu:24.04
tools/linux/build.sh --arch x86_64 --compiler clang    # x86_64 under emulation on an arm64 Mac
tools/linux/build.sh --base ubuntu:22.04               # an older glibc (GCC 11)
GT4R_DISC="<gt4 iso>;<prologue iso>" tools/linux/build.sh --test        # then the unit tests
GT4R_DISC="<gt4 iso>" tools/linux/build.sh --exec './gt4tool info "$GT4R_DISC"'
```

| Option | |
|---|---|
| `--arch x86_64 \| arm64` | the container's architecture (default: the host's). On Apple silicon x86_64 runs under Rosetta (OrbStack, Docker Desktop) |
| `--compiler gcc \| clang` | default gcc |
| `--base <image>` | the Debian or Ubuntu image (default `ubuntu:24.04`) |
| `--type <build type>` | default `RelWithDebInfo` |
| `--jobs <n>` | parallel jobs (default 4) |
| `--target <t>` | build only these targets (repeatable) |
| `--keep-going` | report every compile error, not only the first |
| `--test [filter]` | run `gt4r_tests` after the build; its log is `tests.log` in the build folder, the `FAIL` lines and the summary are printed |
| `--exec <command>` | a shell command run in the build folder after the build |
| `GT4R_SIM_STATES=<folder>` | the original's saved states two tests read, mounted read-only as well |
| `--native` | build on this Linux machine, no Docker |
| `-- <args>` | more arguments for CMake's configure |

Each disc named in `GT4R_DISC` (paths joined by `;`) is mounted read-only into the container and
`GT4R_DISC` is set to the mounted copies, for the tests and `--exec`. The tests and `--exec` run
headless (`SDL_VIDEO_DRIVER=dummy`, `SDL_AUDIODRIVER=dummy`), as the container's user is the host's,
with `HOME` and `GT4R_DATA_DIR` in the container's `/tmp`: nothing is written outside the build folder.

A binary built on `ubuntu:22.04` runs on distributions with glibc 2.35 or newer; one built on
`ubuntu:24.04` needs 2.39. GCC 11 and 12 (Ubuntu 22.04: the release package is built there with
GCC 12, `tools/release/package.sh`) GCC 13 and Clang 18 build it; GCC's library (libstdc++) does not
bring `<utility>`, `<optional>` or `<cmath>` in through other headers as Apple's does, so each file
includes what it uses.

### Running

```bash
build-linux-x86_64-gcc/gt4r "/path/to/Gran Turismo 4.iso"
```

The settings, saves and logs go in `~/.local/share/GT4Revisited/GT4Revisited/` (SDL's preference
folder, `$XDG_DATA_HOME` when set), unless a `portable.ini` next to the executable keeps them beside it
or `GT4R_DATA_DIR` names a folder. The disc can also be chosen from the file dialog (SDL's: the
desktop's portal, else zenity).

A scripted run (`--shot`, `GT4R_RACE`, ...) draws in a container without a display or a GPU when
Mesa's software Vulkan is there (`mesa-vulkan-drivers` on Ubuntu 24.04: lavapipe with
`VK_EXT_headless_surface`) and `SDL_VIDEO_DRIVER=offscreen`; Ubuntu 22.04's Mesa 23.2 lacks that
extension and the app keeps to its 2D screens. The build image (`tools/linux/Dockerfile`) has it, so
`--exec` can take pictures; for example, from the build folder:

```bash
SDL_VIDEO_DRIVER=offscreen SDL_AUDIODRIVER=dummy GT4R_DATA_DIR=/tmp/d \
  GT4R_RACE="course=tsukuba,cars=2,view=chase,drive=auto,skip=600" ./gt4r "$GT4R_DISC" --screen race --shot-frame 60 --shot race.png
```

### Comparing a race across platforms

`gt4tool state-hash <disc> <course> [cars] [seconds=60] [every=10]` runs a field of computer drivers
headless and prints, every `every` seconds and at the end, a hash of all the cars, one of each car's
published state (`race::CarState`, what the race's display draws) and, after `record`, one of each
car's own record (the step's single floats: place, axes, velocity, attitude, engine speed), then
every car's lap times. Two builds whose `record` columns and lap times are equal ran the race bit for
bit alike; the first line that differs says when they parted. `gt4tool car-digests <disc> [all]`
prints the digest an online race checks every car by (`net::CarBuilder::digest`); machines that race
each other must print the same.

### Linux and macOS side by side

Checked on Gran Turismo 4 (US 1.01) and Prologue (Japan), macOS arm64 (Apple Clang) against Linux
x86_64 and arm64 (GCC 13, Ubuntu 24.04):

- **The race step is the same, bit for bit.** Every car's record is equal at every step of 30 s of
  Tsukuba and at every 30 s of 300 s of Tsukuba, 240 s of Fuji, 180 s of Grand Canyon and of Amalfi
  (six computer cars) and 300 s of Prologue's Tsukuba (two), and so is every lap time. The step runs
  in the program's own float arithmetic (`gt3r::ee::F`, integer operations), which no compiler or
  processor changes.
- **The online cars are the same**: all 722 cars' digests are equal, so a Linux and a macOS machine
  accept each other's cars. (An online race sends each car's record, not its published state.)
- **The published state differs in its last bits from the first step**: `Session::publish` makes the
  display's values (the body's right axis and reference point, the wheels' spin) in host floats, and
  compilers fuse `a * b - c * d` into one multiply-add differently (Apple Clang on arm64 within a
  statement, GCC on arm64 across statements, x86-64 without FMA instructions not at all). It feeds
  the drawing, the sound and the headless field's incident counts (`ai::Field::incidents_after`); the
  step and the computer drivers' decisions take the record's values (the drivers' contacts are the
  collision step's flags).
- **What reads the published state differs with it**: the tests' and gt4tool's line driver
  (`sim::LineDriver`, a test driver in host floats) drives a lap of Tsukuba in 74.767 s on macOS and
  Linux x86_64 and 74.783 s on Linux arm64 (`disc_e2e_sweep_pad_lap`), and the road-height check's
  host-float sample points land on a triangle 13656, 13654 and 13657 times
  (`disc_road_heights_by_cells`); both checks pass on all three.
- Every other line the full suite prints is equal, but for timings.

## Windows

### What runs where

| Build | Compiler | State | Checked |
|---|---|---|---|
| Windows x64, native | MSVC 2022 14.44 (Visual Studio 17 2022 generator) | ✅ builds, no-disc tests pass | GitHub Actions `windows-2022`: `gt4r`, `gt4tool`, `gt4r_tests` build; the tests without a disc give the same result as macOS test by test (205 run, 305 skipped, none failing) |
| Windows x64, release package | MSVC 2022, SDL3.dll, ANGLE | ✅ packaged, starts | `gt4r-windows-x64.zip` (11.7 MB: `gt4r.exe`, `gt4tool.exe`, `SDL3.dll`, `libEGL.dll`, `libGLESv2.dll`, `LICENSE-ANGLE.txt`, the notices and docs); started from the archive with no disc on the runner, it draws the disc-choice page through ANGLE on Direct3D 11's software adapter (Microsoft Basic Render Driver) |
| Windows x64, PC VR package | MSVC 2022, `-DGT3R_XR=ON` (SDL's development branch), SDL3.dll, ANGLE, `openxr_loader.dll` | ❓ not built yet | `gt4r-windows-x64-vr.zip`, job `package` of a release run; the workflow checks the loader is in it and starts it as the flat package (no OpenXR runtime on the runner: the window). On a Mac the same option configures and the macOS build compiles ([VR.md](VR.md)) |
| Windows x64, with the discs | MSVC 2022 | ❓ not run | the disc tests, a race and the 3D renderer on a real GPU (Vulkan) need a Windows PC with the discs |
| Windows x64, cross | MinGW-w64 GCC 15 (from macOS) | ✅ builds, all tests pass under Wine | CrossOver's Wine: every test with both discs passes; a race's exact car records (`gt4tool state-hash`, Tsukuba, 6 cars, 60 s) are bit for bit the macOS ones, and the online cars' digests (`gt4tool car-digests`, 722 cars) the same |

The renderer on Windows is Vulkan (SPIR-V shaders); on GPUs without Vulkan, OpenGL ES 3.0 through
ANGLE (Direct3D 11) when ANGLE's DLLs sit beside `gt4r.exe`, as in the release package, else the
driver's OpenGL ES; without either the game runs its 2D screens only.

### With Visual Studio

Needs Visual Studio 2022 or its Build Tools with the "Desktop development with C++" workload,
CMake 3.21 or newer and Git (SDL3, zlib, libchdr and Speex are fetched and built the first time).

```bat
git clone --recursive <this repository> gt4r
cd gt4r
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel --target gt4r gt4tool gt4r_tests
build\Release\gt4r.exe "D:\discs\Gran Turismo 4.iso"
```

The tests, without a disc and with the discs (paths separated by `;`):

```bat
build\Release\gt4r_tests.exe > tests.log 2>&1
set GT4R_DISC=D:\discs\gt4.iso;D:\discs\gt4-prologue.iso
build\Release\gt4r_tests.exe > tests-discs.log 2>&1
```

The last line of the log counts the tests run and skipped and the failed checks; every failure is a
line starting with `FAIL`. Run them through `cmd` (`cmd /c "... > log 2>&1"`) from Windows
PowerShell 5: it stops on a program's standard error otherwise.

### The release package

As the release workflow builds it: Release, SDL built as `SDL3.dll`, ANGLE's DLLs beside the game,
no tests, installed and zipped.

```bat
cmake -S . -B build-pkg -G "Visual Studio 17 2022" -A x64 -DGT3R_FETCH_SDL=ON -DGT3R_SDL_SHARED=ON ^
      -DGT4R_BUILD_TESTS=OFF -DGT3R_ANGLE_DIR=<folder with libEGL.dll, libGLESv2.dll, LICENSE-ANGLE.txt>
cmake --build build-pkg --config Release --parallel --target gt4r gt4tool
cmake --install build-pkg --config Release --prefix dist\gt4r-windows-x64
powershell Compress-Archive -Path dist\gt4r-windows-x64 -DestinationPath gt4r-windows-x64.zip
```

ANGLE's folder comes from `packaging/angle.ps1` (vcpkg, about 18 minutes). With
`GT3R_SDL_SHARED=ON` a `gt4r_tests.exe` of that build needs `SDL3.dll` copied beside it; the test
build above links SDL statically.

### On GitHub Actions

The workflow (`.github/workflows/build.yml`) builds and runs the no-disc tests on `windows-2022` (with Ninja in the
MSVC environment, `tools/ci/msvc-env.ps1`, through ccache: `tools/ci/windows-ccache.ps1`), and a
manual run (`gh workflow run build.yml --ref <branch> -f platforms=windows`) builds the package too,
lists its files with the archive's SHA256, and starts it once with no disc (job `package`, step
"Smoke run (Windows)"): its log is printed, and on a manual run the picture is in the log as base64
between `---- smoke picture (base64) ----` and `---- end ----`. No disc image goes to the runners,
so the tests that need one skip there.

### On a PC over SSH

`tools/windows/` (its README) sends the sources to a Windows PC and builds, tests and packages
there with MSVC over SSH, and runs the game in the signed-in user's desktop session (programs
started over SSH have no desktop and no GPU).

### MinGW cross build (from macOS or Linux)

With MinGW-w64 (`brew install mingw-w64` on macOS) and the engine's toolchain file:

```bash
cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=engine/gt3r/cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DGT3R_FETCH_SDL=ON -DCMAKE_EXE_LINKER_FLAGS="-static -static-libgcc -static-libstdc++"
cmake --build build-mingw -j 4
```

`GT3R_FETCH_SDL=ON` keeps CMake from taking the host's own SDL3. The static executables need only
the system's DLLs. The tests run under Wine; with CrossOver on a Mac, in a bottle of their own and
with the discs as Wine paths (`Z:\` is the Mac's root):

```bash
CX=/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin
$CX/cxbottle --bottle gt4r-windows --create --template win10_64
GT4R_DISC='Z:\path\to\gt4.iso;Z:\path\to\prologue.iso' SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy WINEDEBUG=-all \
  $CX/wine --bottle gt4r-windows --wait-children "$PWD/build-mingw/gt4r_tests.exe" > tests-wine.log 2>&1
```

A crash there prints Wine's backtrace; `x86_64-w64-mingw32-addr2line -f -C -i -e build-mingw/gt4r_tests.exe <addresses>`
names the functions.

### Windows in our code

- Host paths: `std::filesystem` writes `\` on Windows. A path kept as text (a file inside the data
  folder, as the save library's marker) is written with `/` and made native again when read
  (`path::make_preferred`), so that it compares equal to the paths the folder listings give.
- `setenv` / `unsetenv` in the tests are `_putenv_s` on Windows (`tests/test_framework.h`);
  `timegm` is `_mkgmtime`; `popen` is `_popen`, read in binary.
- Floats: MSVC x64 and GCC on x86-64 do not fuse `a * b + c`, clang on arm64 does; everything the
  race steps with goes through the engine's EE float arithmetic, which is the same on every host
  (`gt4tool state-hash` compares a race between two builds).

## iOS

### What runs where

| Build | Compiler | State | Checked |
|---|---|---|---|
| iOS arm64, device (unsigned) | Xcode 27.2, `-G Xcode -DCMAKE_SYSTEM_NAME=iOS` | ✅ builds | `gt4r.app` (Release, iphoneos) built here; CI's `ios` job builds it with Ninja (`-G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64`), and with the Xcode generator on master's push runs (build only, as GT3 Revisited's) |
| iOS arm64, device (signed, installed) | Xcode, your own team | ❓ not run on a device | needs an iPhone or iPad and an Apple ID; the device draws with SDL_GPU on Metal |
| iOS Simulator arm64 | Xcode 27.2 (iOS 26 Simulator, iPhone 17) | ✅ runs, 2D only | the disc opened through the Files app's picker (from On My iPhone › GT4 Revisited), found again at the next start in the next install's folder; the game boots (copyright, name entry on the game's own keyboard with the system's closed, opening, title), Arcade's pages, Gran Turismo mode's map, the home screen (no Quit), the touch controls, GT4R menu clear of the camera housing. SDL_GPU rejects the Simulator's GPU, so it has no 3D: a race says 3D drawing is not available |

The app is built from the same sources with CMake's Xcode generator (needed: it signs the app and compiles its icon
catalog; another generator, such as CI's Ninja check, builds it unsigned and without the icon); no Xcode project is kept in the repository. SDL is always built from source (an installed one is a macOS
build); the shaders are the MSL ones macOS uses. iOS 16 or later, iPhone and iPad, landscape. `gt4tool`, `gt4r_diff`
and the tests are not built for iOS.

```bash
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
      -DGT4R_IOS_TEAM=<team ID> -DGT4R_IOS_BUNDLE_ID=<your.own.identifier>
open build-ios/GT4Revisited.xcodeproj   # scheme gt4r, pick the device, Run
```

Signing is never committed. `GT4R_IOS_TEAM` is your Apple developer team ID; Xcode then signs automatically. A free
Apple ID is enough: signed in under Xcode → Settings → Accounts, it has a personal team, whose ID is the `OU` of its
certificate (`security find-certificate -c "Apple Development" -p | openssl x509 -noout -subject`); a paid membership
shows it on developer.apple.com → Account → Membership details. With a free account the installed app stops opening
after 7 days (installing it again renews it; the user data stays), and the iPhone needs Developer Mode (Settings →
Privacy & Security) and the developer trusted once (Settings → General → VPN & Device Management). A bundle identifier
belongs to the first team that registers it, so a signed build needs one of your own (`GT4R_IOS_BUNDLE_ID`); the
project's `org.gt4revisited.gt4r` is used only for unsigned builds (CI, the Simulator). Without `GT4R_IOS_TEAM` the
build is unsigned, which no device installs.

From the command line, after configuring with your team:

```bash
cmake --build build-ios --config RelWithDebInfo --target gt4r -- -allowProvisioningUpdates
xcrun devicectl list devices
xcrun devicectl device install app --device <device> build-ios/RelWithDebInfo-iphoneos/gt4r.app
```

The app (`packaging/Info-iOS.plist.in`, the icon in an asset catalog made from `packaging/icon.png` at configure time,
`cmake/Packaging.cmake`) is GT4 Revisited, `org.gt4revisited.gt4r`. The user data folder (config, saves, mods,
screenshots, replays, `gt4r.log`) is the app's Documents, which the Files app shows as On My iPhone › GT4 Revisited and
Finder lists under the iPhone's Files (`UIFileSharingEnabled`); a copy of the disc image can go there too. SDL has no file
dialog on iOS, so *Choose a disc image* shows the system's document picker (the shared engine's `platform/ios_files.h`):
the image is read where it is, never copied, and a bookmark of it opens it again at the next start; an image in the GT4
Revisited folder needs none, its saved path is moved into the next install's folder (iOS names it anew). The save folder
and the music folder are picked the same way, as folders; a file the game writes (a memory card image) goes into
`exports/` in the data folder. iOS apps do not quit themselves: the home screen has no Quit and Triangle on the
disc-choice page does nothing.

The Simulator needs its own build tree (the SDK is chosen at configure time):

```bash
cmake -S . -B build-ios-sim -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
      -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build-ios-sim --config Release --target gt4r -- -sdk iphonesimulator
xcrun simctl install booted build-ios-sim/Release-iphonesimulator/gt4r.app
SIMCTL_CHILD_SDL_AUDIODRIVER=dummy xcrun simctl launch booted org.gt4revisited.gt4r   # (no sound)
```

There it runs with the 2D renderer only (SDL_GPU rejects the Simulator's GPU: "Device does not meet the hardware
requirements for SDL_GPU Metal"). `-DGT3R_GLES=ON` gives it the OpenGL ES renderer on Apple's software OpenGL ES: the
title's demonstration race draws, but a race takes seconds a frame and the pages with a car model and the race screen
draw black (an OpenGL ES error 0x502 in SDL's 2D renderer each frame), so it is not a way to check races; races are
checked on a device. `args.txt` in the data folder (`xcrun simctl get_app_container booted org.gt4revisited.gt4r data`,
then `Documents/`) takes the command line, one argument a line (`--env NAME=value` sets a variable).

## Making a release

The workflow `.github/workflows/build.yml` builds the release packages and puts them in a draft
GitHub Release; nothing is published until it is reviewed and published by hand.

### Once: the Android signing key

The Android APK is signed with the project's own key. Every release must be signed with the same
key, or phones that have the game installed can't update it (they would have to uninstall it,
which removes its saves). Make the key once, on your own computer:

1. Make the key: `android/make-release-key.sh` (it needs Java's `keytool`, which comes with any
   JDK). It asks for a password twice (the key's password is the same one), and writes
   `gt4r-release.jks` in the folder you run it from. The certificate names the project, not you.
2. Keep it safe: put `gt4r-release.jks` and its password in your password manager, and keep a
   copy of the file somewhere backed up. Never commit it (`.gitignore` leaves out `*.jks`). If the
   key is lost, later releases can't update installed copies.
3. Give it to the repository's Actions as two secrets (with the GitHub CLI, from the repository's
   folder):

   ```bash
   base64 -i gt4r-release.jks | gh secret set ANDROID_KEYSTORE_BASE64
   gh secret set ANDROID_KEYSTORE_PASSWORD
   ```

   The second command asks for the password. On Linux, `base64 -w0 gt4r-release.jks` in place of
   `base64 -i gt4r-release.jks`. `gh secret list` shows both names (never their values).
4. Delete the `gt4r-release.jks` you made in step 1 from that folder once it is in the password
   manager.

Without both secrets the Android jobs (`package-android`, `package-quest`) fail with a message naming them, and
the release run has no APK and no `SHA256SUMS`: a release never carries an unsigned or debug APK.
Add the secrets, then re-run the failed jobs (Re-run failed jobs); job `release` follows them. Each job checks its
APK before it uploads it: signed (`apksigner verify`), not debuggable, and its version the tag's; the Quest APK also
the headset's build (head tracking required, arm64 only, the OpenXR loader in).
The key's certificate fingerprint (SHA-256) is in the job's log; it is the same in every release.

### Each release

1. Set the version in the top-level `CMakeLists.txt` (`project(GT4Revisited VERSION x.y.z)`); the
   app and the APK take it from there (the APK's version code is `x*10000 + y*100 + z`: 0.1.0 is
   100). Write the version's notes in `docs/RELEASE_NOTES.md`, under the heading
   `# GT4 Revisited 0.1.0`. Once that is merged, push the version's tag from the commit to release:
   `git tag v0.1.0 && git push origin v0.1.0`. There is no need to wait for the commit's CI.
2. The tag's run (Actions, workflow `build`): job `draft` creates a draft release `v0.1.0`
   (title "GT4 Revisited v0.1.0", notes the version's section of `docs/RELEASE_NOTES.md`, its links
   pointing at the tag; GitHub's generated notes, with a warning, when the file has no section for
   it: `tools/release/release-notes.sh v0.1.0` prints what the draft will get). The tag's `checked` job waits
   for Linux, Windows and Android on the same commit. The unsigned iOS build is advisory.
   Once the tag's Mac package job succeeds, a queued or running macOS test can finish separately.
   Before publishing, confirm local Mac tests passed on the tagged revision and check for any
   late failures. If a required check fails or is cancelled, re-run the failed
   jobs (`gh run rerun <id> --failed`), then re-run `checked`. The five `package` jobs build
   and upload `gt4r-macos-arm64.zip`, `gt4r-linux-x86_64.tar.gz`, `gt4r-linux-x86_64.AppImage`, `gt4r-windows-x64.zip`, the PC VR
   package `gt4r-windows-x64-vr.zip` and the Linux arm64 VR package `gt4r-linux-arm64-vr.AppImage` to it, job `package-android` builds, signs and uploads
   `gt4r-android.apk`, job `package-quest` the Meta Quest app `gt4r-quest.apk` (the same key); job
   `release` adds `SHA256SUMS` of those files once they and `checked` passed.
   On public tags, each package job attests its files before upload, including Android and Quest.
   Verify an individual download with
   `gh attestation verify <file> --repo <owner>/<repository> --source-ref refs/tags/vX.Y.Z`.
3. Once `release` succeeds, review the draft and its eight packages (seven if the Mac is pending), checksums and notes, then publish. The workflow
   `.github/workflows/discord.yml` then mentions `@everyone` on the project's Discord with the notes' opening
   paragraphs (secret `DISCORD_WEBHOOK_URL`). **Actions → discord → Run workflow** previews a published release's
   message without posting it.

The files keep the same names in every release, so
`https://github.com/<owner>/<repository>/releases/latest/download/gt4r-macos-arm64.zip` (and the
others) always fetches the newest; the game's **Download update** uses them. Inside the desktop
archives the folder is named for the version (`gt4r-v0.1.0-macos-arm64/`).

A release run stores nothing in Actions storage: the packages go straight to the release, whose
files don't count against the account's storage quota. A failed `package` job can be re-run
(Re-run failed jobs): it replaces its file in the draft, and job `release` then runs again. Pushing
the tag again for a draft that already exists adds to that draft; a tag whose release is already
published is left alone (job `draft` stops the run).

**When GitHub has no Mac runners.** A public version tag can finish without its Mac ZIP
or defer the macOS check only if GitHub explicitly reports both a macOS capacity shortage
and a failure to assign the job. No runner or step may have started. Queued packages wait.
The pending test rule above requires a successful Mac package and does not defer the ZIP.
Other failures still block finalization. Check the warnings on `checked` and `release`, even
if the cancelled package leaves the overall run red. Don't publish an unfinished draft.

If you publish the seven other packages first, the Mac download link will return 404 until
the ZIP arrives. In the original tag run, re-run only **package (macos-15, macos-arm64)**.
It builds and attests the missing ZIP, checks the tag and published files, then adds the ZIP.
The dependent `release` job refreshes `SHA256SUMS` and attestations. If only the checksums
need updating, re-run `release` alone. Re-run deferred checks on the commit's original build.
Manual test runs and nightlies have no capacity exception.

**Build attestations** (`gh attestation verify <file> --repo <owner>/<repository>`) need a public
repository. A run on a private repository makes none and still succeeds. For a release made while
the repository was private: after the repository is made public, re-run job `release` of the tag's
run (in the run's page, the job's re-run button, or `gh run rerun <run id> --job <job id>`); it
checks the repository's visibility as it runs, rewrites the same `SHA256SUMS` and attests the
release's files.

**A test without a tag:** a manual run with `release_tag` set runs the same path into a draft of
that name and makes no git tag:

```bash
gh workflow run build.yml --ref <branch> -f release_tag=v0.1.0-citest
gh release delete v0.1.0-citest --yes     # afterwards: the test draft
```

Without `release_tag`, a manual run builds the packages as workflow artifacts (Actions storage)
and makes no release. A manual run for Android alone (the phone and Quest APKs): `-f platforms=android`; `-f
platforms=windows` builds the Windows and PC VR packages.

### Launchers

Launchers that install and update games from their GitHub releases (RecompLauncher) read
`recomplauncher.json` at the top of each desktop package: job `package` copies
`packaging/recomplauncher.json` there, beside the program (`gt4r.exe`, `gt4r.app`, `bin/gt4r`). It
asks for the player's disc image (`.iso` or `.chd`; the serials of the tested discs), starts the
game with it, and names the save folders and files in the data folder. Its `config` and `settings`
put the common display settings on the launcher's page of the game: a choice writes its key in
`config.ini`'s `[video]`, as the game's own Settings does. The launcher can write a key but not take
it out, so a setting the performance benchmark chooses has `auto` there as its default and first
choice. A display setting renamed, or given another default or other values, changes there too (test
`launcher_settings_page`). Such a launcher starts the game with `RECOMPLAUNCHER=1`, and the game
then offers no update (the launcher installs every release itself): its startup check only tells the
player when online play needs a newer version ([specs/net.md](specs/net.md) "Versions and updates"),
and with `RECOMPLAUNCHER_DATA`, the folder it keeps for the game, which the game uses as its data
folder ([PLAYING.md](PLAYING.md)). The file follows the launcher's schema (`$schema` in it); check
it there after changing it. Its `saves` and the data folder's layout move together: a new save
folder is added at the end of the list, and a moved one keeps its place in it.

### Nightly builds

Every day the workflow (jobs `nightly` and `nightly-release`) packages `master` for testers as the
prerelease **nightly** (`https://github.com/<owner>/<repository>/releases/tag/nightly`).
Nothing to do by hand; `gh workflow run build.yml -f nightly=true` makes one at once.

- **When.** Scheduled starts at 08:17, 09:47 and 11:17 UTC, because GitHub starts scheduled runs
  late, or skips them, when it is busy. The first that runs makes the day's nightly; the later ones
  do nothing, unless it failed, when they try again. A run still going after 75 minutes is stuck:
  the next start cancels it and builds instead. The package jobs stop after 60 minutes.
- **Which commit.** `master`'s newest commit when the run starts, whether or not its push run has
  passed (the nightly run builds packages only; its tests run in the push run). A nightly is made
  whenever something merged since the last one; a day when the nightly already holds that commit
  builds nothing.
- **Failures.** A failed nightly opens the issue "Nightly build failed" (or comments on it); the next
  nightly made closes it.
- **Version.** `CMakeLists.txt`'s x.y.z, with the patch one higher once `vx.y.z` is tagged, plus
  `-nightly.YYYYMMDD`: after 0.1.2 is released, 0.1.3-nightly.20261201
  (`tools/release/nightly-version.sh` gives it to CMake and Gradle; the checkout stays as it is). The app, its
  log and the APK's versionName show it. The APK's version code is that x.y.z's, so a nightly APK
  installs over the release before it, and the release of its x.y.z installs over it.
- **Files.** The packages under the releases' stable names, `SHA256SUMS` and attestations,
  replaced only when every package job passed (a failure keeps the previous nightly whole). The
  release is made again each time (same tag, same links), so its date is the build's. The tag
  `nightly` moves to the nightly's commit. Direct links: `.../releases/download/nightly/<name>`. The
  package jobs pass their files on as artifacts kept two days. The notes list the commits since the
  newest release.
- **Updates.** A prerelease is never `.../releases/latest`, and the relay's versions file names
  releases only, so released games are never told about a nightly. A nightly is told about the
  release that passes its x.y.z by the usual check (x.y.z-nightly counts as older than x.y.z:
  [net.md](specs/net.md) "Versions and updates"); it is not told about newer nightlies.
- **Online.** The relay sees x.y.z: a nightly plays with every game of its x.y, releases and
  nightlies alike, and the oldest version for online play applies to it as to a release. A change
  that breaks online play between versions is the next x.y: bump the minor version in
  `CMakeLists.txt` when it is merged, so nightlies carrying it race only one another.
