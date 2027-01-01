# Online races

Two or more copies of the game race each other, each player with his own car: on one network (LAN) or
through a relay server. The transport is the shared engine's, unchanged (`engine/gt3r/src/net/`:
the lobby, the reliable channel, hole punching, the relay, the clocks' agreement; its
`docs/dev/ONLINE.md`). What is Gran Turismo 4's is here: the car's state, the posed cars, the
prediction, the race's rules, and the lobby's pages and cars.

## What the original does (program facts)

`CORE.GT4`, SCUS-97328 v1.01. ✔ read in the program, ❓ not read to the end.

### The LAN battle the player can reach: every machine runs every car

`RaceLanBattle` (vtable 0x677C28; display mode 17; a `RaceInputLan` per member; its
`RaceLanControlManager`, vtable 0x6785D8, over `PDISTD::ControlManagerLanBase` 0x689B28), started
by 0x10D080. Its conductor is `DynamicsConductorBattleMP` (vtable 0x679B38). It sends **the
drivers' frames, not the cars**:

- A member's message is 0x40 bytes a control frame (0x338088, through 0x501B20): the flags at
  +0x00 (bits 0 - 1 the pad's kind, 4 in the race, 8 a pause asked, 0x10 the race on again, 0x20
  leaving, its end code in bits 6 - 9), the race's 32-byte pad frame from +0x04 (the race input's
  virtual 5: the frame the input phase reads), the menu's and views' button words, a word with the
  picture's side and a time.
- 0x337A70 takes one complete set (a frame of every member) a step and gives each member's
  `RaceInputLan` (virtual 5, 0x335D18) his. A step waits until the set is there. With none for
  5 s (0x337340's 5,000,000 µs; 0x3372E8) the race shows `DISCONNECTED` for 5 s (0x337260) and
  ends (code 7).
- The race's random numbers start from the session's (0x6464DC; 0x12345678 without it; virtual
  103, 0x336DE8), so every machine draws alike.
- A pause by one stops all; only he ends it (0x337528 with the flags above). `LAN_heavy` halves
  the frames sent (one for two steps; virtual 99).
- The grid is the members' order (0x335B48 writes entry i's place i); nothing is drawn.
- The race row is `sample_entry_1` (the arcade project's `doGame`; `RaceInformation` begins with
  the RACE row's bytes, SPEC_DATABASE::RaceSpec 0x446F90): its start type, **the row's +0x40, is 2:
  a hold of 10 s with the opening shots** (so the race information's start type byte +0x40 and its
  seconds +0x41 are the row's own bytes), a standing start from the grid (the conductor's virtuals
  10 and 30 are the base's: no rolling start, no handicap; only `DynamicsConductorBattle2P`'s
  virtual 30, 0x347108, reads a handicap).
- The penalty's kind is for the arcade's single race alone: `DynamicsConductor`'s virtual 26 (0x34CA20) sets the rule
  block's +0x48 (40), +0x49 (8) and +0x4A (10 s of speed cap for kind 1, 0xFF the pit lane's mark for kind 2; 0 and
  0xFF, 0xFF for none) from the race information's +0x04 only when the race is a `RaceArcadeSingle` (0x3BFD00).
- The race information's settings (0x10D080, from the host's six words): +0x00 the laps, +0x04 the
  penalty's kind, +0x08 the tire damage, the same three again at +0x0C, +0x10 and **+0x14**,
  +0x18 the handicap, **+0x1C the boost**.
- `BattleMP`: control source 0 for every member (virtual 29, 0x34CE48), the collision step and the
  order as a single race's (virtuals 13 and 4: 0x34DA70, 0x365790), **tire wear** from +0x14
  (virtual 11, 0x354F30: the rule block's +0x2C .. +0x34 from the setting), **the boost** from
  +0x1C (virtual 12, 0x354EB8): setting 1 the cars behind hurried by up to 7 % past 20 m, fully
  past 200 m, 2 by up to 10 % past 10 m; chained along the order from the leader (the rubber band's
  mode 0), no car slowed.

### The battle that sends cars: `RaceNetBattle`

`RaceNetBattle` (vtable 0x6787C0; display mode 18) is in the program and no menu of the disc leads
to it ❓. Every machine runs its own car and sends **its state every step** (0x3F12B0, between
phases 12 and 13: the cars of control source 0 filtered by 0x3EFF98, packed by 0x3F0230, sent
through the race's virtual 84), 0x30 bytes:

| Offset | Field |
|---|---|
| +0x00 | s32 the race's time (1/3000 s, 0x3F12A0), -1 none |
| +0x04 | the gear (bits 0 - 2), 8 the brake on, 0x10 the clutch locked |
| +0x05 / +0x06 | the throttle F +0x494 x 64; s8 the steering F +0x468 in half degrees |
| +0x08 | x and y (F +0x00, +0x04); +0x10 the heading F +0x570 |
| +0x14 | the velocity's x and y (F +0x544, +0x548); +0x1C the yaw rate F +0x57C |
| +0x20 .. +0x28 | the accelerations along and across the body and of the yaw (F +0x550, +0x554, +0x588), filtered (0x3EFF98) |
| +0x2C | 2 x s16 the axles' longitudinal forces |

The others are entries of **control source 4** (virtual 29 with the race's virtual 83). Their own
phases run; 0x3F1368 then takes the two newest states (0x3F0498), runs each on to now along its
accelerations (0x3F0A48), blends the newer over the older within 3 steps and pulls the car to that
place and heading with a spring and a damper (0x3F0E18, 0x3F05E0; the settings' bytes at 0x621FF8,
the gains at 0x622010), gear, clutch, pedals and steering as sent. The collision step and
everything after it run on them as on any car. A member that has gone is a ghost (F +0x441 = 1).
The height, the attitude and the wheels are the receiving machine's own.

## The race

Every player's machine runs **his car alone**, on Gran Turismo 4's own step, and sends its state
after every step; the others' cars are posed there. (The original's LAN battle runs every car on
every machine instead and waits for everybody's frames; this is the shape of its `RaceNetBattle`,
with more of the car in a state and the car's own step as the prediction.)

Code: `src/gt4r/net/` (`car_state.*` the state, `remote_car.*` the prediction, `net_field.*` the
other cars in our race, without a socket, `net_race.*` the race on a session, `lan_rules.*`,
`online_race.h` what the lobby hands over), `sim/session.*` ("online races": posed cars, `solo`,
`save` / `restore`), `app/race_world.*` (`WorldEntry::remote`, `WorldSetup::lan_wear`),
`app/screen_race.cpp` (`online_`, `Race::step_online`), `race/race_flow.*` (`claim_finish`).

### The car's state

GT4 Revisited 0.4 and 0.5 both use the shared engine's protocol 8. It requires course confirmation,
carries wheel offers in the car record and keeps the race state from protocol 7.

The relay matches GT4 Revisited by major and minor version. The 0.5 lobby is separate from 0.4
because the same mod car can produce a different physics digest with the new parts and yaw inertia
settings. A 0.4 client also rejects [car packages](#mod-cars) with custom sounds. A direct connection
checks both the protocol and the full numeric game version.

`net::CarSnapshot` of the shared engine, as it is (136 bytes on the wire while steering, 60 a
second; a race datagram about 152 bytes):

| In the state | Gran Turismo 4's record |
|---|---|
| place, velocity | F +0x00, F +0x544, bit for bit |
| heading, pitch, roll, yaw rate | F +0x570, +0x568, +0x56C, +0x57C, bit for bit |
| engine speed, steering command, axle speeds | F +0x4FC, F +0x468, F +0x52C, bit for bit |
| pitch and roll rates; rim speeds; suspension | F +0x580, +0x584; each wheel's rim speed and suspension, bit for bit |
| gear, clutch | F +0x520, +0x522 |
| pad frames, the last three | the first 16 of the frame's 32 bytes: +0 the axes' flags, +1 the controller's kind, +2 the shift, +4 the steering, +8 .. +0x0E the pedals and axes. **The nitrous button (+7) travels in bit 3 of the kind** (the kinds are 0 .. 6) |
| entry | the gearbox's style, the wheel's kind F +0x443, ASM and TCS, the control source F +0x466, the driver's kind F +0x467 |
| race clock | 1/3000 s, 50 a step; the countdown negative |

A car the computer drives (after its finish, down the pit lane, B-spec) sends its pedals as its
frame and the steering command with its motion (control source 1 or 2).

Every quantity a car's motion needs fits, for every car of the disc (three-wheelers, stepless and
hybrid boxes, layout 7's motors: `net_state_round_trip`, 97 cars, bit for bit). **What does not fit**: the frame's button bytes +0x10 .. +0x13 (a pit stop's
answer: which tires, fuel) and what a pit stop does to the car outside its step. That travels as the
car's *service* (below), in the car-info block, with no change to the engine.

### Posed cars

`Session::set_posed`: the car's phases 1 - 12 and 15 - 22 do not run. Its record as it will be at
the step's end (`Session::pose`, given before each step: the prediction's record whole, but for the
index, laps, place, finish and ghost flag, the time scale, and who is near it) is taken in **between
phases 12 and 13**, where the program takes the other machines' cars in (0x3F1368): a driver decides
(phase 5) while a posed car, as every car, stands where the last step left it. It takes part in

- **phase 13**, the collision step: its body moves along the posed motion (it starts back by the
  velocity and the yaw rate) from its own outline with no contact held; what the step makes of it
  is thrown away. Both machines solve a contact, each for its own car;
- **phase 14**: our slipstream and the drivers' view of it;
- the race's flow: crossings, laps, places.

Its driver plans along (its line's heading and mode go to its prediction's active steering).

### The prediction

A remote car is run on its own (`Session::solo`: the car's record, body and parameters alone with
the race's road and tables). It has two parts:

1. the car **as its owner last sent it**: from the state before, the owner's own steps are run
   again here on his own frames (every state carries the last three, so a lost datagram loses
   none), then the state is put in: a field that already is what the state says stays as it is. So
   what no state carries (the tires' and brakes' heat, wear, fuel, nitrous, the turbo, a hybrid's
   battery, the pedals' and the steering's filters) follows the owner's car step for step;
2. from there, **up to our race's clock** with his newest frame (no shift of its own), at most 24
   steps (0.4 s); an older car is held.

It drafts and is boosted as our race has it (F +0x59C and the time scale from the posed car). A
state from ahead of our race's clock waits until our race reaches it. The jump between what was
shown and a new prediction is blended out over 0.1 s (place and heading; jumps over 8 m are not);
collisions use the prediction itself.

Measured: two machines in one process, states through the wire format, each car driven with the
pad at Tsukuba (an NSX-R and an R34; `GT4R_NET_TABLE=1 gt4r_tests net_race_remote_car_error`).

60 s of Tsukuba, rms / worst in cm of the posed car against its owner's at the same race clock. One way: the delay, up
to a fifth more at random. *Smooth*: along the road with a steering weave; *jerky*: steering jabs, pedals let go and
stabbed at random, one car on the manual gearbox. The cars touch now and then (3 to 39 steps of a run); *apart* leaves
out the two seconds after a contact. No plausibility warning in any run.

| One way | Driving | no loss: apart, all | 5 % lost: apart, all | 20 % lost: apart, all | carried along its velocity, no loss: all |
|---|---|---|---|---|---|
| 0 ms | smooth | 0.00 / 0.0, 0.10 / 5.5 | 0.00 / 0.1, 0.09 / 5.4 | 0.01 / 0.6, 0.18 / 6.4 | 0.25 / 2.5 |
| 0 ms | jerky | 0.00 / 0.0, 0.15 / 8.1 | 0.00 / 0.1, 0.15 / 8.1 | 0.02 / 1.1, 0.28 / 14.4 | 0.28 / 8.2 |
| 50 ms | smooth | 0.06 / 0.8, 0.67 / 23.2 | 0.06 / 1.2, 0.64 / 22.5 | 0.08 / 1.2, 0.57 / 19.1 | 2.63 / 27.7 |
| 50 ms | jerky | 0.13 / 1.8, 1.18 / 53.7 | 0.13 / 1.8, 1.15 / 53.7 | 0.22 / 5.6, 1.24 / 53.7 | 2.71 / 57.7 |
| 100 ms | smooth | 0.33 / 3.7, 1.57 / 41.2 | 0.35 / 5.3, 1.85 / 50.3 | 0.39 / 5.3, 2.03 / 60.8 | 7.63 / 51.5 |
| 100 ms | jerky | 0.88 / 11.2, 2.89 / 99.3 | 0.84 / 8.8, 2.88 / 99.3 | 1.04 / 16.9, 2.90 / 93.0 | 7.68 / 105.8 |
| 250 ms | smooth | 4.05 / 34.5, 9.85 / 95.9 | 3.86 / 31.4, 10.48 / 153.4 | 4.17 / 40.2, 14.93 / 186.0 | 38.60 / 132.5 |
| 250 ms | jerky | 10.71 / 72.5, 16.28 / 253.4 | 10.62 / 66.0, 17.08 / 278.3 | 11.01 / 83.2, 18.11 / 298.9 | 37.75 / 265.2 |

Two copies of the app on one machine (the B-spec
driver driving both cars, one lap of Tsukuba, contacts between them): 0.05 cm rms, 0.3 cm at worst, directly and
0.1 / 0.8 cm through a relay server here; the same finish times on both (72.718 s and 74.319 s). A step of a
prediction costs what a step of the car costs (about 50 µs on a loaded M-series Mac, `net_race_prediction_cost`).

### Service: what changes a car outside its state

A pit stop changes the car between its steps: the stop's timing (0x35C0B8, in the step's preparation) holds it with its
hold counter (F +0x4BA, which also lifts it on its jacks: the attitude's start hold 0x36AE20), fits the tires chosen
(0x3F3B68 and 0x361570 at the counter's 645, the base grips 0x361798 at 644) and new tread (0x362E58 at 60); the pit pass
(0x35B060) stands the car in its box (0x363560) and turns it; the refuelling (0x354D60) sets the fuel. None of it is in a
state, and the prediction's own run cannot make it (the stop is its owner's race's). So the owner's machine logs each as
it happens, by the race's clock, and the others put it into their prediction at the same moment of the car's run
(`net/car_service.*`; `RaceWorld::take_service`, `NetRace::service`, `RemoteCar::add_service`).

Each car's box is the stop line's point 8 less its place on the race's grid (`PitRace::box_places`), not its number in a
machine's session, where every machine's own car is car 0: the boxes are the same on every machine, one to a car.

| Event | When | Value |
|---|---|---|
| Hold | before the car's step from the clock | the counter, and whether it stands (else counted down one a step, to 0); only a change of course is sent: about five a stop |
| Tires | before (645) | the kinds chosen front and rear (0xFE: the kind fitted), the axles served |
| Grips | before (644) | the axles |
| NewTires | before (60) | the wheels |
| Driver | before | a B-spec driver's pace (car +0x81, the TCS target's class) and shift factor (car +0x83), which the drivers set each step (0x3F19E0); sent when they change |
| Box | after the step that ends at the clock | the box's heading (float bits) |
| Face | after | the heading |
| Fuel | after | the liters (float bits): the last of a refuelling, sent once a step passes without one |
| Flags | after | the pit pass's flags F +0x4B1 (Session::set_pit_flags; bit 0, the line just crossed, pauses the active steering): sent when they change |

The prediction applies an event *before* a step where it runs that step, one *after* a step before the state of its clock is
put in (the owner's own order: the pit pass's work comes before its state is made, the stop's timing after); the tire change
is the program's on the prediction's one-car session (`sim/ai/pit_tire_change.h`, `net::tire_change_on`). An event that
comes after the state of its moment (the service goes reliably through the host, the states straight): the car is run again
from the newest kept state before it through the states since (the last 180 states are kept, 3 s; 15 KB each), then the
prediction on from there, its jump blended out as a new state's. `Session::Memory` keeps the car's parameter block for this
(the tire change rewrites it; 0x361798 scales it in place).

**On the wire.** The car-info block (`Session::set_car_info`, at most 1 KB, sent reliably to the host, which passes it on to
everybody, in a race as in the lobby: `Event::Kind::CarInfo`, no check of the race's phase; checked here directly and
through the relay server) is the lobby's record (`net/lobby.h`, unchanged: its reader ignores what follows) and then the
section: u8 version 1, u16 the lobby's round (`OnlineRace::round`: a section left from an earlier race is not taken), u8 the
count, the events oldest first (u8 the kind, u16 the steps since the one before, 0xFFFF then s32 the clock; the value: Hold
u16 + u8, Tires 3 bytes, Grips / NewTires / Flags u8, Driver u16, the rest u32), then u16 the section's length and "G4SV". The
block is sent when there is a new event, with the events of the last 5 s (the oldest left out to fit 1 KB): every block of
a session arrives in order, but a race reads only the newest. About ten blocks a pit stop, two a lap (the flags).

**Measured** (`net_race_pit_stop_service`; two machines in one process, `GT4R_NET_TABLE=1` for all): a Ford Ka (B-spec)
sent into the pits at Tsukuba, the LAN battle's tire wear (setting 1) and fuel counted; it takes the softest kind the pit has
for it (Sports 4 to 5) or the hardest (4 to 3), a full tank and new tread; an S500 weaving along the road on the other
machine. The service through the host at twice the delay, a loss costing it the delay twice more. rms / worst in cm of the
other machine's car against the owner's, without the service and with it; *in the stop* from the box to the hold's end, then
30 s after it (no contact in these runs: *apart* is *all*).

| One way | Lost | Tires | In the stop: without, with | 30 s after: without, with |
|---|---|---|---|---|
| 0 ms | 0 % | 4 to 5 | 0.21 / 0.7, 0.00 / 0.0 | 0.03 / 0.1, 0.04 / 0.1 |
| 0 ms | 20 % | 4 to 5 | 1.01 / 22.2, 0.00 / 0.0 | 0.06 / 0.5, 0.06 / 0.5 |
| 50 ms | 0 % | 4 to 5 | 2.61 / 33.3, 1.55 / 33.3 | 0.22 / 1.9, 0.22 / 2.0 |
| 50 ms | 20 % | 4 to 5 | 3.95 / 55.5, 1.55 / 33.3 | 0.25 / 1.9, 0.26 / 2.0 |
| 100 ms | 0 % | 4 to 5 | 7.71 / 66.6, 3.94 / 66.6 | 0.69 / 8.5, 0.70 / 8.8 |
| 100 ms | 20 % | 4 to 5 | 9.25 / 88.8, 3.94 / 66.6 | 0.72 / 6.4, 0.72 / 6.7 |
| 250 ms | 0 % | 4 to 5 | 32.97 / 166.5, 14.55 / 166.5 | 4.52 / 46.4, 4.62 / 48.2 |
| 250 ms | 20 % | 4 to 5 | 34.63 / 188.7, 14.55 / 166.5 | 4.46 / 45.5, 4.54 / 45.5 |
| 0 ms | 0 % | 4 to 3 | 0.21 / 0.7, 0.00 / 0.0 | 0.03 / 0.1, 0.03 / 0.1 |
| 0 ms | 20 % | 4 to 3 | 1.01 / 22.2, 0.00 / 0.0 | 0.07 / 1.9, 0.07 / 1.8 |
| 50 ms | 0 % | 4 to 3 | 2.61 / 33.3, 1.55 / 33.3 | 0.21 / 1.9, 0.19 / 1.8 |
| 50 ms | 20 % | 4 to 3 | 3.95 / 55.5, 1.55 / 33.3 | 0.31 / 6.2, 0.29 / 5.8 |
| 100 ms | 0 % | 4 to 3 | 7.71 / 66.6, 3.94 / 66.6 | 0.64 / 6.2, 0.59 / 5.8 |
| 100 ms | 20 % | 4 to 3 | 9.25 / 88.8, 3.94 / 66.6 | 0.91 / 16.1, 0.85 / 15.1 |
| 250 ms | 0 % | 4 to 3 | 32.97 / 166.5, 14.55 / 166.5 | 4.74 / 45.5, 4.46 / 42.8 |
| 250 ms | 20 % | 4 to 3 | 34.63 / 188.7, 14.55 / 166.5 | 5.09 / 50.9, 4.82 / 48.4 |

With the service the car stands in its box as its owner's (held, on its jacks, turned to the box), and its car as the owner
last sent it is on the owner's tires, tread and fuel bit for bit at the stop's end (without it: the old kind, the worn tread,
the fuel before the stop). After the stop the position error is the prediction's own run on the frame held: a softer tire
answers a held steering more, so with the service the error is a little larger after a change to softer tires (up to 3 %)
and smaller after one to harder ones (up to 9 %). The worst in the stop stays: it is the car braking into its box between
two states. Two app copies on this machine (`pit=1` with B-spec driving, tire
wear on, two laps of Tsukuba), directly and through a relay server here: ten events a stop (the default choice: no tires
chosen), each with the state of its clock or before it but one (run again from a kept state, directly); the other's car
stood held with the same counter (721, 661, 121, 61, 1), at the same height on its jacks (0.14 m above where it stopped),
with the full tank (80.000 l) and the new tread (-10000) at the same clocks as its owner's.

**What else the state lacks** (netcore's open list):

- *Repairs*: none. The stop's service (0x35AF18) is tires (service 0x4, 0x40 / 0x80) and fuel (0x8, 0x100); nothing repairs a
  car in a race. The condition block (odometer, engine wear, oil, dirt) runs in the step, so the prediction follows it.
- *A driver change in the pit*: the pit menu's driving mode is offered only to a car a B-spec driver drives (`pit_offer`:
  control source 1); the control source and the driver's kind travel in every state, the B-spec driver's pace and shift
  factor in the service (above). A player's car in an online race is his own (control source 0).
- *Boost (the lobby's)*: each machine's rubber band gives every car its time scale from its own view of the order and gaps
  (`Field::rubber_band`, chained from the leader); the prediction takes the posed car's. The scale is continuous in the gap
  (7 % over 180 m: a centimetre of disagreement is 4 x 10^-6 of it); only a place swapped a step apart on two machines gives
  a step's different scale ❓ not measured (the boost is off by default).
- *The surroundings of a step run again*: the slipstream, the driving line's heading and mode and the time scale given to
  the prediction are the race's newest, also for the owner's steps run again from the state before; the owner's were his
  own at each step. Exact while the cars are apart and the time scale is 1; ❓ not measured in a draft.
- *Contacts*: the owner's car meets the others in his own race (phase 13) and takes the hits another machine reports
  (`apply_impulse`); the prediction's one-car run does neither, so the owner's steps run again here miss the hit until the
  next state puts the motion in (the *all* columns above against *apart*). Sending the hit as an event would need it
  applied within the step (phase 13), which a step of the one-car session does not offer: an engine-free way would be a
  velocity change after the step, ❓ not tried.

### Contacts

The hit our machine's step meets goes to the other car's owner (the engine's Contact message: the
point and the impulse his car took). He applies it to his record (the velocity by j / m, the yaw
by its moment over 10 I, as 0x45F340 does) when his own machine met none with that car within
0.2 s; it waits 0.05 s for that, since between near machines it comes before his own step meets
it. At most 60,000 N s.

A pair's cars are **ghosts** to each other (no contact; the collision step's flag F +0x441): in the
race's first 3 s, when their round trip is above the lobby's limit, when they are more than 0.9
laps apart, once one has finished, before the first state, after its player left.

On grids larger than six the [pit lane rule](physics.md) also suppresses car contact on both machines.
A delayed hit is discarded if either car is still under that rule when the hit comes due.

### The race's rules

| | Here | The original's LAN battle |
|---|---|---|
| Who runs a car | its owner; the host's machine its CPU cars | every machine, all of them |
| Start | the grid in the lobby's order, 10 s with the opening shots; every machine's countdown begins at the same moment (the host's Go, 1.5 s ahead; the clocks agreed by the engine's pings) | the same hold, the steps together |
| Laps, order, finish | as any race; the times are the owners' | as any race |
| Tire wear | the host's setting by `lan_wear` (0x354F30's numbers from the program) | the same |
| Boost | by `lan_boost` (0x354EB8's numbers), the rubber band from the leader; off by default | the same |
| Fuel | as the race row's (`sample_entry_1`) on the course | the same |
| Penalty | none | none: the host's kind is sent, but the conductor's virtual 26 (0x34CA20) takes it only in a `RaceArcadeSingle` (0x3BFD00); a LAN race keeps its row's, which has none |
| Handicap | none | none |
| Pause | opens the game's pause window; the race goes on | stops everybody |
| A player gone | his car leaves the race; the others race on | the race ends (`DISCONNECTED`) |
| Connection lost | our car races on alone | the race ends |
| Plausibility | speed, jumps, acceleration and motion of the others' cars by the engine's checks, reported to the host | none |

### CPU cars

The host's machine drives its CPU cars in its own race, with the game's computer drivers (`WorldEntry::remote` false
there, as for a car of a race without a network), and sends each one's state, finish and pit service as it sends its own
car's (`NetRace::run_here`; the engine's ids `kCpuId + k`). On every other machine a CPU car is posed and predicted as a
player's. A hit another machine saw on a CPU car goes to the host, who answers for it. When the host is gone the race's
other cars leave it.

How well one drives is one of the game's three event levels, Beginner, Professional and Extreme (`net/cpu_skill.*`): the
throttle, braking and arc speed percents that most of the disc's own events of that level (`am_`, `pr_`, `ex_`) give their
drivers, by driveline class. If Professional would duplicate another level, the lobby uses the most frequent
Professional profile between Beginner and Extreme, when the disc has one. This keeps three choices on Spec II
without changing the drivers in the events themselves. The settings travel in the CPU car's 16 driver bytes,
so every machine's prediction drives alike.

### The race's pages

`app/race_online_ui.*`, on the engine's `app/online_race_ui.*`: the players' names over their cars (none past 150 m) and
the list of the players in race order, with the letters of the map. Messages ("Waiting for the other players...", "Get
ready!", "Anna left the race", a warning about a player for the host) stand at the top; the same news of one player joins the
message that is up (`net/race_messages.*`).

Start opens the game's pause window with a note that the race goes on; the car has no input meanwhile. Its exit leaves the
race for the lobby at once. Select there opens a list: Resume, Camera (the view, changed at once), Gearbox (AT or MT, changed
while driving: `RaceWorld::set_gearbox`, sent with each state, and kept by a replay) and Retire. Cross on the results goes
back to the lobby; the host going back ends the race for everyone.

### The steps and the picture

Steps run by the machines' shared clock (`NetRace::steps`, the engine's `FixedStep::follow`): a
stalled frame catches up, and the blend between the last two steps comes from the same clock (by
frame times the picture steps back every other frame above 60 fps). A correction of the start's
moment during the race is eased in (the race at most 5 % fast or slow).

`GT4R_NET_DEBUG=1` logs where every car is by the race's clock, twice a second: the logs of two
machines compare.

### Tests

`tests/net_machines.h` (machines in one process, states with delay, jitter and loss):
`net_state_round_trip`, `net_race_remote_car_error`, `net_race_contact`, `net_race_posed_car`,
`net_race_stalled_machine`, `net_race_six_cars`, `net_race_car_put`, `net_race_hostile_states`,
`net_lan_rules`, `net_service_section` (the section's layout, the log), `net_race_pit_stop_service` (a pit stop, above); over loopback sockets
(`tests/test_net_session.cpp`): `net_session_race` (direct, with datagrams lost, through a relay
server in the process; the clocks 5 s apart), `net_session_finish_and_loss` and `net_session_120hz`.

The tests' hosts and relay servers (`test_net_session.cpp`, `test_net_lobby.cpp`, `test_net_lobby_pages.cpp`,
`test_updates.cpp`) bind ports from `tests/net_ports.h`: a port an IPv4 socket was just given, so none of any process holds
it. On macOS a dual-stack socket bound to port 0 (or to a given port) is not checked against IPv4 sockets: one that holds the
port already gets every IPv4 datagram to it, and a join to 127.0.0.1 times out. A busy machine (other test runs, other
programs' sockets) made this a random failure.

## What runs where

| Piece | Code | Whose |
|---|---|---|
| Transport, lobby channel, hole punching, relay, clocks, plausibility checks | `engine/gt3r/src/net`, `race/net_race.h` `Plausibility` | the shared engine's, unchanged |
| The car's state, posing, prediction, hits | `net/`, `sim/session.*` | ours, on Gran Turismo 4's step (nothing of Gran Turismo 3's runs in a car) |
| A pit stop on the others' predictions (service) | `net/car_service.*`, `net/remote_car.*`; the tire change `sim/ai/pit_tire_change.h` | ours, carrying Gran Turismo 4's own stop (its routines run on the prediction) |
| Wear, boost, start, grid | `net/lan_rules.*`, `race_world.*` | Gran Turismo 4's |

## The lobby

### What the original's menus share (program facts)

Arcade's *Multi-LAN Race* (the script's `LANBattle`; `GameRoot::LANBattle`, `MatchingRoot`, `MonitorRoot`, `CourseRoot`,
`CarRoot`, `SettingPopup`, `PregridRoot` of the project `arcade`) runs the same pages on every machine at once. Each machine
writes its own record and reads the others' through `main::network` (MNetwork, registered at 0x1E9A40; the natives
0x1E4B20 .. 0x1E7210, on RTIME, the session library, at 0x645570).

- A member's record in RTIME's client table (`raceMenuNotify...` writes ours, `raceMenuPeek...(i)` reads member i's; ours
  0x4FA008, the others 0x4F9F70 / 0x4F9F18, written back 0x4FA048): +0x00 u32 the time asked for (`NotifyTime`), +0x35 s8 the
  style (0 .. 2 play, live, monitor; 0x1F0DC0), +0x36 s8 the sequence, +0x37 s8 the players the host waits for
  (`NotifyClientCount`), +0x39 char[0x40] the car's label and +0x79 its paint (0x1F6EF0), +0xBA 0x20 bytes the entry's
  setting (0x1F72A0). The session's: +0xF78 char[0x20] the course (0x1F73B0, the host's alone), +0xF98 0x20 bytes the race's
  setting (0x1F7330, the host's alone), +0xEE0 the members, +0xFCC the menus' state (1: ended, `raceMenuEnd` 0x1F6A98, read
  by `raceMenuForceEnd` 0x1F6AC0), +0xFD4 a counter of changes (`raceMenuChanged` 0x1F7520).
- **All connected** (`raceMenuAllConnected`, 0x1F7460): every member has a record, the greatest count asked for is above 0
  and no more than the members, and the game's time is past the greatest time asked for.
- **The barrier** (`enterNetSync`, `netSync` 0x1F75C8, `leaveNetSync`): yes once every member entered it, or on an error.
- **The race's setting** (`getBattleSettingRace`, 0x161F28): six words, the 2-Player Battle's options and two more:
  split_race_laps, split_handicap, split_boost_level, split_tire_damage not 0, LAN_heavy (the network's load), penalty_type.
  **An entry's** (`getBattleSettingEntry`, 0x162018): automatic gears, ASM, TCS, vibration, active steering, the tires'
  kind, the first view, a bit of the race display's word, and one more.
- The pages: the host waits in *Matching* for `LAN_player_num` + `LAN_monitor_num` members, then names the count and a
  second from now; all go to the course page together (sequence 3). Any player's course is a proposal (sequence 4); the
  host takes it, or chooses its own, and is at 5; the others follow a member at 5 or more with its course. The cars are the
  favorites alone, else the script's `lan_carlist` / `lan_dirt_carlist`; convertibles of the open kind 2 are refused. The
  driving options' OK sends the settings and goes to the pregrid page (7), which shows six names; when every player is at 7
  or past it a count runs out and each machine leaves for the sequence `lan_race` (8) with its car. Back from the race the
  arcade project opens the course page again. There is no chat in the LAN Battle, no removing of a player and no way back
  from the course and car pages.
- Options: *LAN* (machine name, host or not, style, players, monitors, the network's load; Option +0x1344 .. +0x13F0: the
  style, two names of 0x44 bytes, then u32s: monitors, the monitor's place x and y, a delay, host, load, players, automatic
  connection, its count and index). The project `network` sets a console's network adaptor up and opens RTIME; the LAN
  Battle goes through it first (`next_menu_project` "network", argument "LAN").
- **The tires** a race puts on (the race object's virtual 92: `RaceLanBattle` 0x338348, `RaceArcade`, `RaceSplitBattle`,
  `RaceFreeRun`): on a dirt course kind 11 for every entry, on snow 12, else the entry's chosen kinds (+0x160, +0x161 with
  +0x165 set), each the car's fitting part of that kind (its CARS file); a car without one keeps its own.

### The app's lobby

The game's LAN Battle pages are not run. `menu/game_network.*` answers the natives as a console whose session library is not
started (the adaptor there on a disc with online races, `Runtime::network_adaptor`), so Arcade's *Multi-LAN Race* asks for
the `network` project; the app answers it with its lobby (`app/screen_online_lobby.cpp`), and when the lobby closes the
menus open Arcade's own pages. The home screen's *Online battle* asks for the same project at once
(`menu::ask_for_lan_battle`: the boot project's onLoad for a new game's open cars, then the saved game) and goes back to the
home screen after. `gt4r --host` and `gt4r --join <code>` take that way at launch, and the lobby opens the session from its
first page (the engine's `LaunchSession`): Create session, or Host (IP) when no relay server is set, with the code printed
on standard output and in the log (`Session code: ABCD-EFGH`) once the relay gives it; or Join with a code.

On [Spec II](../formats/spec_ii.md), the shortcut runs `BootProject::endBoot` after loading the game so the disc's
script applies the settings in `entrance_addr`. Each race takes the local player's view list, chase camera, gauges and
transmission volume from the lobby's game. These settings stay on that machine. The host sets the lap count.

Spec II's GT Mode reads the three driving assists separately. Online can skip GT Mode altogether, so
`menu::spec_ii_assists` reads `o`, `u` and `t` from the same option. Explicit lobby choices take precedence.
When the save leaves a channel at its car's level, the earlier online ASM and TCS switches can still turn it off.
`CarBuilder::put_on_assists` applies the result to the player's race copy after tires and tuning, before the digest.
The existing car record carries the levels and switches to every peer. The sheet, garage and CPU cars keep their own settings.
On Spec II the stock settings rule excludes exactly the five TCS and ASM bytes. The fitted parts' limits still apply,
and a change to any other setting still fails the rule.

The shared engine draws the connection page and lobby (`engine/gt3r/src/app/online_lobby.*`). The session header
holds the code or address and the main action. A fixed grid viewport sits above course and car shortcuts and the host's
grid controls. Each grid entry shows the driver, status and link above the car and its paint, power and weight.
The lobby derives power and weight from the race setup in the existing player or CPU record. Scroll the grid
by dragging it or using L2 and R2. Rules and personal settings share a column on desktop and controller and use tabs on touch.
The GT4 side supplies course pictures and car previews from the disc and uses the engine's `lobby_pickers.*`,
`course_pages.*` and `opponent_grid.*` pages. Each player's record (`net/lobby.*`) is one block of at most 1 KB in
the session's car info (`Session::set_car_info`, which the host passes on, to players who join later too). In a race the
block carries the car's service after the record ("Service" above). The host's CPU cars travel in the session's settings
(paint, skill, driver bytes) and in a block each (the car, as a player's record has it).

- **Readiness and the start.** A record's sequence is 8 when its player is ready (with its car), else 2. The host's
  *Start race* puts its own record at 8 and wants the race on the course chosen (`Lobby::want_race`): it loads once every
  player is ready in this round, everyone has the course and every car races on every machine (`Lobby::waiting_for`, `car_problem`). After a race
  everyone is back in the lobby, nobody ready (`Lobby::end_race`, `enter_sync`: the round the records belong to).
- **The host's settings** in its record: the course (every race course of the disc's lists that has a course file, not photo travel's places, Quick race's
  Arcade list and the mods' courses, whatever the saved game has open), the laps, the round trip above which two cars do not touch, tire wear, the
  boost for the cars behind (`net::RaceRules`), and which cars may race (`net::LobbyLimits`): mod cars or not, garage cars
  with parts the car as sold does not have or not, settings changed or stock, the tire kinds allowed (both axles' kinds as
  the car races on a paved course, a mask of the kinds 0 .. 12 named by the race's words `Tire_00` .. `Tire_12`), every car or
  each player's favorites (garage cars always; the game's own list, marked on the car page), a type, a drivetrain, an
  aspiration and a power limit, the car's as it races.
  The rules past the first ones follow the host's record in sections: `u8 'T'`, u16 the tire mask, only when it is not every
  kind; `u8 'R'`, u8 (1 no mod cars, 2 stock settings), u8 type, u8 drivetrain, u8 aspiration, only when one is set. A reader
  that knows none stops before them.
- **Each player's car**: a garage car of the saved game with its parts, settings and condition (`menu::garage_choices`), or a
  car of the disc or a mod in a paint of its own; its gearbox and aids, and the game's steering aids (`menu::driving_aids`).
  Its tires: its own, or a kind of which it has a part on either axle that the host allows (`CarBuilder::tire_choices`; the
  entry's chosen kind, "The tires" above). Its settings: its own, or changed in the lobby within its parts' ranges
  (`LobbyTuning`, the save editor's sheet; `CarBuilder::put_on_settings`); the garage car itself is not changed. Both are kept
  for each car. A car the rules do not allow is named with the reason, and its player cannot ready up. On a dirt or snow
  course every car's tires are of that kind ("The tires" above).
- **Another player's mod car** that is not here is asked about before it is downloaded; declined, or when it cannot be shared,
  a car of the disc (its donor) stands in for it.
- **The start page**: create a session or join with a code through the relay server (its name offered to confirm the
  first time; nothing is sent to it before), host or join by address on the local network, the lobbies found there. The name
  is the app's own setting (`config.ini` [online] name, at most 16 bytes; `net::online_name`), apart from the Gran Turismo
  mode player's name; none chosen, it is a new game's LAN machine name, "Player1".
- **CPU cars** (the host's): players and CPU cars together fill up to six places, fewer on a course whose COURSE row (+0x11)
  holds fewer; players who join take places from the end of the lineup. Each is a car of the disc as sold, in a paint and
  with a skill; a garage car or a mod car is none. The host's rules hold for them, the favorites rule apart, and one whose
  tires are not allowed races on the allowed kind nearest them. They start in the lineup's order, the players together at a
  place the host chooses. A record says that its game knows CPU cars (`u8 'C'`, the last section): the race does not start with
  CPU cars while a player's does not.
- Six players at most. A player's record goes with them when they leave; the host closing the lobby, or the session lost,
  ends it for all (the start page says why).

### The session's identity

The disc's id is its release's region group for a release as it shipped, `gt4:<the files' digest>` for any other
Gran Turismo 4 disc (a modified copy, an untested release; `net/identity.*`); Prologue has none and no Multi-LAN Race.
The releases of one group build every car they share alike (`gt4tool car-digests <disc> all`), those of two groups do
not, and a remote car's prediction runs on the receiver's own build of it:

| Group | Releases | Name in a refusal |
|---|---|---|
| `gt4` | US SCUS-97328 v1.01 and v2.00, Korea SCKA-30001 | "another game" |
| `gt4-eu` | Europe SCES-51719 | "another game (Europe)" |
| `gt4-jp` | Japan SCPS-17001 | "another game (Japan)" |
| `gt4-cn` | Simplified Chinese SCCS-60002 | "another game (China)" |
| `gt4-tw` | Traditional Chinese SCAJ-30007 | "another game (Asia)" |
| `gt4-test` | the US online public test SCUS-97436 | "another game (online test)" |
| `gt4-spec-ii-1.10` | Gran Turismo 4 Spec II 1.10 (on SCUS-97436) | "another game (Spec II)" |

US v1.01 and Korea build their 671 shared cars alike; US and Europe differ in 520 of 666 (Europe's converter scale
bytes: +0x124 and +0x128 of the parameter block are half), US and Japan in 628 of 629 (Japan's tables); US and the
online public test in all 722 (its tables: the aids' bytes, physics.md "The releases"). ❓ The two
Chinese releases have not been compared with the others. Within a group a car one disc lacks, or whose parameter block
differs, is still named with the reason and does not race (below). Two ids that differ never meet: the host refuses,
and the refusal names our disc by the names above, whichever side hosts; between two of our discs the player reads both
("The host's disc is the European release, this one the US or Korean release: only discs of one region race each
other."; with the online public test on either side, "... : the online public test races only its own discs."; with Spec II, "... : Spec II races only Spec II."). Through a relay server a player joins only a host of the same x.y
of this game (the version in our game tag, below: 0.1.0 and 0.1.4 meet, 0.1.x and 0.2.x do not): an older player of a host on
the relay's latest release line is told this copy must be updated, otherwise the page says both versions and which side
must update ("The host has version 0.2.0 (you have 0.1.0): update to join."; test `updates_relay_joins_our_own_line`). A
relay server that asks for a newer version is answered on the page by a text of ours with no other name and no download;
the relay's own update notices are not used.

### The car

`net/car_choice.*`. An arcade car travels as its label, paint and the kind of tires chosen; a garage car with its equipment
record (0x178 bytes: parts and settings) and condition block (0x20) as well; each with the owner's gearbox, aids and wheel.
Every machine builds it from its own disc: the car as sold, or the record sent, then the race's tires. The **digest** is
FNV-1a over the parameter block (0x1100 bytes) the converter makes of the car on a paved course, with a garage car's
condition; a car whose digest differs here, whose parts are another car's or do not fit it (its CARS file; wheels and wings
fit any car), or which the disc lacks, is named on the panel with the reason, and the host's race does not start with it. ❓
A garage car's settings are not checked against the ranges the settings page gives: a setting no page gives would race
as sent (on every machine alike).

### Download limits

The shared engine accepts packages of up to 128 MiB including their headers. The lobby checks
`Session::package_limit` for each course, car, wheel and livery before offering or fetching it.
The limit is 32 MiB if the guest or the owner connects to the host through the relay. A direct
connection established by joining with a code still gets the full 128 MiB. An optional package
over the relay limit without a GameBanana source uses the usual Skip behavior. A guest who
already has the matching course can confirm it without downloading, even over the relay.

### GameBanana downloads

An optional final `B` in the member record carries a byte mask. Bits 0 to 4 stand for the host's course,
the car, its livery and the two wheel offers in order. Each set bit adds a pair of positive 32-bit
GameBanana submission and file IDs from the active mod's browser or multiplayer receipt. Older readers stop
before this section. It is omitted when it would push the member record past 1 KiB.

The interactive lobby offers GameBanana only with the player's consent. Automatic downloads keep
using the player connection. The game resolves the IDs with its own GameBanana client for this title,
checks the file's scan and extracts the ZIP in temporary storage. It reuses the last staged archive
in that lobby only when both submission and file IDs match. It rebuilds the selected package
against the local disc and checks its size and SHA-256 before handing it to the session cache.
The same installer validates either source. No other files in the archive are installed. A failed
GameBanana download returns to the source decision while the guest remains in the lobby.

After a successful installation from either source, the game saves the advertised IDs under
`gamebanana/26837/multiplayer/`. Each download folder has its own record, including each individual
livery under `downloaded_liveries`. The record identifies the received package and the SHA-256 of
the package rebuilt locally. The latter must match the next offer to pass the IDs on. The browser
does not use these records to update or remove a full submission. A peer's IDs are only a hint.
The guest still checks the complete offered package, including when it needs to reproduce the
multiplayer installer's encoding of pictures and models.

### Mod courses

The host publishes the course in the shared session's Settings as soon as it is selected, alongside the
course label in its lobby record. Settings always carries a mod course flag. When set, the package
hash, size and name follow. The shared lobby
(`game/course_package.*` in the engine) checks for a matching installation, asks before downloading a
missing course and leaves on refusal or failure. A player with a conflicting local course keeps that copy.

`net/course_package.cpp` supplies GT4's course format. Disc sources remain labels. The package includes the
mod's own inputs, with its separate `.ad` data for a file supplying the road. The receiver builds the recipe
and checks the scenery header, runway, grid and driver data before installation. The runway and driver data
must match the host's digests. After reloading the database the guest confirms the mounted course by its
package hash. Even a ready lobby record (sequence 8) cannot start the race without this confirmation.
The confirmation lasts until the mod course changes. Every protocol 8 guest must send it.

GT4 also shares the menu fields in `[course]` and `[menu]`, including localized descriptions.
It includes the PNGs referenced by `photo`, `thumb`, `map` and `logo` in `[menu]` and `[pictures]`.
The package gives each picture a path based on both the section and the key, so a menu override
and its fallback can coexist. Older builds can reject packages with these fields.

### Mod cars

`net/mod_car_package.*`, `app/online_mod_cars.cpp`. A mod car (docs/formats/database.md "Mod cars") travels as any car,
with its package's SHA-256, size and donor after the rest of the record (`u8 'P'`, the hash, u32 the size, the donor; a
record without them ends before). The package uses the shared engine's `GT3PKG1` layout. Versions 0.4 and 0.5 allow up to 16
non-audio files, counting each path once across the car file, three dealer pictures, six tire pictures (`[model] tire`,
`tire_blur`, `tire_front`, `tire_rear`, `tire_blur_front`, `tire_blur_rear`), and six body files (`file`, `menu`, `race`, `day`, `eve`, `night`).
The definition is limited to 64 KiB and each PNG to 4 MiB. Version 0.3.0 accepted at most eight files
and could not match pictures named only by per-axle keys.

From 0.5, a package can also carry up to five ENGN banks (16 MiB each) and five effect recordings
(8 MiB each). The receiver checks that the car names each sound file and that it can decode the audio.
The [download limit](#download-limits) applies to the complete package, including GLBs and sounds.

The game rejects duplicate paths, including those that differ only in case. A missing or unreadable
tire picture also prevents sharing. A mod rescan discards cached packages and tire pictures,
including failed reads.

A machine that lacks the car and has its donor asks the owner for it (the shared
session's package transfer, through the host: nothing is added to its protocol). The receiver checks the car's label,
donor and parameter ranges. It accepts only the sounds, PNG pictures and bodies named by the car. Each body must
load fully in the glTF loader. All pictures, including those in bodies, are limited to 2048 pixels per side.
The game re-encodes the pictures, installs the package in `mods/dl-<the hash's first 12 digits>/` and reloads
the database. It then compares the installed car with the owner's car. The lobby shows download
progress or the reason a download failed. Players who skip the download see the stock donor car.

### Mod wheels

`net/wheel_package.*`, `app/online_mod_cars.cpp`. In version 2 of the lobby record, bit 6 of the
car flags marks a custom wheel fitted in the garage. Its label follows the equipment and condition.
Every car then carries a one-byte count and up to two distinct offers, each with a label, SHA-256
and byte size (u32). A fitted wheel takes precedence over both default rims. Otherwise a mod car
can offer one or both rims, front first.

With mods allowed, the lobby asks once for the missing rims and shows the combined size. Each
package is checked and installed separately. Only glTF models, PNGs and references to disc rims
can travel. MDLS models stay local. Skipping a wheel, an unavailable download or a failed check
leaves the car on stock wheels. A fitted wheel can use this fallback only if its part ID matches
the advertised label. The other parts and the car's parameter digest still have to match.

### Liveries

`app/online_liveries.cpp`, the shared engine's `game/livery_package.*`. A car whose paint choice is one of its liveries
(race/car_liveries.h) travels with the livery's paint as its paint, and the livery's package SHA-256 and size at the end of
the record (`u8 'L'`, the hash, u32 the size, after the CPU cars' `'C'`; a reader that knows none stops before it). The
package holds what was painted alone: each picture's coverage over the car's texture in that paint as its alpha, pictures
that cover nothing left out, and a `livery.ini` written afresh. It is built once per livery against this disc's textures of
the car (its race and showroom models in that paint, and their textures no paint changes; a mod car with a body of its own:
its `.glb`'s images) and offered to the session; a livery that cannot be built is not sent, and the others see its paint.
Another machine that has the car (a mod car once it is installed) and not the livery
asks for it as Settings' *Other players' liveries* says (`[online] liveries`: `show` at once, `ask` first, `off` never), the
shared session's package transfer again. The package is checked against this disc (its car and paint here, every picture
keyed by one of the car's textures in that paint, PNGs within the texture pack's size) and installed as
`mods/downloaded_liveries/liveries/dl-<the hash's first 12 digits>/`, the pictures encoded again by our encoder. Each machine
draws the car in the livery installed with that hash (our own found by `note_livery_hash`), else in its paint; a livery
holds no race up.

A car in a colour of a mod's (race/car_liveries.h `ComputedColour`: a `color` without pictures, or under a livery's) travels
with the colour's finish as its paint and the colour at the end of the record (`u8 'K'`, u8 R, G, B, after the livery's
`'L'`, so that a reader that knows the livery and not the colour keeps the livery). No file goes with it: each machine draws
the colour from the car's own paints, an installed colour of the same colour and finish when it has one, else one added for
the session (`race::received_colour`, which first makes the car's paints known to the engine's `received_paint`). A machine
that knows no colour shows the finish.

**Starting grid** (`net::GridRule`). An optional trailing `'G'` byte precedes the mode, count and ordered car IDs,
all single bytes. Modes are 0 join order, 1 manual, 2 random, 3 previous results and 4 reverse results. The list
includes CPU IDs and starts at pole. Guests send zero mode and count to advertise support. If any guest lacks
the section, the host sends an empty list and all clients keep the session's default grid.

The host publishes the preview before Load, including a single random draw for the current round and roster.
Every client applies that order to the IDs in Load, ignoring missing or duplicate IDs and appending unlisted cars
in session order. Only the host records finishers, and only for this room.

### Finding a lobby

The engine's LAN lobbies (`engine/gt3r/src/net/discovery.*`, its `docs/dev/ONLINE.md` "Finding a lobby on the LAN") on this
game's wire (`net/discovery.h`: "GT4L", the first free UDP port of 47640 .. 47643). The start page lists those of its own
disc's id. The session's own port is 47634 and the three above it. Nothing is sent but to an open page's question.
On macOS the engine's host socket (dual-stack) binds one of these ports even when another program holds it for IPv4;
IPv4 guests then reach that program, not the host (the engine's `UdpSocket::open`; a port taken by another dual-stack or
IPv6 socket is refused and the next one tried).

### The relay server

The shared engine's (`Session::host_via`, `join_code`, its `docs/dev/ONLINE.md` "Server"), named in `config.ini` `[online]
server`. While the key is absent the server is `gt3r.gameversions.com` (`online_server`), so a new copy creates and joins
sessions without asking; the lobby's first page and Settings change it to a name typed or to none (an empty value), and with
none the first thing that needs one asks, offering `gt3r.gameversions.com` or a name typed. A player's own (`gt3r-relay`) is typed there too. Tests use a server of their own on
the loopback.

### Versions and updates

This game's version is its own (`project(GT4Revisited VERSION x.y.z)`, `gt4r_version.h`; `net::this_version()`), not the
shared engine's. The update check (`net/version_check.*`, `app/updates.*`) asks the relay server which versions of **this
game** it announces:

- **The question**: the engine's version check (`net/update_check.h`) with our game tag: its VersionQuery (our version, the
  platform), then the id `gt4r` and our version again, padded to 199 bytes (the engine's `docs/dev/ONLINE.md` "Other games
  on one relay"). A relay that keeps versions per game answers this game's latest release, oldest version for online play
  and release page, with our id after the page (0.0.0 / 0.0.0 / no page while it lists none for us). A relay that does not
  (the public relay until the engine's relay with games is deployed there) answers its main game's versions without the
  id: that answer is not taken, and nothing is shown, as when nobody answers.
- **When**: at startup when Settings > Disc & saves > *Check for updates* is *At startup* (the default) **and a server is
  set** (`[online] server`: `gt3r.gameversions.com` while absent, none when empty), and on *Check now*, which
  asks the chosen server or else `gt3r.gameversions.com`. Scripted runs use only the kept answer unless
  `GT4R_UPDATE_CHECK=1`. A game started by a launcher that installs its releases (`RECOMPLAUNCHER=1`: `started_by_launcher`)
  checks the same way and tells only *Update required to play online* (the dialog with OK alone, the home screen's notice);
  a newer release that online play does not need shows nothing, and Settings names the setting *Online version check* and
  has no *Download update*.
- **Kept** in `config.ini` `[online]`: `update_latest`, `update_min_online`, `update_url`, `update_checked`,
  `update_dismissed`.
- **Builds that are not releases** carry a suffix (`GT4R_VERSION_SUFFIX`: `0.1.3-nightly.20261201`, `-dev`). Every
  check counts them as their x.y.z, and older than that release: the notice shows once the relay's latest is x.y.z or
  newer. Nightly builds are the next patch version ([BUILDING.md](../BUILDING.md) "Nightly builds"), so the relay's latest,
  always a release, tells their players when that release is out and never tells a release's players about a nightly.
- **The dialog**, drawn by the app over any screen, as the engine's: *Update available* ("GT4 Revisited x.y.z is
  available. You have a.b.c.") or *Update required to play online* ("Online play needs GT4 Revisited x.y.z or newer. You
  have a.b.c. Offline play is not affected."); *Download update* (this platform's package: `gt4r-macos-arm64.zip`,
  `gt4r-windows-x64.zip`, `gt4r-linux-x86_64.tar.gz`, `gt4r-android.apk` in place of the page's `{asset}`; the VR builds their own:
  `gt4r-windows-x64-vr.zip`, `gt4r-quest.apk`, `gt4r-linux-arm64-vr.AppImage`), *Later*, *Release notes*. At
  startup it shows once per release over the home screen or the game's title (Arcade's `TopRoot`); Later remembers the
  release.
- **Enforcement**: every request of our online session to the relay carries the same game tag (`net::name_the_game`: the
  engine's `Session::set_game_tag`), so a relay that keeps versions per game holds our sessions to this game's oldest
  version (a `[gt4r]` section in its versions file: the engine's `set-versions.sh --game gt4r`), never its main game's; the requests'
  header carries the engine's own version, which a relay without games checks against its main game's. Direct-IP
  sessions compare this game's version. The local network and addresses are never affected.

### Discord status

Settings > Disc & saves > *Show what you're playing* (`[discord] status`, off by default; shown only on desktop builds and
when a Discord application id is known: `kDiscordAppId` in `app/presence.h`, or `[discord] app_id`). The engine's own client
(`platform/discord_presence.*`) talks to the Discord app on this computer only. The text (`net/presence_text.*`): the
menus by the project running (the title, Arcade, Gran Turismo mode, Options, Car settings, the Replay Theater, Photo Travel,
Photo Lab, Multi-LAN Race), a race by its kind and course, then the car, the lap and the place; the picture is the
application's `logo` art asset (the app's icon). The clock is the session's. Scripted runs leave Discord alone unless
`GT4R_DISCORD=1`.

*Show the join code* (`[discord] join_code`, off by default): in an online battle through a relay server, the second line
also shows the session code as the lobby writes it ("Hosting · Code ABCD-2345"), for the host and for every player, so
friends can join with it. Direct and LAN sessions have no code and show none.

Joining from Discord: in an online battle through a relay server the status carries the session as a public party (its id
from the session code; anyone with the code can join, so there is nothing to ask) with a join secret (the engine's
`net::join_secret`: the code and the relay server). The profile has Discord's Join button, and friends can be invited from a
Discord chat. The engine's client subscribes to `ACTIVITY_JOIN`. The online lobby (`gt3r::OnlineLobby`, through
`app/screen_online_lobby.cpp`) takes a Join clicked or an invite accepted on this computer while the lobby is open, and asks
first when it is in another session. On the home screen or the game's title, a Join opens the home screen's Online battle
(the title's menus give way) through the engine's launch request (`gt3r::LaunchSession`, as `--join`, with the friend's
relay server). Either way it joins through the friend's relay server; the player's own relay setting is kept. Elsewhere (a
race, the game's other menus) the Join waits until one of those is up. When the game is not running, Discord starts it
through the URL scheme `discord-<application id>`: registered for the user when the status starts (Windows: the user's
registry classes; Linux: a `.desktop` handler), declared in the macOS bundle's `Info.plist`.

Join links (the engine's `net/join_link.*`; its docs/dev/ONLINE.md "Join links"): `gt4r://join/ABCD-2345` opens the game
joining that session, as `--join` does, through the player's own relay server (`?server=<host:port>`: through that one
for this session only). `main.cpp` sets the scheme and the local port (`net::set_join_link_config({"gt4r", 47628})`)
before anything reads the command line. On a desktop run (not scripted) `Presence::startup` registers the scheme for the
user (Windows: the user's registry classes, running the game with the link as its argument; Linux: `gt4r-join.desktop`,
made the handler with `xdg-mime`; macOS: the bundle's `Info.plist`) whether or not the status is on, and listens on
127.0.0.1:47628. A copy started with a link offers it there first and ends when the running copy takes it, so a link
never starts a second copy; macOS gives the running copy the link itself (an `SDL_EVENT_DROP_FILE` the app passes on).
Android opens the link in the game's activity (an intent filter on `GT4Activity`), which keeps it for `Presence::frame`
to fetch.
The running copy opens it as a Join from Discord: from the home screen or the game's title, or in the lobby, asking
first when it is in another session or when the link's server is not the player's own (`LaunchSession::link`; the
engine's lobby names the server). Discord's link buttons open only `https://` addresses, so a bot links to a web page
that forwards to the game's link.

### Scripted races

`--screen online` with `GT4R_ONLINE` (the top of `app/screen_online.cpp`): two copies race without the menus, direct or
through a local relay server. A guest script uses `accept=1` to download a missing mod course and leaves otherwise.
`GT4R_NET_LOOPBACK=1` keeps them on this machine (no addresses told, no broadcast). Through the menus
(videos): `GT4R_LOBBY_CODEFILE=<file>` makes a host's copy write its lobby's code there, which a second copy's
`typefile:<file>` key types on the connection page's *Join with a code*.

### What runs where (the lobby)

| Part | Where | Whose |
|---|---|---|
| The lobby's pages (connection page, session header, grid, rules, car, course and CPU cars), the names and the list in the race | `engine/gt3r/src/app/online_lobby.*`, `lobby_pickers.*`, `opponent_grid.*`, `online_race_ui.*` | the shared engine's |
| This game's side: courses, cars, pictures, rules, CPU skills, readiness, the race | `app/screen_online_lobby.cpp`, `app/lobby_cars.*`, `app/lobby_side.*`, `net/lobby.*`, `net/cpu_skill.*`, `app/race_online_ui.*` | ours |
| The network's natives (no session library), the garage's cars, the home screen's *Online battle* | `menu/game_network.*`, `app/screen_online.cpp` `OnlineMenus`, `app/screen_menu_viewer.cpp`, `app/screen_hub.cpp` | ours |
| The transport, the codes, the relay | `engine/gt3r/src/net` | the shared engine's |
| The update check's question, the update dialog, the Discord status's text | `net/version_check.*`, `app/updates.*`, `net/presence_text.*`, `app/presence.*` | ours (the engine's prompt rules, links and Discord client) |
| The car's parameter block, the race's tires | `sim/convert.*`, `sim/race_tires.*` | Gran Turismo 4 |

Tests: `updates_*`, `net_lobby_*`, `disc_net_cars` (every car of the disc through the wire and the digest), `disc_net_online_lobby_tire_rule` (the tire rule and the kinds a car can have), `disc_net_online_lobby_garage_car` (two lobbies in
one process: a garage car of a saved game, readiness, the host's start, the same race on both), `disc_hub_online_battle` (the
home screen shortcut and Arcade's Multi-LAN Race open the same lobby, with Arcade's pages restored on the latter path),
`disc_hub_online_spec_ii_settings` (the home screen shortcut applies Spec II's saved settings),
`disc_net_online_lobby_spec_ii_assists` (independent driving assists on both kinds of car, wire format and stock settings).
