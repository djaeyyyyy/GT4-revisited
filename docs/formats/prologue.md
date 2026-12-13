# Gran Turismo 4 Prologue

Gran Turismo 4 Prologue (Japan, SCPS-15055 v1.01) is a build between Gran Turismo 3 and Gran
Turismo 4: Gran Turismo 4's file names, database files and scripts next to Gran Turismo 3's
cars, roads, drivers' lines and physics tables. This page says what each format is, against the
shared engine's (Gran Turismo 3's) and this repository's (Gran Turismo 4's), and how Prologue's
are read. Code: `src/gt4r/formats/db/specdb_prologue.*`, `src/gt4r/formats/course/runway_gtrw.*`,
`ai_line_course.*`, `src/gt4r/sim/program_prologue.*`, `src/gt4r/race/car_visual_prologue.cpp`,
`src/gt4r/menu/prologue_natives.cpp`, `src/gt4r/app/race_hud_prologue.*`; `gt4tool prologue <disc>
program | survey | drivers | hud | strobe <path>`; tests `tests/test_prologue.cpp`, `tests/test_prologue_menus.cpp`.

## The disc

One layer, one `GT4.VOL` read from its front table (2,592 files; [../FORMATS.md](../FORMATS.md)).
By folder: `sound/` 1,121, `car/` 416, `projects/` 335, `specdb/` 192, `replay/` 122, `bgm/` 70,
`crs/` 62, `narration/` 59, `script/` 46, `tire/` 42, `mpeg/` 31, `rtext/` 24, `config/` 23,
`menu/` 10, `race/` 9; `character/` holds three `Rdl0` driver files.

| What | Prologue | Gran Turismo 3 | Gran Turismo 4 |
|---|---|---|---|
| Car database | `specdb/GT4_PROLOGUE1000/`: 42 `GTDB` tables stored plain, `GTID` labels, `GTST` strings | `paramdb` (`GTAR` of `GTDT`) | 79 `GTDB` tables, packed |
| Courses | `crs/<name>`, 62 files: 46 in the 64-slot table (45 with `MDLS` scenery, `L_newyork4` with `GTM1`), 16 in Gran Turismo 3's 48-slot table with `GTM1` scenery | 48 slots, `GTM1` | 64 slots, `MDLS` |
| Road | `GTRW` (version 9) in slot 28, all 62 | `GTRW` slot 28 | `RNW4` slot 55 |
| Drivers' lines | the course's slot 31 (Gran Turismo 3's line section, version 8): all 62 files | slot 31 | `crs/<name>.ad` |
| Driver sets | the course's slots 37 .. 40, 0x40 bytes each: 57 files (not `mini`, `nurburgring`, the three `ss_` photo stages) | slots 37 .. 40 | `.ad` slots 2 .. 5 |
| Replay cameras | `REP4` slots 44 .. 46, 48 (46 files); `GTRC` slots 34, 41, 42 (62) | `GTRC` slot 34 | `REP4` |
| Cars | `car/lod/<model>`, `car/menu/<model>`: 204 each in Gran Turismo 3's car file (`GTCI`, `GTM1` body, `GTTR` tire picture, `GTTW` wheel); one (`pdi_0001`) `CAR4` with a `.pat`; no `wheel/` folder | the same layout | `CAR4` + `Pat0` |
| Tires | `tire/` 42 `GTTR` | | |
| Engine sounds | `ENGN` in `sound/engine` (307), `normal0..3` (211, 55, 57, 80), `turbo0..3` (108, 86, 89, 120) | `ENGN` | `ENGN` |
| Banks, effects | `INST` (4), `GTSE` (2), `music/jp/bgmmid.{inf,ins,sqt}` ([sound.md](sound.md)) | | |
| Menus | `ADCH` scripts, text layouts, `gpb0` pictures, `RT02` text, Gran Turismo 3's `FT01` fonts ([menu.md](menu.md)) | | the same, newer versions |

`gt4tool prologue <disc> survey` prints these counts from the disc.

### The Traditional Chinese release (SCAJ-20066 v1.00)

Its own program and 2,797 files. Elsewhere on this page the addresses are SCPS-15055 v1.01's.

- **Region**: the program's is "tw" (0x475400), its language TW, its card folder "BI" + "SCAJ-20066" (0x475408, 0x475420).
- **Program**: load 0x100000, entry 0x106950, 3,841,324 bytes. The five routines that tell the build have the same code at
  0x32B1F0, 0x32B898, 0x32B908, 0x32DCB0 and 0x32E0F0. Its tables are v1.01's values at other places, v1.01's address less 0xDFA70
  (0x5031D8 .. 0x506720), 0xF3830 (the race display's 0x5711C0) or 0xF3820 (0x571C78 .. 0x573A98): 17 of 17 equal but for the
  addresses in them, and the license tests' rules 36 of 36 (`PrologueProgram::at`). The pass codes' key is at 0x478160, the switch
  buttons' colors are made by 0x236878 (the objects from 0x609618).
- **Database**: the disc has Japan's `specdb/GT4_PROLOGUE1000/` and its own `specdb/GT4_PROLOGUE_TW1000/` (45 tables: with
  `CAR_NAME_big5`, `CAR_VARIATION_big5`, `COURSE_NAME_big5`), and `config/config-prologue.adc` takes its own for the region "tw".
  The texts are UTF-8 (`big5` is only the names' word for the language); the cars' names are in Latin letters.
- **Files by language**: `projects/*/TW`, `rtext/TW.rt2`, `rtext/raceTW.rt2`, `race/TW/display/display.imgs`, `font/big5.kf` with
  Japan's `font/system.fnt`, and the race movies `menu/TW/*.strb` (0x2C7888: `menu/<name>` for Japanese, else
  `menu/<language>/<name>`). The recorded runs are `replay/JP/` here too (0x477CC8).
- ✔ The 46 lessons' recordings end as on Japan's disc, each at its recorded time but for lessons 2, 3, 26 and 36.
- ❓ The interpreter has no address map for this program, so its step is not compared with ours routine by routine.

## The car database ✅

`specdb/GT4_PROLOGUE1000/` has Gran Turismo 4's files: a `.dbt` table, an `.idi` label list per
table, `japanese_StrDB.sdb`, `american_StrDB.sdb`, `UnistrDB.sdb`, and `RACES/<16 hex digits>`
(the events' opponents). The program's loader is 0x4070E0 (the folder name and `SpecDB_Version`).

**Tables stored plain.** `"GTDB"`, u32 flags (0x80000; 0x80002 on the name and paint tables: bit 0
clear, where Gran Turismo 4's packed tables have it set), u32 rows, u32 row size, then
`{u32 id, u32 offset}[rows]` by id and the rows, each at its offset from the end of that list
(the offsets step by the row size rounded up past the next multiple of 8). Every row of the 42
tables reads (3,857).

**Table ids** are Gran Turismo 4's up to 26 (`REARTIRE`); Prologue has no `NOS`, `SUPERCHARGER`,
`WHEEL` or `WING`, so its 27 .. 38 are Gran Turismo 4's 31 .. 42 (`TIRESIZE` .. `VARIATION`). The
ids in the label lists, in the rows' `{row, table}` pairs and in the opponents' files are
Prologue's; an opponents' file is named by table 31 (`RACES/0000001F<row>`).

**One paint table for every language**: `VARIATION` (1,054 rows x 39), labelled `<model>_<n>`.
`CAR_VARIATION_<language>` has a row per paint of a car, each `{VARIATION row, table 38}`.

**The columns.** They are read where the program's spec builder (0x404620, a helper per part
in the order brake, brake controller, steer, chassis, engine, drivetrain, gear, suspension,
differential, front and rear tire, lightweight, racing modify, the engine parts, ASCC, TCSC)
reads them, and matched with Gran Turismo 4's on the 60 cars both discs have. Gran Turismo 4's
column ← Prologue's:

| Table (Prologue / GT4 bytes) | Columns |
|---|---|
| `BRAKE` (8 / 6), `BRAKECONTROLLER` (13 / 11), `ASCC` (27 / 25), `TCSC` (12 / 10), `CLUTCH` (10 / 8), `LSD` (29 / 27) | every column two bytes on (Prologue's rows start with five bytes the builder does not read, Gran Turismo 4's with three) |
| `STEER` (42 / 38) | four bytes on: the curves at +0x05, +0x11, +0x1D, the lock at +0x29 |
| `CHASSIS` (23 / 37) | +0x00 .. +0x11 the same; GT4 +0x1A .. +0x1E ← +0x12 .. +0x16 (front weight +0x14, yaw byte +0x15, center of gravity +0x16); GT4 +0x12 .. +0x19 (the widths across the tires, the wheel tops) are not in Prologue's table: made from the car's tread (`RACINGMODIFY`) and tire (width across = tread + tire width, wheel top = tire diameter) ❓ judged; GT4 +0x1F .. +0x24 none |
| `ENGINE` (90 / 113) | +0x00 .. +0x17 the texts; GT4 +0x18 .. +0x1D (sound, PS, torque) ← +0x1C; a 16-point curve (GT4: 24) ← +0x22; GT4 +0x4E .. +0x54 (limits, idle, clutch, points) ← +0x42; the curve's speeds ← +0x49 (16); GT4 +0x6F the output factor ← +0x59; GT4 +0x6D, +0x6E none |
| `DRIVETRAIN` (23 / 21) | GT4 +0x00 .. +0x0B ← +0x04; GT4 +0x0E .. +0x14 (drive, four wheel drive, torque split) ← +0x10 |
| `GEAR` (33 / 45) | seven gears ← +0x04 (GT4: eleven); reverse and the final drive's range ← +0x12; GT4 +0x22 .. +0x28 (kind, count, slider) ← +0x1A; no second reduction |
| `SUSPENSION` (112 / 111) | the ride heights ← +0x04; GT4 +0x0C .. +0x6D ← +0x0E; GT4 +0x6E none |
| `RACINGMODIFY` (52 / 29) | GT4 +0x00 .. +0x17 ← +0x1C (Prologue's first 0x1C bytes are not read by its builder); no part that changes with speed |
| `TURBINEKIT` (18), `TIRESIZE` (4), `TIRECOMPOUND` (90), `DEFAULT_PARTS` (208), `DEFAULT_PARAM` (37), `ENEMY_CARS` (24) | the same columns (`TIRESIZE` +0x02: the rim in inches, which Gran Turismo 4's readers take below 61) |
| `MUFFLER` (9 / 7) | GT4 +0x00 .. +0x03 ← +0x04; the sound's variant +0x06 ← +0x08 |
| `FRONTTIRE` / `REARTIRE` (61 / 59, 57) | the seven parts as they are; GT4 front +0x38 (price, u16) ← +0x38, the kind ← +0x3C |
| `TIREFORCEVOL` (13 / 18) | surfaces 0 .. 9 the same; the wet variants of 0, 1, 9 (Gran Turismo 3's surfaces 12, 13, 14) at GT4's +0x0A, +0x0C, +0x0B; none of 10 .. 14 (the builder's default) |
| `GENERIC_CAR` (13 / 24) | the car's parts as sold (+0x00); nothing of its price, year, makers and kinds |
| `CAR_NAME_<language>` (8 / 16) | the name (GT4 +0x00, +0x04, +0x08), the short name (+0x0C ← +0x04) |
| `VARIATION` (39 / 52) | +0x00 .. +0x26: the texts, the body's box, the color |
| `COURSE` (9 / 22) | +0x00 .. +0x07 the texts; the surface GT4 +0x10 ← +0x08 |
| `RACE` (98 / 151) | the course {row, table}; the grid GT4 +0x3E ← +0x22 and the computer drivers' columns GT4 +0x4B .. +0x73 ← +0x31 .. +0x57, +0x5A, +0x5B, where the race's copy of a row reads them (GT4 0x35E108, Prologue 0x3C5978); the laps GT4 +0x43 ← +0x29; a race's and test's rules GT4 +0x44 (the kind) ← +0x2A, +0x75 (cones) ← +0x5B, +0x86 ← +0x12, +0x87 (time limit) ← +0x14, +0x88 (a hit's penalty in seconds) ← +0x1A, +0x8A (wall limit) ← +0x16, +0x8B (car limit) ← +0x18 (u16, their low bytes); the gold, silver and bronze times GT4 +0x76 .. +0x7B ← +0x5C .. +0x61 (minutes, seconds) and GT4 +0x1A .. +0x1F ← +0x0C .. +0x11 (u16 ms), as 0x409B70 / 0x409BB0 / 0x409BF0 read them (all 0: none; on the license tests +0x5A is the test's number); ❓ the rest |

Values that both discs have but changed between them (Prologue's are kept): brake torques, the
yaw byte (Prologue's is 1.4 to 1.7 times Gran Turismo 4's), the suspension's travel, bump stops
and unsprung mass, some gear ratios.

**What it gives.** 83 cars, every one named (Japanese and American), with its model on the disc
and a car spec that builds; every engine's sound file is on the disc; 64 courses; 105 events
(46 license tests `l0p0001` .. `l0p0046`, the `gt4p_*` races) with their opponents.

## Courses ✅

The 64-slot files have Gran Turismo 4's slot roles where they have the sections (scenery `MDLS`,
`Vls0`, `GTFX`, `BLBd`, `Env0`, `GTCM`, `CRSS`, `REP4`, `GDGT` in slot 47); the 48-slot files are
Gran Turismo 3's courses. On every Prologue course slot 28 is the road (`GTRW`), 31 the drivers'
lines, 37 .. 40 the driver sets, as on Gran Turismo 3's: Gran Turismo 4's lamp glow meshes and
effect pictures (its slots 37 .. 40) are not there.

**The picture as drawn.** Prologue's race puts no correction on its finished picture: the program has no screen
settings (no `race_color_correction` record, no Screen Settings page), no reader of `Env0`'s own grade (+0x980 ..
+0x994, which Gran Turismo 4 reads at 0x33F70C with its most of 235), no correction tables (Gran Turismo 4's 0x4A8CB8
and its 1 / 255 step), and no glow filter (none of `Env0` +0x1754, +0x175C, +0x1764 is read; no 781.22, the picture's
diagonal). The files still carry them: `ss_nanzenji`'s grade (gammas 0.5, black 0, white 0.85) and `ss_sanmarco`'s glow.
Ours (`screen_race.cpp` `render`, `RaceWorld`): on Prologue's disc neither the screen settings, a course's grade nor
its glow filter. ✔ Against the original's Tsukuba grid shot (14-prologue): the road's and the sky's levels closer to
ours without a correction (road 49 against 62; with the +3 of a new Gran Turismo 4 game 77).

**The road** reads with the shared engine's `GTRW` reader and is presented as a `Runway`
(`runway_from_gtrw`): the segments' vertices and triangles in one list (at most 60,135
vertices and 55,147 triangles, Laguna Seca and the Nürburgring), the material as the
triangle's material and the flags (0x01 pit lane, 0x02 wet) as its flags byte, as in `RNW4`;
the vertices' two light values (u16 / 65535) as its bytes / 255 and / 127; the checkpoint lines
with left and right as a driver sees them (right less left is (dir z, -dir x) when the travel is
-dir), at the road's height; the start grid with the heading as Gran Turismo 4's (Gran Turismo 3's
yaw: the direction (sin, cos) of it); the wall points as they are (the last point's tag is
-count, which the wall reader closes back to the first). A lookup tree is made over the
triangles: x and z split by turns at the median of the triangles' centres, a leaf listing every
triangle whose box meets it, about 32 a leaf.

Checked (`tests/test_prologue.cpp`, `gt4tool road`): all 62 roads read; all 287 grid places
are over the road; every triangle is found in its cell; the first place faces along the
checkpoints on 55 courses (the three gymkhanas' and Laguna Seca's face against their order, Las
Vegas's lies before the first checkpoint, two photo stages have 3 and 8 checkpoints).

**The flags, people and color animations** are stepped by one routine (0x2CF920 in SCAJ-20066: the clock, then each set's colors
and tick scripts), called by the race's step (0x2A4350) without asking about the start's hold: they run through
the countdown, as Gran Turismo 4's ([course.md](course.md) "When they run").

## The drivers ✅

No `.ad` files: the computer drivers read the course file's slot 31 (Gran Turismo 3's line
section, the older layout Gran Turismo 4's reader already takes from 17 of its `.ad` files) and
slots 37 .. 40 (0x40 bytes; Gran Turismo 4's sets begin with the same 27 bytes, its later bytes
are 0 here). All 62 files have lines, 57 the four sets (`gt4tool prologue <disc> drivers`); Laguna Seca, the photo
stages and `test2` carry another road's lines (the same counts as other files), as some of the
Concept discs' development courses do. How the race prepares and drives them: "The computer drivers" below.

## Cars ✅ (race view)

A Gran Turismo 3 car file is decoded by the shared engine's car reader and cut into the race
view's pieces: the body (lamps unlit and lit), and each wheel with its tire moved back into the
wheel's own frame (units of the rim's radius, a left wheel with its face at x = 0), so they turn
and steer as Gran Turismo 4's. The paint is the body's paint variant (`VARIATION` +0x04 less 1).
One car (`toyt0030`, the `mtr_gmv_04`) names its info block `CIF0` for `GTCI`; the reader reads
nothing else of the block, so it is taken under the other name.

**Shadows and lamps.** The body model's extra nodes are the shadows, as on Gran Turismo 3's cars:
node 1 the body's shape thrown along the light, node 6 the shadow under the car, node 5 the
headlamps' light on the road (the shared engine's race takes the same three). They are drawn by
the race view's shadow pass with the course's look; their y = 0 is the road (Gran Turismo 4's
models' is the ride height), so the thrown shape is sheared from the road up. The lamps are the
info block's three lists (`gt3r::race::CarLampSet`). The glows' meshes are the disc's `race/flare.bin` (0x2BC960 in
SCAJ-20066; a disc and three rays, the six-point star), the courses' slot 37 being a driver set here. Pictures: `~/gt4re-out/prologue/r4/v1.png`.
**Brake parts** ✔ (`race/brake.bin`, 45,488 bytes, loaded by 0x4126B8 into [0x50573C]): Gran Turismo 3's file and rule, drawn by
Prologue's own copy of Gran Turismo 3's tire packet (RaceTirePacket, vtable 0x53ADA0): the rotor 0x4130C8 (the same constants as
Gran Turismo 3's 0x2227E0), the caliper 0x413588 (Gran Turismo 3's 0x222CE0: 5 mm outward, the corners turned by the record's
angle), the glow's square 0x414530 (1 mm outward; drawn when the rotor's flag bit 0 is set, RaceTirePacket::vf5 0x4141E0, with
the file's glow picture, vf3 0x414008), each wheel's level by its size on screen 0x412918 (0 over 0.09, 1 over 0.03, 2 over
0.001, else 3; the parts on levels 0 and 1; `race::prologue_wheel_detail`). The info block's two records (+0x14 front, +0x28 rear) choose the pictures and
place them (the shared engine's `brake_model.*`, its "Brake parts (races)"). Every one of the disc's 82 Gran Turismo 3 car files
has both axles' parts; 149 axles a caliper, 150 a glowing rotor (test `disc_prologue_brake_parts`). Ours: the shared engine's
parts in each wheel's frame (`CarVisual::build_gt3`), drawn while the eye is outboard of the wheel's face on levels 0 and 1, the
glow at FIX = 128 x heat^2 x the course's gain (🔎 the gain the race gives Gran Turismo 4's cars, Env0 +0x4C / +0x38: Prologue's
own source of it not followed). Picture: `~/gt4re-out/prologue8/shots/cmpwb.png` (the Impreza's front wheel without and with).
**Levels of detail** ✔: Gran Turismo 4's rule ([model.md](model.md)) at Prologue's addresses. The body's callback 0x40EDD8 (v > T: 0,
v > 0.33 T: 1, else 2, or the level given); the cars' pass `RacePS2Base::vf73` 0x37F730 sets T from the course's Env0 +0x54
(200 on 33 of the 62 files, 220 on 29), half of it for the car the camera follows (`CameraManager::vf20` 0x3D08A8), and
gives level -1 in the race view (vf67), 2 in the mirror (vf78 0x380638); a wet road's cars have 2 (vf74 0x3801E8). The size is
K x 3.0 / depth of the model's origin (0x411338), and **K is Gran Turismo 3's, one unit's width on screen at depth 1**
(0x4122C8), where Gran Turismo 4 takes the height x 10 / 7. Ours: K = 320 / tan(A / 2), A the race view's lens across a 4:3
picture; with the chase view's 540.9 another car is at level 0 to 8.1 m and level 1 to 24.6 m (T 200), or 7.4 and 22.4 m
(T 220), the followed car twice as far. 🔎 K is not measured in the original. The wheels are models of their own at every level
(Gran Turismo 4's far level draws them as the body's shapes); ours stay at their second level beyond it.
**Showroom wheels in races** (ours, [model.md](model.md)): the nearest level's rims and tires are those of the car's showroom file
(`car/menu/<model>`, its `GTTW` and `GTTR`), built by the shared engine (`CarModelOptions::showroom_car`; `race::gt3_near_wheels`)
and drawn as Gran Turismo 4's are, blurred as they turn; the farther levels keep the race's. They keep their own colors: the
race wheel's colors are not laid over them as they are over Gran Turismo 4's (`race/rim_texture_transfer.h`). A rim has about 1,610 triangles for the race's
153. The brake parts are moved in behind a rim deeper than the race's (`brake_record_behind_rim`). `toyt0030`'s showroom file
has no wheels: it keeps the race's.
**Camera mounts** ✔: the info block's +0x68 count and +0x6C offset, 0x40 bytes each (20 on every car looked at), their first 0x20
bytes Gran Turismo 4's mount record (the place with x to the left (so mount 6 looks at the car; Gran Turismo 4's the same, [camera.md](camera.md)), y down and z forward, pitch, yaw, roll in degrees, the lens 1.4352, the
flags: mount 0 the in-car view 0xD, 1 the chase view 0xA, 2 unused, 3 .. the replay's on-board places 0xF); the program's
camera system reads them so (0x3D2BF8: a mount chosen by its flags, bit 1 the car drawn; CameraOnBoard 0x3D24D8: the place of
mount n from mount 3 on, else its own table 0x572078). The x is to the car's left: the program moves the view by the place as
stored and then turns it by the yaw (0x3D2750, Gran Turismo 4's 0x37B580 the same), which puts the eye on the side opposite to the
one a positive yaw turns toward. The places that come in pairs look in at the car only so (alfa0001: 14 / 15 at x 1.27 / -1.27,
yaw 23 / -23; 16 / 17 at x 1.27 / -1.27, yaw 157 / -157; mount 6 at x -0.89, 3.68 m ahead, yaw 202), and a held Right puts on
mount 11, yaw 90 (0x5046D0). Pitch, yaw and roll turn as Gran Turismo 4's do. Mount 0's x is 0 on all of the disc's 208 car files
but hond0014's (-0.16). Ours: `CarVisual::mounts()` from them. The in-car view at Tsukuba's grid
against the original's (`14-prologue/19_start_banner_nose_view.png`): the stand, the lights and the grid's lines in the same
places (`~/gt4re-out/prologue8/shots/m_cmp.png`). The car's shadows go with its body, as for GT4's cars ([camera.md](camera.md) "In-car view"): the
in-car view's own car has none (the original's grid shows none; with mount 0's place ours showed its front edge).
The menus' 3D car (car faces) takes these files too.

## The program ✅ recognized, ✔ tables as values

`CORE.GT4`: load 0x100000, entry 0x106A98, 4,901,192 bytes; 13,831 functions, 510 classes with
run-time type names (`analyze.py --text-end 0x4FC12C`). Gran Turismo 4's `sim::Program` does not
take it; the build is recognized by the hashes of five routines (`PrologueProgram`): the spec
builder 0x404620 and two of its helpers, the database's loader 0x4070E0, a part's row by id
0x407520. Its car spec is Gran Turismo 3's layout: the builder starts the engine factors at +0xA4
(1000) and +0xA6 (100); the chassis helper writes the length +0x1A, wheelbase +0x24, weight
+0x2A, front weight +0x2C, yaw +0x2E, center of gravity +0x31, grips +0x36 / +0x37 (+124).

The shared engine's locator finds none of Gran Turismo 3's routines in it (another compiler).
Its own tables, at fixed places in the recognized build, each addressed by the routine named:

| Table (Gran Turismo 3's) | Prologue | Addressed by | Bytes equal to GT3's |
|---|---|---|---|
| the static physics block (0x120) | 0x503208 | 26 routines (0x3764E0, 0x3B3748, ...) | 221 of 288 |
| the AI driver parameter sets (0x60) | 0x5065B0 | 0x427424 | 93 of 96 |
| the AI line loading order | 0x5066E8 | 0x429340 | 8 of 8 |
| the spec's lock curve default | 0x571C78 | 0x3B3CA0 | 16 of 16 |
| the spec's tire curve B default | 0x503E18 | 0x3B3E9C | 14 of 14 |
| the spec's surface classes | 0x571C88 | 0x3B3DDC | 16 of 16 |
| the differential type letters | 0x504AD0 | 0x3DF0E0 | 8 of 8 |
| the machine test sectors | 0x503E68 | 0x3B511C | 16 of 16 |
| the tire effect parameters | 0x503EA0 | 0x3B98A8 | 87 of 88 |

They are the only tables of the shared engine's race core when a session runs on Prologue's disc (`exact_bridge`
`core_program`): the core's others stay 0, none of Gran Turismo 3's (Prologue's step reads its own, `rules_prologue.h`; every
Prologue test and the demonstrations are the same with the others filled with a marker byte). The controller settings are at 0x504950 (Gran Turismo 4's 0x622110 layout ❓ checked only for the row; the input
phase 0x3DEDE0 reads the steering prefilter row at +0x70, the automatic shift 0x3CD6B8 its +0x08 .. +0x0B); not located (no reader in a Prologue session; 0 in the core's): the core's surface classes, soft materials, gear
kinds, stick curve, tire effect kinds and scales.
`gt4tool prologue <disc> program` prints the build's routines, these tables and, for each table
not located, the place in the data most like Gran Turismo 3's values.

**Its tables as values** (`sim/program_tables_prologue.*`, `program_tables_prologue_values.inc`): every area of the program that
GT4R reads on a Prologue disc, 17 areas, 3,812 bytes (the demonstrations' delta bases 0x5031D8, the static block 0x503208, the
special rides 0x503CB0, tire curve B / the soft materials / the machine test's sectors 0x503E18, the tire effects 0x503EA0, the
steering force's bytes 0x503F20, the wheel layouts and special rows 0x503FA8, the camber force's terms 0x504294, the flaps
0x50430C, the grid lines 0x504518, the hybrid's tables and the finish camera 0x504548, the input globals, controller settings,
the race start's constants and the effects block 0x504930, the stock tires' labels 0x505298 / 0x573A68, the computer drivers'
tables 0x506510, the race display's 0x5711C0, the spec's defaults and the view follower's gains 0x571C78), each a struct with
named fields packed into its bytes, pinned by a hash (the test `prologue_tables_values`). `sim::Program` serves them on every
Prologue disc, a recognized build or not (never Gran Turismo 4's or the shared engine's); the disc's program is compared with them
once and logged (17 of 17 equal on SCPS-15055 v1.01 and SCAJ-20066 v1.00, the test `disc_prologue_tables_equal_the_disc`); a read outside them is the
image's and logged (each 256 bytes once). The license tests' rules, which the program makes in code (0x3E1C20's switch on the
test's number, its table 0x572CC0), and the penalty's cap (the constant 0x3C5B48 loads, 50 km/h) are values too
(`prologue_lesson_rules`), the test decoding the disc's code at test time: 36 of 36 equal.

## The race step ✔

Prologue's step (0x3B7020, the conductor's car i at conductor + 0x77A8 + 0xC64 i, its parameter block at + 0xC8 + 0xEDC i,
the count at + 0x107E4) has Gran Turismo 4's phases in Gran Turismo 4's order (the same three phases Gran Turismo 3 has not,
0x3BDEC8, 0x3C3C90, 0x3C4400). Its routines are a mix: some are Gran Turismo 3's, some Gran Turismo 4's, some its own.
The session runs a Prologue car's phases in the same frame as Gran Turismo 4's (`Session::step_once`): the phases before the
input over every car (phase 4's downforce part, 0x3DBB70's end, included), then each car's driver and input, the phases to 12,
the collision step over all, phases 14 and 15, then the rest car by car; races of six cars still end to the millisecond
(`disc_prologue_demonstrations`).

**The record.** The car record is Gran Turismo 3's without the parameter block: an offset of Gran Turismo 3's record from
+0xEC0 is Prologue's + 0xEAC (the state block F at car + 0xD8, the wheels at car + 0x138 + 0xA4 w, the drive blocks at
car + 0x3C8 + 0x24 w), and from Gran Turismo 3's F + 0x39C on + 0xEA8 (4 bytes inserted after the rolling resistance; the
ground records at car + 0x614 + 0x34 w); then 0x430 bytes more to 0xC64. car + 0x10 points at the parameter block (0xEDC
bytes): Gran Turismo 3's (0xEB0) with each tire record 4 bytes longer (0x1B8; its +0x1B4 .. +0x1B6 the record's kind bytes,
Gran Turismo 4's direct slip ratio, direct lateral speed and x1da), what follows the six records 24 bytes on, and 20 more
bytes (0 in every race seen) before the wear's load terms (Gran Turismo 3's P + 0xE6C, Prologue's + 0xE98). The drive
block's +0x18 / +0x1C hold the steering offset's rate and the offset (Gran Turismo 3's: the steer angle's sine and cosine).

**The spec and the converter.** The spec builder (0x3B3998 over 0x404620, Gran Turismo 3's builder and layout, 0x3E2 bytes)
and the converter (0x3C74B8) are ported whole (`convert_prologue.*`); `GT4R_CONVERT=1 gt4r_diff <disc> prologue` runs the
program's builder and converter in the interpreter on all 83 cars of its database and ours on the same: every spec byte and
every word of the parameter block equal (test `disc_prologue_converter_equal`, at Tsukuba and on Grand Canyon's dirt: the
builder is handed the course's kind, 2, which only the wrapper's `mtr_gmv_04` rule reads; the inner builder takes no course, so
Gran Turismo 4's loose set-up of a rally car, 0x6224A0, does not run on a Prologue disc).

- *A made gearbox* (`sim::computed_gears` on a Prologue program, `prologue::gear_ratios`): 0x406190 (Gran Turismo 4's
  0x443240) builds the equipment's spec (0x404620) and calls 0x3E0BE0 (Gran Turismo 4's 0x354FF8) with the slider (equipment
  +0x10A) x 10, the ratios into the equipment's +0xF8. 0x3E0BE0 is Gran Turismo 4's rule on the core's layout: the gears +0xC8,
  the rev byte +0x6F, the driven axle's (0x3DFFD0's D +3) tire radius (0x3DFE98), the steps table 0x504AF0 (rows of 5, 6, 7
  gears; fewer take 5's), but the final drive (+0xC6) x 0.001 in the soft doubles (0x4B5AC0, 0x4B5E20 with the double at
  0x572CB8, 0x3F50624DD2F1A9FB, 0x4B63C0: the later builds', toward zero). The builder's own 0x3DF1C8 makes a spec's ratios the
  same way when its +0xCA and +0xCB (the slider; 0xFF reads as 255 km/h) are set. ✔ word for word with the program's
  0x406190 on all 23 made gearboxes at sliders 10 .. 50 (test `disc_prologue_gear_ratios_equal_the_programs`).
- *The spec* (`prologue::core_spec`): ours is Gran Turismo 4's builder on the database in Gran Turismo 4's layout, read into
  the core's layout (`core_spec`), with the inner builder's own bytes where they differ: no byte +0x0F, the pitch and roll
  inertia bytes +0x2F / +0x30 as the chassis row has them, the gearbox's kind +0xE1 (our spec's +0x158), no controller bytes
  +0x112 / +0x113, each tire block's surfaces 10, 11 and 15 empty and its kind bytes +0x6C .. +0x6E. Then the wrapper's
  rules: +0x10 = 2, +0x2D = 0; the special cars by their labels (the database's label index, its tables 0, 0x1E, 0x1F, 0x22
  listed at 0x573D00: `sl500_02` / `sl55_amg_02` kind 7, `pod_tmv_01` 1, `r35_gtr_tmv_01` 2, `mtr_gmv_04` 8 with lock byte
  0x26 and, on a dirt course, its ride heights + 100 and its springs and stops); the aerodynamic devices (+0x0A .. +0x0E:
  kind, two speeds, a rate, a downforce) of `r35_gtr_tmv_01`, `crossfire_dmv_02` / `crossfire_04`, `cien_dmv_02`,
  `w12_tmv_01`, `hsr2_concept_89` (none of them in Prologue's database); the overhangs +0x1C / +0x1E half the length when 0;
  the pitch inertia times (100 + the static block's signed byte +9) / 100 (+35 on the disc); the second and third steering
  curves' defaults (0x571C78 / 0x571C80) when empty; +0x112 / +0x113 100 / 50 when 0; +0x110 0 when +0x117 is 100;
  +0x12 = 1; the surface classes from 0x571C88; the front block's surfaces 12, 13, 14 from 0, 1, 9 when empty; each block's
  curve range 45 degrees and curve B (0x503E18 / 0x503E20) when empty and its empty surfaces from the front block's.
- *The converter*: Gran Turismo 3's (0x1DBFD8) in its structure with the later builds' constants (folded toward zero) and
  soft doubles (rounding toward zero) and these of its own: the block's +0x30 the wheel layout's row of the special kind
  (spec +0x11: 4 → 1, 5 → 2, 6 → 3), +0x32 the kind, +0x33 the special table's row (spec +0x2D, or 1 when 0 and the front
  tire's grip byte is 180 or more); a special car of kind 3 or 4 its wheelbase, center of gravity, tire sizes and steer
  coupling from the program's table 0x5040F8 (0x78 bytes a row); each tire record's kind bytes (+0x1B4 .. +0x1B6) and, for one
  read at its sideways speed, the slip angle of curve A's peak the axis point of its greatest value (0x3BC218); with the
  static block's +0xDA set (it is) each tire record's base grip times its load curve at the axle's static load per wheel,
  after the mass (Gran Turismo 4's rule); the sprung mass less each axle's unsprung mass times its wheels in the layout; the
  aerodynamic device's words +0xE84 .. +0xE97; the driveline's layouts 9 (four wheel drive system 6) and 10 (system 8),
  system 3's gain and capacity from 0x504AD8 / 0x504AD9, the differentials opened by the wheel layout's byte +8 + w, the
  gearbox kinds of +0xE1 (1: stepless, the launch at idle; 3: one gear, the top speed 50 m/s), the first shift's speed
  halfway to the launch speed with the static block's +0xDE, the up-shift speed's class (+0x13: 3 from 5,000 rpm, 2 from
  4,500, else 1, 0x3CBA70); the axles' spring places by their wheels' count; the braking constant by the front wheels'
  count. The race's start's values it reads (the air's density 0x504A74, the rolling curve 0x504428 and its paved factor
  0x504438) are made from the static block as 0x3DBA58 / 0x3C5BC0 make them (equal to the program's).
- *The car's set-up* (0x3C93A0): an entry with the stability control off (+0x3FB8) clears the spec's switches +0x109 but
  for bits 6 and 7 while 0x504B04 is set, one with the traction control off (+0x3FBC) its +0x110 (`prologue::build_car`).

**The routines** (`gt4r_diff <prologue disc> prologue [course] [car] [steps]` with `GT4R_TAPS=engine | prologue | input`;
the test `disc_prologue_step_routines_equal`): Prologue's step runs in the interpreter (its database's table objects
{image, vtable} at 0x505358 + 0x124 + 4 t, the course's container relocated by 0x3A8058, entries of 0x4000 bytes: +0x20 the
equipment, +0x3FA4 the controller (+0x184 set: a player's; its frame read car + 0x0C → +0xD0 → +0x28), +0x3FA8 the grid
place; the conductor 0x3B5468, its initialisation virtual 25 0x3B6BA0) and each of ours runs in place at every call of the
program's on the record as the program has it, every field compared. On a test drive (Civic Type R, Tsukuba, 1,200 steps):

| Phase | Prologue | Equal at every call |
|---|---|---|
| 1 | 0x3B2480 | Gran Turismo 4's 0x343ED0 in Prologue's layout (`rules::save_previous`, below) |
| 4 | 0x3BF608 (with the peak force 0x3BF338, slip angles 0x3BF598, aerodynamics 0x3DBB70) | Prologue's (`prologue::prep`, `phases_prologue.*`): the start's hold 0x3B2140, the hold counter and the message timer 0x3C2DF0, the step's length 0x3C9F00 (Gran Turismo 4's 0x3658A0), the aerodynamics on the slipstream's constants 0x504A78 .. 0x504A84 (made by 0x3DBA58 from the static block's +0x00 .. +0x06) with the device's downforce, the torques 0x3B7AC8 / 0x3B7B30 with the engine's condition 0x3B9710 on its limits 0x503E78 (made once by 0x3B9530 from the static block's +0xA0 .. +0xA8), the wear's grip 0x3BEF38 and the peak force 0x3BF338 over the wheel layout (the peak force Gran Turismo 4's 0x357418 but the axle's camber P +0xE14 in place of the wheel's, no computer driver's grip, no x1da kept), the slip angles Gran Turismo 4's. 1,200 of 1,200 calls equal, 900 of 900 with made-up wear rules and each wheel's wear in another band (`GT4R_PROLOGUE_WEAR=1`) |
| 5 | 0x3DEDE0 | Prologue's (`prologue::driver_input_pad`): the input phase's steering prefilter (row 0 of the controller settings' +0x70 rows; kind 6 rows 1 / 2), the pad path 0x3DED50 with 0x3DE270 (`pad_pedals`): the pad's pedals eased by the settings' byte +0x11 (the back axis too), a wheel's by its curves 0x715220 / 0x715230 (made by 0x3C2938 from the settings' +0x64 .. +0x69), reverse, shift, the clutch by the pedal style (0x3DD608) and the hybrid's, the special kind 8's clutch at once and the stepless gearbox's creep; its steering 0x3DDC98 (`prologue::pad_steering`): the lock curve by speed (a pad: curve B, C on a loose surface: the steered wheels' least class of 0x504AC0, 2 counted as 0; a wheel: A, C on a dirt course), the steering wheel's least lock, the steered wheels' mean slip direction's extension, the full lock; the follower 0x3DDA10 (Gran Turismo 4's 0x3485D0) with its own gains and limits by rate class and mode, a pull toward the mean slip direction, limits moving with the speed; the HUD percentage. Its settings are the controls' set-up 0x3DD068 (Gran Turismo 4's 0x347A00, `prologue::controls`) on the controller settings' bytes. 1,200 of 1,200 calls equal (Civic, Impreza) |
| 7 | 0x3B5A20 | Prologue's angles over the wheel layout (`prologue::wheel_angle`: 0x3B5898, a wheel ahead of the center of gravity the command times its side's ratio, a middle one's the command, the axle's toe by the side; 0x3B5998 for the in-line kind 1, the command times cos(the special row's +0x30) x (3 - 2 cos(the roll against the ground's)), Gran Turismo 4's 0x3F7E20); with the steering mode (0x714880: 1 in a race, built by 0x3B57D0 from the static block's +0xB9 .. +0xC0, Gran Turismo 4's rule) Gran Turismo 4's steering offset (0x3F7EA8's) but a wheel without the slip's fade aims at 0; no follower, no compliance steer (`prologue::wheel_steer`) |
| 8 | 0x3BA450 with 0x3BA070 | Gran Turismo 4's slip ratio but the direct one: (hub less rim speed) / the static block's +0xE6 (driving) or +0xE5 (braking) km/h, each falling back to the other, then 50 (`prologue::slip_ratios`) |
| 10 | 0x3BBFE0 | the engine's order and routines (brakes and clutch, tire curves, the class grip, longitudinal force, wheel torques, vectoring, axles, wheel speeds, engine speed, gearbox, the hold), the hybrid's axles and box (0x3CEAE0 = Gran Turismo 4's 0x36D818 with Prologue's box 0x3CC448: below), the one-speed gearbox 0x3BABC8; Gran Turismo 4's tire slip force (0x3BB138: its direct lateral speed's scale pi / 2 over the static byte +0xE4 km/h; the mean slip angle into F + 0x420 with the switch 0x506612, which the race's set-up leaves 1) and forward step (0x3BAC98); the lateral forces and yaw (0x3BB5D0) Gran Turismo 4's but the lateral acceleration the sum times P + 0x4C (1 / mass), no yaw follower, no computer driver's grip (`prologue::dynamics`); the rolling resistance and the brake heat (phase 11) the engine's within a unit in the last place (another order of operations) |
| 19 | 0x3B29D0 | Prologue's ground contact 0x3754D8 (`prologue::ground_contact`: the query points along the body's up axis by the hub's rest drop, Gran Turismo 3's road query 0x3882D0 = 0x18FB58 on the course's GTRW road (the engine's `CourseGround`, bit-exact), its own bump tables), terrain 0x375D00 (Gran Turismo 4's dot product) with its places 0x375A38 (one terrain factor for every wheel, the parameter block's +0x28C tire drop), its suspension 0x375F58 (`prologue::suspension`: Gran Turismo 4's 0x36A758 over the wheel layout and groups without the wheels' normal speeds, contact states, lateral geometry and wheel mass; each wheel's spring 0x375848 the engine's on the rate 0x3C4478, the ride 0x3B15E8 on the bytes 0x503CB0 for the special kinds 7 and 8 (the SL55 AMG's, `mtr_gmv_04`'s), its half track and camber Gran Turismo 4's 0x36A690 / 0x36A578, the bars 0x36A048 by group, the in-line lean term F +0x3AC the attitude reads), its attitude 0x3765F8 (Gran Turismo 4's 0x36B0C8 but every damper counted, the sums times P +0x50, each wheel's whole load onto the ground's up axis, no speed part's lift; its pitch terms 0x376440 at the tire's radius by the static byte +0xD9; the car's hold 0x376330 Prologue's own, `prologue::start_hold`: 300 steps, 0.3 m, the turn toward the box ❓ its heading), its bump nudge 0x376EC8 (Gran Turismo 4's 0x36BA88 on these places), the ground frame (0x3C4D80, `prologue::ground_frame`: the layout's kind 0, the only one Prologue's cars have, with Gran Turismo 4's axes); the hub offsets, speed ramp, speeds and wheel spin the engine's. The whole phase as the session runs it equal at every call but the effects' fields (below) |

| 9 | 0x3E0838 | Prologue's (`aids_prologue.*`): its indicators (0x3E02A0, `prologue::steer_indicators`: the engine's 0x1E3708 over the wheel layout, the grip the layout's records', the oversteer the wheels behind the center of gravity's, a computer's car's from 25 km/h always; equal at every call, a computer's in the whole step), its own traction control 0x3E1960 (no clutch test, class factor, speed raise or follower; the target from curve D's rising side with the static block's +0xE3), brakes 0x3E1540 (the ABS target blended toward curve D's falling side at the wheel's curve A byte by the static block's +0xE1 + axle, 100 % on the rear on the disc; the dirt cut by its +0xB5 .. +0xB7) and stability control 0x3E11F8 (Gran Turismo 4's 0x3F94C0 without the throttle cut, its multiplier's operands in another order: 1 x scale and scale x 1 differ on the PlayStation 2), Gran Turismo 4's brake shares 0x3E1008 / 0x3E1078, the speed caps 0x3E0670. 1,200 of 1,200 calls equal with the entry's aids on (the engine's, Gran Turismo 3's 0x1E3B18: 1,197) |
| 13 | 0x3B6FB8 with 0x41CA90 | Gran Turismo 3's collision step (0x1FA8F8 in another layout): the engine's port (`collision_exact`) on the GTRW road's walls, grid and links (`CourseCollision`), `collide_prologue.*`. The test drive's wall touch at step 862 equal to the program's |
| 8, 11 | 0x3B3810, 0x3BBF18 | Prologue's brake heat (`prologue::brake_heat`) and Gran Turismo 4's rolling resistance (below) on Prologue's own race-start constants (0x3B3740's brake heat constants, 0x3C5BC0's rolling curve: the later builds' roundings, 0x46191FFF, 0x3DCCCCCC, 0x3E8E38E3, 0x3A83126E): equal at every call |
| 20, 21 | 0x3BBBB8, 0x3BBD80 | Prologue's (`prologue::tire_wear`, `wear_flags`): the engine's tire wear over the wheel layout; the wear flags with the conductor's virtual 43 (may a car go to the pits: 1 the single race's and the machine test's, 0 a license's, a training's and free run's) and 39 (its mode: 3 a license's and a training's, else 0), and bit 3 for control source 1 or 2 whatever the race (no race flow's kind, unlike the engine's 0x1E8340). Equal at every call, with made-up wear rules too. The race's conductor's answers (`prologue::PitRule`, `Session::set_pit_rule`; checked by calling each conductor's virtuals, test `disc_prologue_conductors_pit_rule`): a lesson's (license, training) no pits and mode 3, a free run's no pits, a single race's and the machine test's pits; virtual 43 also gates the ground contact's pit-lane mark (0x3754D8, F +0x535 bit 4) |
| 14 | 0x3DC1C8 | the cars' pairs (`prologue::proximity`): Gran Turismo 3's routine in Prologue's layout (the pair's view 0x3DBD10, the position codes 0x3DC0B0 into the conductor + 0xDCF4 + 8 i + j, the slipstream 0x3DC038 into + 0xDBF4 + 4 (8 i + j) and its sum, the gap closing 0x3DBEE8 without the test of drawing apart) with its drivers' zone cells (0x4281E8) and contact (0x428530); `gt4r_diff <disc> prologue-near <course> <cars> <steps>` and the test `disc_prologue_pairs_pass_equal`: 6,000 of 6,000 car records and 24,000 of 24,000 table values equal |
| 15 | 0x3B1C58 | the aerodynamic devices that move with speed (the parameter block's kind +0xE84 1, 2 or 4; states F + 0x514 / 0x518, flags F + 0x51C / 0x51D, speeds P + 0xE88 / 0xE8C, rate P + 0xE90), set up by 0x3B1BD0, their downforce in phase 4: `prologue::part_*`, equal on a made-up device (`prologue_taps.cpp`; no car of the disc has one) |
| 22 | 0x3C26F0 | the flaps (`prologue::flaps`): the engine's arithmetic over the wheel layout on Prologue's constants 0x50430C .. 0x504324, its draws on the VU0's random register (0x4482D8), which the tire effects and other draws of the step move too: equal at every call |
| 10 | 0x3BC7F0 | the steering force (a wheel's force feedback): Gran Turismo 4's 0x353EE8 without the steering change's factor, on Prologue's tables 0x714958 + 0x8C m (0x3BC350 makes them from the rows 0x5049C4 + 0x20 m and the bytes 0x503F20 .. 0x503F26) with its smoothing kinds; the pad block's index is F + 0x3EC (`prologue::steer_force`), equal at every call |
| 19 | 0x3C5740 | the speeds' bookkeeping (`prologue::speeds`, `feel_prologue.*`): the speeds along the ground's frame and the hubs' velocities by the wheel layout (Gran Turismo 4's 0x35D920 / 0x35D6B0 with Prologue's lean and roll switches), the odometer (0x3B1788, Prologue's own), the engine's condition by the step's distance, the top speed, the speedometer at car + 0xC60 (111.1 m/s a second), the free wheels. 1,200 of 1,200 equal |
| 19 | 0x3B4238, 0x3B9020, 0x3CB1E0, 0x3CE1A8 | the view's follower (its own gains 0x571C98 / 0x571CA0; its block in the conductor + 0xDB48), the engine sound's levels (scales of the effects block 0x504B08 + 0x1E0), the tire effects (Gran Turismo 4's 0x367148 on Prologue's surfaces and its effects block) and the pad's vibration (its block in the conductor + 0xDAC8): `prologue::view_follow`, `engine_sound`, `tire_effects`, `pad_rumble`, each 1,200 of 1,200 equal |

Prologue's tables these read, at fixed places (`PrologueProgram`): the static block 0x503208 (Gran Turismo 3's layout: the
slip bytes +0x84, the direct speeds +0xE4 .. +0xE6, the steering offset's +0xB9 .. +0xC0), the camber force's reference and
gain 0x504294 / 0x504298, the wheel layouts 0x503FA8 (Gran Turismo 4's 0x54-byte rows), the surfaces whose offset aims at 0
0x504AC0, the controller settings 0x504950 (Gran Turismo 4's 0x622110; read by the input phase).

**What the step reads of the race's start** (`prologue::Tables`, `prologue::race_rules`; `gt4r_diff <disc> prologue-start` and
the test `disc_prologue_race_start_tables`: 72 of 72 values equal to what the program's conductor leaves on a single race's and
a lesson's row, each also with made-up tire wear rules):

- *The automatic gearbox* (0x3CD6B8): the controller settings' +0x08 .. +0x0B (0x504958: the mode 1, the down-shift's rpm
  less 100 x 5 under a quarter throttle, plus 100 x 0 lifted, plus 100 x 0 braking). The values are Gran Turismo 3's; they
  are read from Prologue's own block.
- *The engine sound's scales* (0x3B8720 into 0x714904 .. 0x714910): the effects block's +0x1FC .. +0x1FE x 0.01 and +0x1FF x 0.1.
- *The class grip* of a car a computer drives (phase 10, 0x3BC03C: control source 1 or 2, or a driver kind): 1 + 0.01 x the rule
  block's signed byte +0x18 + the drive class (the conductor + 0x10798, copied from the RACE row's +0x39 .. +0x3C by 0x3C5978)
  times each wheel's slip fade and friction circle, the wheels of its layout. No routine of Prologue turns a 0 into 20 (the
  only instruction addressing the conductor + 0x10798 is the reader); its single races' rows carry 20 themselves (5 rows:
  20, 20, 20, 20; the lessons' 0).
- *The tire wear's rules* (0x3CB8C8 into the conductor + 0x84, Gran Turismo 3's arithmetic and the static block's +0x8E as the
  slip cap): from the rule block's +0x2C .. +0x34, with +0x31 = 4 and +0x32 = 0 written by the copy whenever +0x2C is set. On
  in a single race, off in a lesson (0x3B650C: the conductor's virtual +0x50 and 0x3B63E0). Every RACE row of the disc has
  +0x2C = 0: no Prologue race wears its tires.

**The hybrid** (the Prius, gearbox kind 3): the box's state is at car + 0x5DC (+0x8 the fuel used, +0xC the kilometers per
liter), set up by 0x3CC0B8; its routines are Gran Turismo 4's (`rules_hybrid.*`, the HybridCar overload) on the tables 0x504560,
0x5045B0, 0x504638, 0x504648, the engine's fuel an hour. The mileage (0x3CC298): every 30 steps (F + 0x4A0) the distance over
the fuel since the last (F + 0x3B0 / 0x3B4), in tenths of a kilometer per liter, at most 999.

**Hits** (0x3B9430): each is handed on by itself, in the collision step's order: kind 0 a wall, 1 a car, 2 a cone; the part
0 .. 7 a corner, 8 .. a side (the classes 0x571DA0: 1 to 4, under 3 the front).

### What runs where

A session on Prologue's disc (`sim::Session` with `prologue::Tables`, `rules_prologue.*`): the car's spec Prologue's
(`prologue::core_spec` on Gran Turismo 4's builder), the parameter block Prologue's converter (`convert_prologue.*`), the step
as the table above, the collision step Gran Turismo 3's on the GTRW road (`collide_prologue.*`), the aids Prologue's
(`aids_prologue.*`). `gt4r_diff <disc> prologue` with `GT4R_WHOLESTEP=1` loads the program's record into the session every
step and compares the step's end (`=front`: phases 1 .. 11 alone; `GT4R_VS19`, `GT4R_AFTER19`, `GT4R_GROUND_CHECK`,
`GT4R_SHOW_COLLIDE`): on the test drive (Civic Type R, Tsukuba, 1,200 steps, aids on) every physics field equal on every
step of 2,400 (two touches of a wall in them; Tsukuba with the Civic, New York with the Impreza WRC; the test
`disc_prologue_whole_step_equal`; the Prius, the SL55 AMG and the cars of every lesson's recording too, "The recorded runs"). (The octagon of the collision step cuts its corners by 0x3E4CCCCC of the width, 0x41C8E0: the
engine's builder has it as its later builds' constant.) `GT4R_START=1` with it compares the car's set-up: on
`L_20r60r2` and Tsukuba every field equal but the plan of a car no driver was made for.

- **The car's set-up** (0x3C93A0, `Session::place`): the place's heading turned by 0x40490FDA (0x388138), the body's front on the
  place, the pose 0x3C89D8 (the height under the place, Gran Turismo 4's axes, the wheels' points on the GTRW road, their loads at
  rest, Prologue's ground frame, the pitch of the ride heights), the view's lags at rest (0x3B41E8), the standing start 0x3C8E10
  (`prologue::standing_start`: Gran Turismo 4's 0x363560 in Prologue's record, over the wheel layout, the mean slip angle F + 0x424
  at 0, the pad's vibration block in the conductor). The pose's wheels (`prologue::pose_wheels`, over the layout): each at rest under
  half its axle's load (+0xE6C + 4 a) and its axle's preload, its angle at no command (0x3B5898), its steering offset 0 (with the
  steering mode 2 its angle), camber and half track Gran Turismo 4's 0x36A578 / 0x36A690 in its layout (0x375D78 / 0x375E90). The
  wheel type is the entry's +0x3FB4 + 1 (0x3DDC30).
- **Starts on the move**: kind 2 (behind the line) or 1 (past it), the license's 0x3B6888 and 0x3B67B0: the place on the main
  line at the distance (0x3B61F0, at most the lap less 20 m; 0x429860: the line's place there and 10 m on, the road under it from
  the segment of the point there), the body's middle on it; the line by the kind (2 .. 5 the main line, 8 the nearest, else the
  pad's line 7, a computer's by its grid place % 6 and the table 0x504518, lines 1 and 2 changed over by the side of the grid's
  second place); a pad's car of kinds 2 .. 4 driven by its driver (0x3B3FD0: kind 1, onto the main line, its shift lock 12); the
  moving start 0x3C9108 (`prologue::moving_start`: Gran Turismo 4's 0x363868 without its top speed's cap, the stepless box 0x3DB670
  on the record's driveline, the boost 0x3B7DC8 = Gran Turismo 4's 0x34ECF0, the throttle open for a driver on a straight
  (0x424B68), the layout's wheels; its gear 0x3CD4C0: 2,000 rpm under the up-shift in first, 500 in the others).
  `prologue::moving_start`, `CourseLines::start_place`; equal to the program's field for field on every lesson's start.
- **A computer's car** takes the axles' grips of the rule block (+0x04 / +0x08 + class), and in a race (the conductor's virtual
  11: the single player's and the training's) every car but the reference its band's time scale, the overall percent's
  arithmetic included (0x3F7FFFFE for 100).

**Whose code each routine of the step is** (`GT4R_TAPS=prologue`, the test `disc_prologue_step_routines_equal`: each of ours
at every call of the program's on the record as the program has it, 1,200 of 1,200 equal on the test drive):

- *Gran Turismo 4's port, Prologue's routine being Gran Turismo 4's in its own layout* (the same instructions but for the
  record's offsets, or the map's "layout only" / "same"): the previous step's values 0x3B2480 (= 0x343ED0), the tire curves
  0x3BA538 (0x351850), the longitudinal force 0x3BA5E8 (0x3518E8), the rolling resistance 0x3BBF18 (0x3534A0; Prologue's curve
  and per-surface factors), the slip angles 0x3BF598 (0x357690), the hub offsets 0x3B44B0 / 0x3B4600 (0x3458D0 / 0x345A20), the
  speed ramp 0x3B4630 (0x345A50), the effects' reset 0x3CA7B0 (0x366718, with Prologue's draw mode 0x3CA750), a computer's
  brake pedal 0x3B2338 (0x343D60), the tire slip force 0x3BB138 and forward step 0x3BAC98, the airborne flag (0x3BC198); the
  drive of phase 10 on the parameter block's engine and driveline in Gran Turismo 4's form (`prologue::drive_extra`): the
  brakes and clutch 0x3B9E10 (0x3511A0), wheel torques 0x3CE4D0 (0x36D230), vectoring 0x3CE5A8 (0x36D2F8), the axles 0x3CEAE0
  (0x36D818; not the hybrid's), the wheel speeds 0x3CF740 (0x36E4B8), the engine speed 0x3BA6C0 (0x3519B8) and the gearbox
  0x3BAAD8 (0x351DC8, the automatic shift with Prologue's settings). Tapped also on the Impreza WRC, Skyline GT-R, S2000, MR2,
  Prius, SL55 AMG, Odyssey, Viper, GT-One and `mtr_gmv_04`: every call equal but the Prius's axles (its own path). The special
  kind 8 (`mtr_gmv_04`, gearbox kind 0) is where Gran Turismo 4 tests its gearbox kind 4: its clutch closed at once (0x3B9E10)
  and its rpm without the idle's floor (0x3B9BB8), `drive_extra`.
  The wheels' spin and the drawn car's points 0x3B25F0 (0x344040, on the special row's height; no lean's view).
- *Prologue's own, the small routines* (`rules_prologue.cpp`): the pad's HUD percentage and full throttle 0x3DD910 (= Gran Turismo
  4's 0x3484D0), a computer's HUD percentage 0x3DDC40 (two thirds of the way to its command's, 100 % at 15 degrees), the pad's brake
  onto the layout's wheels 0x3B22D0 (= 0x343CF8), the sideways hold near standstill 0x3BAFE0 (= 0x3522B0) and the bump wave
  0x375340 (= 0x369640) (both Gran Turismo 4's own, `rules::low_speed_hold` / `rules::bump_wave`), the surface index 0x3B46C8 (= 0x3F4E40) and the soft materials 0x3B4738 (the words 0x503E28 + 4 m) counted over
  the layout's wheels on the road, phase 12's hit feedback 0x3B9280 (= 0x350308: kept after a hit of kind 2).
- *Prologue's own*: the class grip 0x3BC03C, the standstill hold 0x3BB9F0 (Gran Turismo 3's rule of when a car stops, over
  the layout's wheels), the brake heat 0x3B3810 (Gran Turismo 4's over the layout but heating with the pedal up too), and the
  routines the table above names `prologue::`.
- *Prologue's own, ported from its program* (`phases_prologue.*`): phase 4's preparation 0x3BF608 whole (its aerodynamics,
  torques, wear grip and peak force), phases 20 .. 22 (the tire wear, the wear flags with the conductor's pit rule, the flaps),
  the steering angles of 0x3B5A20 (`prologue::wheel_angle`), the aids' indicators 0x3E02A0, phase 19's suspension 0x375F58, phase 14's pairs 0x3DC1C8, at the set-up new tires 0x3C8878 over the layout and the step's length 0x3C9F00, the hybrid's axles (Gran Turismo 4's 0x36D818 with Prologue's box on the engine torque 0x3BD6F8 = 0x3554A0).
- *At the start* (`start_prologue.cpp`): the pose's wheels, the standing start 0x3C8E10 and the moving start 0x3C9108,
  Prologue's own (the set-up equal field for field, `GT4R_START=1`, on the Civic, Impreza WRC, Prius, SL55 AMG, `mtr_gmv_04`,
  GT-One and Viper, but for what differed before them too: the plan of a car no driver was made for, the Prius's hybrid box
  over two of the engine record's places, the lap count and pit box on Fuji and Seattle ❓).

Still not run, or not Prologue's own:

- Phases 2, 3 and 6 (0x3BDEC8, 0x3C3C90, 0x3C4400: the four-motor layout 7's state and the special car kind 1's moods): not run
  (no car of the database has either; the special kinds 1 and 2 are `pod_tmv_01` and `r35_gtr_tmv_01`).
- The special kind 8's no blips (`mtr_gmv_04`), the in-line lean's steering (0x3DE310, kind 4), the computer drivers'
  stop zone (0x3C46C8 ..: the conductor's +0x10BA8, set by no race here) and their PD steering and throttle (0x506612 of 2 or
  more; 1 on the disc): not ported.
- The program's sensor lines of a pit stop: no Prologue course has the records.
- The showroom's figures, charts and jack droop (`sim::Showroom`) are Gran Turismo 4's ShowRoomCar's; Prologue's program has no such
  class (none in its type information), and on its disc `Showroom` reads none of Gran Turismo 4's tables and answers nothing.

## The computer drivers ✔

Prologue's driver object is Gran Turismo 3's record (car + 0x1C, 0xBC bytes: +0x80 the recovery state, +0x81 the line, +0x82 the
next point, +0x83 the mode, +0x84 the next stretch's kind, +0x85 held to the pit's speed, +0x86 the line before, +0x88 the steps in
the arc, +0x8C / +0x90 the two speeds, +0x94 the blend, +0x9A the lane change's cooldown, +0x9C / +0xA0 / +0xA4 / +0xA8 / +0xAA the
outputs, +0xAE the stop's state, +0xAF the status, +0xB0 the contact, +0xB4 eight zone cells), its parameters in the conductor
(+0x10808 + 0x74 k, 0x424BC8). The program (`sim/ai/drivers_prologue.*`, which `sim::ai::Field` runs on a Prologue session) is a
step between Gran Turismo 3's drivers and Gran Turismo 4's:

| Routine | Prologue | |
|---|---|---|
| the lines prepared | 0x4292C8 | Gran Turismo 3's 0x1F92F8 (order 0x5066E8, fallbacks 0x5066F0) |
| a line by its fallbacks | 0x42A330 | the first of the request's row (a request past 7 asks for 6) whose slot is set, -1 none |
| a line's place, the span, the stop line | 0x429CA0, 0x429B90, 0x42A090 | Gran Turismo 3's arithmetic with the later builds' 2 pi (0x40C90FDA); the place returns the span's first point (-1 none) and, when asked, the two points' road segments |
| the side map | 0x42A2B0 | the span's first point's kind on line 5 (the hint 0 past its count) |
| the line's heading | 0x425968 | from the place at s to the first at least 0.2 m on in 0.5 m steps (at most 10), and the place at s |
| the aim, the look ahead | 0x4257F8, 0x425D20 | the aim at the race distance + look (1 m longer while nearer than 5 m, 9 times at most); the look by the speed |
| the plan | 0x427E00, 0x427ED0, 0x424C20, 0x424C48 | the next segment, the plan anew from the race distance, a line at once and a line asked for (blended): Gran Turismo 3's |
| the start hold | 0x424CC8 | Gran Turismo 3's at 13 steps (no 50 Hz rule), constants 0x3E4CCCCC, 0x3ECCCCCC, 0x3B03126E |
| the speed toward a target | 0x4256A0, 0x425718 | base + gain (v - vt), the difference held to 10 km/h (0x4031C71B) |
| a line's neighbors | 0x42A3C8, 0x42A408 (the side map 0x42A2B0 changes them over) | 1 → 6 (2 without it), 6 → 2; 2 → 6 (1), 6 → 1 |
| parameters | 0x427450 on the set (0x4273C0: the course's by class, else 0x5065B0 by its kind), 0x427AA0 | the braking factor is 100 / its byte |
| the event's percents | 0x427840 | throttle rule +0x0C, braking +0x10, arcs +0x14 + class; a computer's car differs by its grid index (braking - 7 (i % 3) %, arcs - (4 i & 4) %, - 2 (7 i % 5) km/h, the yaw gain x (97 + 3 ((i + 1) % 3)) %) |
| an arc's speed, the segments | 0x427AE8, 0x427E00, 0x427ED0 | Gran Turismo 3's (no adjustment byte skipped, no draws, no trim) with the tires of the wheel layout: the front and rear records those of its groups' first wheels (+0x0C / +0x0D) by their axles (0x3C6EA8: P + 0xDE8 + 16 axle + surface), the wear's grip over the layout's wheels by their axles |
| the braking point | 0x424E80 | the front's grip, load, peak and camber as Gran Turismo 3's (the record of group 0's first wheel, the load over its axle's width), the steered wheels' wear, the downforce at both speeds; + 18 m x contact + 2 m; 25 m early for status 1 |
| the decision | 0x425F20 | below |
| traffic | 0x428610 | from 5 s + 0.1 s x rank on; a passing line only where the front cell on its side is under 2; 180 steps' cooldown; back to the main line (a blend anew every step) with nothing around |
| zones, contact | 0x4281E8, 0x428530 | phase 14's |
| the steering's rate, the outputs | 0x425B28, 0x425DC0 | the throttle moves by dt a step in the arcs |
| the stop, parked | 0x425BB0, 0x425CD8 | kind 6 brakes at 0.2, the others at 0.5, kind 8 under 0.25 km/h and 3 degrees a second |
| the engine held | 0x424CC8 | Gran Turismo 3's blips by the rank, from 13 steps before the start by the speed |
| the step of a driven car | 0x3E8C98 | the clutch asked for over 3/4 of the up-shift speed, kept down to idle |

The decision: the look ahead by the speed (a computer's car that starts under 30 km/h, off a dirt course, 200 m longer falling over
the first 5 s; else 40 m over 2 s), 5 m on the stop line, 10 / 40 m backing out and turning round; the drive and the recovery as
Gran Turismo 3's later builds (turning round to backing out also where the line's heading is 60 degrees off the car's); the pure
pursuit's yaw rate by the gain x the share of the peak slip angle the front's mean slip angle (F + 0x424) leaves, the steered
wheels' mean peak and slip direction; the stretch's speed by its mode, the corner's bonus, the straight's bonus of the static block's
+0xDC / +0xDD (0 on the disc); the throttle cut and the brake past the peak.

Every routine of the table is Prologue's own in our code (`drivers_prologue.cpp`, `drivers_prologue_plan.cpp`), none of the engine's:
`gt4r_diff <prologue disc> prologue-ai [course] [cars] [steps]` runs the program's own race with its own drivers and at every call of
each routine (the set-up's plan 0x424AB8, the step, the decision, braking, traffic, the steering, the segments, the corner speed, the
line requests, the speed control, the hold, the stop and parked, the look ahead, the aim, the line queries, atan2 0x42A850 and the
angle difference 0x377620) runs ours on the record as the program has it (the driver's parameters from the conductor), every field
and result compared; first the prepared lines point by point (`GT4R_AI_HOLD=n` a standing start's countdown, `GT4R_AI_PIT=<step>,<line>`
the cars asked onto a line by the program's own request, `GT4R_AI_STOP=<step>` told to stop, `GT4R_AI_HUMAN=n` cars by the pad;
`gt4r_diff <disc> prologue-demo <label>` with `GT4R_DEMO_AI=1` the same in a demonstration). ✔ The lines of all 34 courses equal
point for point; every call equal on Tsukuba, Fuji, Laguna Seca and Grand Canyon (six cars, 2,400 steps from a standing start's
hold), New York and Seattle (six cars, 2,400 steps), Akasaka (four cars told to stop: braking to a stand, then parked), Midfield's
stop line, and through lessons 31 and 35 (four cars, ten laps of Fuji); the test `disc_prologue_drivers_equal`. Asked onto the stop line far from it (a made-up request), the line's heading reads the
program's stack words where neither evaluation finds a span, which ours cannot know. The math (atan2, sine, cosine, square root) is
the engine's later builds', equal to the program's at every call.

A player's pad car plans only (0x428AA8: the braking point and the suggested gear). Phase 5 reads every car's controller all the
same: its steering's prefilter runs, and a pad's car keeps its display's values, while its driver drives.

## The license tests

- **Where a test ends**: on a road whose goal distance (the GTRW header +0x1C) lies inside the lap and that has no
  stopping box, where the lap's progress crosses it after the line (`judge_goal`, screen_race.cpp; Gran Turismo 3's
  section test): test 2 on `L_fisco6` ends 203.1 m from the line (its gold 0'12.180).
- **Failing** (`judge_license`): Prologue's judge is Gran Turismo 4's (DynamicsConductorLicense, 0x3C1318 = 0x3F8D70) on its own
  rows: a wall hit whose change of speed is past the row's +0x16 (10 m/s on most tests, 20 on two), a car hit past +0x18, a cone
  (counted where the test has cones, +0x5B), the time limit, and every wheel off the course where the course counts it (not on a
  dirt or snow course): the program's table 0x503E28, materials 2, 3, 4 and 6. ✔ The original's lesson 1 off the course: fails at
  once, "失格です", no time, retry / EXIT. A car hit counts at the front and its corners alone (the part's class under 3, 0x3C5F40;
  Gran Turismo 4's 0x35FE80 the same). The pit lane's surface counts inside the course's pit zone (0x42A670: along the stop line from
  its second point to its third from the end; `race/license_prologue.*`). The clock runs from the start signal whether the car moves
  or not (the original's too).
- **Ending** (`judge_license`, 0x3C1318): a stop in the box at the clock + the speed's share x 50; the cones all down (+0x46 of them) at the
  clock + 50; a lead held for the rules' seconds (+0x44: 10 s on lessons 29, 30 and 31) at the clock + 50; else the goal or the laps
  by the crossing's share. The judge runs within the race's step: the cones it counts and the place it reads are the last step's.
- **How the run ends** (0x3C0DD8, 0x3C0F28: `end_mode`, `fail_mode`): by the rules' +0x41 (1: driven on, 2: coasting down, 3:
  braking), else by the kind (3 and 4 driven on, others coasting), braking for cones, driven on with other cars; ✔ states of the
  original: driver kind 5 after lesson 1's medal, 8 after its course-out.
- **The grade** (0x3C1050): with fewer than three other cars the first target time that is not beaten by the time (an unset target:
  any time), none with another car ahead; with three or more the place (gold, silver, bronze). Lesson 36 (the Prius, rule +0x45 = 100)
  asks for 10.0 km/l of the run.
- **A race's rules** (the race's copy of its row 0x3C5978 into the conductor's rule block + 0x10780; `sim/race_rules.*`): every
  `gt4p_*` race gives a **penalty** for a hit at the car's front (DynamicsConductor's virtual 45, 0x3C6078): a wall hit past 20,
  10 or 5 m/s (the row as it is, `_h`, `_p`) or a car hit past strength 1 caps the car at 50 km/h (the block's +0x4B, a constant
  of 0x3C5978) for 10 seconds (the counter F + 0x51E, counted down by the aids' phase 0x3C5FE8); the display counts it (0x38A7B8,
  the words `RaceDisplay::Penalty`). Test `disc_prologue_race_rules`. Each hit of a step is judged by itself. Gran Turismo 4's rows have the same rule (5 seconds in the
  rally events and missions), run by its own judge in the session.
- **A test's own changes**: 0x3C5978 hands the test's number (+0x5A) to 0x3E1C20, a switch (0x572CC0) that for test 1 writes the
  cars' speed cap +0x42 = 50 km/h (✔ the original's lesson 1 tops at 50), for tests 26 .. 35 the other cars' starts (+0x4F .. the
  speeds, +0x56 .. the distances, below), for test 36 the mileage +0x45 = 100. `sim::race_rules` reads the cases' constants from the code.
- **The test's car** is entry 0 of its event's pool with that entry's parts, settings and paint (`lcns_pt_*`, `lcns_pr_*`: lesson 2's
  Fit pulls to 52 km/h in first, the car as sold to 50; ✔ its speeds against the original's lesson 2 within 1 km/h over 4.5 s).
  Gran Turismo 4's tests the same: the files of its demonstrations hold entry 0's equipment for their car (test
  `disc_license_car_is_the_pools`: 47 of 53 equal in every part and setting; the rest list the pace car first, or another region's
  car).
- **Rolling starts**: a test with a start speed (RACE +0x27, km/h) and a start distance (+0x1E, metres, below 0 behind the line; the
  rule block's +0x4E and +0x54) sets its cars moving at that speed and distance, each driven by the computer until it takes the line
  (the start kind 2, the driver kind F + 0x538 = 1 from 0x3B3FD0; 0x3B4C88 gives the car back). 25 tests (8 .. 12, 14, 15, 17, 18,
  21, 22, 24, 26 .. 35, 41 .. 43; test `disc_prologue_test_starts`). Tests 26 .. 35 have one to five other cars, the pool's entries
  from 1 in order, placed by the switch: behind the line, or ahead of it (up to 1,950 m; those cars go at once, their crossings' count
  1; at the line, distance 0, on the grid and counted by its sector). The clock runs from the first step (no hold); 0x3B4C88 writes
  the moment each car takes the line (its share of the step x 50 units, in ms) into F + 0x534, and its times count from it.
- **The cones** (the lessons' gadgets): the road's records (GTRW +0x50 / +0x54, the records of Gran Turismo 4's RNW4) with the kinds of
  `GDGT` (slot 47): `L_fisco6` has 64 of three kinds. The bodies step as Gran Turismo 4's (0x39B368, 0x39B608 .. 0x39D758) but no
  kind stays fixed (flag bit 1) and a wall's impulse has no check of the energy (0x39CFB8). A cone touched ends a test that counts
  none: ✔ the original's lesson 2 driven straight on ends as the car passes the blue cones after 0'04.516, ours at 0'04.583.
- **The driving line** (course slot 27, an `MDLS`: on 21 of the 28 `L_*` courses and on `tsukuba`, `newyork`, `assisi` and
  `grandcanyon_north`; addresses of SCAJ-20066): all its models right after the scenery's and the billboards, in the race view and
  the mirror (0x2CF458), while the switch 0x424128 is on (ours before the billboards). A course's loading turns it off; a lesson's page sets it by the lesson's
  number (0x15D930): 1 .. 19 on, 20 .. 25 off, and in all of these its button (R3, action 11 of the pad's preset 0x3292B8) turns it
  over in the race's step (0x2A43C0); 26 .. 46 off without the button. The guide film has it on in 1 .. 25 (0x15D9A0). Ours:
  `race::prologue::driving_line`, `CourseScene::set_driving_line`.
- **After the test** the camera circles the car (CameraSys::CameraFinishType1, 0x3D4018: half a degree a step, 4 m away, 30 degrees
  up, a lens of 65 degrees: 0x504674 .. 0x50467C) while the car's driver stops it or drives on (above). The race
  display fades out; with a medal its three target times stay. ✔ (`reference/37-prologue-medal`)
- **The medal**: gold and silver by their times, bronze by its time or, where the test has none, for any finish (✔ the original's
  lesson 1: 1'49.301 past the silver 1'48.000 is bronze). The emblem `race/trophy.mdl` (a `GTM1` with its own reflection picture, the
  gold, silver and bronze sets by 0x572B68) turns over the whole picture where the movie places its `BRONZ` (0x3D99C0; its motion
  0x3DA130 / 0x3DA310 is Gran Turismo 4's). ❓ The movie's words are under it here where they cross it.
- **The laps**: the RACE row's +0x29 (the race's getter 0x37CFD0 reads it through the race information's row pointer +0x28):
  2 on lesson 1 (`l0p0001`, "Lap 1/2" in the original), 1 on lesson 2, 2, 3 or 5 on the championship races by their
  variant; it is Gran Turismo 4's column +0x43 in our database (the byte +0x25 read before is not the laps). A test whose
  road's goal lies inside the lap ends there on its last lap. 
- **Where the crossings start** (0x3C9790 .. 0x3C9860): the sector of the car's start place among the road's split points (GTRW
  +0x22 / +0x24: 8 bytes each, u16 type 0 the start, 1 the goal, 2 a split point, u16 its list, f32 the distance; 0x415FE0,
  0x416028): the last sector 0, else 1, as Gran Turismo 4's; so a grid past the line (Fuji) runs its laps and no more.
- **The results movie** (`menu/result_license.strb`, ResultLicense 0x3D95D8): GetTime the time as 0x409D88 writes it
  (M'SS.mmm), PrizeLevel (the result kind 1, 2 → 0, 3 → 1, 4, 5 → 2, else 3), GetRank the run's place in the test's
  ranking (0x3FE3B0: the first of ten entries that is empty or slower; -1: no name entry), GetDefaultName the user
  profile's name (0x402428, +0x1133C; empty before any entry: the page then takes one letter at a time, each from A; else the three
  letters stand with the cursor on the last), NameEntry the name into the run's record (0x37B378) and the profile (0x402438). Its
  script keeps the 41 letters in an array, hides the letters not reached (`_visible`) and slides the cursor (`_x`); Down is the next
  letter, accept the next box, cancel one back; the third letter enters the name and the page goes back to the lesson's. ✔ The ranking keeps each run with its name at its place.
- **The record** (`menu/prologue_license.*`): the 48 units in the program's layout (a unit of 0x2E8 bytes, 0x3FDFC0: +0x00 the
  category, an index into the names at 0x504FD0 (none, B, A, IB, IA, S, D, GREEN, ORANGE, BLUE, RED, PURPLE, COFFEE); +0x04 the
  medal, an index into 0x505008's (none, bronze, silver, gold); +0x08 the most points; from +0x10 ten entries of 0x48 bytes in
  time order; +0x2E0 the unit's number, not saved). An entry (0x3FDF80 empties one): +0x00 the name (16 bytes), +0x10 the time
  (359,999,999 none), +0x18 the date (u64 seconds from Julian day 0 at noon: 0x4762A8 adds 2,451,544.5 days of seconds to the
  clock's seconds from 2000-01-01), +0x20 the run's points, +0x24 the pass code (32 bytes, "--------" none). The license race's
  end (0x19ED58): result kinds 2, 3, 4 keep medal 3, 2, 1 (0x3FE1A0, the best); a run with a time goes to 0x3FE430: the most
  points kept, the entry at the time's place (0x3FE3B0), the slower moved down (0x3FE250). The unit's natives (0x1582C0):
  `isPassed` the medal not 0 (0x153640), `isCompletePassed` gold, `getBestTime(k)` / `getDate(k)` / `getEntryName(k)` /
  `getPoint(k)` entry k's (text by 0x409D88 / 0x3FDED8), `getMaxPoint` the unit's +8, `getPassCode(k[, part])` the code or its
  eight characters from part x 8 (0x3FE710), `category` / `detail` by the names; `forcePassedAll` does nothing (0x3FEF38).
  The saved game takes the units' first 0x2E0 bytes (`prologue_license_units` / `prologue_license_load`; the file is gt-mode's,
  `save/prologue_data.*`).

- **A start's hold** is 4 s (the race information's start type 1, 0x37A7B8).
- **Wrong way** (0x3C0878 with 0x3C0038, `step_wrong_way`): shown once the car goes back along the lap faster than 5 km/h with
  nothing touched, until it goes forward or slower than 3 km/h (not while its driver drives).
- **The lesson's page** plays the lesson's recorded run behind it (its entry's aids: ASM off and TCS on but in 44) with the
  replay's cameras; ✔ the original's lesson 1 page, its car on our run's line to the cm. **The guide film** (`dispGuidePage`,
  COMMAND_DEMONSTRATION): the course's scenic shots once (slot 48), then the recorded run under the display's monitors with the
  narration (`startStream("narration", <label>)`), "AUTO DRIVE" lit; it ends with the recording (`onSceneViewFinish`).
  Its page (GuidePage, `quick.adc` onInitialize) puts a fade actor on `ButtonInfo::ButtonTex` (`image/quick/marubatu.png`, the
  circle and cross) and on its text (`PushButton_text`), each `MFadeActor(w, 1)`, `over` 17, warped in, then turned out: both
  stay about 17 s and fade over one. The original shows the text and not the picture (✔ lesson 1's guide); ours hides the
  picture (`hide_guide_buttons`). ❓ Why: its pack (`GuidePage.gpb`, one Tex1 of 944 bytes, 4-bit, a CLUT of 16) holds it, with
  the CLUT's alphas 0 .. 0xFF (0x1B, 0x40, 0x65, 0x89, 0xAC, 0xDD, 0xFF: over the GS's 0x80), so the GS would draw it over-full,
  not hide it; not followed further.

## The recorded runs ✔

`replay/JP/<label>/<label>` (`formats/replay/demonstration_prologue.*`): Gran Turismo 4's replay data a version earlier, its body
complemented, "GT2K"; the RACE and COURSE rows, the entries (equipment, condition, place, pedal style, aids), a control stream
a recorder (16-byte pad records, the deltas' bases 0x5031D8). 46 lessons and ten races. They were recorded on the console, so a run
of one in our race is held to it to the millisecond: `race/demonstration_run_prologue.*`, test `disc_prologue_demonstrations`.
**43 of the 46 lessons end at the recorded time to the millisecond**, from 9.6 s (lesson 23) through four minutes of New York with
another car (31) to ten laps of Fuji in a McLaren against four cars (35, 13'09.602), standing starts and starts on the move, pads
and a wheel, with every crossing, stop, cone and lead. The others: lessons 2 and 3 end a step before their recordings, where the
program's own step ends them too (`gt4r_diff <disc> prologue-demo`); 26's file has another traction control than its pool's car
(its TCSC part and index), and 36's keeps no time.

`gt4r_diff <prologue disc> prologue-demo <label> [steps]` runs a recording through the program's own conductor (a race against
others under DynamicsConductorTraining's virtuals) beside ours and names the first steps that differ (`GT4R_DEMO_CAR` the car
compared, `GT4R_DEMO_EVERY`, `GT4R_DEMO_LEAST`, `GT4R_DEMO_SHOW`): every physics field equal on every car through the runs looked
at (9 .. 12, 27, 29, 30, 32 and 35, 1,200 to 5,000 steps).

**The title's time-out** ✔ (the program's sequence `autodemo`, 0x10A1F0): the title's watcher (`SchoolRoot`, every 60 frames) counts
30 checks with the cursor on its first item and the ring still, then `go_demo` sets `next_sequence` "autodemo". The sequence keeps
`next_menu_project` as it found it (the title's project, `prologue`), sets the time-out's tries anew (MDemonstration +0x34 from
+0x30) and plays one demonstration after another (0x3FDD18: the configuration's `setNextDemo(index)`, then the list's index on,
the tries down one; below none the tries anew and that one is the last): kind menu (0x108D30) runs the project it names, a
skip of it ("terminate") ending the time-out; kind replay (0x109FB0) plays the race recording `replay/JP/<name>/<name>` (0x19B030),
a key (its end code 2) ending it; kind autodemo (an Arcade demo race, 0x109EB8) is in no list. Then the project it kept again
(0x3FC640). MDemonstration's `initialize(count, time)` (0x3FDC40) sets four tries (+0x30, +0x34) and the list from its start; its
kinds by name (0x504FC0): none, autodemo, menu, replay. The disc's list (config/prologue/demo.adc, 20 entries) alternates the ten
race recordings (the first Evo IV at Grand Canyon) with the opening movie `prologue_opening`, so a time-out
plays a recording, the movie, a recording, the movie and a recording, and the next goes on from there. A recording plays as a
replay: its cars as sold with the file's parts, gears and settings, car 0 driven by its records, the others by the computer
(screen_race.cpp `prologue_recorded_race`). ✔ Here: `menu::autodemo_step` (test `disc_prologue_title_timeout`); a scripted run left
on the title plays Evo IV at Grand Canyon to its end on the road (145 s in), a key there brings the title back.

## School Mode

The lessons open in the order 1 .. 10, 37, 11 .. 16, 38, 17 .. 23, 39, 24 .. 29, 40, 30 .. 36, 46, 41 .. 45. Each lesson passed for
the first time gives a car (`PrizeRoot`), five of them an emblem too (`StatusRoot`, after 6, 12, 19, 25 and 45), lesson 25 the
ending movie (`MovieRoot`). Test `disc_prologue_school_lessons` passes all 46 through the menus and reads the record back from the
card. A lesson asks the race for no car of its own (the request's car and sequence are empty): the race takes the pool's. With
`GT4R_LESSON_DRIVE=1` the recordings drive the lessons in the app (lesson 1 through the whole chain, `data` kept on the card: its
finish 1'48.664, the medal, the name, the page).

**The new-car page** (`PrizeRoot`). `MMovieFace::expandAlpha(1)`; its two movie faces load the same film `prize_<course>`
(`prize_w_<course>` in a wide picture; the course by the present unit) and its car face's `stream` (`MModelStream`) loads
`mpeg/prologue/prize_<course>.lmv`. The film is 640 x 448 at 29.97 a second, each half a field of 224 lines: in a field the left
320 pixels are the colors, the next 160 the alpha (128 full: what stands before the car), and the 128 x 128 at 480 what the car
reflects, a sphere map. `MpegBack` (`blend` 2) draws the colors whole, the car stands on them, `MpegFront` draws the colors by the
alpha. The film's frame 90 fades the page's text out (`setFrameHook`); the stream's end (`onStreamFinish`, 14 s) or Cancel leaves the
page. Read by 0x1FFCB0 / 0x200E70, sampled by 0x1FFE70 / 0x1FFD00 (`menu/model_stream_prologue.*`, `app/expanded_film.*`; test
`disc_prologue_model_streams`):

| Offset | What |
|---|---|
| 0x00 | `LMOV` |
| 0x0C | version, 2 |
| 0x10 | frames (840: 60 a second) |
| 0x14 | where they are (0xD0) |
| 0x20, 0x70 | two lights: direction toward it, shadow color, diffuse, ambient, specular, four floats each |
| frames, 0x30 each | eye x y z, rotation x y z and field of view (degrees), each light's scale (its ambient, diffuse, specular and its shadow's alpha times it), 0 |

❓ What follows the frames in the files (0xB50 .. 0x21A0 bytes; the program's loader does not point at it).
❓ The stream's clock without `sync_mpeg`. The page's dark picture (`Veil.bg`, `best_bg.png`) covers the car until the film's frame
90, as the original shows it (`37-prologue-medal`, 307.5 .. 311 s): nothing hides it, for Prologue's layout reader (mWidget::vf57)
has no `visible` (the layout's 0 is not read; `menu/widgets.cpp`); the script's `setFadeActor(Veil::bg, 0)` puts a fade actor on it
at full (its warp; the actor sets a picture's own alpha, mColorFace::vf55 0x299248, a text's +0x58, mTextFace::vf55), and `start()`
from the frame hook turns it out with the title, the name and the first line. Ours the same (`~/gt4re-out/prologue8/shots/nc.png`,
lesson 1's page through the menus).

**Arcade's settings** (0x10A360, 0x1A0130): the stability control by the driving assist (0x402348: Status +0x110 not 0; the traction control by
the option word Status + 0x2F560, the option object's (Status + 0x2F510) +0x50, the saved options' +0x48: 1 from the
constructor 0x3FFA50, read back from a card, and no other store to it found (the one other instruction at that offset, 0x32AFC0, writes 0x70F560), so on; its own page has no such choice), the gearbox by the game's bit 0, and the tire grip (`tire_type`, the names 0x505110) as the player's equipment's
byte +0x13E: "low" 0, "high" 1, any other 3, its own. With 0 or 1 the spec takes the compounds of the tires of the ENEMY_CARS rows
labeled at 0x505298 / 0x50529C on the car's own sizes (0x406258, 0x406400; `prologue::fit_grip_tires`, test
`disc_prologue_arcade_tires`).

## The pass codes

A ranking entry's 30 digits (`menu/prologue_passcode.*`), made by 0x19EC08 over 0x1A31A0 from ten fields: the record's kind (5
bits, 11 for a license run), the car (9: the place of the run's car among table 0's row ids, 0x40A270 with the search 0x406AE8),
the course (8: its place among table 30's, `COURSE`, 0x40A2A0), a flag (1), the test's number (12: the race code's digits from
the fourth, 0x19F238), two words (12, 3), the time (22, ms), two more (4, 4); the license run's unnamed ones 0. 0x1A4660 packs
them low bit first into 80 bits. 0x1A2FA8: the 10 bytes after two zero bytes (12 bytes); bits 0 .. 3 a nibble of a 32-bit hash
(x ^= x >> 16, >> 8, >> 4) of the program's word 0x5057C0 (0 in every state seen; ❓ what writes it); bits 4 .. 15 the CRC-32
(0x498530, the standard one) of the 12 bytes folded (c ^ c >> 12 ^ c >> 24, 12 bits); then SAFER SK-128 (the exponent 45 modulo
257 tables, 0x1A3340; the strengthened key schedule 0x1A3618) of 13 rounds under the program's key halves 0x55CAD0 / 0x55CAD8,
enciphering the 8 bytes at each offset 0 .. 4 in turn in place (0x1A3E70). The hash (0x1A2EA8; 0x1A2C00 .. 0x1A2E58) keeps 16
bytes h from zero and steps on 8-byte blocks m (the word's 4 bytes and 4 zeros): t = E[h1 ‖ m](h0) with a 10-round schedule,
h0 ^= t, t = E[m ‖ h0 (before)](~h1), h1 ^= t; the 32 bits are h's bytes folded 4 apart. 0x1A48B0 writes the 12 bytes, a
little-endian number, as decimal digits least first, padded with '0' to 30 and turned round; the first digit is then the check:
from 0xFFFFFFFF, x 3 plus each later digit's character, modulo 10. `gt4r_diff <disc> prologue-passcode [n]` runs the program's
0x1A31A0 on made-up fields against ours (test `disc_prologue_pass_codes_equal`: equal on every set). The arcade's course records
(the `course` object's units, `quick-arcade`'s PasscodePopup) carry codes too: ❓ their maker 0x1A0498 not followed.
## The race display ✅

Prologue's display is its own `RaceDisplay` (0x388FC8; `app/race_hud_prologue.*`): an object a part (0x38E7A8 the base: +0x01 /
+0x02 the alignments: 0 left or top, 1 right or bottom, 2 centered, + 4 the wide picture's edge; +0x08 the opacity, +0x0C / +0x0E
the place, +0x10 / +0x12 the size) in a frame of 640 x 448, its colors constants of its code. The parts a mode shows and their
places are Gran Turismo 3's tables `database/racemode_e3.db` and `racedetail_e3.db` (16 modes; 122 rows differ from Gran Turismo
3's; `gt4tool prologue <disc> hud` lists them), applied by 0x38D020 (the part's number) and 0x38D548 (a time line's).
**The mode** (RaceDisplay::vf1 0x389698, 0x389BA0; `race/display_mode_prologue.*`, test
`prologue_display_mode_by_its_race_classes`): the race class's label (RaceArcade and its demonstration `RACE_MODE_SINGLE`,
RaceLicense and RaceTraining `RACE_MODE_LICENSE`, the machine tests theirs; no free run, time trial, free practice or split
race exists), the two-player modes by the 16:9 option; a replay (play kinds 1, 3) `RACE_MODE_REPLAY` (a two-player race's
kept when its replay is split), a demonstration (kind 2; kind 1 becomes 2 when the race's +0x9C is set and the display's
+0x78F6 is not 🔎) `RACE_MODE_DEMO`. Unlike Gran Turismo 3's display no mode turns into the endurance one at 10 laps or a time
limit (lesson 35 runs ten laps under the test's display). The texts are the menus' text object (0x506C14; the font's name with
`#` its variant and `*x,y` its scale in percent, 0x40BDD0) at the positions the parts give, the pen kept between two
draws (0x40C630): menu.md "Text" (Prologue's fonts). The parts:

| Part | Object | Drawn |
|---|---|---|
| 1 rank | RaceRankDisplay 0x38ECB8 | the place in `FC_48` (orange 0x5EA8F2) rolling up or down to a new one, its "st" in gray 0.9 of a digit on |
| 2 laps | RaceRichCountDisplay 0x394448 | "Lap" in `DC_12` (its width + 10, kept), the lap in `FC_26` (0.3 of the two fonts' line heights' difference lower), the slash in gray at 0.77 at the pen the lap left, the laps at 0.77 at the first lap's width (measured once and kept) + int(15 / 0.77) = 19. ✔ The 2 of "1 / 2" ends at 129.5 against the original's 129 (`14-prologue/20_race_nose_view_2nd_80kmh`; was 4 short) |
| 3 panel | 0x38D730, two lists of places in its code | view 0 (the car's own views): the tachometer and speedometer (155 x 122 at x 345 and ending at 295), the gear's box, the lamps; view 1: the small panel 0x3928A0 |
| 8 targets | RaceLicenseDisplay 0x386340 | a test's three times, each with its cup (`mark_1st` ..) |
| 9 map | RaceMiniMap 0x398958 | the course's map, the other cars' marks at 0.66, the player's pulsing |
| 11 times | RaceTimeDisplay 0x38FC40 | `FC_16` at 0.9 ending at the place, "Best" / "Last" in `DC_12`, the lap's with the stopwatch. The objects: Total + 0x2E0, Best + 0x34C (subs 3, 6), Record / Fastest / P.P. + 0x3B8, Last + 0x424, the lap's + 0x490 (vf24 0x38D548's table 0x5708A0). ✔ Best and Last show until START, then for 8 s from it and from each lap of the display's car: START (vf33 0x38CDC8) and the lap's time event (0x38B678 → vf35 0x38C988) call vf36 (0x38CA18), which starts their faders (+0x374, + 0x44C) with 0x392DA0 (hold 8 s, fades 0.15 s), stepped by 0x392C78 a 60th a step (the hold runs out on the 480th step); a test's display (RaceLicenseDisplay::vf36 0x386570) keeps them always on. Checked in the original's Tsukuba race (shown at the count, gone at 0'20; its saved state's faders at 0, state 2) and ours (`race::prologue_times_opacity`). The time goes through the text object right-aligned (0x40C3C8 with +4 = 2): 0x40C4C8 makes the box [0, int(x)] after the place has gone through the screen's projection (0x40C230 → 0x40C0D8: VU0, to fixed point with 4 fraction bits, less the GS offset, a 16th); every font set (0x40BDD0) clears the text object's + 0x64, so 0x445780 takes 0x445538: the line measured (the width is the pen, nothing taken off: 0x445328's quarter of the size is the other path's), then drawn from the box's right less it. The draw begins with the glyph the measure ended on still the previous one (+ 0x48), so a right-aligned or centered line's first glyph is kerned against its last (none between the race fonts' digits; ours does it too). The label left-aligned (0x40C378, no measure) at the place less max(the time's measured pen (0x444F28) × 1 / 0x505690 (1.0), 70) + 10 less its own width. ✔ The place's projection (0x40C0D8, the matrix read from that saved state: VU0's vf24 .. vf27 (1/320, 0, 0, 0), (0, -1/240, 0, 0), (0, 0, -1, 0), (-1, 6/7, 0, 1), the viewport's scale (320, -112) and middle (2048, 2048) in the scratchpad at 0x70003E40 / E50, the frame's offset 1728 / 1936 at +0x1A8; the matrix stays in VU0's registers, not in the EE's memory): each VU0 step chops, so 614 comes out 613.9375 and the box [0, int(x)] ends at 613, as the original's GS dump of that frame shows (the time's glyphs from 527.5, its box's right edge 613 for the row's 614), while the in-car speed's 250, the rank's 32 and the map's 16 come out whole. Ours (`race::prologue_screen_x`, test `prologue_display_places_through_the_projection`): every right-aligned line of a display that goes through it (the times, RaceTimeDisplay; the speeds, RaceDigitalSpeedmeter::vf5 → 0x40C1D0; the hybrid's mileage and fuel, RaceGasMileageDisplay / RaceGasConsumptionDisplay) ends at int of the projected place, the time's label and icon from the projected place; ✔ by picture: the race time 1 px left of before. ❓ The 16:9 frame's matrix not read (the wide picture's side added after the projection) |
| 6, 7 | messages | the penalty's line (red), the pop-ups |
| 26 | 0x38A558, 0x38CDC8, 0x38CE68 | the count (`FC_48`, 0.8 s a second), START (1 s), FINISH (3 s) |

A dial (0x397268 .. 0x397518) is its black base (`sprv_base`), the red zone's ring from the up-shift revolutions (P + 0x226), the
face and a needle drawn eight times at a sixth, led by its motion. The tachometer's face is the first of 0x5711F8's whose limit
holds the limiter's revolutions (P + 0x1C4) + 1,500 to the thousand under (6,000 .. 18,000); the speedometer's 160, 240 or 320
km/h by 1.1 x the top speed (0x3CDFF8, 0x5713D0). The needles turn from 174 to 394 and from 146 to 366 degrees round a middle
16.5 under the face's. The in-car panel's places are in a frame of 480 lines (0x38BEEC).

The race's opening (0x389D30): the course's logo (the course file's slot 49) at the bottom right from half a second for five, the
display fading in over half a second from 4.5 s before the start. A replay shows only `gt_logo_mini` until its display is asked
for (a minute's slow blink). ✔ Against the original at Tsukuba and lesson 1 (`reference/14-prologue`): the rank, laps, times, map,
dials, gear, small panel, cups, logo and count in the same places and colors. The other parts: the boost gauge (0x398520, a turbo's car, its needle by the panel's motion), the pedals' monitor of replays and
the guide (RaceABMonitor 0x391110), the Prius's panel (0x3930D8) and energy monitor (0x393718, its arrows by palette), the cones'
count (0x394028; ❓ its place is judged), the wrong-way sign (0x38A890: blinking at 0.2 s, lit 0.06), the seconds of a lead
(KeepLeader), AUTO DRIVE's word. An event's times have no label. (The steering's monitor is in the program, but nothing puts it in
the list of parts drawn.) **Square in a replay or a demonstration** (SCAJ-20066's 0x2A85A0: the pad's word 0x400, play modes 1 and 2) goes
through three displays (RaceDisplay::vf38 0x2B4738, its mode + 0x7904, the parts shown + 0x7900 by vf39 0x2B4790): 0 none, 1
the display (0xD: 0x1 the meters and the messages, 0x4 the times, 0x8 the rank and the laps), 2 the display with the
pedals' monitor (0x40; 0x4D). The camera stays as it is: there is no Dive. A replay starts with none.
A replay's display (with the display asked for: its replay mode's
"Display") shows the followed car's name, part 23 (0x38D260: RaceDisplay + 0xF20, a message in `sw_20#1*75,75`, 0x80C0C0C0), its
text the database's short name (0x38B620 / 0x4087A8: table 35's row by the car's id, +0x04; the database's language is the first
of its list, `japanese`, index 0 at the database object + 4 in the saved states: CAR_NAME_japanese, whose short names are the
names without the year, where every short name of CAR_NAME_american is " "), its kana from the disc's double-byte font
(`unicode.kf`); 🔎 its line in the box (the message's own drawing not followed). The view mode, part 24, has no object in this
program: RaceReplayModeDisplay (0x3920C0, its pictures `replay_mode_l2` / `_r2`) is never made, so nothing shows.
Picture: `~/gt4re-out/prologue8/shots/rpdc.png`. ❓ Not drawn: the
lamps of fuel and oil never light; the small tachometer's bar is cut by its width where the program tests its alpha ramp.

The
pause and results are the race movies `menu/pause.strb`, `menu/result.strb`,
`menu/result_license.strb` (Prologue's: TIME, the medal, a three-letter name entry for a new
record; its callbacks `GetTime`, `GetRank`, `GetDefaultName`, `PrizeLevel`, `EXIT_MENU`).
Its texts are drawn in `font/race.fnt` (FC_16 .. FC_48, DC_12) and the movies' own fonts (`font/menu.fnt`), and its mask
track is a box the texts are clipped to, as the program draws it ([strobe.md](strobe.md), the track's clip depth): the white
box the page drew was the mask's bar. What a passing run shows: "The license tests" above.

## The saved game ✔ written and read (`src/gt4r/save/prologue_data.*`)

Prologue's game data (`GT4MC::FileGT4GameData`, "GAMEDATA", the card's `BISCPS-15055` folder) is its
`GranTurismo4::Status` (ctor 0x401E90; size 0x402150, save 0x4021F0, check 0x4021A8, load 0x402288) written as raw
copies, each part padded to 16 bytes (0x401D20), in this order:

| Payload | Size | What | From |
|---|---|---|---|
| 0x00 | 0x10 | u32 0xFF60BAD0 (Gran Turismo 4's is 0xFF60BAD3), i32 minus the body's length, u32 the body's CRC-32 (0x498530, the table at 0x51F488: the same CRC as Gran Turismo 4's), 0 | 0x4021F0 |
| 0x10 | 0x10 | u32 the garage's car count (its list at UserProfile +0x11330), padded | UserProfile::vf5 0x402500 |
| 0x20 | 0x148 a car | the cars: nothing written (CarGarage::vf5 0x4045F0 only moves on): ❓ Prologue keeps no garage | |
| 0x20 | 0x10 | the profile's name char[0x10] (UserProfile +0x1133C; 0x402428) | |
| then | 48 x 0x2E0 | the license units, the first 0x2E0 bytes of each 0x2E8-byte unit from the license object's +8 (UserProfile +0x11350; 0x3FF190, 0x3FE998) | |
| then | 64 x 0x550 | the course units from the course object's +8 (UserProfile +0x19ED8; 0x3FD438, 0x3FCE30) | |
| then | 0x6C0 | the options: 0x6B8 bytes from Option +8 (Status +0x2F510; 0x3FFEF8) | |
| then | 0xB0 | two controller settings of 0x54 (from Option +0x6C0 +4, 0xAC apart; 0x404458, 0x4041F0) | |
| then | 0xE0 | the LAN battle's settings (Option +0x81C +4; 0x400ED8) | |
| then | 0x130 | the network settings (Option +0x900 +4; 0x4017B0 -> 0x48B308) | |

Measured on the program's own save of a constructed Status (`gt4r_diff <prologue disc> prologue-save`): 0x1E7A0
bytes (its size routine says the same, and its check accepts them); the name at 0x20, license unit k at 0x30 +
0x2E0 k, course unit k at 0x8A30 + 0x550 k, the options at 0x1DE20: the options begin 16 bytes before the course units
end (the profile's size, 0x402460, counts the name but not the cars' count block's own padding the same way), so they
are written over the last course unit's last 16 bytes; the load (0x402288) reads them in the same order.

**A new game** (the constructors' values; ours, `new_prologue_payload`, is the program's byte for byte, CRC included,
`gt4r_diff <prologue disc> prologue-save`): every ranking entry empty (a license unit's ten of 0x48 from +0x10, a course
unit's ten of 0x88 from +0x00: the time 359,999,999 at the entry's +0x10, the pass code "--------" at +0x24 / +0x68);
the options' block: its size 0x6B8 first, then (offsets from 0x1DE20) words 1 at +0x10, +0x14, +0x18, +0x20, +0x24,
+0x2C, +0x38 .. +0x48, +0x60, +0x70; 0.9 at +0x28; 2 at +0x34 and +0x54; 1,200 at +0x74; bytes 1 at +0xAE, +0xAF;
0xC63 at +0xB0; 0x100 at +0xC0 + 0x10 k for 64 rows; the two controller settings at +0x6C0 and +0x714 (the same 0x54
bytes, 0x4041F0); the LAN settings at +0x770 ("machine01", 1 at +0x7F4 .. +0x7FC, 2 at +0x840, 6 at +0x84C); the network
settings at +0x850 ("default setting", 1 at +0x870 and +0x8D4, the addresses 192.168.0.2, 255.255.255.0,
192.168.0.1, 192.168.0.100, 192.168.0.101, 192.168.0.200 at +0x874, +0x894, +0x8B4, +0x8D8, +0x8F8, +0x91C). ❓ What
the option words mean is not followed: a loaded game's options are kept as they were read and written back.

**The file**: the card's folder `BISCPS-15055GAMEDATA` (the product, 0x19BCB0, and "GAMEDATA", 0x19D250) holds the game
data file of the folder's name (the file path as Gran Turismo 4's, File::vf15), `icon0.ico` (the disc's
`icon/gamedata.ico`) and `icon.sys` (the disc's, with the title). The game data file is the payload as it is: the read (0x19C9D0) makes a buffer of the file's size
rounded up to 64 (0x4CC708, a vector's resize, the same routine as Gran Turismo 4's 0x5D0F50), reads the file into it and
nothing else, and the load (0x19D2F8) hands that buffer to the Status's check and load, where Gran Turismo 4's read
(0x1CDAC8) calls its decoder (0x1D4E60) in between. ❓ The write side (0x19C0F0) is not followed past its virtual calls,
nor the file's padded size on the card;
there is no garage file (the count is 0). ❓ The title's text in
icon.sys (the program builds it at +0xC0 in 0x19C488 with a "[%d]" number): here the title the page gives.
Not checked against a card the original wrote (no Prologue save from the console here).

**Saving and loading** (`menu/game_natives.cpp`, the card manager as Gran Turismo 4's): before a save the license
record's units (`prologue_license_units`, `menu/prologue_license.h`) and the license's default name (the profile's name)
go into the state; after a load they go back (`prologue_license_load`, `setDefaultName`). The title's Save and Load
Game start `memcard` with `save_game` / `load_game` (its GameSave and GameLoad pages); power on with a saved game loads
it (AutoLoad). Test: `disc_prologue_game_saved_and_loaded` (a gold run and its name saved through GameSave, back
through GameLoad on the next start). ❓ The course units (Prologue's course records) are kept as loaded: nothing of
ours fills them yet.

## The menus ✅ boot to a race

Power on: `memcard` (the card's warning: with no saved game, "No" goes on), the opening movie
(`prologue_opening`; Cancel skips it), the title page `prologue` (`SchoolRoot`: the School
Mode's signs), a license test's entry and the race. What Prologue's scripts ask of the program
that Gran Turismo 4's do not:

- A project's first page is its `getStartPage(arg)` (the argument the project was started with,
  `main::game.next_menu_arg`): `memcard` chooses Warning, GameSave, GameLoad, AutoSave or the file
  list; `prologue` the school, a present's page or the status.
- `MScriptWatcher(context, module, "name")`: the function by its module and name.
- Arrays' `bsearch(value)`: the index in the sorted array, -1 when absent.
- `main::game.license` (the program's license record: 48 units of 0x2E8 bytes from the object's +8, its natives
  0x1582C0 and 0x15B4D0): `getUnit(number | race code)` a unit per license test (the code by the scripts' own
  `main::prologue::getLicenseID`; the main script writes each unit's `category`), with `isPassed`, `isCompletePassed`,
  `getBestTime`, `getRankNum` (the entries in its ranking of ten, 0x3FE548), `getPoint`, `getPassCode`;
  `isPassedCategory` / `isCompletePassedCategory` (every unit of the category with a medal / gold: 0x3FF000 / 0x3FF080),
  `getDetailCount(name)` (the units whose medal is that of the names at 0x505008: none, bronze, silver, gold;
  0x3FEF78), `getTotalPoint` (their points summed, 0x3FEFA8), `forcePassedAll`. A unit keeps its medal (+4: 3 gold,
  2 silver, 1 bronze; the best, 0x3FE1A0), its points (+8: the most, 0x3FE430) and ten times in order (from +0x20,
  0x48 bytes each). The license race's end (0x19ED58) records a run: its medal, its time and its points (0x19F410: by
  the test's RACE +0x22 and +0x5B and whether it has a bronze time, 0x19F508: gold 100 x (silver - time) /
  (silver - gold), silver 50 x (bronze - time) / (bronze - silver), bronze 10; 0x19F620: 100 / 50 / 10; 0x19F670: gold as
  0x19F508, silver 50, bronze 10; integer arithmetic, ms). `recordResult` from the race's end keeps
  them with the name entered on the results page (the record and its save: above and "The saved game").
- A license race's gold, silver and bronze times go into the race menus' work (`MQuickWork` goldTime ..) from its
  RACE row as the program's race set-up does (0x1A1C10 with 0x409B70 ..): the race display's three medal lines show
  them (`~/gt4re-out/prologue/r5/lic3.png`: test 1 1'47.600 / 1'48.000 / none; `lic4.png`: test 2 0'12.180 / 0'12.200 / 0'13.000).
- A license test's car is the first of its event's pool (`demio_sport_03` for `l0p0001` on `L_20r60r2`), its grid the event's
  (1; 2 to 6 on tests 26 .. 35: "The license tests").

**The older layouts.** Prologue's `.mproject` files give a face's states as `cond_active`,
`cond_focus`, `cond_prelight`, `cond_insensitive` (0 either, 2 the bit off, 3 on), read as the
visible condition and mask over bits 1, 2, 4, 8 (a license sign's grey face shows until the test
can be tried). They have no `clip`: a scroll box's select bar shows only what is inside it (the
title's one item of eight, the arcade's Start, the five course pictures); ❓ judged from the
original's pages. Their scripts call `getDeepCopy` (a widget's copy), read a text face's `value`
where it has only its `key` (the car page's formats "%Cfff%d %C222%s/..."), and tint picture faces
with `setColor(color)` (the paint balls).
**Its pictures' alpha.** A picture face draws in a vertex alpha of 63 (mImageFace::vf63 0x2B4BA8 halves the color's alpha, 0x1D7240
halves what goes to the GS), so its pictures keep alpha as 0 .. 255, where Gran Turismo 4's have 128 for whole: the board's
background (130 .. 250) lets the film behind it show. A frame's parts (0x2A4E80) are drawn without that. `Project::set_face_alpha`.
**Arcade's pages.** The paint's name is a text of `UnistrDB` (`VARIATION` +0x0C). The settings begin with the driving assist on and the
medium tires (0x401AD8; the tires' names 0x401C20: unselectable, low, high, medium, racing; `game.assist_type`, `game.tire_type`).
The disc has no `menu/select`: a car face stands before the page's own film, with its picture on the floor (`mirror`).

**MSwitchActor's colours** (the arcade's settings buttons, the license signs): the update
0x2EB848 colours the button's `base`, `text` and `ring` by its state each picture: active base
(0.902, 0.525, 0), idle (0.5, 0.5, 0.5), insensitive (0.451, 0.263, 0) and (0.25, 0.25, 0.25); text
black when active, white idle, grey insensitive; the ring blinking while focused. The colour
objects are made by 0x2EBC48 (at 0x70C218 + 0x10 n); `prologue_switch_colors` reads their four
floats by following that routine's constant loads in the disc's program (the values match the
original's memory on its pre-race page).

**The title** (`prologue`, `SchoolRoot`): the ring of license signs, the SCE line, one item of
the select bar at a time with its arrows (School Mode, Arcade Mode, Save, Load Game, Option,
Replay Theater, Credit). **School Mode**: the item moves the focus into the ring (Status, then
the tests); a test's sign opens its entry popup and asks for `license_race` with the test's
event (`l0p0001`: `demio_sport_03` on `L_20r60r2`, one car, one lap). A license test's race
menus are the project `quick` (`LicenseRoot`: Start, Replay, Guide, Records, Load and Save
Replay, Exit; `MQuickWork.dispGuidePage` 0 opens it there, 1 on the test's guide film).

**The Replay Theater**: the item asks for the sequence `load_replay`, which on this disc is the project `memcard` with the
argument `MODE_LOAD_REPLAY` (the program's 0x10A388; there is no `labomode`): its page `FileSelector` lists the card's
replays (`FileReplayFull`, `FileReplayLicense`: the time, date, size, title and car), asks before it loads one (No focused)
and ends. A replay loaded is played and the page comes again; with none loaded (Cancel) the title comes, its cursor on the item again. The page never
sets the card manager's action, as Gran Turismo 4's does. The script puts a row for a new file before the files when
`isUseNewFile` says so; its load takes the row's index as the file's, so a load mode has none. No script gives the list the
focus, and its rows are made after the page has opened: the box has the focus once it has rows (`widget_children_changed`).
Here the list is the data folder's `replays/`, those of a race of this disc (its event, course and cars), with the course's
name for a title; it runs without a card too. Save Replay writes the file at once, without the page. ❓ Load Replay in a
race's menus (`MODE_LOAD_BESTLAP_REPLAY`) opens the page with nothing to list: Prologue's ghosts are not kept. Test:
`disc_prologue_replay_theater`.

**Arcade** (`prologue_arcade`): `TopRoot` (Start / Option / Exit over the film), the course page
(the course's film, logo, map and five pictures from the store house), the car page (the 3D car on
the cloud studio, maker and model logos, the spec pills in the region's units: Japan's PS and
kgf.m), the paint balls, the settings popup (Transmission, Driving assist, Tire grip, START), then
`single_race`. Its race is its event's: `gt4p_dirt` when not run against opponents (the option
`run_with_enemies` 0), `RACE` +0x3E the grid (1) and +0x43 the laps (2), which the scripts do not
set. With the option page's opponents on ("筑波、富士、NYに敵車を出現させる") the car's own event (`car.race_code`,
`_h`, `_p` by the difficulty): six cars from its pool, the grid page listing them (`grid1CarName` ..). The option page's
`getDeviceConfig("CHEETAH")` counts from 1 (❓ the device's default).

The car page's bar has a row for each of the list's cars; those not acquired yet (`isSelectable`) or not for the course
(`isDirtRunnable`, `isRoadRunnable`) are disabled (`makeDisableList`, menu.md "SelectBox"): the keys pass over them, so they are
not seen. On a dirt course the script's `car_code` is `gt4p_md_` + the car, an `ENEMY_CARS` row: the car with its dirt parts (35
rows; the request keeps the car and the row, `RaceRequest::car_enemy`), and the tire grip is `unselectable`. Test
`disc_prologue_arcade_car_page`.

Pictures (under `~/gt4re-out/prologue/r4/`, not kept): the title ring (`d1.png`), the arcade
pages (`f2`, `f3`, `h4`, `h5`, `i6`), the pre-race page (`m1`), the race with its display
(`m3`, `n1`, `k3`), the pause (`p1`), School Mode's ring (`q1`), the license race (`s3`, `t2`) and
its results (`u1`). Against the reference: the title, arcade, car, paint, settings and pre-race
pages match the original's layout; the pre-race page runs the race behind it as a replay shows one (below); Japanese words are drawn by
`menu-draw` (the settings' labels and START are blank here). ❓ Not done: the license tests'
target times (the `RACE` rows hold none; not located), the dialogs' Japanese text; the license results (see "The license tests").

## The cameras of a race ✅

- **The driving views** (CameraSys::CameraOnBoard; addresses of SCAJ-20066 v1.00): the change-view button steps through 0x424BF8:
  **0, 1, 20** — the in-car view, the chase view and a higher chase view. (Gran Turismo 4's third, mount 6, is a place ahead of the
  car that looks back at it here.) The pad gives the camera the step and the look back, nothing else (0x2F8EA8).
  - **In-car and chase** (0x2F8FC0): the car's mounts 0 and 1 (1.5 m up and 6 m behind on nearly every car). The in-car view has the
    shake of Gran Turismo 4's, and neither its nod nor the hits' jolt. The chase view's heading follows the car's through a spring of
    30 / 10 (0x47E478, 0x47E480, stepped at 0x2DACE0; Gran Turismo 4's 120 / 15: the car turns further in the picture), its pitch
    20 / 10 as there.
  - **View 20** (0x2F9460): 7 m behind the car's point and 2.7 m above it, 15 degrees down, with the car's heading at once; no pitch
    or roll of the car's.
  - SCPS-15055 v1.01 the same: the view list 0x504668 (0, 1, 20); CameraOnBoard::vf9 0x3D2000 takes views 0 and 1 to 0x3D24D8
    (the mount's place, the car's turn), view 20 to 0x3D2978 (2.7 m up, 7 m behind, 15 degrees down; looking back turned half
    round about the car) and every other to 0x3D2750 (the mount's whole record).
  - **The replay's places on the car** (CameraRideOn, SCPS-15055): Gran Turismo 4's tables, 0x504680 ahead 0, 1, 20, 7, 5 and
    0x5046A8 back 0, 1, 20, 8, 9 (the first three turned back); held Right 11, Left 10, R2 4, L2 3 (0x5046D0). Its vf9 is
    CameraOnBoard's, so the third place is view 20, the high chase view (looking back in the second table), not a mount of the car.
  - Ours: `DriveCamera::set_prologue`, `kPrologueViews`, `kHighChase` (view 20 in the race and the replay). The program has no view
    option; the last race's view is kept as Gran Turismo 4's is, the third as BONNET. Test `drive_camera_prologue`.
- **The opening** (CameraSys::CameraStarting, 0x3D3A90; `race/start_camera_prologue.*`): the last record of the course's REP4 in
  slot 45 (a race) or 46 (a replay), its eye (+0x34) and look-at (+0x40) curves in the followed car's frame (x to the left, z
  ahead; whatever the record's kind: L_fisco7's replay has 0), the picture upright in that frame. A car on an odd place of the
  grid (its +0x3FA8, from 0) has left and right changed over (0x2FA6A0 in SCAJ-20066): the player's in a race of six, the last
  place. At t = 1 - n / 1,200 with n the start's count less 60 steps (a race) or plus 60 (a replay). A race's path runs
  to n = 0; in a replay the view stands where it is below n = 59 and the car drives out of it (0x2FA688 in SCAJ-20066).
  A race's ends 1 s before the start, with dissolves of half a second 2, 1 and 0 s before its end; a replay's 1 s after the start.
  Tsukuba's race: the approach, the tail, the nose; its replay: the nose rising, then one shot a second (tail, side, above, nose).
  Test `disc_prologue_start_camera`.
- **The lens**: a camera's angle A (degrees, field +0x0C) shows a half width of 10 / 7 tan(A / 2) at 4:3 (4/3 x 480/448: the angle up
  the 448 lines), measured as 1.43 on three shots of the original (the opening, the grid page, a trackside shot).
- **The pre-race page** runs the race behind it: the computer drives the player's car too, the replay's opening shots for ten
  seconds and one, then the course's replay cameras, no car heard (✔ the original's Tsukuba page, 45 s).
