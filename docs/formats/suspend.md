# The suspend checkpoint

A race of Gran Turismo 4 can be suspended in its middle — any completed tick of the simulation — and resumed later,
bit for bit as the race would have gone. The suspend checkpoint is the file that carries it. This document is the
format's specification; `docs/dev/` notes are not part of it.

The design follows Gran Turismo 3's (the shared engine's `sim/exact/suspend_container.h`, GT3 Revisited's
`docs/formats/suspend.md`): the canonical input prefix is the race, the snapshot is an accelerator beside it. A race
built again from the prefix's setup and stepped through the prefix is the same race bit for bit; the snapshot installs
the state directly and the restore verifies it against the checkpoint's race hash. Corruption, truncation, foreign or
incompatible files are never silently accepted.

## The container (GT4SUSP1)

The outer container is the engine's, parameterized for Gran Turismo 4 (`sim/suspend_chunks.h` `kGt4Container`):

- Magic `GT4SUSP1`, end mark `GT4SEND1`, container version 1.
- Large chunks (the 64 MiB small-chunk cap does not apply): `GRCP`, `GSNP`, `GBRN`, `GGHO`. Every chunk is bounded
  (64 chunks, a chunk at most 64 MiB inflated, the container at most 256 MiB), CRC-checked, and compressed as a whole
  payload: zstd level 3 for a manual suspend, zlib level 1 for a background capture (the app's close, a mobile
  backgrounding: speed over ratio, it is best-effort).

The chunks, in written order:

| Tag    | What it is |
| ------ | ---------- |
| `GTID` | The execution environment's identity (the engine's Identity codec): app version, git commit/dirty state, platform, timestamp, step rate, disc key/serial/version/digest/region/video mode/modified flag, program fingerprint, and structural mod manifest (`mod_manifest_kind`, SHA-256, active mods). Checked strictly on player resume (`app/screen_suspended.cpp`). |
| `GCTX` | The fast context (the engine's Context codec): the checkpoint tick, the step rate (50 or 60 Hz, matching `SGLB`), the race hash pinned, the prefix's frame count, car count, course/event/car labels, creation reason (1 manual, 2 background, 3 diagnostic), the slot generation. Probeable without inflating the large chunks. (`GCTX.feature_flags` stays 0 because the engine bounds it to GT3's 7-bit mask; GT4's feature flags live in `GSNP`.) |
| `GRCP` | The canonical input record prefix: the race's `WorldRecord` (app/world_record.h) — setup, overrides, choices, commands, the log of every input and race call up to the checkpoint tick. The race. |
| `GSNP` | The exact snapshot (below), carrying GT4's `feature_flags` (`kFeatureFuel` .. `kFeatureTimeTrial`, mask `0x7fff`). |
| `GRTX` | Two length-prefixed UTF-8 strings: the display line for the resume menu (converted safely via `suspend_display_text()`), and the run's id (a fresh race's non-zero random draw at its first capture; a replacement capture supersedes within the run, never adds). |
| `GLCH` | The launch and career shell (below), versioned as a whole. Readable standalone without inflating large chunks (`read_launch_shell()`). |
| `GPNT` | Paint metadata (`PaintMetadata` codec, optional; unused in version 1). |
| `GBRN` | The visit's `BestRunRecord` (`GT4BRN01` v1: `total_ms`, `sections`, `current_sections`; optional, sets `kFeatureGhost`). |
| `GGHO` | The visit's best-lap ghost (`GT4GHO01` v1: 1-car solo `Session` `GSNP` seed snapshot, recorded `PadRecord` frames, per-step `Session::Given`, held start inputs, recorder moment, car record, split times, `from_line`, `release_at`; optional, listed in `kGt4LargeChunks`, sets `kFeatureGhost`). |

Consistency rules a strict reader (and `probe_checkpoint` for the directory/small chunks) enforces before any
reconstruction: all six required chunks appear exactly once, optional known chunks at most once, known chunks are
version 1, unknown mandatory chunks are rejected; the context's tick is the snapshot's tick is the prefix's frame
count; the step rate is 50 or 60 Hz and agrees across `GCTX`, `SGLB` (and `GTID` when set); the race hash pinned in
`GCTX` is the snapshot's hash is the hash recomputed over the snapshot's canonical sections; the launch shell's entry
count is the car count.

## The exact snapshot (GSNP / GT4ESNAP)

The whole deterministic state of the race at the tick, as detached plain data: no host pointers, callbacks, course
references, transient output buffers or presentation state outside the completed-tick race interface. Encoding is
logical, fixed-width little-endian — never a copy of object memory — so it is stable across hosts, compilers and
endianness.

The payload: magic `GT4ESNAP`, schema 1, section count 8, the checkpoint tick, the race hash, the car count, feature
flags; then the sections in fixed order, each framed as tag, schema version 1, reserved zero, byte length, payload:

| Section | What it carries |
| ------- | --------------- |
| `SGLB` | The session's counters and switches: steps and run steps, the countdown, the hold, both random streams (the flaps' `0x874D50` and the VU0 random's `r`), pylons hit, the active steering's switch, the crossings switch, the step fraction pending, the course kind and road byte, the loose flag, the release and step-rate validation echoes (GT4 rules, Japan, Simplified Chinese, 50 vs 60 Hz), the hit rules (`rules::HitRules`) and the aid block's race constants (`rules::AidRace` — its start speed is rewritten every step of a rolling start's run-up, so it is race state, not setup). |
| `SCAR` | Per car, in car order: the engine's mirror of the record (sparse by the engine's car field schema: ordinal, type, width, bits, ordinals ascending), Gran Turismo 4's own part of the record (`sim/record.h`'s Extra, positional in its schema's visitation order — the same template writes and reads — plus what the schema does not reach: the camera follower `feel.view`, the conductor pad bytes `feel.pad`, the steering force's record `force`), the session's per-car state (`Session::Extra`: the distance hint, the wheel ground records, the contact of the last step), the pad mail, the wheel options, the pit box and line headings when held, the pit-by-caller flag, the start counter, the rolling start's pace, the backward crossings, the entry's equipment as the race has it now, and the completed tick's published `race::CarState` whole: body pose and velocity, controls and lamps, every wheel state, flaps and speed parts, course distance and lap, contact and landing records, view jolt/nod echoes, accelerations, and the rolling-start flag. |
| `SPRM` | Per car: the parameter block, whole — the `0x1100` bytes, the base, the built down-shift speed. A pit stop's tire change rewrites the block; it is race state. |
| `SBOD` | Per car: the collision body, whole — the sweep state, the committed pose and velocity, the hit records. |
| `SAID` | The computer drivers (empty for a race without one — a checkpoint refuses the stand-in simulation). The field's bookkeeping (the hold count, the spreads' switch, the steps, the race clock, the rubber band, the speed limits); per car, driven or not: the place, the proximity pass's results, the pit lane and tire marks, the filters the field keeps where the cars do not give them, the time scale; then every driven car's driver object whole — the plan, the traffic state, the random draws, the B-spec pace and the 0x40 bytes of the driver's record of the race (its experience). Prologue's driver record is not here: a checkpoint refuses Prologue, so it is the initial record on both sides. The incidents' bookkeeping never decides a step and is not serialized. |
| `SPIT` | The pit stops (empty without them): per car the pit record whole, the distance and lap bookkeeping, the stops' count and the last four stops' records, the player's choice pending, the B-spec wait's outcome. The message times are the program's constant table and the stop line the course's — rederived with the race. |
| `SFLW` | The race's flow: the start's signal and hold, the clock and whether it runs, every car's crossings, times, marks and finish, the order, a free practice's list, the finishers' count. |
| `SWLD` | The race world's bookkeeping beside the simulation (app/race_world.cpp fills it): each driven car's B-spec pace and overtake, the computer-player switch, the per-car end marks, the pace and pit bookkeeping, the visit's oil milestone, the license cones' and boards' bodies whole (`race::GadgetBodies::Body` — GT4's license tests grade them), the gadget hit count, a mod course's weather clock in race steps. |

The published `race::CarState` is canonical race state even though much of it can also be derived at a step's end:
the drivers read it before the next publish (course distance, laps, positions, speed and wheel contact/materials),
`lap` and `course_v` persist when no checkpoint pair holds the car, direct writes happen outside publish, and
republishing is not pure because it advances wheel-spin, airborne, rest-drop and course-distance accumulators. It is
therefore serialized whole rather than reconstructed at install.

Validation echoes (the step rate, the release) are serialized where the state lives and checked at install against
the rebuilt race: a checkpoint never papers over a mismatch.

### The race hash

`gt4_race_hash`: FNV-1a (64-bit) over the canonical section frames — tag, schema, reserved, length, payload — in
order, before compression. Compression-independent, host-independent. It catches drift in fuel, wear, the parameter
blocks, pit timers, B-spec experience, the drivers' random draws and the flow's counters alike. Pinned in `GCTX` and
in the `GSNP` header; verified at write, at parse, and against the reconstructed race at restore.

## The launch shell (GLCH version 1) and career contract

How the race was asked for, what the race screen counts beyond the exact state, and the saved game the race belongs
to (`sim/suspend_chunks.h` `LaunchShell`, versioned as a whole). A resume starts the race through the same launch as
the race it was and settles the launch's choices from this chunk, so the finish goes the way of any finish: result,
prize, mileage, wear, records.

For career-linked races (`race/suspend_career.cpp`: any GT Mode sequence, or an arcade race driven in a garage car;
Quick race is never career-linked):

- `career_sha256()` hashes a layout-normalized canonical `Layout::Us` (`0x3A080`) payload (domain `GT4CAREER1\0`,
  so US/Europe and Japan saves share the same hash shape) plus garage header `money`, garage slot identities, the
  suspended race's own `0x4B8` `CarRecord`, `race_units` + matching `mod_race_units` entry, non-zero `course_record`
  B-spec marks (`+0x228`), `machine_record`, `license_record`, and the championship block.
- Arcade-only state is excluded (`garage_serial`, available cars/courses, favorites, presents, used-car week/sold,
  options/controllers/LAN/menu context, other garage cars' records/odometers, and `course_record` arcade rankings),
  so arcade progress in between neither blocks resuming a GT Mode race nor is undone by it.
- Unsaved in-memory career changes since the save on disk travel in a strict `GT4CDLT1` v1 delta. Capture proves the
  delta reproduces `capture_live_career_sha256` from disk (and refuses capture rather than downgrading a career race).
  Restore verifies disk matches `base_career_sha256`, applies the delta onto a temporary `GameState` retaining current
  arcade-only progress from disk, proves `capture_live_career_sha256`, and only then commits into `live`.

## The log's continuation

A resume does not start a new log: the race's own goes on. `race::LogWriter::resume_from` takes the canonical prefix's
bytes and its count of steps over — validated by a sweep of the whole stream that counts its steps and rebuilds the
inputs its last step left each car with — so the first step after the resume delta-encodes exactly as the writer that
never stopped would have encoded it, and the record of the resumed race is the uninterrupted one bit for bit. The
sweep also collects the operations that rewrote the race's setup between steps (SetPlayer, SetEquipment, SetCondition,
SetBspecBook): their live effects the snapshot restores, but the next restart seeds from what they wrote, so the
restore applies them over the restart's seeds in their order — after what the race was built from is frozen, never
into it. At the capture the live log is itself swept and the reconstruction compared against the writer's state: a
checkpoint is written only of a log that sweeps back to the state its writer is in.

## Live wiring and UX

- **Capture & restore:** `app/race_world.cpp` fills/reads `SWLD`; `app/screen_race.cpp` assembles `GT4SUSP1`
  (`GTID`/`GCTX`/`GRCP`/`GSNP`/`GRTX`/`GLCH`, optional `GBRN`/`GGHO`, `build_suspend_identity()`,
  `suspend_display_text()`, `fill_career_capture()`) and validates every install by re-capturing and checking the
  pinned `snapshot_hash`. `GT4R_SUSPEND_CHECK=<capture step>,<run steps>` with `GT4R_RACE` compares per-step car
  pose/velocity and final completed-tick `snapshot_hash` against the uninterrupted run bit for bit.
- **Replacement-shell resume:** `make_suspended_race_screen()` (and `make_resumed_game_screen()` for career-linked
  runs) constructs a fresh `RaceScreen` from `GLCH`, installs `GRCP`/`GSNP`/`GBRN`/`GGHO` paused at tick `T`, and
  finishes through the normal `report_result()` / `enter_quick()` / `leave_to_menus()` pipeline.
- **Player entry points (`app/screen_suspended.cpp`, `app/screen_hub.cpp`, `app/screen_menu_viewer.cpp`):**
  - Home **Resume race** page lists valid runs per disc (newest first, manual wins ties), supports **Resume** and
    two-press **Delete**, and reports failures in non-technical language.
  - Title screen (`arcade`/`TopRoot`) shows a touch-safe **Resume race** button when a suspended run exists.
  - Launching a career-advancing race while a resumable suspended race exists opens `SuspendPrompt` (**Resume** /
    **Start new race** / **Cancel**), reading only `GLCH`
    (`read_launch_shell()`) so checking never inflates large chunks.
- **Pause & lifecycle:** Pause **Exit** opens **Exit race?** (**SUSPEND & EXIT** / **EXIT** / **CANCEL**) in place of the
  game's own Exit confirmation (`CONFIRMEXIT` answers 0 for a race that can be suspended), so Exit asks once, with a
  **Replace your suspended race?** confirmation when `manual_holds_other()` is true. Manual saves write `zstd` level 3 to
  the manual slot, clear the run's older background save, and exit without posting a result (staying paused on failure
  without touching any prior save). Backgrounding (`SDL_EVENT_WILL_ENTER_BACKGROUND` /
  `SDL_EVENT_DID_ENTER_BACKGROUND`) and desktop close (`SDL_EVENT_QUIT`) perform one quiet best-effort `zlib` level 1
  save per `BackgroundSuspendEpisode` into the separate background slot (reset on `SDL_EVENT_DID_ENTER_FOREGROUND`).
  Explicit **EXIT**, **RETRY**, and finishing a race clear the run's saves via `end_suspended_run()`.

## What a checkpoint never holds

- GT4 Prologue races, online races, two-player split-screen races, demos and attract modes, the Replay Theater,
  Analyzer playback, finished runs: refused at capture.
- Presentation state outside the canonical race interface: the monitor's speed, the camera mode, the HUD. The snapshot
  is the race, not the showing of it; `race::CarState` is serialized because the race and its drivers consume it.
- Host pointers, object memory, the course's or program's tables: rederived with the race and verified by the hash.

## Files and limits

`<user data>/suspend/[<disc key>/]race.gt4suspend` for the manual slot, `background.gt4suspend` for the background
capture, isolated per disc key (path traversal rejected, `race/suspend_saves.cpp`). Writes are atomic (`.tmp` write,
close, backup `.bak` rotation, rename, read-back verification), with generation flooring and corrupt-file quarantine.

Known limits of this version:

- GT4 Prologue, online races, 2P split-screen, demos/attract playback, Replay Theater, and Analyzer remain excluded.
- In GT Mode, the game's own Strobe pause exit confirmation runs before our **Exit race?** dialog (**SUSPEND & EXIT** /
  **EXIT** / **CANCEL**).
- Verified with `GT4R_DISC` on `SCUS_973.28 v1.01` and `SCUS_973.28 v2.00` (`suspend_live_capture_install` and
  `GT4R_SUSPEND_CHECK` plain, B-spec, start hold, and `pit=1` before/after first crossing all pass bit-for-bit);
  full menu-driven GT Mode/championship/license resume and Android lifecycle backgrounding remain pending.
- Opt-in synthetic endurance benchmark (`GT4R_SUSPEND_BENCH=full ./build/gt4r_tests suspend_endurance_benchmark`,
  6 cars with continuous player input and varied AI inputs every 6 ticks, measured on a `Debug` build):
  - `10 min` (`36,000` ticks): raw `3.66 MiB`, `zstd-3` `0.40 MiB` (`175.9 ms` write, `141.2 ms` read), `zlib-1`
    `0.57 MiB` (`157.3 ms` write, `136.1 ms` read), `sweep 27.6 ms`, `probe 0.10 ms`, `GLCH 0.03 ms`.
  - `1 h` (`216,000` ticks): raw `21.93 MiB`, `zstd-3` `2.39 MiB` (`362.0 ms` write, `203.1 ms` read), `zlib-1`
    `3.40 MiB` (`250.7 ms` write, `170.7 ms` read), `sweep 165.8 ms`, `probe 0.08 ms`, `GLCH 0.03 ms`.
  - `24 h` (`5,184,000` ticks): raw `526.42 MiB` (`sweep 4046.4 ms`) **exceeds the shared engine's
    `kMaxLargeChunkBytes = 64 MiB` decoded-chunk cap** (reached around ~2.9 h in this synthetic churn model). Supporting
    full 24-hour endurance checkpoints requires a follow-up (segmented `GRCP` chunks or raising the engine's cap); on-disk
    compressed size would remain well below `kMaxContainerBytes = 256 MiB` at the ~9.2x `zstd-3` ratio observed at 1 h.
