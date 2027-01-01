# Race movies: `STRB`

Code: `src/gt4r/race/strobe.*` (the reader), `src/gt4r/race/strobe_player.cpp` (the player: the
timelines, the scripts, the buttons' focus), `src/gt4r/app/race_hud.cpp` (`draw_movie`),
`src/gt4r/app/screen_race.cpp` (the pause and the results). Facts from the program (`CORE.GT4`,
SCUS-97328 v1.01; addresses are the program's) and the disc's files. ❓ not read to the end.

## Files

The race's pages are converted Flash movies, not `.pmb` pages: `menu/common/pause.strb` (the
pause menu, every language and mode; path builder 0x3EC2B8 `"menu/%s/%s"` with `common`),
`menu/common/result.strb` (the results, `ResultArcade::vf12` 0x3DF940), `pitmenu.strb`,
`racemonitor.strb`, `racephoto.strb`. The five `menu/*.pmb` (`pause1`..`3`, `replay_panel1`, `2`)
are pages in the shared engine's `.pmb` layout that nothing in the program opens (no `.pmb`
string, no reader); the smaller `menu/pause.strb`, `menu/US/pause.strb`, `pause_license.strb`
have no reference either.

## The container

A converted Flash movie: timelines of placed objects with a key per frame, vector shapes, text fields,
buttons, and AVM1 (Flash 5) action bytecode. The program's library is `strobe::` (classes
`PlaceObjectInstance`, `SpriteInstance`, `EditTextInstance`, `ButtonInstance`; code about
0x473000-0x485800). The menus' `mFlash` widget uses the same loader (0x272880).

Everything is little-endian; every pointer is a file offset (the loader 0x473CC0 adds the load address:
`+0x0C` is 0 on disc and receives the file's own address). A "list" is `{u32 offset, u32 count}`.
Verified by parsing `common/pause.strb`, `common/result.strb` and the two small `pause.strb`.

Header:

| Off | What |
|---|---|
| 0x00 | `"STRB"` |
| 0x08 | u32 file size |
| 0x10 | f32 width 640, f32 height 480 (the canvas, y down) |
| 0x18 | u32 0x00999999 (❓ the movie's background color; nothing is cleared with it) |
| 0x1C | f32 frames per second: 30 |
| 0x20 | u16 frames of the root timeline (99), u16 1 |
| 0x30 | list **sprites**, 0x24 bytes each (fix-up 0x474430); sprite 0 is the root |
| 0x38 | list **shapes**, 0x18 each (0x47E988) |
| 0x40 | list, 0x28 each (0x47F1D8), empty here ❓ (morph shapes?) |
| 0x48 | list, pointer only, empty ❓ |
| 0x50 | list **fonts**, 0x18 each (0x479730) |
| 0x58 | list, 0x30 each (0x4798D0), empty ❓ (static texts?) |
| 0x60 | list **text fields**, 0x34 each (0x479BB8) |
| 0x68 | list **fill styles**, 8 each (no pointers) |
| 0x70 | list, empty ❓ |
| 0x78 | list **gradients**, 0xC each |
| 0x80, 0x88 | lists, empty ❓ |
| 0x90 | list, 0x14 each (0x4790B0), empty ❓ |
| 0x98 | list **fill matrices**, 0x40 each (4x4 f32) |
| 0xA0 | list **buttons**, 0x14 each |
| 0xA8 | list **action blocks**, 8 each `{offset, byte length}` |
| 0xB0 | list **textures**, 0x10 each `{offset, byte size, u16 width, u16 height, u32 0}`; data is a `Tex1` set (the shared engine's `gt3r::Tex1`) |
| 0xB8 | list, 0x18 each (0x47FA40), empty ❓ |

**Sprite** (0x24): list tracks (0x28 each); list frame actions (u32 each: low 16 bits the frame, high 16
the action block: run when the timeline enters that frame); list labels (0xC each: `{u32 frame, ptr
name, u32 name bytes}`); list ❓ (8 each, empty); u32 frame count.

**Track** = one object on a depth for a span of frames (0x28):
`u16 kind, s16 first frame, s16 end frame (exclusive), u16 index` into the kind's table;
`u16 depth` (draw order, ascending), `u16 clip depth`: 0 none, else this object is a mask for the tracks of its sprite of depths up to it: it is not drawn itself, and those are drawn through it (0x480518: the object's `lhu 0xA`, drawn by 0x47D660 after 0x474698, the masked ones between 0x474750 and 0x4747B8). Here the mask is its shape's box (its tracks are a bar; `StrobePlayer::Draw::clip`). Seen in Prologue's `result_license.strb`: the bar that wipes in "New Record" (it was drawn as a white box). A `kind 1` track (index 0) sits beside it at the same depth ❓ (a morph shape: none in the list; not drawn); `u32` union of the clip-event masks; list clip actions (8 each:
`{u32 event mask, s16 action block}`; mask 0x40 = key down, dispatched by 0x47D968); list keys (0x24
each); list instance name (chars; the count is the byte length). Kind (0x47D510): **2 sprite, 5 text
field, 6 button, anything else a plain object (0 = shape)**.

**Key** (0x24), one per frame of the span: f32 rotation (radians), f32 ❓ (0 everywhere: skew), f32 scale
x, f32 scale y, f32 x, f32 y (the object's origin in its parent, canvas units), u32 color multiply
(0xAABBGGRR, 0x80 = x1: alpha fades by it), u32 color add (0xAABBGGRR), u32 ❓ (not needed).
Which key (0x47D410): `k = max(frame - first, 0)`, and when the track has two keys or more
`k = min(k, keys - 1)` (the last key holds). A track with no key is at its parent's origin, unscaled,
color x1 (the buttons' state sprites). Rotation pi with scale (1,-1) is how the left arrow is the
right one mirrored.

**Shape** (0x18): f32 bounds x0, y0, x1, y1; list parts (8 each = a list of groups). Group (0xC):
`u16 fill style index, u16 flags (0 or 0x0300 ❓ on the highlight plates: an additive blend?)`, list
paths. Path (0x14): `s16 -1, u16 1` ❓, f32 start x, y, list edges. Edge (0x14): u32 0, f32 control x, y,
f32 end x, y (quadratic; in the pause movie every edge is a straight line: the control is the middle
point or the start). All shapes of the pause movie are one closed polygon per group (boxes, boxes with
4-unit notched corners): fill the polygon. A group's paths are filled together (0x47EB20 → 0x47EC98: every path's
points into the tessellator 0x607640 / 0x607758, then 0x607850; the group's flags byte +2 picks its rule, 1 on the
only group with two paths): a path inside another is a hole. The one on the disc is the US `result_license.strb`'s
FAIL, its A an outline (8 edges) and its counter (4 edges, wound the other way). ✔ Ours with the counter cut out
beside the original's FAIL page (reference `05-gtmode/37_license_test_fail_page.png`); before, each path was filled
by itself and the A's counter drawn filled.

**Fill style** (8): `u16 kind, u16 index, u32 value`: kind 0 solid color (value 0xAABBGGRR, alpha 0x80
opaque); kind 1 gradient (index into gradients, value = fill matrix index); kind 4 texture (index into
textures, value = fill matrix index); kind 5 (style 0) unused ❓. **Fill matrix**: texture coordinate
(0..1 of the texture) `u = x*m[0][0] + y*m[1][0] + m[3][0]`, `v = x*m[0][1] + y*m[1][1] + m[3][1]` for a
shape point (x, y) (checked on the button plate: its box maps to u 0..0.578, v 0..0.8125 of the 256x32
picture). **Gradient** (0xC): list stops (8 each `{f32 position 0..1, u32 color}`), u32 ❓.

**Font** (0x18): list ❓ (empty), list spec string, u32 0x04000000 x2 ❓. The spec is the program's usual
font string: `hm_16*80,80` = font `hm_16`, drawn at 80% x 80% (the shared engine's
`gt3r::menu::FontSpec::parse` reads this form; `docs/formats/race_display.md` "Text").

**Text field** (0x34): f32 box x0, y0, x1, y1 (relative to the track's origin); u32 color (its RGB
shows as it is, 0xFF white: the pause title's 0x7A is the original's mid gray, the results rows'
0xD4 its near white, measured on the reference pictures; the alpha with 0x80 opaque); s16 font
index (+0x14); u16 height in twips (+0x16; 320 = 16 px); u16 ❓; u8 flags (+0x1A; bit 0x80 is set by the
loader once translated); u8 align (+0x1B; 2 in every field here: centered in the box ❓ by Flash's
numbering 0 left, 1 right, 2 center); +0x1C..0x21 ❓ margins/indent (0); s16 leading in twips (+0x22;
40); list ❓ (variable name, empty); list text (+0x2C; the count includes the NUL). Read by the drawing
routine 0x479CA0 (where its text lands: "Playing" below).

**Button** (0x14): u16 x4 sprite indices for the states **up, over, down, hit area**; u16 0; u16 union of
the condition masks; list conditions (4 each: `{u16 mask, u16 action block}`; Flash's bits: 0x01 the
pointer comes over it = it gets the focus, 0x04 pressed).

**Actions**: plain AVM1 bytecode (0x88 constant pool, 0x96 push, 0x1C/0x1D get/set variable, 0x3D call
function, 0x52 call method, 0x4E/0x4F get/set member, 0x9B define function, 0x9D if, 0x99 jump, 0x81
goto frame, 0x06 play, 0x07 stop, ...). The pause movie uses 27 opcodes: Push, Pop, GetVariable,
SetVariable, CallFunction, CallMethod, GetMember, SetMember, GetProperty (13 = `_name`), DefineFunction,
Return, If, Jump, Not, Equals2, StrictEquals, Greater, Less2, Add2, Increment, Decrement,
StoreRegister, ConstantPool, GotoFrame, Play, Stop, End (`result.strb` adds PushDuplicate).


## The pause menu: `menu/common/pause.strb`

51 sprites, 21 shapes, 3 fonts (`hm_16*80,80`, `hm_16*97,100`, `hm_16*85,85`), 14 text fields, 33 fills,
3 gradients, 27 matrices, 6 buttons, 53 action blocks, 14 textures (four 4x4 corner pieces, the 256x32
button plate, 16x16 arrow, 2x32 x2, 128x4, 256x32 x3, 256x16 x2). 

### Root timeline (99 frames at 30 per second), six labeled states

| Label | Frames | Panel (at 224,178) | Rows, top to bottom (row centers x 320; y) |
|---|---|---|---|
| `MENU_NORMAL` | 3-18 | 192x104 | CONTINUE 198.2, EXIT 228.2, Screen Setting 258.2 |
| `MENU_RETRY` | 19-34 | 192x134 | CONTINUE 198.2, RETRY 228.2, EXIT 258.2, Screen Setting 288.2 |
| `MENU_NO_SCREEN` | 35-50 | 192x104 | CONTINUE 198.2, RETRY 228.2, EXIT 258.2 |
| `MENU_NO_SCREEN_NO_RETRY` | 51-66 | 192x74 | CONTINUE 198.2, EXIT 228.2 |
| `SCREEN_SETTING` | 68-82 | 192x134 | "Brightness" label 186 + slider 211.85, "Contrast" label 231 + slider 256.85, OK 292 |
| `CONFIRM` | 83-98 | 192x104 | text "Exit Sure?" (box top 188), CONTINUE 228.2, EXIT 258.2 |

Always there from frame 3: the title bar, a 192x20 box with notched top corners at (224,158), solid
black at alpha 0x5A/0x80; four 4x4 corner pictures at (224,158), (412,158) and at the panel's bottom
corners (224 and 412; y 278, 308 or 248 by the panel's height), drawn with color multiply 0x59000000;
the panel body is the same black at 0x5A. Title text "Paused" ("Screen Setting" in that state): font 0,
16 px, color R 0x7A G 0x7A B 0x80, box x 255.4-384.5, y 161.4-186.2. Nothing dims the rest of the screen.

Each menu state fades in: the color multiply's alpha goes 0, 0x2A, 0x55, 0x80 over its first four
frames, then the timeline stops (frames 7, 23, 39, 55; `CONFIRM` stops at 87; `SCREEN_SETTING` at 68,
no fade). The rows appear one frame after the panel.

### A row (sprites 7, 11, 15, 19, 23, 26, 27; 15 frames each)

- Frame 0: a button; the timeline stops there. Frames 1-14: the "chosen" animation (the plate flashes
  out over 8 frames, the text flashes white), and **frame 14 runs the row's action**: 14 movie frames
  (about 0.47 s) pass between the press and the effect.
- The button's states: *up* = plate (shape 6: 159.85 x 26 box, the 256x32 texture) + the word in the
  buttons' font (font 1, 16 px, drawn black: field color white x track multiply 0x80000000), box x
  -75.1..75.0, y -10.9..12.7 around the row's center; *over* (focused) = the same with a pulsing
  highlight (sprite 1: two additive plates whose color goes from multiply 0x80404040 + add 0x00004373 to
  plain over 4 frames, looping every 5 frames); *down* = as over; hit area 142x20.
- Conditions: getting the focus plays `PLAY_SOUND("cursor")`; a press plays `PLAY_SOUND("ok")`
  (**CONTINUE plays `"cancel"`**), calls `_parent.inactivateButton()` and plays the row's timeline.
- The row whose instance name is `DEFAULT` gets the focus when a state appears: CONTINUE in every
  menu and in `CONFIRM`.

### The scripts (all of them)

- Root frame 0: `topMenu` = `menu_no_screen_no_retry`; with `retryEnable()`: `menu_retry` if
  `screenSettingEnable()` else `menu_no_screen`; without: `menu_normal` if `screenSettingEnable()`.
  `confirm = confirmExit()`. Then `gotoAndPlay(topMenu)`.
- State frames call `NavigateAll()` (menus, confirm) or `NavigateVertical()` (screen settings).
- Row actions (frame 14): CONTINUE `EXIT_MENU("continue")`; RETRY `EXIT_MENU("retry")`; EXIT: if
  `_root.confirm` then `_root.gotoAndPlay("confirm")` else `EXIT_MENU("exit")`; Screen Setting
  `_root.gotoAndPlay("screen_setting")`; OK `_root.gotoAndPlay(_root.topMenu)`; in `CONFIRM`: CONTINUE
  `EXIT_MENU("continue")`, EXIT `EXIT_MENU("exit")`.
- A slider (sprite 25, instances named `BRIGHTNESS` and `CONTRAST`): a 158x24 bar (two 1-unit edges at
  alpha 0x33 and a gray gradient at alpha 0x4D), arrows `LA` and `RA` at x -67 and +67 (16x16 picture,
  the left one mirrored; each plays a 2-frame blink), a text field `TEXT` (font 1, 13 px, black) and a
  110x20 button. Its script: `min = -5`, `max = 5`, `v = defaultVal(_name)`; `settext()` writes `v`
  (with a `+` before a positive value) into the field and calls `setVal(_name, v)`; `inc()`/`dec()`
  step `v`, at the limit they play `play_sound("disable")` and stay, else blink the arrow, `settext()`
  and `play_sound("cursor")`. Getting the focus sets `_root.sel = _name` and plays `cursor`; the OK
  row's focus sets `_root.sel = 0`.
- A key-down clip event on the `BRIGHTNESS` instance: `s = _root.getSel()` (the slider named by `sel`,
  0 for none); key code 37 (left) calls `s.dec()`, 39 (right) `s.inc()`.

### Ours: SUSPEND

`race/pause_suspend.*` adds a row to the parsed movie where the race can be suspended ([suspend.md](suspend.md)); the file
is not changed. The row is EXIT's sprite and button again with the word SUSPEND, in EXIT's place in each of the four
menus; EXIT and what is under it move down 30, and the panel and its lower corners with them. Its press goes to
`SUSPEND_CONFIRM`, frames added after the last: `CONFIRM`'s page with our question, OK (the focus;
`EXIT_MENU("suspend")`) and CANCEL (back to `topMenu`). A movie not laid out this way is left as it is.
Only the new fields get translated when the movie is made. The Japanese and the two Chinese releases and Spanish, French, German and Italian get our words
(`suspend_word`: JP 中断セーブ, TW 存檔點, CN 存档点, ES SUSPENDER, FR SUSPENDRE, DE UNTERBRECHEN, IT SOSPENDI and their questions), other languages the English.
In the last four CANCEL and the replace question are the disc's own, read in the language chosen (`read_disc_words`: projects/cursor's
CANCEL, projects/memcard's "Overwrite save"); no table of the disc has a word for suspending a race.
When a text table lacks a translation, as on Spec II, the pause menu uses a localized fallback.

## The pause as the program drives it

- `RacePause::vf2` (0x3C2FC0, "open/reset"): makes a player (0x19C bytes, 0x474F38) on the loaded
  file, registers the command handler 0x3C3260 (0x475D78), sets the player's pad mode (`+0x10 = 1`).
- Each paused frame (`RacePause::vf4`, 0x3C3820): the first time, the movie restarts from frame 0
  (0x4751D0); then it advances by 1/60 s (0x475488: an accumulator of dt x 30; **a movie frame every
  second call**); then the pad is fed (0x3EBF40).
- Pad to movie (0x3EBF40; pad bits as 0x426A08 returns the newly pressed ones): bit 0x01 up -> key 0x26,
  0x02 down -> 0x28, 0x04 left -> 0x25, 0x08 right -> 0x27, 0x10 accept -> key 0x20 and a pointer press
  (0x476500; its release 0x476558), 0x20 cancel -> key 0x1B.
- Focus (0x475BB0, 0x475AF0, 0x4759B0): the buttons on screen are a list; the focused one is where a
  virtual pointer sits (its center), which is what puts it in the *over* state. Up/down move to the
  nearest button in that direction (wrapping round) when vertical moves are allowed, left/right when
  horizontal ones are (`NavigateAll` allows both, `NavigateVertical` only up/down, so left/right reach
  the sliders' key handler). When buttons appear and none is focused, the one in the sprite named
  `DEFAULT` is (0x4757D0).
- Functions the movie calls that the program answers (0x3C3260; names compared without case):

| Call | Program |
|---|---|
| `PLAY_SOUND(name)` | plays the named sound (0x4857C8): `cursor`, `ok`, `cancel`, `disable` (the menus' sound names) |
| `EXIT_MENU("continue" / "exit" / "retry")` | result 3 / 4 / 5 (`RacePause+0x1C`); the menu is marked closed unless the result is 4 |
| `RETRYENABLE()`, `SCREENSETTINGENABLE()`, `CONFIRMEXIT()` | 1 or 0 from `RacePause+0x28`, `+0x30`, `+0x2C` |
| `DEFAULTVAL(name)` | the stored value: `BRIGHTNESS` the first number, any other name the second |
| `SETVAL(name, value)` | stores it at once |
| `NAVIGATEVERTICAL()`, `NAVIGATEALL()` | which directions move the focus |

- Screen settings are kept in the game object (the pointer at 0x622F4C) at +0x39E34: four s32
  `{brightness, contrast, ❓, ❓}`; a second record at +0x39E44 is used when `RacePause+0x34` is set
  (`RaceArcade` sets it in the B-spec mode). Both -5..+5. The race's final picture pass builds a color
  correction from the record (0x3EFDF0 -> 0x3EFC10, the record of the photo mode's corrections): a **gamma**
  2^(brightness / 10) on every channel (out = in^(1 / gamma); 1 at 0), the red and blue ones moved by
  -/+ (T - 5500) x 0.2 / 2000 with T = 5500 + 200 x balance (0.02 a step), the black level 0, the **white level**
  1 - 0.06 x contrast, a saturation (saturation + 10) / 10; used by 0x33F2E8, the race's last picture pass. The records
  are the options' `MOption` `race_color_correction` and `replay_color_correction` (the Picture Quality page's Racing
  Views and TV Live Relay Views: `[brightness, contrast, saturation, balance]`). **A new game's racing views
  have brightness +3** (the option's reset 0x4363A0 stores 3 at Option +0x1184 and zeros in the rest of both records; the
  original's options page and pause after a new game), the replays' 0. The race's mode picks the record (0x33F738): mode 0
  (the player driving) the racing views', any other (the B-spec race, the replays) the replays'.
  The numbers (0x3EFDF0): b = brightness / 10, k = contrast x 3 / 5, saturation (saturation + 10) / 10, T = balance x 2000 / 10
  + 5500; 0x3EFC10: white 1 - k x 0.1 (the constant 0x3DCCCCCC, a step under the nearest 0.1), the gain 1 when b is 0, else
  the program's pow(2, b) (0x57D6C0: exp(b log 2) with its own logf 0x57D5A8 and expf 0x57D488, below; 2^0.5 comes out
  0x3FB504EF, four steps under the nearest float), red x (1 - d) and blue x (d + 1) with d = (T - 5500) x 0x3E4CCCCC / 2000.
  ✔ `gt4r_diff <disc> grade`: the program's 0x3EFDF0 in the interpreter against ours on 3,993 records (every brightness,
  contrast and balance, saturation -5 / 0 / +5): every number bit for bit.
  **The pass** (0x4A7D90): per channel a table of 256 levels (0x4A8CB8: 0 at or under the black level, else trunc(255
  t^(1 / gamma)) held to a most of 255 for these settings and the photos, 235 for a course's own grade, 220 for the Dive
  camera's colors; t = min((x - black) / (white - black), 1), x = i x 0x3B808080 (a step under the nearest 1 / 255);
  1 / gamma is 1 / max(gamma, 0), the inverse 0 when black equals white; the entries are stored with bits 3 and 4 of the
  level swapped, the CLUT's storage order, so the GS reads level i's entry), put
  through the frame's channels as color tables, then the saturation mix over 0.30 / 0.59 / 0.11 in 128ths with the
  saturation held to -1 .. 1 (more than 1 is 1: the settings' +1 .. +5 change nothing), the shared engine's mix. Which record
  (0x33F680): the camera manager's own colors, else `Env0`'s (bit 7), else these (when not plain, 0x3EFD08).
  The levels' log (0x4A8AD0) and exp (0x4A8BB0) are short series on the FPU's accumulator: log x = e ln 2 + N(m) / D(m)
  for x = m 2^e (m the mantissa 1 .. 2), D = 30 + 750 m + 3000 m^2 + 3000 m^3 + 750 m^4 + 30 m^5, N = -137 - 1625 m -
  2000 m^2 + 2000 m^3 + 1625 m^4 + 137 m^5 (N times the reciprocal of D); exp x = 2^k (r + r^2 / 2 + r^3 / 6 + ... + r^8 /
  40320 + 1) with k = trunc(x / ln 2), r = x - k ln 2, the constants 1/6 0x3E2AAAAA, 1/24 0x3D2AAAAA, 1/120 0x3C088888,
  1/720 0x3AB60B60, 1/5040 0x39500D00, 1/40320 0x37D00D00, 0 under 2^-127. The pow's logf and expf are the same functions
  with their terms added one by one instead of on the accumulator. So a gamma of 1 gives 28 levels one under (35, 36, 37,
  44, ..., 250), brightness +3's levels every 16th are 0 26 47 65 82 99 115 130 145 160 174 188 202 216 229 242 255.
  Here (`race/picture_settings.*` `correction`, `screen_correction`, `correction_levels`, `correction_grade`) they are the
  3D view's grade, its tables our own (the engine's `PostGrade::own_table`), in the EE's arithmetic (`base/ee_float.h`) in
  the program's order. ✔ `gt4r_diff <disc> grade`: 0x4A8CB8 in the interpreter against ours on 1,353 tables of the
  screen settings and 300 made-up corrections (any gammas, black and white levels, most 220 / 235 / 255): every level the
  program's. A new table costs ~110 µs here (Apple M4 Pro); the last four are kept.
  ✔ **Against the original** (PCSX2, Clubman Stage Route 5's tunnel at night, the race paused on its Screen Settings page
  and the brightness moved from +3 to 0 on the same frozen frame): the original's levels at 0 map to its levels at +3 by
  exactly this table (the median at every level), so the screen setting is this one stage. Ours from the original's own
  eye (`eye=`, `picture=` of `GT4R_RACE`) with the picture's scale on (the engine's #497/#498), per channel mean R/G/B
  outside the display and the car: at +3 55.1/36.5/22.8 against the original's 55.5/35.7/21.8, at 0 41.3/24.8/14.1
  against 41.8/24.3/13.4 (without the picture's scale 57.6/38.9/25.1 and 43.4/26.6/15.6; with the engine's earlier GT3
  curve in place of the table, at the same place in the reference's state: 53.6/34.6/21.2 against 59.9/39.8/25.0, now
  57.3/39.2/25.4). By day ours was a little lighter before the correction (Tsukuba's `03-race` state before the first corner, Grand
  Canyon): the scene, not this pass. Most of it was the frame's second multiply by `Env0` +0x3C (FIX 127, two levels;
  course.md "The picture's scale"), which ours now does where the shared engine has `DrawItem::pre_fix`: per channel
  mean R/G/B at +3 outside the display and the car, Tsukuba 120.3/129.5/137.7 against the original's 119.6/128.2/135.5
  (122.3/131.5/139.6 without it), Grand Canyon 124.7/120.2/115.5 against 123.8/119.0/113.8 (126.6/122.1/117.6). 🔎 What is
  left is mostly the road's reflection (a level or two lighter on the road, course.md "Road reflection"). (It was taken for a gain and a stretch
  about the middle before, then computed in host floats, a level under the program's at places: wrong.)
- Drawing (`RacePause::vf5` 0x3C3988 -> 0x3EC0B0): the movie on the 640x480 canvas over the whole
  frame, global color 0x80FFFFFF, in the race's 2D pass (`RaceBasic::vf107`, only while paused).

## The race around the pause

- **Which key, when** (`RaceBasic::vf149`, 0x38B0E0, every frame; `+0xCC8` is the race's mode: 0 race,
  1 B-spec race, 2 and 3 replays, 4 the scene behind a quick menu): a new press of the pad's bit 0x40
  (Start):
  - mode 4: ends the scene with code 1;
  - the race is over (`+0xCDC`) or the mode is 2 or more: ends the run with code 2 after a 0.5 s fade
    (so Start ends a replay; **replays have no pause object**: `RaceArcade::vf38` 0x3870E8 installs
    none in modes 2 and 3);
  - else (modes 0 and 1), unless the end fade is running (`organization+0xD4 >= 0`) or the lock
    `+0xCD0` is set (❓ set by the mode setter): opens the pause (`vf150`, 0x38B428).
  - ❓ Nothing was found that refuses the pause during the start's count.
- **Opening** (`RaceBasic::vf150`): the idle time-out = `organization+0xD0` seconds x 60 frames (the
  race information's `PauseTimeOut`; 0 = none); the paused flag `+0xCD8 = 1`; the race's time step
  (global 0x6214DC, normally 1/60) becomes 0; the race's sounds and its music are paused
  (`RacePS2Base::vf90`: 0x399300 on the sound object, 0x3D33C0 on the music); event 0x18 is posted.
  The display keeps being drawn (the pause is one more 2D layer).
- **While paused** (`RaceBasic::vf77`, 0x38B2B0) the pause's result decides:

| Result | From | The race |
|---|---|---|
| 1 | still open | nothing |
| 3 | `EXIT_MENU("continue")`; **or a press of cancel at any time** (0x3C3820 returns 3 at once, whatever page is shown); or the race's events 0x16 | resumes (`vf151` 0x38B4B8: flag off, sounds on, time step back to 1/60) |
| 4 | `EXIT_MENU("exit")`; or the race's event 0x17 | ends the run with **end code 2** (`vf87(2)`: `+0xCE0 = 2`, no fade) |
| 5 | `EXIT_MENU("retry")` | ends the run with **end code 4** |
| 2 | the idle time-out ran out | ends the run with end code 3 |

  (`RaceFreeRun::vf77` 0x3BA260 differs: exit calls 0x3BA3E8 and resumes.) What a sequence does with the
  end codes is the mode's own routine (the license, mission and machine-test sequences read `+0xCE0`;
  `RacePS2Base::vf101` runs the race again at once on code 5). Start does nothing while paused.
- **Entries per mode** (flags at construction; the movie picks the page):

| Race class | retry | confirm | screen | Page |
|---|---|---|---|---|
| `RaceArcade` (single race), `RaceFreeRun` (the time trial's sequence 0x112620 and the free run's 0x116E20 make one), `RaceFreePractice` (0x1181C8) | 0 | 0 | 1 | `MENU_NORMAL`: CONTINUE, EXIT, Screen Setting |
| `RaceLicense` (0x3BC05C), `RaceMachineTest` (0x3BDE20), `RaceTrainingBase` (0x3ECD98: missions) | 1 | 0 | 1 | `MENU_RETRY`: CONTINUE, RETRY, EXIT, Screen Setting |
| `RaceGTmode` (0x3EDF68: an event's race 0x113B48, the photo drive 0x11ABE0), the championship's race (0x3EF5C0) | 0 | 1 | 1 | `MENU_NORMAL`, EXIT asks "Are you sure?" (`CONFIRM`: CONTINUE, EXIT) |
| `RaceLanBattle` (0x3366D4) | 0 | 0 | 0 | `MENU_NO_SCREEN_NO_RETRY`: CONTINUE, EXIT |
| replays | | | | no pause menu: Start ends the replay |

- Other pause classes: `SimplePause` (0x681B60; in `RaceSinglePlayer`, `RaceSolitaire`, the split-screen
  race): no menu, the line `SimplePauseMessage` ("Press %Bb to resume") in font `hn_14#1*107,100`;
  closes on the pad's bit 0x80 or 0x20. `PhotoPause` (0x681B98) is the photo mode's camera page
  (`racephoto.strb`). In the B-spec modes the pad's bit 0x80 opens a second object (the race monitor,
  `racemonitor.strb`) the same way.

## Text

The movie's strings are **keys** looked up when the file loads (0x3EBE80 -> 0x474130 -> 0x479BE8 with
the callback 0x3EBE28 -> 0x3AEAE8: the race's text table, the one the race display uses): page
`RaceDisplay` of `rtext/race<LANG>.rt2`; a key without an entry stays as it is. US values:

| Key in the movie | Text |
|---|---|
| `Paused` | Paused |
| `CONTINUE`, `RETRY`, `EXIT`, `OK` | the same |
| `Screen Setting` | Screen Settings |
| `Brightness`, `Contrast` | the same |
| `Exit Sure?` | Are you sure? |
| `-` | (the slider's value, written by its script) |


## Playing (`strobe_player.cpp`)

- A sprite's instance plays its timeline at the movie's 30 frames a second, looping unless a
  script stops it. Entering a frame places the tracks that span it (a sprite, a button or a text
  field becomes an instance with the track's name; leaving the span removes it) and runs the
  frame's action blocks; a newly placed instance starts on its first frame and moves on from
  the next. A track's clip actions run on its instance: mask 0x01 when it is placed, 0x02 every
  frame, 0x40 on a key.
- The scripts are AVM1 (Flash 5) bytecode: names are compared without case; the movies use
  ConstantPool, Push (string, float, null, undefined, register, boolean, double, integer,
  constants), Pop, Get/SetVariable (paths with `.`), Get/SetMember, GetProperty (13 `_name`),
  CallFunction, CallMethod, DefineFunction, Return, If, Jump, Not, Equals2, StrictEquals,
  Less2, Greater, Add2, Increment, Decrement, StoreRegister, PushDuplicate, GotoFrame, Play,
  Stop. A clip answers `gotoAndPlay`, `gotoAndStop` (a frame from 1 or a label), `play`, `stop`,
  `_name`, `_parent`, `_root`, `_visible`, `inactivateButton` (the player's own method, 0x47B5E0: every
  button under the clip is switched off, below); `Key.getCode()` gives the key; a text field's `text`
  is its words. A function the movie does not define is the host's (the program's handler).
- Buttons: the focused button shows its *over* state (*down* for a moment after a press). When
  buttons are on the stage and none has the focus, the one inside an instance named `DEFAULT`
  takes it (else the highest), and its focus conditions (mask 0x01) run. Up / down (and left /
  right when the movie asked `NavigateAll`) move to the nearest button that way, round the
  list at the end; accept runs the press conditions (mask 0x04) on the button's parent.
  A switched-off button (`inactivateButton`: a sprite's vf10 0x480D28 passes it to its children, a
  button's 0x485358 sets its +0x98) is left out of the focus list (0x4852F8 lists only active ones, and
  only they can be the DEFAULT) and keeps the look it had (its state update 0x484D48 is skipped). The
  pause's rows switch their menu off as they are pressed (`pitmenu.strb` names the method too), so while the chosen row
  plays its animation no row has the focus: none other lights, and further presses do nothing.
  Ours also takes a mouse and a finger (the program's player has only the pad's virtual pointer): a
  hover, or a tap on a button not focused, gives that button the focus (its focus conditions run); a
  tap on the focused one presses it as accept does. The button under the pointer is the one whose hit
  area (its fourth state's shapes on their first frame, through the instances' matrices; a pause row's
  is 142 x 20) holds it.
- Drawing: each shape group is its polygon filled (solid, a picture through its fill matrix, or a
  gradient along the matrix's u: here a ramp of 256 texels for 0 .. 1 held at its ends, each texel from the first pair of stops
  that holds its place, ❓ the program's ramp not read; the pace-up mark's gradient has stops red 0, yellow 0.314, red 1 and
  blue and magenta also at 1, drawn red to yellow in the original's); colours are 0xAABBGGRR with 0x80 a full channel, through the
  instances' colour changes (multiply 0x80 = x1, add / 255) from the root down; texts in the
  menus' fonts (`font/menu.fnt`) by the font string `name#palette*x%,y%` (palette 1, the plain
  glyphs, when none is given), the glyphs at their own pixel size (scale 1) times the font string's percentages and the
  instance's scale, laid out by Gran Turismo 4's own text layout (`menu/text_layout.h`: its pair
  spacing and space) in the field's box, aligned as the field says, the first line's baseline the font's ascent
  below the box's top (the program's 0x479CA0 gives its text renderer the field's whole box, no margin inside it,
  its corner, width and height each cut to a whole unit; the renderer's box mode 0x491418 places the line so; ✔ the pause rows'
  words against their plates on the reference pictures, within a unit); a line's width, by which it is centered or ends at the
  box's right, is its whole pen (the renderer's +0x68 is 0 in a race: 0x491418 takes 0x491220, not the menus' 0x491028, which
  takes half a space off; ✔ the results' title and times on the online public test and the US disc's pictures); the words looked up in the race's text table. A picture is placed at the size the
  movie's texture list gives (a power of two, 128 x 64), the set's texture (its own size, 99 x 34)
  at its top left: the fill matrices map the list's size.

## The results movie (`menu/common/result.strb`)

142 root frames. Frame 0 asks `isChampionship()` and stops (a championship goes on at frame 31,
the points pages). The program puts it at frame 0 when the page goes up (0x4751D0); the root waits there until its sprite 1 (40 frames, 3.3 s at the movie's 12 frames a second) plays it on; rows
`R1`..`R6` slide in from frame 1, each with a `BAR` instance whose per-frame script asks
`cb_stable(row)` and, once the row's result is fixed, fills `RANK` (`gotoAndStop(1)` for the
player's row `cb_playerrank()`, else 2), the name (`cb_getname(row)`) and the time
(`cb_gettime(row)`); `cb_isvisible(row)` hides the rows past the field. Frame 20 stops with an
invisible full-screen button whose press asks `cb_EnableExit()`, plays `ok` and plays on; frame
30 calls `cb_raceexit()` (the run ends). Here the callbacks answer from the race's results
(`RaceFlow::results`): rows in finishing order, times written `M'SS.mmm`. Every row starts as a
running car's (0x3E0530, from ResultArcade::vf2): no car, its time the race text's `Running`
("Running..." on the US disc), its changed mark set; a car's finish writes its time over it, so the
cars still racing show their names and "Running..." (✔ the original's results over a race not yet
over). The program steps the movie by 1/60 s a tick (ResultArcade::vf4 → 0x475488: its clock += the
step x the header's 12 frames a second, a movie frame each time it reaches 1), no frame between. GT4 Revisited steps it the same way and draws the page between frames
(`StrobePlayer::smooth`): each track of a playing clip is drawn part way to its next frame's key
(place, scale, turn and colour) by the time since the last frame, so on a 60 Hz display the rows
slide and fade in about 60 pictures a second instead of 12. The frames, their scripts and their
timing stay the program's.

A race of more than six cars (ours) shows its places six at a time in turn: the movie goes back to frame 1, its rows asked for
the next six, and the places past the sixth are written as numbers over `RANK`, whose pictures are 1 to 6 (`MovieNumber`). The
first turn stays 5.6 s from the rows' coming in, the others 3.5 s (5.5 s with two turns); left and right turn at once, and the
button leaves as before (the page does not go on by itself, as the movie does some 10 s after its rows). A championship's times and its
Point Ranking turn the same way (`race::kResultPages`): the race's rows come in from frame 1 and stop at frame 20, a championship's
times from frame 32 to 51 and its Point Ranking from frame 112 to 131 (✔ the US and Japanese discs); Drivers Point keeps the six
places the times were left on.


## The license test's results (`menu/<language>/result_license.strb`)

`ResultLicense::vf12` (0x3E1BF8) names `result_license.strb`, in the menus' language's folder: the US
disc's in `menu/US/`, the Japanese disc's in `menu/JP/` (its only language folder there; its words in
Japanese, "失格です" for FAIL, "リトライ" for RETRY), Europe's in `menu/GB/`, `menu/FR/` and the rest.
Every Gran Turismo 4 disc also has a larger one in `menu/`, byte for byte Prologue's own page
(Prologue's disc has only that one); the app reads it on Prologue's disc only
(`race::license_results_paths`). 232 root frames: frame 0 asks `PrizeLevel()` (0 gold, 1 silver, 2 bronze, 3
failed) and, unless it is 3, plays on at the label `PASSED` (frame 72); frames 1-71 are the FAIL
page. Its first track is a picture the program supplies (kind 7, no name): **the race's live
picture**, 300 x 225 at its scale, which starts at 2.13 (the whole frame) and shrinks to (214, 239)
over the page's first frames; over it the run's time and its gap in red (`GetTime()`,
`GetTimeDif()`, both written by the program's time writer 0x42E478: M'SS.mmm, H:MM'SS.mmm past an hour, the dashes
for none). A graded run (0x3E1C80, from ResultLicense::vf4) shows its time alone ("0'10.832", 11-license-tt
`b1_pass_result_live_scene.png`); a timed run without a grade (0x3E1EA0, at the run's end) its time and "+" its gap to the
bronze time ("1'33.366" and "+1'22.066" in the original's B-1 run, 05-gtmode `37_license_test_fail_page.png`); a run failed by the test's rules has no time: "-'--.---" and no gap (its end 0x3F8980 sets the
conductor's result word +0x88 to -1 and its time +0x8C to none, 0x157529FF, and pushes event 10; on that event 0x3E1EA0
writes the page's time from +0x8C and a gap only beside a time). The test page's Best is the visit's best graded time
whatever came after it (race_flow.md "BestTime"; ✔ ours by picture, a pass then a rule fail: the FAIL page's dashes, then
"Best: 0'10.664"); ✔ 27-license-fails `b1_fail_page_after_wall.png`), the test's title (`GetTitle()`: the race words' word for its class and its number, "%s%d", "License B-1", "Permis B-1" in
French: ✔ Spec II's B-1 in both), the FAIL picture,
then RETRY and EXIT (`EXIT_MENU("retry")` / `EXIT_MENU("exit")`, the RETRY row named `DEFAULT`).
The movie's pictures the program draws are listed in the header (+0xB8: 0x18 bytes each, f32 x0, y0,
x1, y1 the box about the track's origin, u32 name, u32 length), an external track's index naming one:
here `screen` (300 x 225: the live picture) and `TropyPanel` (282.3 x 270.5). ResultLicense's picture
callback (0x3E0E38): `screen` sets the race view's box (the FAIL page's inset; the PASSED part has
none, so a passed test's page shows the race over the whole picture), any other name draws the
trophy (0x3E0FF8): `race/trophy.mdl` in its colour by the result's kind (table 0x6A38F0: kinds
1, 2 set 0, 3 set 1, 4, 5 set 2; gold, silver, bronze; 0x3E18D0 writes it, at most the set's +0x1A, into the model's +0x18).
The colour is the paint (Tex1 +0x20, three variants): the model's one picture, a 64 x 64 sphere map, read through the gold, the
grey or the copper palette; its material variations are all white. The reflection is that picture of its own, sphere
mapped by the view's normals (light faces and dark sides as it turns), not the course's. Its lights are its own too (0x3E1780,
light set 0x66 alone, 0x65, 0x67 and 0x68 off: ambient 0.3, diffuse 0.5, specular 0.5 (parameters 0, 1, 4: the light record's
+0x10, +0x20, +0x40, 0x4ABEC0) and its parameter 13 (0, 1, 0): the direction towards the light, normalized and turned by the
view matrix of the moment into the record's +0x60, the parameter the course's scene lights take from Env0 +0xAD0 (0x397F18):
a light from above the trophy, whose camera sits at the origin); ✔ by picture against the original's bronze, 18-round4-gt `license_b1_whole_test_page_to_bronze_result.mp4`:
copper, light and dark faces), through a lens 50 degrees high (0x49AC00:
0.1 .. 100 m, the 640 x 448 frame's aspect 1.4286, or 640 x 336's 1.9048 with the wide flag 0x6184F0), drawn into a
640 x 224 picture of its own that is then laid over the whole frame (0x3E1FF0 sizes the target from the display's own width and
height; 0x3E0FF8 draws the picture from (0, 0) to that size). The TropyPanel record's box is not used: the movie's callback
only says when the trophy is drawn. At rest the trophy stands about a third of the frame high (✔ the original's bronze,
11-license-tt `b1_pass_result_live_scene.png`: 150 of 480 lines; ✔ ours by picture, the same); three
passes a frame averaged, the motion stepped half a frame between them. The motion (0x3E18D0, stepped
by 0x3E1A80, each value v += ((target - v) x gain + rate) x dt): the place's z from -0.5 to -2.5 at
gain 0.5 (0.35 for kinds 1, 2), the turn about y at the rate of a spin easing to 60 degrees a second
(gain 0.5), the picture's opacity 0 to 1 (gain 1); kinds 1, 2 start turned -22.5 degrees, kind 3 at 180
with its spin from 1000 (gain 1.2), kinds 4, 5 at 270 and turned over (about x from -180 to 0, gain
1.5; the spin's gain 3). The race display's three target times with their trophies stay over the
page (the original's pass pictures). Here: the trophy drawn once a frame (no averaged passes), the
grade's kind gold 1, silver 3, bronze 4 (❓ the result's kind +0x88 is not read), the live picture
the race's own view after a run with a time, until the license staff's cameras take it over (pit_scene.md "The license
scene"), and after a run failed by the rules the camera circling the car (CameraSys::CameraFinishType1: 0x37CC58 starts it at 0
degrees, 0x37CCA8 steps it half a degree a step; the view translate(0, 0, -4) x rotate X 30 degrees x rotate Y by its angle x
translate(-the car's drawn point, 0x344798 ..), so 4 m off, 30 degrees above, from the course's +z at first; a lens of 65
degrees; ✔ by picture against the original's B-1 overshoot, 18-round4-gt `license_b1_whole_test_overshoot_fail.mp4`: the car's
front with the cone first, its left side about 2 s on, a turn in 12 s). It is put on by the results page: ResultLicense's
event step (0x3E1E10) finds event 10, and with the conductor's result word not 0 (-1: the rule failure's end 0x3F8980; a slow
finish leaves it 0) 0x3E1FB0 sets the camera manager's mode for screen 0 to 6 (0x3720A0: screen +0x144 = 6; mode 6 in the
manager's switch, 0x3747B8, takes the camera at screen +0x160, CameraFinishType1, and starts it). What the original shows as
the run fails is this camera at once, the race display going out and the picture shrinking from the whole frame into the
page's inset (the movie's `screen` picture from 2.13; ✔ 18-round4-gt overshoot and 27-license-fails wall videos in 0.1 s
frames, ours the same: there is no separate still). ✔ The
page's timing against the original's pass (18-round4-gt `license_b1_whole_test_page_to_bronze_result.mp4`, 0.1 s frames
from the stop): the title 0.1 s after, the time 0.6 s, the trophy fading in from 1.2 s (the original's 0.1 .. 0.3, 0.5 .. 0.7,
1.3 s). ❓ The original fades the race display out over about 0.3 s as the title comes; ours takes it away at once.
Here: the grade from the run's time against the page's gold, silver and bronze times (❓ the
tests' own failing rules are not read), the time and the gap as the program writes them, the title from the race code
(❓ the program's title routine is not read); RETRY runs the test again at once.
A mouse or a finger takes RETRY and EXIT too (ours, as the pause's entries).

## The race monitor (`racemonitor.strb`)

B-spec's R1 opens it over the race (the pad's bit 0x80 in the B-spec modes). The program fills the movie's
named instances each frame (0x3D8DB8 → 0x3DAF60 the current car, `BAR%d` rows, `LAP` with the race words
`RaceMonitorLapFormat1` / `2`, `TOTAL`; 0x3DBF90 / 0x3DC5D8 the rows and `CARPOS_%c`). The instances
(`gt4tool race <disc> strobe-tree menu/common/racemonitor.strb`): `CURRENTCAR` (text), `CURRENTCAR_ICON`
(the car's picture, an external), `CURRENTCARGRID` (a letter, sprite of 6 frames A .. F), `TOTAL`, `LAP`,
`SPEED` (the view's speed "x 1" .. "x 3"), `PACEPANEL` with `PACETEXT` and `PACE1` .. `PACE7` (3 frames each),
`BAR1` .. `BAR6` (2 frames: the second lit, the followed car's row) each with `NAME`, `GRID` (6 frames), `TIME`,
`DIFF`, `LAP`, `PIT`, `BEST`, `ICON` (6 frames), `BESTMARK` and two externals; `CARPOS_A` .. `F` (the map's
letters: `GRID` of 12 frames, `PACEUP_MARK`), `GAP1` .. `GAP5` (`TEXT`: the gap strip), `PITPANEL` (three
stops' lap and front / rear tires, `TIRE_PANEL` of 80 frames), `DISTUNIT`, `MAP_PANEL` (an external: the
course map). Here (`screen_race.cpp` `fill_monitor`): the followed car's name, letter and picture, the
pace's word and lit key, the total time `h:mm'ss`, the lap, a row per car in race order (its short name, its
grid letter, its last lap, its gap to the leader: the time since the leader was where it is ❓), the
followed car's row lit; the course map drawn in `MAP_PANEL`'s place with each car's grid letter at its place
(the followed car's orange: race_display.md "The course map", "In the Race Monitor"); the gap strip (two neighbors d meters
apart stand 62 + 38 x clamp((d - 20) / 80, 0, 1) units apart, 0x3DBE98, the whole row centered) with its
pace-up marks, the pit panel, and the rows' `LAP`, `PIT`, `BEST`, `BESTMARK`, always filled and shown (0x3DA7C8 has no test of
Show Map: `MAP_PANEL`'s black covers that column while the map is up, ✔ 21-gtmode-deep `bspec_race_monitor.png`)
(race_flow.md "What runs where"). The
reference's B-spec race (`03-race/bspec_race_monitor.png`) has the same rows, letters and lit row.

**Larger fields in Revisited.** The movie has six rows, one picture for places 1 through 6 and six
letter sprites. For more than six cars, `race::monitor_rows` keeps two cars ahead of the followed car
where possible, filling all six rows at either end. The table, sector bars, paint chips and gap strip
use the same six cars after the race steps. The time differences still refer to the overall leader.
`RaceHud::draw_monitor_places` draws the actual places and the range above the names. Grid letters run
from A through Z and then AA through AF. The map reserves space for the followed car's letter first
and uses dots for cars outside the table or where letters would overlap.

**The view's speed** (`SPEED`, `"x %d"` 0x3DBBD0 of the monitor's +0x74): the monitor's keys (0x3D95F0) with the race pad's bit
0x80 held (L1, the help line's "L1 + ◁▷ Change View Speed") take Left (0x100) one slower down to 1 (0x3DA008) and Right (0x200) one
faster up to 3 (0x3D9FB8); each opening of the monitor sets it to 1 (0x3D91C0). While the monitor is up (its +0x28 and +0x2C 1),
0x3D8B00 gives the race the scale +0x74 x +0x78 (vf30 0x38A288: race +0xD3C, +0xD38 set when it is not 1), and the race's frame
(RaceBase::vf74 0x389990) then runs as many steps as the scale's whole part accumulated (+0xD40). +0x78 is 4 once the monitor has
faded fully in (0x3DA3EC) and 1 otherwise, and the same value goes to the frame's vsync count (0x6186E4 by vf142 → 0x107AB8):
the monitor is drawn at 15 frames a second with four times the steps each, so x1 .. x3 run the race one to three times as fast
as real time (✔ 21-gtmode-deep `bspec_race_monitor_speed_up.png` "x 3"; the race's clock in ours: 15 s in 5 s at x 3). Here
(`screen_race.cpp`): L1 held with Left / Right while the monitor is up, its speed's steps for each 60th of a second (the pace is
not changed then); drawn every frame.

**The pit panel** (`PITPANEL`, 0x3DB7B8): shown while the followed car is the player's (0x3D8BD0: the monitor's +0x64 = +0x60);
the three stops' rows; over them `TIRE_PANEL`, a sprite of 80 frames that plays on its own (12 a second, so every 6.7 s) and
fades a black cover with the external `tire` in and out. The program draws on that external (0x3D7EAC, in the external's colour's
alpha x 1/128): the tire diagram (its RaceTireWearDisplay, colours by 0x3D80A8) from (x0 + 12, y0 + 10) of the external's box and
the fuel gauge (its RaceFuelMeter) from (x0 + 60, y0 + 44), the gauge at a quarter of the alpha when the car's tank is empty
(0x354E38: a race that counts no fuel). ✔ 21-gtmode-deep `bspec_race_monitor_speed_up.png` (blue tires, the bar),
26-endurance `practice_monitor_lap6_b_blank_tire_diagram.png` (black tires, a dim bar in a Practice without wear or fuel),
`fc_race_monitor_lap2.png` (the stops' table between). Here `RaceHud::draw_monitor_tires` at the movie's `TIRE_PANEL` external.
`MAP_PANEL` is shown while the monitor's +0x70 is set (Show Map, toggled by the monitor's keys 0xC00; 1 at the start).

**The sector bars** (each row's external `sector`, the "Best / Sector" column; drawn by the externals' callback 0x3D7930 for the
row of the `BAR` whose last digit names it, through the monitor's row → car list +0xC4): the external's box (x0, y0 .. x1, y1)
cut across into the lap's sections (the conductor's vf42: the split points and the line), section k from x0 + (x1 - x0) k / n
filled in the car's colour for k (the monitor's +0x118 + car x 0x40 + k x 4), and under the car's section now (+0xDC + car, F
+0x4AE) a strip of 0x80C8C8C8 over the box's lowest fifth (from y0 + (y1 - y0) x 0.8). The colours (0x3DC7B0, each frame): each
car's best time through each section (0x3FA3D0: vf18 0x3578B0 keeps, per car and section, the time from the car's last section end
passed, its clock's 0 before the first, and the least of them with its lap) ranked among the field's: no time, 0x80282828 for an
even section and 0x80181818 for an odd one; else r = (the cars whose best there is under it) / (cars - 1), red (1 - r) x 255,
green (1 - r) x 0.2 x 255, blue (0.4 r + 0.2 (1 - r)) x 255 in EE floats, truncated, OR-ed with 0x80000000 (the fastest
0x803232FF, the slowest 0x80650000). The bars are drawn whatever Show Map says; the map's panel covers that column while it is
up (✔ 21-gtmode-deep `bspec_race_monitor_show_map.png`: red to dark blue bars, the grey strip under the section now). Here
`race::SplitLists::best`, `race::sector_color`, `screen_race.cpp` (the `sector` external; not drawn while the map is up).

## The PIT STOP menu (`menu/common/pitmenu.strb`)

Opened (RaceBasic::vf74) in the step 0x35BC70 finds the player's car asked for its choice (F +0x4B8 bit 0, set by 0x35AF18 as the car
comes onto the pit lane; made 0x10 there): tires when its bit 2, fuel when its bit 3, the driving mode by the race's
+0x970 (1 from its making; an event's, 0x110498: its row's +0x45 is 0 or the license of that number, `l0b` .. `l0s`, is passed). In arcade, free run, Gran Turismo mode and championship races. The
race goes on under it, its movie moved through with up and down only. The US and Online movies have `FTIRE`, `RTIRE`,
`FEED` and `DMODE`. The Japanese SCPS-17001 v1.05 movie returns to OK after `FEED` and reports only rows 0 to 2.
The movie asks, by the instance's name, `nItem` (tires: the kinds + 1,
fuel and mode 2; 1 where not allowed), `defaultVal`, `item(name, i)` (a tire's word `Tire_%02d`, past them `Tire_NoChange`; `DoFeed` /
`DontFeed`; `BSpecMode` / `ASpecMode`; "---" where not allowed) and gives `returnVal(name, i)`; `exit` makes the choice (0x35BF08: the
kinds, 0xFF for no change, the fuel, the mode, 0xFF where it may not be chosen). A mode other than the car's control source F +0x466
(0 the pad, 1 B-spec) goes by command 10 (0x3F1BD8 → 0x3F19E0): F +0x466, the race's mode (0x387D38: the display's), the
suggested gear cleared; the pace level stays, every player's car having the starting one from the race's start (command 2). The kinds (0x4076E0): those of the fitted kind's class (0x441300: 0 .. 5, 6 .. 10, 11, 12), in a
Gran Turismo mode race only those the garage's car owns (0x4078D0: the record's bits 0x40 and 0x4D on) and the fitted. A key while it is up
stops B-spec's 300-step wait (0x35BCC8); it closes with the choice, off the lane, or a step before the wait runs out (0x35BCE8). The help
line is the race words' `TOOLTIP|PitMenu`, while refuelling `TOOLTIP|Refuel` (Cross, the line's button, or Circle stops it: command 2, 0x35BFC0).

