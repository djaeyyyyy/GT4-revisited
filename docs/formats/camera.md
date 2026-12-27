# Cameras

Code: `src/gt4r/race/drive_camera.*` (the driving views and the mounts), `src/gt4r/race/replay_script.*`
(the replay script and the camera that plays it: the place, the target or the car, the lens, the
picture offsets, the roll, the operator's filter, the lens's spring, the focus, the record search; the scenic shots on time; not the
roadside points or the marks), `src/gt4r/race/replay_view.*` (watching a replay), `src/gt4r/race/start_camera.*`
(the start's shots). Facts from the program (`CORE.GT4`, SCUS-97328 v1.01;
addresses are the program's) and from the disc's cars and courses. The camera's own angles are
degrees; a car's attitude angles are radians. 🔎 partly understood, ❓ not investigated; the
rest is read from the program and, where data is involved, checked on the disc as stated. The shared engine's counterparts: [RACE.md](../../engine/gt3r/docs/dev/RACE.md)
("Cameras", "Replay (TV) cameras"), `engine/gt3r/src/race/camera_rig.*`, `replay_cameras.*`,
`course_camera_aim.*`.

## The camera system

A race has one camera manager with six screens (one in use; two in a split-screen race). Each
screen owns one camera of every kind and remembers its driving view. The kinds, in the manager's
order:

| # | Kind | Use |
|---|---|---|
| 0 | on board | the player's driving views; any camera mount of a car |
| 1 | designer | a record of the course's `REP4` script (below) |
| 2 | finish | the shot after the finish (field of view 65, table at 0x6211F4) |
| 3 | path animation | a `Mot1` motion: the start sequence |
| 4, 5 | pit in, interrupt | pit stop shots |
| 6 | point | 🔎 a roadside point of the script's second list |
| 7 | auto fix | 🔎 |
| 8 | shot | 🔎 |
| 9 | ride on | on board through two tables of mounts (0x621200: mounts 0, 1, 20, 7, 5 looking ahead; 0x621228: 0, 1, 20 looking back, then 8, 9, 11, 10) |
| 10 | round | 🔎 circling the car |
| 11 | follow | 🔎 trailing a car, with the other cars within 100 m in mind |
| 12 | heli | 🔎 from above |
| 13 | grid | 🔎 the starting grid |

Every 1/60 s the manager runs the screen's mode (nine modes: 0 is the race the player drives),
which picks a camera, runs its control step (the pad) and its update. A camera holds a field of
view angle in degrees (70 when made), a focus distance (the on-board views: 100 m), an eye
matrix, and scale factors for the near and far planes.

**The picture from the angle**: the projection is the usual perspective matrix with
`1 / tan(angle / 2)` on both x and y, times the screen's own 4x4 matrix (identity unless set)
and, for cameras that ask for it, the screen's scale (1 unless set). No call that sets the
screen's matrix or scale during a race was found, only photo mode's (aspect by its "photo
aspect" option: the matrix's x is 1 / aspect for aspect >= 1, else its y is the aspect).
🔎 How the square frustum of angle A meets the picture (which side spans A) is
decided below the camera system and has not been read. The shared engine's convention (the
angle spans the 4:3 picture's width; a 16:9 picture shows more at the sides: ✔ below) is used
for every angle in this file. A picture narrower than 4:3 (ours: fill on a squarer screen) keeps the angle across
4:3's width and shows more above and below (`ViewPose::fovy(aspect)`).
GT4's own 16:9 mode (the wide flag 0x6184F0, +0x20 of the display's state at 0x6184D0) is set when the monitor figures'
width / height (Option +0x30 / +0x34, 425 / 240 for 16:9, 275 / 205 for 4:3) is at least 1.5 (0x4390D0, applied by
0x4365B8 and 0x436640). Its readers found by its own address: the race display's side push (0x3AFD18 / 0x3AFD78 /
0x3AFDD8), the two-player layouts (0x32FCC8, 0x3A29A0), the lens flare's screen factor (0x3B80E8: 1.2140 wide, 0.9110
otherwise, 4/3 apart), loading and a few race routines.
**The 3D screen scale** ✔ (0x107328, reading the flag through the display's state): across 0.75 with the flag, else 1.0;
down the state's +0x14; depth 1.0 (set by 0x4A7890). The menus' 3D (mRenderContextPS2's vf65 0x217058 and vf66 0x2177B8:
vf66 makes the perspective from the view's angle about the 640 x 480 page, 0x4A59B8, then this scale) and the reflection
camera (DynamicEnvmapCamera, 0x1D5C00) apply it. So in 16:9 every menu 3D view (the cars of car selection, the dealers,
the garage and the showroom, Gran Turismo mode's map's places) is drawn 3/4 as wide, which a 16:9 TV stretching the
picture 4/3 across brings back to its shape: the menus show the same view in either mode. Here the menu pages are drawn
at 4:3 whatever the display, so their 3D is drawn unsqueezed in either mode.
✔ The race's own picture in 16:9 (the online public test, a race loaded with the flag set beside the same one without it, the
in-car view at the same place): what stands in it keeps its height and is drawn about 3/4 as wide, so the race shows more at the sides and
loses nothing above or below; ours does the same. The lens is set as the race loads: the flag changed during a race moves
only the race display. 🔎 The routine that sets it was not read; the race's readers of the flag are the same ones on the
online public test and the US disc.

**Near and far** ✔: the screen (camera manager +0x9C0) starts with near 0.1 m (+0x44) and far 750 m (+0x48) (0x3FB430). A camera
keeps three factors, +0x1C on the near plane, +0x20 on the far and +0x24 its zoom (0x378F18), set when its angle is set (vf12):
the on-board camera (every place of a car, and the ride-on camera derived from it; 0x37A170) 1, 1 and 1 / tan(A / 2); every other
`CameraVariable` (0x3794A8: the replay script's, the start's, the finish's, the pit's, Dive's own) 0.700208 / tan(A / 2) (0.700208 =
tan 35 degrees, 0x3794FC), 1 and 1 / tan(A / 2), so a telephoto shot's near plane moves away (0.80 m at 10 degrees); the photo camera
the same with A taken no narrower than 45 degrees in the near factor (0x400CB8). Its projection (vf13 0x379588) is the screen's with
those factors applied. The race's one-view draw sets the screen's far to `Env0` +0x20 ([course.md](course.md)) every frame
(0x33EB9C), the several-view draw half of it (0x33FF7C), the mirror 120 m or 60 m (below). The renderer's state carries the guard
band's (0.5, 0.5, 1, 1) at +0xFD0 into the VU's vf23 as the shared engine's GT3 renderer does (0x49FFA0, 0x49E5E4): triangles are clipped at
twice the screen and at the projection's near plane. Here `ViewPose::near` (`race::lens_near`), the projection's near plane and the
guard band's (`DrawOptions::guard_near`).

## Camera mounts of a car

A car file's info block (`CAR4` +0x10, [model.md](model.md)) lists the car's camera mounts:
`info +0x40 u32 count` (25 on all 256 cars checked), `info +0x44 u32 -> records` (from the
file's start), 0x20 bytes each:

```
0x00 f32 x, y, z     the eye's place in the car's frame: x to the car's left, y down, z forward. So
                     the eye is x metres to the left of the car's origin, -y metres above it and z
                     metres ahead of it (z = -6: 6 m behind). The camera's view (0x37B580) is its own
                     turn, then a shift by these, then the body's turn and place: a positive x puts
                     the eye on the side opposite the one a positive yaw turns to.
0x0C f32 pitch       degrees; the camera's own turn at its place. A positive pitch looks down
                     (the chase place's 8; mount 19, ahead of the car at yaw 180, looks back
                     down at it: seen in a picture with the sign either way)
0x10 f32 yaw         degrees (180: looking back)
0x14 f32 roll        degrees
0x18 f32 zoom        1 / tan(half the field of view); +infinity in an unused record
0x1C u32 flags       bit 1: the car's own body is drawn (clear: it is hidden);
                     bit 2: no speed wobble; bits 0, 3 ❓
```

The car's origin is the model's: on the ground under the car's middle (the program moves the
body's reference point down its own up axis by the car's reference height).

**The side of x** ✔: with x to the car's left the places beside the wheels look in at the car, on every car file of the US disc
(807): mounts 14, 15, 16 and 17 turn toward the car's middle on 789, 790, 762 and 805 of them (x and the yaw's sine the same
sign), and ours with mount 14 at Tsukuba shows the car's left flank and front wheel filling the right of the picture. Read as the car's
right, they face away from the car. Prologue's program reads its cars' places the same way
([prologue.md](prologue.md) "Camera mounts").

| Mount | Flags | Zoom | What it is |
|---|---|---|---|
| 0 | 5 | 2.0503 (52 degrees) | the in-car view: on the centre line at about head height (AC 427: 0.94 m up, 0.52 m behind the origin; a pickup 1.29 m up) |
| 1 | 2 | 2.699 (40.7 degrees) | the chase view: (0, -1.7, -6), pitch 8, on 249 of 256 cars; up to (0, -2.0, -6.5) on tall ones |
| 2, 12, 13 | 0 | | unused on nearly every car |
| 3, 4 | 7 | 2.0503 | beside the cabin on the left / right looking back along the body (yaw about -164 / 164: a little outward) |
| 5 / 9 | 5 | 2.4142 (45) | front bumper looking ahead / rear bumper looking back, 0.6 m up |
| 6 | 0xF | 2.0503 | the roof view: on the centre line above the roof (AC 427: 1.25 m up; a pickup 1.80 m) |
| 7 / 8 | 7 | 1.7321 (60) | above the roof looking down ahead / back |
| 10, 11 | 5 | 1.7321 | mount 0's place looking left / right (yaw -90 / 90, pitch 3) |
| 14-17 | 3 | 2.4142 | outside the wheels, about 1.3 m from the centre line: 14 / 15 on the left / right looking ahead and in (yaw about 15 / -15), 16 / 17 looking back and in (yaw about 165 / -165) |
| 18, 19 | 3 | 1.7321 mostly | outside the car, behind and ahead of it |
| 20-24 | 0 | | on some cars only: shots of their own |

## The driving views

The change-view button steps through a table of three mount numbers, 0x6211E8: **0, 1, 6** — the
in-car view, the chase view, the roof view, and round again. (The program steps through the
table as if it had 12 entries; whatever lies past the third is not a mount the car has and
falls back to view 0, which is the wrap.) The manager keeps the view per screen (❓ whether
and where it is saved between races). There is one chase view: no near / far choice.

Common to the three: the car's position, heading, pitch and roll are the body's, blended
between the last two physics steps for the frame being drawn.

**Look back** (a button of the race pad; the game's key names are `BUTTON_BACKVIEW`,
`BUTTON_LEFTVIEW`, `BUTTON_RIGHTVIEW`) is held, not toggled.

**Field of view** 🔎: views 0 and 1 do not read their mount's zoom. They take the on-board
camera's own angle, which is 90 when the camera is made (0x379C1C) and has one setter (the
manager's, for all six screens at once) for which no caller was found; a special case (the
shot at the finish) switches to 75 or 100 with the screen's scale applied. The roof view, as
every other mount, uses its mount: 2 atan(1 / zoom) = 52 degrees, times the screen's scale.
Mounts 0 and 6 carry the same zoom on every car, which suggests views 0 and 6 are meant to
match. **The on-board lens as the original shows it: 61.2 degrees across a 4:3 picture's width**
(47.9 degrees high). Two measures agree: the view's size factor K (0x456918: one unit's height
at depth 1 on screen x 10 / 7; kept at 0x8465E4) is 721.2 in a saved state of the original's
chase view, and for a picture 448 lines high K = 224 / (0.75 tan(A / 2)) x 10 / 7, so
tan(A / 2) = 0.5916; and the cars in the original's chase pictures are as wide as this lens
draws them (the Ka in 20-race-chase, the R390 in 25-sound-cars: about 300 of 640 pixels for its
2 m). **What a lens shows** ✔: for every camera whose lens the disc gives (the replay shots, the scenic shots behind the menus, the
start clips, the roof view), the original's states hold K = 293.1175 / tan(A / 2) with A the program's angle exactly (the 30, 50.7,
65.4, 41.37, 52 ... degrees of the disc), so across a 4:3 picture's width an angle A shows 2 atan(1.4556 tan(A / 2)): 7.43 degrees
shows 10.8 (`race::shown_angle`). All 47 replay states of the Tuning Car GP's race 1 (`30-championship/race1_replay`, r_apricot, the
script's second lap) have the lens ours has at that distance (to 0.01 degrees where the record's lens is fixed, 2 % where it
follows the car), and the pictures are the same size (the Dunlop bridge, the R34 under it). The chase view's 721.2 is 44.25 degrees by
that rule; the in-car view is taken to use the same lens.

**How the program gets there** ✔ (`CameraSys::CameraOnBoard`, read in the saved states `03-race/state_before_first_corner_chase`,
`state_at_start`, `35-ice-arena/state_ice_bonnet`, `state_ice_chase`): the projection takes the camera's zoom (+0x24) and, where the
camera's byte +0x266 asks, the screen's scale (vf13 0x37A208 into 0x3FB4C0: the screen's +0x4C, with +0x40 applied when asked). The
in-car and chase views keep +0xC = 90, zoom 1 and +0x266 = 0; every other mount (the roof's, the bumper's, the ride-on places) sets
+0xC = 2 atan(1 / the mount's zoom) and +0x266 = 1 (0x37B580's path); a lens set from outside (+0x267, the dive's on-board shots) also
sets +0x266. With K 721.2 for zoom 1 unscaled and 601.0 for the roof's 2.0503 scaled, the screen's scale is 0.4064 (as
set by the monitor, below), so an unscaled zoom z shows tan 0.5916 / z to a side of a 4:3 picture and a scaled one 1.4556 / z (0.5916 / 0.4064: the
replay rule above). **By picture** ✔: rendered from the original's own eye and turn in those states (`eye=` of `GT4R_RACE`), the chase
view's scenery at Tsukuba (the pylon, the yellow wall, the ADVAN banner), the nose view's (the stand's roof, the 150 m board) and the
roof view's at the Ice Arena (the people, the post, the tents) fall on the original's to a pixel or two across 640 and within a
few pixels up and down (ours a little lower). **The chase view's place** ✔: in `state_before_first_corner_chase` the eye is 6.07 m
behind and 1.43 m above the car's origin with the frame pitched 2.7 degrees nose up like the car, which is (0, 1.7, 6) of mount 1 in
that frame; the view looks along it (the mount's pitch 8 unused), as below.

**Spec II's Monitor settings.** The race (0x26BDB0, addresses in SCUS-97436) gives the camera manager
(virtual 25, 0x2363D0) a matrix and a scale. At the center monitor the matrix (0x315528) magnifies both axes in
proportion to D = Zoom × Distance. Distance is in millimeters from the viewer to the screen. The scale (0x3154A0)
is atan2(Height / 2, D) in radians, about 0.4064 at the usual 4:3 settings. The bumper and chase views use D
alone. The other mounts and race shots use D times that scale. Here each factor is relative to the preset
identified by the saved screen dimensions (4:3 by default), so the app keeps its own aspect ratio. At zero
zoom the projection uses one step (0.01) to keep its width and height. The camera's position and custom
cameras' lenses stay the same.

### Chase view (view 1)

The eye rides a frame at the car's origin that has the car's **lagged heading and lagged
pitch and no roll** (the horizon stays level). In that frame the eye is at the mount's place
(6 m behind, 1.7 m up) and looks straight along the frame's forward axis: the mount's pitch
(8) and zoom are not used. There is no lag in position or distance: the eye stays exactly 6 m
from the origin whatever the car's acceleration, and nothing in the view reads the car's speed,
gear or direction of travel (reversing changes nothing).

The lag is kept per car, stepped once per physics step (h = 1/60 s) after the car has moved
(routine at 0x345658):

```
state: heading T, its rate w, the last acceleration a0; pitch P, its rate wp
reset (race start, a car placed anew; 0x3455F0): T = car heading, P = car pitch, the rest 0

e  = wrap(car heading - T)          a  = 120 e - 15 w        (120.0 at 0x69F4C8, 15.0 at 0x69F4D0)
w  = w + (a0 + a) / 2 x h           a0 = a
T  = wrap(T + w h)

ep = wrap(car pitch - P)            ap = 20 ep - 10 wp       (immediates 20.0, 10.0)
wp = wp + ap h
P  = wrap(P + wp h)
```

`wrap` brings an angle into -pi..pi. The view uses T and P (blended between the last two
steps like everything else). The heading spring is four times stiffer than the shared
engine's 30 / 10; the pitch spring is the same 20 / 10.

Looking back: heading + pi and the pitch negated, so the eye goes 6 m ahead of the car and
looks back at it.

The online public test's follower (0x2063D8) is another: it takes no mean of two accelerations and eases the pitch. On that
program the view takes the simulation's followed heading and pitch; its gains, and Spec II's: [spec_ii.md](spec_ii.md) "The
chase view".

### In-car view (view 0)

The car's own body is not drawn, nor its shadows (✔ Tsukuba, RX-8 '03 in the nose view through the hairpin: the
original's road is clear to the picture's bottom edge, `~/gt4re-out/reference/25-sound-cars/rx8_03_tsukuba_tt.mp4` at
~22 s; with the shadows ours drew a dark arch there, and on other courses a large dark patch under the gauges). The eye is at mount 0 in the body's frame (heading, pitch and
roll), looking ahead. On top of that, in the order they turn the view (first is nearest the
eye):

1. **Speed shake**: two shakers (pitch, yaw), as the shared engine's in-car shake. The
   amplitude is A = sum over the four wheels of 0.3 |slip ratio| + |slip angle| / (pi / 2);
   the speed factor S = (speed clamped to 2.7778..33.333 m/s) / 33.333. Each frame one random
   draw gates both shakers: under 0.5, each shaker's input is (a draw of its own - 0.5) x A x
   250 (the yaw shaker draws first), else 0. A shaker with input u: v += ((u - u_before) -
   12 v) / 60, x += v / 60, output x clamped to -1..1. The view pitches by 8 S x and yaws by
   2 S x degrees. (No cap on A was seen.)
2. **A hit's jolt** (the in-car view only; mount 0 and 25): the collision step's results back to the cars (0x3F4C18), with the
   switch byte 0x6202BA on (1 on the disc), keep per car at cond + 0xCAB8 + 0x30 i the change of velocity the step made (the
   body's after it less the record's F + 0x544) along the body (F + 0x0C) as a and across it to the right (F + 0x18) as b,
   when its size s = sqrt(a^2 + b^2) is past the floor: held to the cap, scaled so that its size is base + gain (s - floor),
   into +0x1C (a) and +0x20 (b), with +0x24 set for that step (a step after one with it set only clears it). The floor and
   cap are the bytes 0x6202BB and 0x6202BC in km/h (10 and 200; the cap one more than the floor where they are equal), both
   raised by 0x6202C0 (20) on a course of kind 2 and by 0x6202BF (0) on kind 3 (K + 0xCBDD); base 0x6202BD km/h (1), gain
   (0x6202BE km/h (50) - base) / (cap - floor) (0x34A4B8 at the race's start). The in-car view (0x37A8E4 through 0x34A8B0)
   kicks six springs for that frame, with A = a|a|, B = b|b|, m = sqrt(|A| + |B|) and the random draws (0x578598) r:
   pitch -(A's sign) x 10 (|A| (0.4 + 0.4 r) + |B| (0.1 + 0.4 r')) (a head-on hit looks down); yaw -10 B; roll 5 m x
   (0.1 .. 0.8); the shifts m x (0.4 .. 0.8), (0.05 .. 0.2), (0.03 .. 0.3) (each of the last four either way: 0x37A418).
   Each spring every frame (0x3853A0): v += (750 (input - x) - 17 v) / 60, x += v / 60, the input 0 but for the hit's
   frame: a bounce of about 4 Hz that dies in half a second. The turns (degrees, within 90) and shifts (metres, within
   0.6, 0.1, 0.3) are applied as a camera place's are (0x37B13C: roll, pitch, yaw, then the shift). ✔ Against the
   original's wall hit at Tsukuba's first corner (`03-race/incar_view_start_to_first_corner_runs_off.mp4`, 0'16.5: 44 to
   3 mph, the view thrown down, back up past level, settled by 0'16.9; the original also blurs those frames, not built)
   and ours (the Ka, `drive=pad`, the throttle held into the same wall): the same throw and swing. Not in replays here (a replay
   keeps no record of the hits). Here
   `sim::rules::view_jolt` keeps the record and `race::DriveCamera` the springs (our random generator for the draws).
3. **Looking sideways** (not while the car's +0x546 is 6 ❓): an angle that eases towards -60, 0 or +60 degrees by 0.2 of the
   difference per frame while a look-left / look-right button is held (0x37AF94); yaw about
   the eye.
4. the mount's place.
5. **Lean** (place 25 only, which is place 0 with it: 0x37B384; ❓ who asks for it; not in the driving views): the view rolls by -15 x degrees, x following the car's sideways acceleration in g
   (clamped to 3 each way; 🔎 the car record's field) through a spring: the input may change by
   at most 8 / 60 a frame; v += (60 (u - x) - 20 v) / 60, v held within 35; x += v / 60.
6. the body's roll, pitch and heading. The pitch has **the nod** added: x, where
   d = body pitch - the road's pitch under the car (🔎 the car record's second pitch),
   clamped to 3.5 degrees each way; target = 3 d; x'' = 100 (target - x) - 20 x' (h = 1/60).
   The view pitches with the body on its springs up to 10.5 degrees more than the body
   itself: the dive under braking. (Bytes at 0x6202B0: on, 35 tenths of a
   degree, gain 30 tenths, 100, 20; the same set follows for roll, used by the car's drawing.)
   ✔ It is the simulation's sway (0x34A668, cond + 0xCAB8 + 0x18), which the in-car path reads (0x34A760) and adds to the
   body's pitch: the d above is the body's pitch less the ground's (the record's). Here `CarState::nod` from the simulation
   (our own follower of the line through the wheels stays for a simulation that gives none).

Looking back: heading + pi, pitch and roll negated; the sideways angle stays.

### High chase view (view 20) ✔

View 20 is no place of the car's (0x37AC14 sends it to 0x37B918; mount 20 is unused on every car): the replays' ride-on camera
puts it on as the third of its places, ahead and back (0x621200, 0x621228); the change-view button does not reach it. The view is a
look 9 degrees down about the eye, the eye 2.4 m above and 6.5 m behind the car's origin in a level frame turned by the car's own
heading (between the last two steps, 0x3448B8: no lag, no pitch, no roll), and a half turn of that frame when looking back. The
lens is the on-board camera's own (as the chase view's: +0xC kept, the screen's scale not applied, unless a lens is set from
outside, +0x267); the car is drawn and heard from outside (CameraOnBoard::vf21). Prologue's third driving view is the same view
with its own numbers ([prologue.md](prologue.md)). Here `DriveCamera::pose` for `kHighChase`.

### Roof view (view 6) and any other mount

The eye is at the mount in the body's frame (heading, pitch, roll: the view rolls with the
body), then turned by the mount's own yaw, pitch and roll. Field of view from the mount's zoom.
Mount 6 has flags bit 1 set: the car's body is drawn (its roof or bonnet shows). A mount
with flags bit 2 clear gets the speed wobble: two values that, with probability 0.3 a frame,
pick a new random target in -1..1 and move 0.4 x strength of the way to it each frame
(strength = (speed squared - 7.716) / 493.83 clamped to 0..1, speed in m/s); the view turns
0.7 degrees per unit in pitch and yaw, and the eye moves sideways and up by twice the output
(metres) of the two shakers, which outside the in-car view are fed by the body's lateral acceleration x 0.5 and its heave
acceleration less gravity x 2 (car + 0x658 / + 0x65C, F +0x554 / +0x558; 0x37AAB8). Mount 6 has bit 2 set: it is steady;
so are the bumper (5, 9), the roof's looks (7, 8), the sides (3, 4, 10, 11); the places beside the wheels and ahead and behind
(14 .. 19, flags 3) wobble and heave, which shows in the replays' and Dive's on-board shots (a rough road shakes them).
Here as the program does it (`DriveCamera`; the two shakers are kept apart from the in-car ones, which the program shares,
so they differ only for a moment after a change of view).

**What moves each view** (CameraOnBoard::vf10 and its getters; no input from the engine, the gears or the surface's kind):
- **chase** (mount 1, 0x37B3B8): the body's point (car + 0x888, at the center of gravity's height; ✔ ours: the drawn body's
  place is that point, 0.000 m apart on the Ka, F-150, Range Stormer and Escort) and the followed heading and pitch. Nothing
  else: ✔ on Grand Canyon's first straight (`07-courses/grand_canyon_start.mp4` 33.5 to 39.5 s, 11 to 34 mph) the distant
  ridge moves 0.11 pixels rms of 480 from one picture to the next beyond a third of a second's mean (0.23 every second
  picture); ours over the same straight 0.48 every second picture (its followed pitch 0.019 degrees rms, its body point 6.8 mm
  rms): both still to the eye.
- **in-car / nose** (mount 0, 25): the body's pitch, roll and heading with the nod (above: the ride on rough ground, 0.2 to 2.6
  degrees on Grand Canyon's straight here), the speed shake (tire slips by speed), a hit's jolt; mount 25 the lean.
- **roof and other places with bit 2**: the body's pitch, roll and heading only.
- **places without bit 2**: also the speed wobble and the lateral and heave shakes.
Looking back is defined for view 6 only: the mount's yaw + 180, its pitch and roll negated.

### The rear-view mirror 🔎

The original's default (nose) view shows it at the top of the picture, (190, 18) 259 x 63 of the
640 x 480 frame, with a thin light edge (measured on its in-car view); the chase view and the
higher view have none. The course has visibility lists, a sky and fog for it ([course.md](course.md),
slots 3 and 24, Env0 +0xA90; drawing step 9). Here (`RaceWorld::render_mirror`) it is the in-car
view seen backward and mirrored, the course by its mirror lists, sky and fog, the other cars, 120 m
deep. **Its lens** is the view's own zoomed 1.3 times (race + 0xE2F0, 0x33EFBC; RacePS2Base::vf120 0x341E50), as here. A
picture check from the original's eye in `03-race/state_at_start` drew the start gantry behind 5 % smaller than its screenshot
(98.5 against 103.5 pixels between the posts): the gantry is only about 18 m behind and the car covers 0.42 m a picture, so a
screenshot a frame or two older than the state's camera would account for it (🔎 not shown) (the views' far scenery is not sensitive to that). the on-board camera publishes the view's turn (the sideways
angle, + 180 while looking back).

#### The mirror in the program

**The program's mirror** ✔ (`RacePS2Base::vf120` 0x341E50, called from the one-view draw `fn_0033EAB8` and a split half): a
picture of its own drawn into a rectangle of the frame (race + 0xE2E0: x, y, w, h, then the lens factor k at + 0xE2F0). In the
one-view race (0x33EF6C ..) the rectangle is w = 260 W / 640, h = 58 H / 448 centred at W / 2 across and 49 H / 448 down: (190, 20,
260, 58) of the 640 x 448 frame (read in `03-race/state_at_start`, race object 0x1BBBD40), k = 1.3. A split half
(`RaceSplitBattleBase::vf16` 0x32FCC8): side by side (the wide flag 0x6184F0) (90, 41, 140, 46) with k 1.3, one above the other (200,
16) or (200, 8), 240 x 40, with k 2.0 (`race/split_battle.cpp`). The mirror's camera is the view's own: the current camera's projection
(`CameraManager::vf2` with no blend, `CameraOnBoard::vf13`) times Scale(k r, k, 1), r = (the rectangle's height / width) / (the
display's: 448 / 640), so its pixels are as square as the view's; the view matrix is the same eye turned round by Scale(1, 1, -1).
The far plane is 120 m (60 m in a split half, which also takes the course's half list, + 0x1C) and the size factor K (0x456918) is
recomputed for it (121.38 in that state = 721.2 x 1.3 x 58 / 448; `RaceWorld::render_mirror`'s `lines`, 58 or the split half's
mirror height). The mirror's cars are all at level 2, whatever their size ([model.md](model.md)), cut at its far plane as the race view's. Then its fog (Env0 + 0xA90), its sky (slot 24, depth 1000), slot 1
by its list with Env0 + 0xF38, the multiply by + 0x3C, the cars, and a one-pixel outline round the rectangle.
So the program's lens is the in-car lens zoomed 1.3 (half-height tangent 0.4437 / 1.3 = 0.341), the same factor as the shared engine's.
The screen's own matrix in that state is diag(1.7320508, 2.2537780, 1, 1) (the in-car view: tan 0.5774 across the frame's x, 0.4437 up).

## Replay cameras: `REP4` (course slots 44, 45, 46, 48)

The course loader also relocates a `REP4` in slot 41; no course on the US disc has one.
Checked on all 110 courses: every byte up to the block's stated size is the header, the
records, the curves or the two lists, apart from zero padding (8 bytes after the header in
slots 44 and 48, none elsewhere). Bytes between the stated size and the next section are
leftovers.

| Slot | What | On the disc |
|---|---|---|
| 44 | the course's replay script: records by distance along the course | 3 to 162 records; 6,386 in all |
| 45 | unused: a shot round the car (flies in from 30 m ahead and 2 m up to the car's nose) | one record, the same bytes on all 110 courses; the same path as `cameras/start.cam` |
| 46 | unused: shots round the car, cut at 0.8, 0.85, 0.9 of the way | one record; one version on 104 courses, own versions on Assisi, Grand Canyon, Tsukuba |
| 48 | the course's scenic shots, run on time: the scene behind the race's menus | 4 to 6 records, 475 in all |

There is one replay set per course (slot 44): its lap variants (below) are what changes from
lap to lap. **Slots 45 and 46 are not used by the program**: the loader relocates them
(0x3966D4, 0x3966F0) and `RaceCourse` has getters for them (0x5F73E8, 0x5F73F8), but nothing
calls those getters and no other code reads header +0xB4 / +0xB8. A race's start is the `Mot1`
motion of slot 52 (below).

### Layout

It is the shared engine's `GTRC` rearranged: the same curves, the same record search, a
0x7C-byte record. Offsets from the magic; pointers are offsets from the magic too.

```
header (0x40 bytes)
0x00 "REP4"            0x0C u32 size of the block
0x14 f32 lap length L (0 in slots 45, 46)
0x18 f32 script end T: the largest record end (the program works it out again when loading)
0x1C u32 lap variants (see below; 0 in slots 45, 46)
0x20 u32 records       0x24 u32 -> records (0x48 in slots 44 and 48, 0x40 in 45 and 46)
0x2C u32 points        0x30 u32 -> points, 0x30 bytes each     (slot 44 only)
0x34 u32 marks         0x38 u32 -> f32 distances, ascending     (slot 44 only)
0x04, 0x08, 0x10, 0x28, 0x3C: 0

record (0x7C bytes), sorted by start
0x00 u32 kind
0x04 f32 start, 0x08 f32 end: distances D along the script (slot 44); 0 and 1 (slots 45, 46);
     0 and the shot's length in seconds (slot 48)
0x0C f32 > 0: the camera's flag 0x2000: the heat haze (227 records)
0x10 f32 > 0: flag 0x4000: the depth of field (2,109 records: exactly those whose aperture is not 8 in the file)
0x14 f32 > 0: flag 0x8000 (57 records)
0x18 f32 🔎 0 on 5,034 records, else 0.1 to 1.0 (0.5 on every record of slot 48): by its
     values the seconds of dissolve at the cut; its reader was not found
0x1C f32 aperture as an f-number: 8, 2.8, 5.6, 1.4, 4 ...; under 1 reads as 8. Kept x 100 as the
     camera's aperture for the depth-of-field pass.
0x34, 0x38, 0x3C -> curves: the camera's x, y, z
0x40, 0x44, 0x48 -> curves: the look-at point's x, y, z
0x4C -> curve: the lens (see kind 0x100)
0x50, 0x54 -> curves: where the target sits in the picture, across and up, in half fields of
     view (0: the middle); in slots 45 and 46 empty curves
0x58 -> 0 in slots 44 and 48; an empty curve in 45, 46
0x5C f32 smallest field of view, 0x60 f32 largest (degrees: 0.1 or 1, and 100, on most)
0x64, 0x68 -> curves: 🔎 the operator's following of the car, across and up (1 on most; a value
     of 1 or less selects one mode of the aim filter, more the other); 0 in slots 45, 46
0x6C -> curve: roll in degrees (0 pointer: none)
0x70 -> curve ❓ (the same curve as 0x6C on 5,853 records of slot 44)
0x20-0x30, 0x74, 0x78: 0

curve: u32 n, then n x {f32 t, f32 value}; piecewise linear in t (0..1). On the disc n is 4
(a constant: the value four times) or 100 (a path) in slots 44 and 48.

point (0x30 bytes; 23,492 on the disc): u32 kind (0xC; 8 on 74), f32 x, y, z (beside the road,
every 20 m or so), f32 start, f32 end (a stretch of about 120 m around the point), three
words (0 on all but a few), f32 field of view (30; 90 on 55), two zero words.
```

**Kind**:

- `& 3`: 0 world coordinates (slots 44, 48), 1 the car's frame (slots 45, 46: kind 5).
- `& 0xC`: not 0: look at the car (its origin + 0.4 m up); 0: look at the look-at curves.
- `& 0x30` = 0x10: the record runs on time: t = seconds since the cut / its end field
  (all of slot 48). Otherwise t = (D - start) / (end - start), clamped to 0..1.
- `0x100`: the lens curve is the **width of the picture at the target in metres** (2 to 45
  on the disc, 5 on most): field of view = 2 atan(width / (2 x distance)). Without it the
  curve is the **field of view in degrees** (30 on most; down to 1 for the telephoto shots).
  Either way the result is held between the record's smallest and largest.
- `0x200`: a shot entered within its first 5 % (0x3FD940) aims at the look-at curves' point on
  its **first frame only**; from the second frame the target is the car and the aim's dampers
  swing the camera onto it. A shot entered past its half ignores 0x200.
- `0x400`: the roll curve at its full size (each other shot scales its roll by a random 0..1
  drawn at the cut, 0x376DE0); the scenic shots (camera mode 5) use the full size too.

On the disc (slot 44): 4 (4,709 records), 0x104 (705), 0 (538), 0x204 (361), 0x100, 0x304,
0x404, 0x200, 0x400 (a few each).

**The shot** each frame (`CameraDesigner::vf10` 0x37C138; `race/replay_script.cpp`
`ReplayCamera`): the camera's place from the three curves at t; the target (the car + 0.4 m or the
look-at curves); pitch = -atan2(dy, |dxz|), yaw = 180 - atan2(dx, dz) in degrees. The lens
angle F (clamped to the record's limits) goes through a spring (k 100, c 20; falling at most 150,
rising at most 100 degrees a second) and is used as F' = max(1, F / zoom). Then yaw -= across x F'
/ 2 and pitch += up x F' / 2, the two picture offsets (curves +0x50 / +0x54) each through a
spring (k 70, c 20, slew 2 a second, at most 150 a second); a car shot also lowers the aim by
0.15 F' cos(pitch) (the car sits below the middle, 0x36EBE8). **A car shot's yaw and pitch go
through the aim dampers** (0x384E58 / 0x384EE8): the target led by five frames of its motion
(error = wrap180(target - out) + 5 x its last step), v += (600 n error g - 60 v) / 60, out +=
v / 60, with g = the follow gain (curves +0x68 yaw, +0x64 pitch: 1 on most records, each
through a spring k 50, c 20, slew 1.5 a second, at most 100 a second) clamped to 0..1, and n = 1
when the gain is over 1, else 0.6 + 0.9 x a slow random hand (a value moving by a spring toward a
random target that changes now and then: 0x384C48). The roll (curve +0x6C) x a random share drawn
at the cut (1 with kind 0x400) through a spring (k 300, c 40) for a car shot. **At a cut** every
spring starts on its value and the dampers on their target: the shot starts exactly aimed. The
view: roll about z, pitch about x, yaw about y, then the eye. Focus on the target (its distance
+ 0.7 m when it is the car).

**Record +0x18**: the dissolve in seconds when the shot ends (`CameraDesigner::vf25`
0x37C9C8; 0.5 on every record of slot 48; 0 on most of slot 44's), handed up as the cut's
dissolve. The last picture shown before the cut is frozen and drawn over the new shot: the race's fader takes
the frame's time over the dissolve's seconds off a weight from 1 down to 0 (`RacePS2Base::vf74` 0x33C794, +0xCF3C),
and the frozen picture is drawn at the **square** of that weight (vf108 0x342B28; Prologue's alike, 0x3810F8), so it
is half gone after about 30% of the dissolve. ✔ The original's Grand Canyon standing start: the start camera's last
picture is about half gone 0.3 s into its 1 s dissolve. Here the shared engine's dissolve pass, at the square of the
weight left. A change of view that brings no length of its own takes the race's (+0xCF44, set by the race's
constructors: 0.5 s in the single race, Gran Turismo mode, free runs, licenses; 1 s in the two players' race).

**Which record** (0x3FD980 -> 0x396078 -> 0x3DDFF0): D at or past T wraps by the period; a
binary search finds the **last record with start <= D**, taken only if D < its end (records are
in the order of their starts, so an earlier record that still covers D is not found); past the
last record the search goes on from record 0 with D - period. No record: the on-board camera,
and the search runs again every frame. The record found plays until its own progress leaves
0..1 (`CameraDesigner::vf10` 0x37C138); then the next frame searches anew at the car's D. A
record that starts meanwhile does not cut in.

**The scenic shots** (slot 48; the camera manager's mode 5, 0x375980, forced on screen 0 while the
race's menus show, `RaceBase::vf40` 0x388880): the records in file order from record 0, each
run on time for its `end` seconds (t = frames since the cut / (end x 60), 0x3FC9A0), then the
next, after the last record 0 again, cut with the ended record's dissolve; roll at full size. No
car is drawn while they run: the mode's start (0x374A28) and its step (0x375AF4) set
CameraDesigner +0x16D, which the camera's draw (`CameraDesigner::vf30` 0x37CA2C) reads to leave
the cars out (✔ the original's pre-race menu at Tsukuba: flying shots of the empty track,
reference/02-arcade). A course with no slot 48 record shows the on-board view.

**D and the lap variants** (slot 44; 0x3FD980 -> 0x396078 -> 0x3DDFF0): the camera manager keeps the
followed car's place per screen (block at manager + 0x10 + 0x19C x screen: +0x14 its position, +0x2C its
crossings of the line, +0x30 its distance along the lap, +0x34 the crossings x L + the distance, +0x38
its speed; ✔ read in the reference's saved states: during Tsukuba's rolling run-up +0x2C 0 and +0x34 =
+0x30 = 1872.7 m, 242 m before the line; just after the start +0x2C 1, +0x30 20.6, +0x34 2135.7 =
2115.1 + 20.6). D = +0x34 + +0x3C (0 here) x L, L the script's lap length (+0x14). The script's period
is L x (int(T / L) - 1 - int(first record's start / L)); **a D at or past T becomes D - period x
int(D / period); a negative D or one under T is kept** (0x3DDF18). So the run-up of a rolling start
(no crossing yet) takes the records of the end of the first variant, the first lap after the line the
second variant, and so on; a standing start's cars, behind the line with no crossing, likewise. The
records are chosen (0x3DDFF0 via 0x3DDF88): none when D is before the first record's start; else the last
record with start <= D when D is under its end; when that search ran past the last record, the first
record from record 0 that covers D less the period. Header +0x1C states the variant count (3 on 72
courses; 1 to 6); it equals the formula on 103 of the 110 courses and differs on drag strips and short
layouts, where the program still uses the formula. Within a record the camera brings the car's distance
into the record's stretch by whole laps before taking t.

**Marks** (slot 44's last list): distances D. The manager checks each frame whether the
followed car has passed one, and one mark, drawn at random when the race is set up, is told
apart from the others. ❓ What a mark triggers.

**Versus `GTRC`** — what maps onto the engine's structures: the header's L, T, record count
and record pointer (at other offsets); the record's kind bits 0-3, start, end, the seven
position / look-at / lens curves, smallest and largest lens; the curve format; D, the
variants and the record search. What differs: the lens is an angle in degrees or a width in
metres (GTRC: 1 / tan(half angle), or a factor of the distance under kind 0x10); kind 0x10
now means "on time" (GTRC: a look-at record of 1 s or more runs on time); the haze flag moved
from +0x1C to +0x0C. What is new: the aperture and the flags for the depth-of-field pass, the
picture offsets, the operator curves, the roll curve, the stated variant count, the roadside
points with their stretches (GTRC's second list had no stretches), the marks as plain
distances. Gone: the on-board mount number (+0x18 in GTRC) — on-board shots are the ride-on
camera's, from its two tables.

**The lens spring and the aim's shares**: the offsets' shares, the 0.15 and the yaw's are of the lens angle before its spring, over the
zoom, at least 1 degree (0x37C53C); what is shown is the spring's over the zoom (0x37C880).

**Focus** (0x37C7F0): on the screen's car whatever the record looks at: its model's nearest point's depth (0x3FD260) + 0.7 m, x a share
that a cut starts at 1 (on 16 of 100 cuts at -0.5 .. 0.5) and a spring (k 50, c 20, slew 2) takes to 2, held within 0 .. 1; within
0.001 .. 100,000 m and no nearer than the lens lets (0x36EDB0: 16 m at 2 degrees and under, 4 at 15, 1 at 30, 0.1 at 90). Here the
nearest corner of the car's box (🔎 the program's set of points of the model).

**Marks** are the moments of the saved replay's picture: when the followed car passes the one drawn at the set-up, the next frame is
copied to 64 x 64 (0x33E25C -> 0x330AE8).

## Watching a replay

Code: `src/gt4r/race/replay_view.*` (the keys and what they do), `Race::step_view` in `app/screen_race.cpp`. The replay's pad (0x43D288,
the race input's word +0x174, read by 0x3FB1E0) while the play mode is 1 to 4; the words of the plates are the race texts'.

| Key | Does |
|---|---|
| Up / Down | the car followed: the one ahead / behind in the race's order (0x3FD5A8), the shot chosen anew at once |
| Cross | the course's cameras (mode 1) or the car's own (mode 2, `CameraRideOn`); in Dive a cut |
| Square | the playback mode (screen +0x138): without the display 1 -> Dive 2 -> with the display 0 -> 1 ("Normal Replay", "Dive Replay", "Display"); from Display to Normal Replay the camera stays, and the modes after Dive start on the course's cameras (✔ the original's replay, issue #377's video); Prologue's has no Dive: the display's parts alone ([prologue.md](prologue.md) "The race display") |
| Triangle held | zoom 1 to 4 of the course's car shots (0x3852A0: a spring k 40, c 10 toward 20 while held, x 0.8 a step after; zoom = 1 + 3 x / 20) |
| Circle | the music on or off (race +0xCFBC; not in Dive, which turns it on), "BGM ON" / "BGM OFF" |
| L3 | the speed x 4 or x 1 (race +0xD3C), two arrows or one |
| R1, L1, L2, R2, Left / Right held | on the car's own cameras: the next of five places, ahead or back, the cameras beside the cabin, the looks to the sides (the two tables 0x621200 / 0x621228, 0x621250 .. 0x621268: places 0, 1, 20, 7, 5; back 0, 1, 20 turned and 8, 9; 11 and 10; 4 and 3) |
| Select | holds it still (`SimplePause`: the black strip from 438 of 480 with "Press SELECT to resume"); in the Replay Theater's and the photo drive's replays the photo pause instead (`PhotoPause`: [photo.md](photo.md) "The photo pause") |
| Start | ends it |

The mode starts by the options: Dive with `replay_mode` DIVE, else by `replay_display_enable`. **What the display shows** (its replay list 0x39F878, by the
display's parts +0x58, which RaceDisplay::vf33 0x39CCF0 takes from the replay's word +0x60 in the play modes 2 and 3, less the steering
in mode 3): the map (bit 0x2), the place (0x40), the laps (0x20), the times (0x10), the meters, and the mode's plate over the place and the laps
(drawn after them); no REPLAY sign (its message is set up hidden, 0x39B6D4; ✔ the original's Tsukuba replay in Display: Position, Lap,
the map, the lap clock, a section time with its gap, Best Lap, Last Lap and the meters, the plate "Display" over Position); the lap and section
lines (the times event, 0x39FF78 under bit 0x10) as in the race, for the car followed;
the small logo (0x1170) only when no part but the car's name (0x80) is on. The car's name (the text line 0x23DC, 5 s with fades of
0.25 s each time Up / Down changes the followed car) shows in Normal Replay and Display; with the meters at the middle over the gear bar
(the panel's layout 1: 320, 430), without them at the bottom left (40, 441) (✔ the original's replays, both places). ✔ The original's
Tsukuba replay: a car chosen before the music's caption is over (under the opening card at about 3.3 s, between the card and the caption
at about 6.7 s, under the caption at about 16 s) has no name, neither then nor after; one chosen after the caption has; Dive's cuts to
other cars show none.
Here: `screen_race.cpp` `name_time_`, `race_hud.cpp` `draw_car_name`. The replay's word (RaceDisplay::vf56 0x3A2040, by a level
+0x64): level 0 the options' word (save.md 0x1140) & 0x80, level 1 the options' word, level 2 0x800003FE (every part); the display
starts at level `replay_display_enable` (0x39B5A8). So "Display" shows the parts the race options turn on, for the car followed (the
display's car is the camera's target, RaceDisplay +0x2E), and "Normal Replay" the logo alone. 🔎 What sets level 2 (RaceDisplay::vf55
0x3A1FA8 steps the level 0 -> 1 -> 2 -> 0 in the play modes 2 and 3; no key of the replay's was found calling it). The place on the car is kept for the
race over changes of camera and car. The plate (`RaceReplayModeDisplay`, 0x39F018): black words in `hm_16` at 0.8 on `replay_plate`
(230, 134, 0), 0.25 s in and out round 3 s; while it shows, the "REPLAY" sign does not. **The opening** (`RaceDisplay::vf30`
0x39BEC8): the card and the course's logo from 0.1 s to 6.1, a second in and out, the rest of the display from 6.1 s over 0.5;
✔ the original's replays: black under the card until about 2.1 s, the picture there at 2.9 (❓ its fader); the music's caption from
7.2 to 17.6 s, the small logo after it (❓ the program's own times).

On a standing grid, **B-spec** (play mode 1) opens on the player's car as in a replay. The course's cameras
take over one second after the start signal. A rolling start uses them immediately. Cross switches to the
car's nose and back. ✔ In the original's Tuning Car Grand Prix at Fuji Speedway '90s the Skyline is seen
from the front at 2 and 1, from behind at START and 0.933 s, then from trackside at 1.066 s.
`python3 tests/bspec_start.py "$US"` checks the opening camera at Fuji Speedway 2005 GT and Tsukuba.

## Dive

Code: `src/gt4r/race/dive_camera.*`; the tables are read from the program. The playback mode 2 (the manager's mode 8, 0x376AF0):

- **When it cuts** (`DiveController` 0x400A18 at manager +0xB80, from the race's music, `RaceBGMPS2::vf3` / `vf4`): at the markers of
  track 0 of the playing piece (`.adm`, [sound.md](sound.md)) while the next is within 8 s, otherwise every 8 s, and on Cross.
  The director reads two steps ahead, 1/30 s at 60 Hz (0x33D170), 1/25 s in a 50 Hz recording (Europe, 0x33D2C8).
  The seconds to the next marker are the new shot's length T.
- **The car**: after four seconds a cut can choose another car (240 steps at 0x400BA8, 200 in Europe at 0x400F28).
- **A pit stop** takes priority over the music's choice of camera. After choosing the car, Dive checks that car's view each
  step (SCUS-97328 v1.01, 0x376C40, 0x3FD620). Mode 1 cuts to the [pit camera](pit_scene.md)
  and mode 3 to the forward view from place 0 on the car (0x376778, 0x3767E8). Neither waits for a marker or changes the car.
  Dive cuts directly between them. A marker that leaves the same car and view in place keeps the shot, with the colors still
  following the music. The exit shot continues past the lane's end to the next cut (0x376C50 to 0x376C80).
- **The camera** (0x376638) by nine shares: T over 7.8 s 0x621108, under 2 s 0x6210B8, else 0x6210E0. The test for a fourth
  table at 0x621130 always returns zero on SCUS-97328 v1.01 (0x35C7C0). The choices are
  on board; round the car in three ways; a fixed camera beside the road in three (`CameraAutoFix`); from above; the rest a roadside
  point of the script.
- **Roadside point** (0x375F58): the points whose stretch the car is in or within 500 m of, scored (0x3FF1B0) by how the shot's
  length fits the way to the point and its stretch, those passed within T's middle eight tenths first; of the best the tables
  0x6210A8 (70 %, 25 %). The shot (`CameraPoint` 0x37E4D8, 0x37EA78): the target 0.4 m up and up to 0.8 m more or less over the
  stretch; a roll from one to another of ±20 degrees on 60 %; on 15 % a start turned by up to 100 degrees on a spring; the lens from
  a picture 1.5 to 11.5 m wide at the car at the stretch's start to another at its end, or held from the point on; on 30 % it starts
  3 to 18 times as wide; the lens changes by 0.91 to 1.03 of itself a picture at most; the operator lets go of the car after half of
  T on half of them; the aim leads by the target's own motion; aperture f/1.4 to 22 with the depth of field.
- **Round the car** (`CameraRound` 0x380E48, 0x3814A0): the eye's height and distance and the place looked at go from one to another,
  in the car's heading; the angle sweeps 100 degrees and up to 220 x 0.6 a second of T more (ways 0, 2), or 20 to 180 (way 1), slower
  about the nose and the tail (0x381428); a roll of ±20 degrees to another; the lens 25 to 60 degrees.
- **From above** (`CameraHeli` 0x3834A0): 1 to 7 m round and 3 to 7 m over the car, 40 to 70 degrees, its turn following by a share of 0.2.
- **Fixed** (`CameraAutoFix` 0x381C90), standing still and rolled by up to 15 degrees, 0.1 to 1.7 m over the ground, 50 to 80 degrees:
  way 0 ahead of the car by up to half a second, looking its way (it comes past); way 1 beside the line ahead (T x 0.5 to 0.85), 2 to
  7 m off it, looking back; way 2 beside the car, the lens' edge where the car will be in 1 to 3 s.
- **On board** (0x376238): the nose or the front bumper three in ten each (60 to 80 degrees, half of them looking back), else another
  of the car's places; a roll on 40 %.
- **The picture**: on one cut of ten it trails (0.5 to 1, at most 0.8 drawn); round the car and from above behind a wall too. Its
  colors (`GammaEffector` 0x4004A8): plain, one of 21 tints (0x622700) or of 12 strong ones (0x6228F8), by what it was; on a fifth of
  the cuts they ease in, else they stand at once.

Here the program's random numbers are a generator of ours, the line ahead is the recorded run's own (a demonstration's: straight on;
the program's is the driving line), the point's own distance along the course is the middle of its stretch and the lens's distances are taken from the point
along it (🔎 the program asks the road), a wall is the scenery's, the on-board shots' wobble is not here.

Not done: a wheel's own keys, ❓ the speed's effect on
the sound (four steps a picture here).

## Camera motions: `Mot1` (course slots 52, 53)

Code: `src/gt4r/race/start_camera.*`. A set of named clips keyed with cubic curves. The
path-animation camera (kind 3) plays slot 52's `start_camera1` for an A-spec start (camera mode 3,
0x3756D8) and slot 53's `replay_start_camera1` for B-spec and replay (mode 4, 0x374720, 0x375860; names at
0x69FB60 / 0x69FB48). All 110 courses have both: slot 52 holds one of `start_jingle3` ..
`start_jingle9` (7 s) with `start_countdown_B1` (1.0167 s) and `_A1` (1 s); slot 53 holds
`start_jingle2` (7 s) and `start_countdown_A2`, `_B2`, `_C1`, `_D1` (1 s each).

```
0x00 "Mot1"
0x10 u32 -> root: u16 clips, u16 sequences, u32 -> clips, u32 -> sequences, u32 -> ❓
0x14 u16 1, u16 names      0x1C u32 -> name index, 0x10 bytes a name: u32 -> name text,
                           then a search tree's links
0x20 the names' text
clip (0x20 bytes): f32 length in seconds, f32 ❓, 0, 0, u32 -> name, u32 channels (10),
                   u32 -> channel pointers, u32 -> the key data
channel (0x10 bytes): u32 1, 0, 0, u32 -> keys
keys: u32 n, 0, 0, f32 first value, then (n - 2) / 4 pieces of
      {f32 control 1, f32 control 2, f32 end time (seconds), f32 end value}
sequence (0x10 bytes): u32 clips, u32 -> ❓, f32 total seconds (9.0167 in slot 52, 11 in 53), 0
```

A piece is a cubic Bezier in value from the previous key to its end over the time between them
(🔎 time taken as linear in the curve's parameter; the disc's controls lie on thirds of a
straight where a channel moves evenly). A clip's 10 channels: eye x, y, z; look-at x, y, z; the
up vector (unit length); the field of view in radians (Tsukuba 0.722 = 41 degrees).

### The start's shots

- **How long** (`CameraPathanim` vf39 0x37D338, vf10 0x37D620): entered while the start's hold
  runs. It runs for the hold less 60 frames (A-spec) or the hold plus 60 (B-spec and replay), counting its
  remaining seconds r down. The clip is chosen by r, not by the time played (0x37D5B0; table
  0x621270 race, 0x621290 replay); the motion advances 1/60 s a frame and restarts at each
  change of clip. Race: the long clip while r >= 2, the second for 1 <= r < 2, the third for the
  last second. Replay: the long clip while r >= 4, then one clip a second. A 10 s hold: the
  whole 7 s clip, B1, A1, and the camera ends 1 s before the start signal (the driver's view
  takes the last second). An 8 s hold shows only the first 5 s of the long clip.
- **Its end** (vf10 0x37DAF8, vf26 0x37DB48): a race's camera ends with a 1 s dissolve (outside a replay, +0x1D0),
  read by the camera manager at the change of camera (vf22 0x373210, through the camera's slot 26, kept at +0xAC0) and
  handed to the race (`RacePS2Base::vf106` 0x33F93C, +0xCF40), whose fader takes the frame's time over those seconds
  off the frozen last picture's weight (vf74 0x33C794): the start's shot fades into the driver's view as the count
  shows 1. A replay's start camera ends without one.
- **A rolling start's opening shots** end with a dissolve as the player's view takes over: their last picture
  frozen and faded out in about 0.5 s (✔ the original's Tsukuba and Route 5 arcade races; the race's own 0.5 s
  dissolve above). ❓ The path by which the hand-over reaches the race's fader is not read.
- **Where**: the race's long clip at the course's **start place 0** (0x3FCA08: its place and
  heading, the height from the road under it; on a race that runs on a road section, a license test away from the line,
  the section's own place 0: 0x3952C0 / 0x395228 read the section record's +0x18 when the course object has a section,
  +0xB0 >= 0); its other clips, and every clip of the replay's
  (the long one too: vf10 0x37D714 takes start place 0 only outside a replay), at the **followed
  car's place and heading when the camera began**, mirrored left to right for a car with entry
  flag +0x3444 bit 0 (0x37D874, ❓ that flag). A replay's opening card therefore shows over the
  player's car, standing last on the grid. The clips' frame: x across, y up, z toward the back of the anchor
  (the program's frame has the course's z the other way round). Seen on Tsukuba: the long clip
  flies from the line back over the grid to the last car, B1 is the player's car from in
  front, A1 from behind.
- A skip was not found in the camera's code.
## `cameras/attach.cam`, `replay.cam`, `start.cam` 🔎

Three files in the shared engine's `GTRC` layout, which its parser reads. `start.cam` and
`replay.cam` are the same bytes: one car-frame record (kind 0x420, zoom 2.414, 0.3 s
dissolve) whose path is the one of course slot 45. `attach.cam` has 33 car-frame records
(kind 0x21), each a fixed eye and look-at point round the car. The program has no string with
their path and no reader for them was found: the per-course `REP4` slots and the cars' camera
mounts appear to have taken their place.

## What runs where

- **Gran Turismo 4's**: the in-car, chase, high chase and roof views (places, lenses as the program sets them, the chase view's follower, the nod, the
  speed shake, the speed wobble, a hit's jolt), the replay script and its camera, the scenic shots, the start's shots, Dive, the
  ride-on places in replays; checked against the original's saved states and pictures as stated above.
- **Gran Turismo 4's, read in the program**: the near plane (0.1 m; the tan-35 rule for the cameras other than a car's places) and the
  guard band's near plane with it; the mirror's depth (120 m, 60 m in a split half), its lens (the view's zoomed by 1.3; 1.3 / 2.0 in the
  split halves) and the split halves' mirrors.
- **Measured on the original's picture**: the rear-view mirror's place.
- **Ours**: the far chase view (mount 1's place x 1.45), the in-car view without the mirror, the right stick's look round the car,
  the blend of two steps' poses for a frame between them, `eye=` for pictures. Not in replays: the hit's jolt (a replay keeps no hits).
- **Not built**: the original's blur on the frames after a hit; the lean (place 25) and who asks for it.
