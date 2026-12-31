# Architecture

GT4 Revisited is its own game on a shared engine. The engine is GT3 Revisited, pinned as the
git submodule `engine/gt3r`; this repository adds what Gran Turismo 4 needs on top.

```
   src/gt4r/app/      the executable: window, screens (asset browser, ...)
   src/gt4r/...       Gran Turismo 4: disc, formats, game (this repository)
          │
   engine/gt3r/src/   the shared engine (submodule): base, disc, vfs, formats, audio,
                      video, render, input, ...; its src/app is GT3's own executable
```

## Building against the submodule

`CMakeLists.txt` compiles the submodule's engine sources into `gt3r_engine` exactly as its own
build does (same sources, dependencies and generated headers), then `gt4r_engine` from
`src/gt4r` (everything but `app/`), then the `gt4r` executable. The executable also compiles the shared app sources listed in
`GT3R_UI_SOURCES`. They include the UI renderer, fonts and prompts, the landscape layout and
gestures, the launcher, the vehicle catalog, pickers, the lobby and the race tools.
`app/page.*` supplies GT4's common rows and confirmation dialogs. The screens own their
disc queries, eligibility, save formats and actions. The [landscape notes](design/revisited-touch.md)
cover the split between the app and the game's own pages.

Includes tell the two apart: `"gt4r/disc/disc.h"` is ours, `"disc/iso9660.h"` the shared
engine's. Our code is in namespace `gt4r`, the engine's in `gt3r`.

The app's name, "GT4 Revisited", is in `src/gt4r/app/app_identity.h`: the window, the system's
app name (`org.gt4revisited.gt4r`), message boxes, `--version`. At start it gives the engine the
name, version and log file stem (the engine's `base/app_identity.h`), which the engine uses for
the log (`gt4r.log`, `gt4r.prev.log`, the build information it starts with), the text a host sends a player whose copy
is too old, and the disc's volume in the log.

The game logs memory at startup, on entering a course, after the load frame, every 15 seconds
and when it detects a lost graphics device. Game RAM is the process's resident memory. On Windows,
compare the game's local GPU usage with its current DXGI budget. The dedicated VRAM figure is
the adapter's capacity. Windows also reports non-local usage where supported, the peak working
set and how much more memory the process can commit. Metal reports allocated resources and the
recommended working set. Linux reports resident VRAM where the driver exposes it through DRM.
GPU memory can overlap game RAM, especially on unified memory systems. Don't add them together.

## Principles (the shared engine's, kept here)

- **No game data in the repository, none written to disk.** Files are read from the user's
  image on demand. Only `gt4tool extract` writes files, when the user asks.
- **Everything through the file layer** (`gt3r::Vfs`), so a mod can replace any file.
- **Decode through hardware models where the data depends on them** (textures through
  `GsMemory`).
- **SDL3 is the only platform layer.**

## The disc under the shared engine's file layer

The shared engine reads game files through `gt3r::Volume`, a reader of Gran Turismo 3's
volume layout. Gran Turismo 4's volumes are indexed and packed differently
([FORMATS.md](FORMATS.md)), so `gt4r::Disc` lists the files itself (`archive_index.*`) and
hands the engine an `ArchiveImage` (`archive_image.*`): a read-only view of the disc that
presents those files as one volume in Gran Turismo 3's layout, every file stored plain.
Plain files are read from the disc where they are; a packed file is unpacked when a read first
touches it. Above that, `gt3r::Volume`, `gt3r::Vfs` (mods), the music and movie streams and
every decoder work unchanged.

## GT Mode campaigns

The [Campaign creator](design/campaigns.md) and the game share `campaign::resolve`.
`campaign/catalog.cpp` reads the open disc's tickets, dealer lists and progression data.
The creator writes references to those entries and any fields the author changes.
`app/campaign_session.cpp` checks the disc key and enabled packs, then supplies the
resolved campaign to GT Mode for the lifetime of that career.

`menu/campaign_menus.cpp` chooses the tickets the player sees. `formats/db/mod_events.cpp`
builds temporary race rows for edited and new events. The menus and the starting grid
use the same race codes. `formats/db/event_paints.cpp` resolves each opponent's livery
by car and pack ID, with a factory paint for missing packs.

`campaign/library.cpp` selects a save library per disc and campaign. The game and garage
stay in their usual formats. `save/campaign_files.cpp` writes them and a companion
containing the campaign identity and results as one recoverable generation. Records
use stable ticket and round IDs so that moving a ticket preserves its wins.

## The race view

`src/gt4r/race/` draws a race from the states of a `race::Simulation` (`simulation.h`) and
nothing else of it: `course_scene.*` (a course's model sets in the game's order),
`animated_models.*` (its scripted models), `car_visual.*` with `car_pose.*` and `car_spec.*` (a
car's parts placed from a state), `drive_camera.*` and `replay_script.*` (the views),
`race_display.*` (the display's places and numbers). The model sets become the shared engine's
(`formats/model/mdls.*`) and are drawn by its renderer; the environment block, the visibility
lists, the billboards, the lamp glows, the sun and the smoke are the shared engine's layouts
and go to its own code as they are. `rail_simulation.*` is a stand-in that runs the cars along
the road's line. The app's part is `app/screen_race.cpp` (the *Drive* screen) and
`app/race_hud.*` (the display's drawing). A replay is the race run again: `app/race_world.*` logs every step's inputs and
every change made to the race (`race/race_log.*`), `app/world_record.*` keeps that with what the race was built from, and a
replay restarts the race from it and steps it by the log (docs/formats/race_flow.md "Saved replays").

B-spec's Race Monitor covers the whole race view. While it is up, `RaceWorld::render` steps what goes on from frame to frame
(the scenery's fades, the lamps, the light occlusion) and draws only the pictures a later one is made from
(`race/covered_picture.h`): those shortly before a cut that dissolves, the first at a new size, one in 30 in any case, so that a
dissolve always has a recent picture to start from, and all of them with the motion trail, the optional lighting and spray passes
or shader mods on. Car detail and dynamic resolution do not judge the frames without a scene.

The race view is left out the same way while the player has the window minimized or hidden (`App::follow_window`,
`app/unseen_window.h`, which lists the runs that keep drawing it), but for ten pictures a second. A picture without the race is not
presented, so a window wrongly taken for minimized still shows the race. Everything else goes on at its rate, the menus
included. A window that is only covered by others is drawn as usual.

## Loading a race

`app/race_world.cpp` reads the cars' files; a few threads decode their shapes
(`CarVisual::make_unuploaded`), each car's from when its own files are read, while the main
thread goes on to the course; every car may be decoded before the first is handed over. The
main thread hands them to the GPU, a car's equal pictures once, and decodes cars too while the
one it needs is not ready. The course's triangles for the
sight tests are sorted on a thread of their own (`CourseScene::occluder`). What several parts
of a race read is worked out once: the program unpacked (`Disc::program_image`, begun on a
thread as the disc opens; every `sim::Program` of a disc holds that one image), which Prologue
build that program is, or that it is none (`sim::PrologueProgram::of`, kept as long as the image;
a restart asks it several times), the sound banks
of the race's cars (`audio::EngineBanks`), the triangles of a road by cells of the ground for
the heights beside it (`course::Runway::Cells`). A course's animated models are decoded a key of
all of them at a time (`race/animated_models.cpp`), beside the still scenery where there are four
processors or more and 7 GB of memory (`AnimatedModels::begin`), on one decoding thread fewer
until the scenery is done; their set-up scripts run on the main thread, whose
random numbers they draw. A `gtm1::Gtm1` points into the block it was
parsed from: the block has to outlive it.

The course itself is read and built while the menus are still up, from when the player has
chosen it (`menu::chosen_course`: Arcade's pages after the course's, Gran Turismo mode's event
and course pages; Quick race's setup page): `race::CourseAhead` builds the scene on a thread,
its uploads kept for the main thread, and the race takes it when its disc, course and road
section are the same (a license test and a mission build their own). It must be forgotten
before the disc, its mods or the texture packs change.

The same race built again at once (into and out of a championship's Free Qualify; a resumed race's
first Retry, or Exit and Start) hands its course and its cars' models over (`app/race_parts.*`)
when everything they are made from is the same (`RaceParts::Source`: a new input of a course or a
car's model goes there too); otherwise they are let go before the new ones are loaded. Everything
else of a race is made new. What a race changes in its course, `CourseScene::begin_again` puts back.

## Device test

Settings > Display > *Performance benchmark* runs the shared engine's device test (its
docs/dev/RENDERING.md "Device test"): a copy of the game in a process of its own (`--device-test
<file>`, re-launched on computers; `GT4DeviceTestActivity` in the `:devicetest` process on Android)
loads Tsukuba in the wet with six cars, the computer driving, and plays one section of the race
again and again: from a second after the start (`GT4R_RACE` `skip=60,section=1`: the field bunched
ahead, their spray on the road), 2 s of lead-in and then the 5 s measured. Of the race's first 25 s
they are the heaviest on a Galaxy A15, and at fixed settings their half seconds stay within 7% of
their average. Settings change live between short blocks of frames while the race runs. At the
lead-in's end the race keeps its whole state (`Race::note_section_step`:
`RaceWorld::save_live_state` with its smoke and particles, and the screen's as a replay's keyframes
keep it) and goes back to it at the section's end (`back_to_section_start`). The copy shows the
scene as it measures it (the phone's screen; on a computer a window over the game's), its frames
overlapping as the game's (the GPU's time of each from a fence after it; on OpenGL ES, or with
`GT4R_DEVICE_TEST_WAIT=1` for comparisons, each frame waited for before it is shown), without vsync;
it is silent, the player's input never reaches it, and closing it stops the test.
`app/device_test.cpp` holds the scene and the settings it may lower, best first and in the order
they come down: MSAA 4x, every car's nearest model (`car_detail = full`) and the tire smoke's and
spray's picture at the view's size, then the smoke's picture at a quarter of it, MSAA 2x (where the
GPU offers it: Mali does not), the game's own car models, no MSAA. Where the optional passes run
(Vulkan, Metal; `GT4R_DEVICE_TEST_RT=0` leaves it out) the best mix has the default lighting and no
ray tracing, and when it holds 60 frames a second Full lighting with ray tracing Full, Standard,
then Shadows only is tried on top of it, the first that holds kept (`lighting_shading`,
`ray_tracing`). Races and replays draw both alike (`race/replay_effects.h`), so the race measures
them; it takes the settings live (`App::effect_settings` each frame), its models load with the
triangles to trace (`App::device_test_ray_tracing`), and a trial is sampled from the first frame
that traced. The result (`device_test.ini` in the data folder, for this GPU and driver) gives what
Automatic means where the player set nothing in `[video]`, or `auto`: `App::msaa`, `App::car_detail`,
`App::smaller_smoke` and `App::effect_settings` (lighting and ray tracing) read it. The 3D
resolution stays Automatic; the result only says how low dynamic resolution may go. A hand-set value
wins until the results page's *Use the benchmark's settings* (shown when there are any) takes out those
of the settings the result names; the 3D resolution the player set stays. 60 frames a second is the
only target, and the settings are measured at one 3D resolution, where Automatic starts. The section is then played at the settings chosen as a race
runs, dynamic resolution working, until two passes agree (six at most). A device that cannot reach
60 keeps the settings that measured as saving time, dynamic resolution may go down to 35% on it, and
the result has the frame rate and the resolution it ran at. The phone's touch controls are not shown
meanwhile; Android's back button or switching to another app stops the test (the row then says
Stopped). When a run ends the row opens a results page (the GPU, the target, 60 fps, the frame rate and 3D resolution of the last passes, whether 60 was out of
reach, the frame time and what limits it, each ray tracing tier tried and its frame time, each
Automatic setting it chose with Lighting & shading and Ray tracing, and dynamic resolution's
lowest), and the game's log has a `Performance benchmark:` line with the same; the copy's own log
(`gt4r-device-test.log`) has every sample. On an Apple M1 Max the copy takes about 14 s, on a Galaxy
A15 (Mali-G57 MC2) 23 to 28 s, 10 of them the two final passes. `GT4R_DEVICE_TEST=1` starts the test
with the game and `GT4R_DEVICE_TEST_TARGET=<ms>` aims it at another frame time (checks of the search
on a fast computer); `GT4R_DEVICE_TEST_DYNAMIC=0` keeps the last passes at the settings' resolution.

## What comes from the shared engine

On a Gran Turismo 4 or Prologue disc no value of Gran Turismo 3's serves as a fallback for one of
Gran Turismo 4's.

- **The program's tables.** Gran Turismo 4's are values in our code (`sim/program_tables*`,
  SCUS-97328 v1.01's). `sim::Program` serves them by their v1.01 address on any Gran Turismo 4
  disc and checks the disc's own program against them once, logging what differs or is missing
  (physics.md "Program tables"). The online public test's own values are read from its program instead
  (physics.md "The releases"); Spec II's disc runs the same program with a module of its own (formats/spec_ii.md). Prologue's are values too (`sim/program_tables_prologue*`,
  SCPS-15055 v1.01's), served on any Prologue disc and checked against its program once
  (formats/prologue.md "The program").
- **The engine's GT3 tables** are never used: `sim::core_program` (the engine's `ProgramData`) holds Gran
  Turismo 4's static block and soft materials on a Gran Turismo 4 disc, Prologue's own tables on a Prologue
  disc, and 0 everywhere else; the engine's own step rules do not run on any disc (physics.md "What runs where").
- **A program that is neither Gran Turismo 4's nor a placed Prologue build** races nothing: the race shows the
  player "this release is not supported yet".
- **What still runs the engine's code on a Gran Turismo 4 disc** is listed where it runs:
  - the race step: physics.md "What runs where" (only the shared math, checked bit for bit);
  - sound: formats/sound.md;
  - the camera: formats/camera.md;
  - drawing: formats/course.md and race_display.md;
  - input and rumble: specs/input.md.

## Changing the shared engine

A change the engine needs for both games is made in GT3 Revisited, in terms that apply to any
game on the engine, and arrives here by moving the submodule. Nothing in `engine/gt3r` is
edited in place.
