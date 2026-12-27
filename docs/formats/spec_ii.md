# Gran Turismo 4 Spec II

Gran Turismo 4 Spec II 1.10 is made from the online public test (SCUS-97436 v1.00): the same program file but for one call, which
goes to a module of its own (loaded at 0x68A480). The module changes some of the program's instructions and data as it starts and
adds calls for the menus' scripts. Addresses below 0x68A480 are the online public test's program's, the others the module's.
Facts read from the disc's own program and data. ✔ also checked on the running original, 🔎 read but not confirmed there,
❓ not known.

Code: `src/gt4r/menu/spec_ii.*` (the calls), `src/gt4r/race/spec_ii_switches.*` (what they set, as a race reads it),
`sim::Program::spec_ii` (the changes that are always on).

## The program's module: the script calls

On the car class (0x132E60):

| Call | What it does |
|---|---|
| `getPerformanceIndex` | the car's performance index (no script of the disc asks for it: not written) |
| `makeNew` | `DebugMenuRoot.setNewCar` calls this diagnostic (0x68B4F4). It prints the odometer and engine condition and leaves the car unchanged. |

On the game object:

| Call | What it does |
|---|---|
| `toggleBonnetCam`, `toggleRoofCam`, `toggleInteriorCam`, `toggleRaisedCam` | a view of the view button on with any argument, off without one |
| `toggleGT3Cam` | the option "Loose Chase Camera": on with any argument, off without one |
| `toggleTriggerSensitivity(n)` | on above 0: the pedals' buttons read over a trigger's whole travel |
| `toggleGaugeMode(n)` | the option "Race Gauge Mode": -1 Default, 0 Always Analog, 1 Always Digital; another number changes nothing |
| `setTransmissionVolume(n)` | the gearbox's whine: 0 off, 1 .. 3; another number changes nothing |
| `overrideLaps(n)` | the race's laps when n is above 0, the race's own again otherwise; without an argument it answers the last n |
| `toggleMultiCategoryAI(n)` | not 0: opponents of every category |

A class `MMyModule` has `GetHookSTDCVersion`.

The module's own data start with the bonnet, roof and interior views on and the raised one off. The boot project's scripts make the
calls again from the saved options (`entrance_addr`: `vm=`, `c=`, `g=`, `tm=`) at every start; they have no call for the raised
view. The Gran Turismo mode project calls `overrideLaps(-1)` and `toggleMultiCategoryAI(0)` as it loads.

## The program's module: races

### The view button (0x23F438, 0x23F444 to 0x68ADB4)

The round, by the cars' camera places ([camera.md](camera.md)): 0 (the first view), 1 (the chase view), 6 (bonnet), 7 (roof), 18
(interior), 20 (raised: the high chase view, at no place of the car's), each of the last four only while its switch is on. A view
that is not in the round is followed by the first. ✔ (the order, with all four on)

The cars' files hold the places' positions for these views. On 734 of the 816 cars with places the disc's places 6, 7 and 18 differ
from the online public test's: 6 is on the bonnet (pitch -1, zoom 1.74), 7 is where the online public test has 6, 18 is beside the
driver's head (pitch -2, zoom 1.8). All three have the flags 0xF: the car is drawn and the view is steady.
✔ The round's five views at El Capitan's start against the original's: the Micra '03, the ESSO Ultraflo Supra '01, the RX-8 Concept
(Type-I) '01 and the mm-R Cup Car '01. From inside, the car is a dark outline with the bonnet in its colors.

The round is each player's own in a two-player battle. Here: `SpecIISwitches::views`. With all the views on ([cameras] race_views) ours come beside these, and the player's own cameras
after them. The last race's view is kept where the original begins again with the first one.

### Looking back (0x240254, 0x68AC50)

Every place of the car's turns half round (the online public test turns place 6 alone). The car is left out of the picture while
looking back from places 6, 7 and 18, as the online public test does for 6. ✔ Here: `DriveCamera::set_spec_ii`.

### The chase view

The chase view follows the car's heading with a gain and a damping for moving toward it and another pair for moving away (0x2063D8;
bytes at 0x6635D8). The module writes them over whenever `toggleGT3Cam` is called:

| | gain toward | gain away | damping toward | damping away |
|---|---|---|---|---|
| online public test | 120 | 120 | 15 | 15 |
| off | 120 | 15 | 15 | 15 |
| on ("Loose Chase Camera") | 30 | 10 | 10 | 15 |

The numbers are taken as a race starts ✔. On, the car turns further out of line with the view. ✔ Here: `sim::rules::set_loose_chase`; the chase view takes the simulation's
followed heading and pitch (`CarState::follow_heading`) on Spec II and on the online public test, whose follower differs from
SCUS-97328's (no mean of two accelerations, an eased pitch).

### The first view's movement

- The pitch sway (0x20B590) returns at once: no nod. (The roll sway, 0x20B6E8, does so in the online public test already.)
- The hit's jolt (0x20B718) answers 0: a crash neither shakes nor blurs the first view.

Both are always so. The speed shake stays.

### The gauges (CameraManager's virtual 37, 0x238000)

The race display chooses its panel by the place's number the camera manager answers (RaceDisplay's virtual 12, 0x1C2648): 0 the
driver's panel with its dials, every other the small digital panel (6 has a layout of its own, which looks the same ✔). "Always
Analog" makes the manager answer 0 ✔ (the dials in every view), "Always Digital" 1. Here: `SpecIISwitches::dials`.

### Sound

- **The gearbox's whine** (0x27EAD8) takes its gain from another column of the table of gains by view (0x663800, five views of 24
  columns in one run; [sound.md](sound.md)): level 1 column 19, 2 (as the module starts) column 11, 3 column 25, which is column 1
  of the next view's row; the online public test's is column 4. Level 0 is column 255, past the table: the words there
  are 0 in three of the five views' rows and a huge negative number in the other two, which is silence too ✔. The module's
  setter writes the column into the immediate operand of the program's instruction at 0x27EAD8 (the gain column's load) through
  its patch routine. In 1.10 the initial write of 11 precedes the four choices. Levels 0 through 3 use
  255, 19, 11 and 25 respectively ✔ (read in the running program). The four columns come from the last
  four writes (`RaceSoundTables::set_transmission_volume`), and a program without them keeps its own gain (test
  `disc_spec_ii_transmission_columns`).
- **The exhaust's banks** (the folders' names at 0x6F02B0): `sound/exh0` .. `exh3` by the muffler, the same with a turbo and
  without. The disc's `normal` and `turbo` folders are not read. Here: `CarSoundFiles::shared_exhaust`. Every car has a bank there
  with every muffler and turbo kit it can carry (744 cars, 9,319 combinations, 997 banks), and every layer of them loops ✔ (test
  `disc_spec_ii_car_banks_play`), so a missing bank is never reached; here a missing one falls back to `normal` / `turbo`.
  Next to the beta's banks: 890 of the `exh` files are the beta's `normal` / `turbo` bank of the same car and muffler, 1,068
  differ, 2,399 are for cars the beta has no bank for; of the engine banks 897 are the same, 42 changed, 166 new.
- **The race's effect banks** (`sound/gt4race.ins`, `gt4race2.ins`): the same programs and tones as the beta's; only samples
  differ: pebble, cheer and the crowds in the first, clash10, clash11, backfire, backfire2, on_skill (the skid) and turbine2
  (the gearbox's whine) in the second.
- **Heard against the program** ✔ (its own recordings beside ours, Test Course practice from the nose): the Shelby Series 1, the
  787B and the Corvette C2 (new banks) at idle, full throttle through the gears, off the throttle, braking and a standing start.
  The player inputs (revs, sides, Doppler) of the engine, the exhaust and the wind are the same numbers; at idle the spectra match
  0.999 and every octave from 80 Hz up is within 0.4 dB. The 787B's gearbox whine at Transmission Volume Off, Default and Loud:
  the 600 .. 1,300 Hz octaves within 0.4 dB of the program's at each.
  In a race with five opponents (the Sunday Cup, from the opening shots through the start and the first gears), the FPV GT '04,
  the R89C, the R92CP, the Prelude Type S '98, the Escudo Dirt Trial Car, the RX-7 Type RS '00 (also with the Stage 4 turbo kit),
  the S500, S600, S800 and S800 RSC, the Audi S4 '03 (also with the Racing muffler, whose bank is the same file), the NISMO 400R,
  the Pajero Evolution Rally Raid Car, the 787B, the Corvette C2 and the Ford GT '05: the program plays the engine and exhaust
  banks ours picks (test `disc_spec_ii_car_banks_as_played`), all six cars' engine, exhaust and wind inputs are the same numbers
  (the levels' median difference 0.00 dB). Over the opening shots, the opponents' engines near and passing included, the whole mix
  matches 0.996 .. 0.999 with every octave from 80 Hz within 0.6 dB; through the start and the first gears 0.983 .. 0.997, the
  octaves mostly within 1 dB (up to 2.6 dB at 80 .. 320 Hz once the cars' places part). The spool, the gearbox's whine and the cabin's rush are held at the
  program's levels ([sound.md](sound.md)).
- **The engine sound's levels** (0x212D68 .. 0x212DC0 in 0x212CD8, `sim::rules::engine_sound`): a hybrid is not silenced while its
  engine is under its idle. A load under 0.105 becomes what a register happens to hold and the exhaust's last level is taken as 0 in
  its mean, so an engine off the throttle stays heard. ✔ The register holds 0.5 after the steering force of a car with a player at
  its wheel (0x216A88); a car of the computer's leaves that routine before it, and the car's roll (F +0x58C, read at 0x2301C4)
  stands there.

### The pedals' buttons (0x319114, 0x31911C, 0x319194, 0x3191F0)

A DualShock 2 button's pressure for the throttle or the brake is doubled and then full at 35 % or 65 % of its range. On, neither is
doubled and both are full at 90 %. The scripts switch it on when the throttle or the brake is on an analog trigger.
Here the switch is kept for the scripts and changes nothing: no pad here reports button pressures (docs/specs/input.md), and a
trigger already has its whole travel.

### The player's car from rest

Not the module's: held against the running program ✔ (its car record read each step, World Circuits' practice on Tsukuba, the
car braked to a stop on the main straight after the run-up, Cross held, automatic or manual, ASM and TCS on as the options leave
them, the cars as the garage has them: the Demio Sport '03 on the road tires Spec II's parts give it as sold, the Corvette C2 '63,
the Impreza WRX STi '02 (four-wheel drive) with each gearbox, the 787B '91). The throttle pedal ramps a sixth a step; the engine
speeds of the launch, the clutch's slip and lock, the TCS's cut of the throttle, the automatic gearbox's shift points and how
long its clutch stays in the shift state (about 32 steps for the Demio's first shift, 22, 16, 12 and 10 for the faster cars') are
the program's, and the speeds stay within 2 % of the program's through the gears, mostly within a few tenths of a km/h (test
`disc_spec_ii_player_launch`). The run-up leaves a manual gearbox in second, and the car starts in second. A launch depends on
the place: here the four-wheel-drive car from Tsukuba's grid shifts about 2 km/h earlier than from the straight.

### The laps (DynamicsConductor's virtual 38, 0x21A464)

Above 0 the number is the race's laps: its display, its end, its pit stops and its results. The conductors of the free run, the free
practice, the license tests and missions, the machine test and the races between machines have a virtual 38 of their own, which it
does not change. The Event Synthesizer sets it to its event's laps; the race length multiplier (R1 on an event's Entry) to the
event's laps times the factor. The race's own menus (the quick event's and the quick championship's) call it again as they open,
after the race was asked for, so here it is read at each run's start (`SpecIISwitches::race_laps`).

### The opponents' category (0x308578)

On, every car's category is answered as 0, the player's too, so Arcade's picker ([menu.md](menu.md) "The race's entry table") draws
from the whole list. Here: `opponents::PickInput::any_category`.

### At the program's start

- 0x6605F4: the second of the two pictures of `advertise/us/main.img` shown before the menus is number 1 (the Polyphony Digital
  logo) in place of number 3. Here these pictures are not shown ([menu.md](menu.md) "Before the menus").
- 0x5225F0: the memory the module is in is not cleared. Nothing the player sees.

### Dates in the rankings (0x31F728)

A ranking entry's date (the license tests' and the courses' Ranking pages, `getDate`) reads day/month/year ("20/12/2026"); the
base game's (US 0x42E660, Europe's too) reads year/month/day. Spec II's program asks 0x588E50 of the region's number (0x69AC80; the
table at 0x72A0A0: JP, US, GB, FR, DE, IT, ES, PT, KR, CN, TW, DB): the year first for Japan, Korea, China and Taiwan, else the day.
The program sets US at its start, and the language page's languages (US, FR, DE, IT, ES) are all day-first ones, so the day always
comes first (✔ the original's B-1 Ranking page).

## Title, Arcade and options

- **Start.** The language page comes first (US, FR, DE, IT, ES). Without a game it then asks whether to make one; No leads to "GT mode
  is not playable", whose No asks again and whose Yes goes on to the opening and the title. Yes shows a welcome, then the name page:
  four boards, up to 30 characters, with digits, spaces and marks. With a saved game the opening follows at once. The language sets a new
  game's units: miles and HP in English, kilometers and CH, PS or CV in the others. A language changed in Options leaves the units.
- **Settings kept in a text.** Spec II keeps its own settings in the option `entrance_addr` as `key=value` pairs with `;` between
  them. `r` holds the randomizer bits, `o`, `u` and `t` the driving assists, `as` the A-spec reward, `so` the highlight for owned cars,
  `vm` the display mode (0 normal, 1 480p, 2 1080i), `c` the camera bits (1 bonnet, 2 interior, 4 loose chase, 8 roof),
  `g` the gauge (-1, 0, 1) and `tm` the transmission volume (0 .. 3).
- **Driving assists.** `GTmodeProject::refreshRideCar` applies `o` to oversteer ASM, `u` to understeer ASM and `t` to traction control.
  Each independently keeps the car's setting (-1), turns it off (0) or sets level 1 (1). Off writes zero. Level 1 writes 2 to
  both indices of the corresponding ASM pair (equipment +0x157 and +0x159) or the fitted TCSC row's +6 to equipment +0x156.
  A refresh increments the positive ASM variables in the running project, so another refresh can raise the level again.
  [Online battle](../specs/net.md) starts from the saved choices each time and applies them to a race copy.
  All 27 combinations agree with the first refresh on all 744 cars as sold.
- **Title.** Arcade, Gran Turismo Mode, Replay Theater, Options, the credits and Spec II's own credits (two pages: `textdata/c1.txt`
  and a picture with a code).
- **Arcade.** Single Race, Time Trial, 2-Player Battle; no LAN battle and no online item. All courses (20, 13, 12, 7 by category) and
  744 cars are open from the start, 371 by era. L1 and R1 on the car page move ten cars. Up on a car asks to add it to the favorites.
  Laps go to 99 in the race and, on its own setting, in the battle. A car a mode or a surface does not take is refused with a dialog.
- **Race Options.** Transmission and seven switches: Position/Timing (`race_display_config`, set when Off; [race_display.md](race_display.md)), Meter,
  G-Meter, Suggested Gear, Lap, Map, Steering. Meter Off turns G-Meter and Suggested Gear Off and closes them. No switch hides the
  current lap's time or the mirror.
- **Other options.** Sound has the transmission's volume. Screen tries 480p or 1080i for 15 s and asks to keep it. Monitor holds zoom
  (0 .. 5), distance (200 .. 1200), width and height (100 .. 2500), aspect and scale (0 .. 5) and borders (0 .. 300). Secret holds the car, course and
  opponent limits and the special tuner. Language shows only with more than one language and not during an event.
  Here Screen opens Display Settings. Monitor keeps Zoom and Distance, the two controls for the race camera.
  The other monitor values stay in the save. The app sets the picture's shape and size.
- **quick-challenge.** The program's sequence "challenge" shows this project. Nothing on the disc starts it.
- **Two handlers for one button.** The Screen page's file also gives Arcade Options' Cancel an `onActivate`, the same as the Arcade
  page's own; coming later, it is the one that runs. Options has no Network tile, so the Network page's handlers never run.

## Gran Turismo mode

- **Map keys.** START opens Spec II Settings, SELECT the Quick Menu (GT World, Home, Event Halls, Car Settings, Options, Cancel), L1 Home,
  R1 the dealer of the car being driven, L2 GT Auto, R2 Tuner Village when that car has a tuner. 38 places show; `Special` stays hidden.
- **Settings.** Beside the ones under Options above, `r` holds the randomizers (bit 0 prize cars, bit 1 tracks) and `so` highlights owned cars.
- **Randomizers.** FNV-1a of the player's name and the race's label gives the seed of `MRandom.GetValue(0, size, seed)`. Tracks come from
  `projects/specii/EventSynthCourses` by the race's tires and grid (dirt tires `rally_dirt_courses`, snow tires `rally_snow_courses`,
  else under 6 cars `rally_road_courses`, else `six_car_courses`), prize cars from `PresentData`'s `allcars_carlist` (744 cars). A prize
  car's text is the name, the present's event or license and its reason (`GT4Ram_sunday_0000win`, `GT4Rl0ball_gold`); its paint is
  drawn without a seed. The present page marks a drawn car with a shuffle sign. A hall keeps showing the event's own tracks; the drawn
  one shows when the race is entered.
- **Race length.** R1 on a race's Entry / Preview step: x1 to x10, kept in `option.LAN_auto_machine_num` (not in the endurance hall:
  there R1 does nothing, `EventHallRoot::is_endurance`, so its races run their own laps); the step's "No. of laps" shows
  the race's laps times it. The prize page pays the place's prize times the laps run over the race's own (the Sunday Cup's 2 laps: 5th
  at x2 Cr.1,000, 2nd at x10 Cr.15,000, counted down on the page as any prize). Gran Turismo mode's script sets the option back to 1
  while no championship is left in the middle, so the next race's step starts at x1.
- **Regulations past with R1.** The event won, completion at least 20.0 %, no dirt or snow tires asked for. The endurance hall opens at
  20.0 %, the Extreme hall with license IB. The regulations' page then says "Event complete - press R1 to ignore regulations" and R1
  opens the event's page with the car being driven; its races pay and count as any other (a won race keeps its gold).
  ✔ Against the program on the same cards: without IB the Extreme hall gives the error "International B License required"; under 20.0 %
  the Endurance hall gives "... a game completion percentage of 20."; OK goes back to the Quick Menu; the Formula GT enters Gran Turismo
  All Stars' first race with the same grid.
- **License and mission results.** The test's grade (0x2B6F88) is the base game's (0x3F8AB0: the first target the time is within, none
  0x157529FF) with one more branch: a test of kind 8 (its settings' +0x2) is judged by its time limit (0x2B7BF8, 0x2B7C80) instead, and no
  license test or mission on the disc is of that kind. A mission's result (0x115618) is the base game's 0x11C328: the place's prize
  whatever the place, the record, the score and the day.
- **Prize cars.** A present that names no paint gets one drawn without a seed (`MRandom.GetValue(0, getColorNum())`), the hand-picked
  ones as well; each car given is a day in the diary (a car got, how 4), so the race that completes the Sunday Cup moves the calendar three
  days with the event's car and the Beginner hall's (Mazda RX-8 Concept (Type-II) '01, "this prize is available to win just once").
- **Own regulations.** `CustomRegulations/<event>` holds `category;direction;value` joined by `#`; the categories are CarType, Price,
  Weight, Power, Displacement and EngineType. The last rule alone decides whether the car is refused.
- **Typical opponents.** `textdata/raw/TypicalOpponents/<event>`: names split by `;`, two columns, at most 32.
- **Descriptions.** `textdata/raw/CarDescriptions/<number>.txt`, the number from `MCarData.GetDescriptionID`.
- **Dealers.** A closed counter is gray. `DiscountData` has the discounts by week (`discount_week<N>`: maker, share paid). The Polyphony dealer
  opens at 100 %, with missions 35 to 40, the Nürburgring 24h, Formula GT or GT World won, or with a Formula GT '04 owned.
- **GT Auto and tune shop.** Repaint 5 % of the price (special paint 6.25 %); a maker's wheels 1,000 Cr and others 500 Cr
  (`makerwheelinfo`); Rigidity Refresher a quarter of the price up to 35,000, Full Restoration half up to 250,000. A repaint
  is a new car in the new paint (`copyGarageCar`): it takes the next free place and is driven, its oil is replaced, the owned and
  fitted parts and the settings are copied, and the old place is cleared (no credits); no day passes. A Full Restoration is such a copy too.
  The Rigidity Refresher is refused while the body has no wear, the Full Restoration while the odometer is 0 ("These parts have already
  been applied."); the restoration's question has Buy focused, a part's sheet Cancel. The tune shop's Others sells the drivetrain parts
  (type 10): a car of `DrivetrainSwapCars` has a second DRIVETRAIN row, the VCD controller; fitted, the car is four-wheel drive, since
  `getDTrain` and `getDTrainType` read the drivetrain row of the car's current sheet (the online public test's 0x12C680 / 0x12C818).
  The discount of the week shows on its maker's counter as "-N%" (the text's `%%` is one percent sign); a new car there costs the
  price times the share, by 100.
- **Used cars.** The week's list is `usedcar/<zone>_used<week>`, the weeks counted from the day Gran Turismo mode starts and round
  in 100; the cars' seeds step by 311 (the online public test: 111). Sixteen of the US lists differ from the beta's (weeks 0, 1, 2,
  5, 10, 14, 16 .. 20, 31, 40, 51, 58, 63); the other zones' are the beta's. Every week on all three lots reads its week's list and
  each row has a car and a price (test `disc_spec_ii_used_cars_every_week`). ✔ The original with its calendar set to weeks 0, 17,
  31 and 63: Used Car Showroom II's first rows (names, prices; week 0 also the mileage) are ours.
- **Garage.** Also sorted by length, displacement and engine type, by the values' texts.
- **Name.** Up to 30 letters, with figures, marks and spaces, on four key sets.
- **Event window and car page keys.** Select opens and shuts the window's list of cars that may enter. On a dealer's car page Start hides
  the list and the page's lines (the car alone; the list moved to y 900, so the pointer goes out of sight below the screen) and
  shows them again; L1 and R1 move the list ten cars, held at its ends.
- **Car zoom.** In `BuyCarRoot`, `CarViewRoot`, `CarPaintRoot` and `EventCourseRoot`, the page's `onTick` watcher reads the
  vertical right stick (pad 0, channel 1) and eases the car face's `view_angle` toward the chosen zoom. Up brings the car closer,
  down moves it away, and centering the stick restores the starting view. The page's `zoom_range` sets the travel.
  The wheel and a pinch over the car hold that same input until the player moves the stick or leaves the page.
- **Button codes.** Five pages have a key sequence of their own (`craft_command`; a wrong key starts it again, the calendar must have
  begun): the map's (fourteen keys, the arrows then L1 R1; the arrows also move the map's focus) gives 10,000,000 Cr; the License
  Center's (eight) gold on all sixteen tests of the focused license, a day each; a license's page of tests (eight) gold on the
  focused test and a day; Driving Missions (thirteen) the hovered mission cleared (MISSION CLEAR shows) and a day; an event's list
  of races (eight) the focused race won and a day. With the scripts' `is_debug` set, R1 alone is the code on the License Center and the event list. The
  date at the top moves on when the map shows again. Select opens the Quick Menu on the License Center, a license's page of tests,
  Driving Missions and an event's page.
- **Script parts nothing reaches.** The raffle page after a quick event (`RaceEventProject::RaffleRoot`) opens only with a prize
  number above 0, and that number is set to 0 and never changed. The debug page (`DebugMenuRoot`, with its own lap override, credit and
  car list functions) is opened by no page. `EventHallPopup::clearMenuRefs` and `DescriptionPopup::setupSlider` are named by no code (the
  Quick Menu's and the race setting window's own functions of those names run). Status's Start runs its earlier-game check only
  outside the online public test's branch, which Spec II's program is. Gran Turismo mode's project-wide `onKeyPress` takes no key.
- **Which script code runs.** `GT4R_VM_COVERAGE=<file>` makes ours note every script instruction run (merged into the file at exit);
  `gt4tool script-coverage <disc> <file> base=<other disc>` lists the functions new or changed against the other disc (variable slots
  and line numbers ignored) with what of them ran and the lines never run.

## The data
- Tables (beta in brackets): GENERIC_CAR 744 (723), RACE 725 (713; 189 new labels, 177 gone), ENEMY_CARS 2,736 (2,558), COURSE 114 (110),
  DEFAULT_PARTS 3,121, DEFAULT_PARAM 1,162, ENGINE 746, DRIVETRAIN 885 (four-wheel-drive swaps: rows ending `_b`), GEAR 2,333 (2,265),
  TURBINEKIT 1,855, SUPERCHARGER 93, WHEEL 1,204, TIRESIZE 288, ALLOW_ENTRY 73.
- Courses: 111 files, the beta's unchanged and `tt_valencia` (row 177): 4,150.2 m, 14,689 triangles, 79 checkpoints, 6 grid places, no
  pit. Rolling start: 100 m before the line, 80 km/h, 150 m apart. Rows tt_infineon, tt_suzuka, tt_tsukuba (178 to 180) have no file.
- Events: 479 races in the menus, 434 ask a license; 85 license tests, 40 missions. The Sunday Cup has three races (r_mini,
  grandvalley_east, r_route5_club), 3,000 credits for a win.
- Missions 35 to 40: one opponent, 2 laps, rolling at 60 km/h, the rival 10 m behind to 500 m ahead; assisi, capri, paris_rally,
  midfield, yosemite, nurburgring; 40,000 credits, mission 40 150,000. Mission 22's places moved 5 m.
- Event rules of its own: [database.md](database.md) "Spec II's own event rules".
- Event Synthesizer: rows eventgen_0000, eventgen_2car_0000, eventgenlong_0000, placeholder course Tsukuba; the scripts set course and cars. The two-car row (a
  grid of 2) is for a car of open model type 2 or a test car: of the opponents the scripts choose for the course the race runs
  the first ([menu.md](menu.md) "The race's entry table"). `eventgen_0000` has no pool: its races run the scripts' opponents
  only, as many as the course takes (Las Vegas two cars; [ai.md](../specs/ai.md) "The places and the scripts' opponents").
  Its prize is the race page's own (quick-event's PrizeRoot): more for the distance driven (the course's `CourseLength` times
  the laps) and for a better place, at most 1,500,000; at Las Vegas 2,000 whatever the place. The record and the prize total
  take the row's prize of the place as for any event. ✔ The original at Tsukuba (2 laps, 2,115 m a lap): 6th 2,110 Cr.; ours
  the same, 1st 16,790, 2nd 7,560, 5th 2,890 (test `disc_spec_ii_event_synthesizer_prize`); Las Vegas 2nd 2,000 in both. The
  diary's day keeps the best lap (at Las Vegas the run's time, its one pass).
- Missions 35 to 40 have an empty course map on their start page: their pictures (`piece/license_map/l0m0035` .. `l0m0040`) are one transparent pixel.
- ✔ Missions 37 and 40 run beside the original on PCSX2 from the same card, untouched, the car's record read every step. Mission 37:
  up to 3rd at 105.2 km/h and back to 2nd at 100.3 km/h 44 steps later in both (three runs of the original). Mission 40: within
  3 mm and 0.3 km/h of the original until the computer hands the car over on the first bend; from there the pad's slip aid, which
  follows the yaw acceleration (F + 0x63C), steers the car, and the two drift about 2 m apart before the barrier, the original's
  brushing it first (77 km/h, then 16 at the barrier; ours 85, then 33). A change of 1e-4 rad/s in the yaw rate once during the
  run-up makes ours brush it the same way: the run there is that sensitive, and PCSX2's arithmetic is not the console's.
- Presents: hall_clear (8), aspec_1 to aspec_3 (10,000, 15,000, 20,000 A-spec points).
- Entry list of kr_hyundai_sport names one car id (2403) not on the disc.

## Assets

- **Cars.** 744 cars. New bodies: `fpv_0003`, `hydi0008`..`hydi0010`, `lxus0011`, `mazd0093` (with an open one), `peug0013`, `vxhl0001`,
  `vxhl0002`; `hydi0007` is on the disc without a car. `ttho0005` has paint rows without a car. Most other bodies differ from the base
  game's in their camera mounts only.
- **Jay Leno Tank Car '03 (intentional difference).** Spec II's open race file (`car/open/jay_0001`) is identical to
  `car/lod/jay_0001`, with cockpit kind 0 and no driver. This holds from 1.0 through 1.10. GT4 Revisited restores the
  online public test's open cockpit kind 6 in the race's in-memory copy. The driver from `character/classic2.mdl`
  uses the car's existing seat, steering wheel and gear lever positions. The wheel turns with the driver's hands.
  The stock gearbox uses a selector (kind 4) with one position for all forward gears and another for reverse.
  A mod's replacement file takes precedence. See `disc_spec_ii_tank_car_driver`.
- **Auto Union V16 Type C Streamline '37.** The seat stays empty in races, as on the online public test.
  Its [embedded driver set](model.md#the-driver-in-the-car-0x34) is incomplete even though its showroom file has a complete one.
- **Bodies without their driver or swapped.** `ford0013` and `nike0001` have no driver. `chry0001` and `toyt0030` have another race body
  but the old paint file, whose changes are put on the whole car file wherever they fall.
- **Paints.** More paints than the base game: `bmw_0010 bmw_0014 dodg0002 fdeu0007 lnca0005 mbnz0018 nism0002 niss0033 re__0001 re__0006
  slen0001 subr0002 subr0005 subr0029 toyt0006 toyt0025`. `mazd0036` lists a ninth paint that its file does not have (nor does the base game's).
- **Paint and wheels.** A paint's changes can cover the wheels in the car file (the NSX '97's last paint has white rims).
- **Wheel** `mits0072`, named MI0303, is first in GT Auto's Mitsubishi wheels.
- **Circuit Valencia** (`tt_valencia`) has the reflection mask (slot 13)
  and the reflection sky (slot 50) but no mirrored scenery (slot 9), so its road mirrors the sky alone. See course.md.
- **Pictures.** The tuners' 245 pictures are 8-bit, 960x450 but for one smaller. The other new pictures and the fonts are of the base
  game's kinds.
- **Names.** Cars have Japanese and American name tables only; the other languages show the first.
- **Wide picture.** The language page turns the game's wide mode on at every start. The original then draws a squeezed 16:9 picture: on
  a 4:3 screen its texts and cars look narrower than ours, and long names fit that are cut at 4:3. Its scripts have a layout of their
  own for each shape. With Options > Screen at 4:3 the original's pages are as ours, down to where a name is cut.
