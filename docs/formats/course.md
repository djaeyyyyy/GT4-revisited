# Courses

Code: `src/gt4r/formats/course/` (the file, the road and the file as a .glb), `src/gt4r/race/course_scene.*` (the
course as the race view draws it), `gt4tool race <disc> sections | models <course> [slot]`, `gt4tool course-glb`, `gt4tool course-recipe`. `crs/<name>` (packed, 4-12 MB) is one course layout; the US
disc has 110 (Spec II's 111: its own `tt_valencia`, [spec_ii.md](spec_ii.md)), with a `crs/<name>.ad` file each for the computer drivers (below) and the license tests'
driving-line models in `crs/bestline/`.
All 1,145 model sets of the 238 files under `crs/` decode.

## Container

Gran Turismo 3's table of section offsets
([engine/gt3r/docs/formats/course.md](../../engine/gt3r/docs/formats/course.md)) grown from 48 to
64 u32 slots, with the same roles in the slots both have. Slot 0 is 0 and slot 1 starts at
0x100. A section runs to the next section's offset.

| Slot | Tag | Contents |
|---|---|---|
| 1 | `MDLS` | The scenery of the race view |
| 2, 3, 4 | `Vls0` | Its visibility lists: the race view, the mirror, a two-player half |
| 5 | `MDLS` | The scenery drawn into the cars' reflection picture (6: its lists) |
| 7 | `Vls0` | Slot 1's lists for the mirror of a two-player half |
| 8 | `Vls0` | Slot 1's lists for a photo's pictures (63 courses, none of the photo locations; "Visibility lists" below) |
| 9 / 13 | `MDLS` | The scenery mirrored below the road, and the road mask of that reflection (10 / 14: lists; "Road reflection" below) |
| 17 | `MDLS` | Drawn after the cars (`ss_shibuya`, `ss_snow`, `ss_tsumago` only; slots 18-20 would hold its lists, no course has them) |
| 21 / 22 | `MDLS` | Sky dome / distant backdrop |
| 23 / 24 | `MDLS` | The reflection picture's sky / the mirror's sky |
| 26 | `Tex1` | Tire smoke and dust: one 128x64 T8 picture (0x2480 bytes on every course) |
| 27 | `MDLS` | A driving line, not drawn (9 courses): Prologue's lessons draw theirs from it ([prologue.md](prologue.md)), Gran Turismo 4's tests have `crs/bestline/` |
| 29 | `GTFX` | Lamp glows |
| 30 | `BLBd` | Billboards |
| 32 | `Env0` | Environment: far clip, fog, lights, sun |
| 33 | `GTCM` | The course map of the race display |
| 35 | `CRSS` | Ambience emitters |
| 37 | | The glow meshes of the lamps (the layout of Gran Turismo 3's `race/flare.bin`; "Lamp glows" below) |
| 38 | `Tex1` | The sun glare picture, 512x512 T8 (93 courses; the same bytes as the disc's `race/glare.img`) |
| 39 | `Tex1` | Particle pictures: one 16x16 and eight 32x32 (`race/particle.img`) |
| 40 | `Tex1` | The lamp streak of the road reflection, 32x64 T4 (`race/reflection.img`) |
| 42 | `Tex1` | One 256x128 T8 picture on ten loose-surface courses (assisi, capri, grandcanyon, icerace, nursnow, paris_rally, smtsouth, tahiti_maze, yosemite_dirt and its short layout) ❓ |
| 43 | `MDLS` | `ss_snow` only ❓ |
| 44-46, 48 | `REP4` | Replay cameras (44); two shots round the car the program does not use (45, 46); the scenic shots behind the race's menus (48) |
| 47 | `GDGT` | Cones and boards |
| 49 | `Tex1` | A picture of the race display (256x64 or 256x128 T8; 102 courses) ❓ |
| 50 | `MDLS` | The sky of the road reflection (35 courses) |
| 51 | `CRPM` | The 15 `ss_` photo locations: where the camera and the car may stand, the map ([photo.md](photo.md)) |
| 52, 53 | `Mot1` | Camera motions: the race's start shots (52), a replay's (53) |
| 55 | `RNW4` | The road: surface, walls, checkpoints, start grid (below) |

Checked on all 110 courses: every one has slots 1-7, 21-24, 26, 29, 30, 32, 33, 35, 37, 39, 40,
44-48, 52, 53 and 55; slot 9 is on 85, 10 on 64, 13 on 99, 14 on 95. The program gets the
effect pictures and meshes from slots 37-40; it never opens `race/flare.bin`, `glare.img`,
`particle.img` or `reflection.img`.

`Vls0`, `CRSS`, `GTFX` and `BLBd` read with the shared engine's parsers as they are.

## The course as a .glb

Code: `course_glb.*`, `gt4tool course-glb <disc> <course> <out.glb> [nomodels] [notextures]` and
`gt4tool course-import <course.glb> <out>`. A course file goes into one .glb and comes back from it byte for byte
(test `disc_course_glb_round_trip`: every course of the US, Japanese and Prologue discs):

- **The sections** as they are, in the extras of the root node "course data" (the shared engine's carried data,
  [engine/gt3r/docs/formats/gltf.md](../../engine/gt3r/docs/formats/gltf.md)): "table", the bytes before the first
  section (the 64 offsets, or a Prologue course's 48), then "slot <n>" for each section in the order the file holds
  them. Each section carries the padding behind it, so the import writes them one after the other behind a new
  table (the slots are not always in the file's order).
- **The model sets as layers to look at** (not with `nomodels`): "scenery" (slot 1), "scenery2" (5), "after_cars" (17),
  "course_line" (27), "backdrop" (22), "sky" (21), "sky_object" (23), "sky_low" (24), "road_reflection" (9),
  "road_reflection_mask" (13), "road_reflection_sky" (50), every level of detail and every pass. Each layer's root
  carries the mark `"native": {"mdls": "slot <n>"}` in its extras "gt3r": the import takes such a layer's model set from
  its section, so edits to it are not read back. A Prologue course's `GTM1` scenery has no layer.
- **A scenery of one's own**: a layer "scenery" without that mark (a model made in a 3D program) becomes the scenery
  (slot 1), below.
- **Through Blender**: opened in Blender and exported with the settings the shared engine lists
  ([engine/gt3r/docs/formats/gltf.md](../../engine/gt3r/docs/formats/gltf.md) "Through Blender": glTF Binary, Include >
  Custom Properties, Data > Mesh > Attributes, Use Vertex Color: Active, Data > Mesh > Loose Edges), an untouched course
  comes back byte for byte (`engine/gt3r/tools/blender_course_round_trip.py`; checked on Tsukuba, Autumn Ring, Grand
  Canyon and Yosemite (dirt): with the road retyped, raised 1 m or a start place moved, only the road section changes,
  the drivers' file staying the disc's). Every custom property the export writes is one Blender keeps (`glb_extras_problems`,
  checked on every course in `disc_course_glb_round_trip`), and a file whose "gt3r" Blender wrote back as text is
  refused, naming the object. A layout layer with none of its lines (exported without Loose Edges) is refused when the
  course has some; deleting some of them is an edit.
- **The road** as the layer "road", in the shared engine's form (gltf.md "Road"): the RNW4 section's triangles (on
  Prologue's courses, the `GTRW` road of slot 28), all in the mesh "segment 0", a flat unlit material per
  (material, flags) pair named "surface <material>[ <flag>...]": the material "tarmac" for 0 and its number for the
  others, the flags "pit" (bit 0), "wet" (bit 1), "leaves" (bit 5) and "0x4", "0x8", "0x10", "0x40", "0x80" for the
  rest ("surface tarmac", "surface 2 pit", "surface 1 wet 0x10"); the extras "gt3r" `{"surface": {"material",
  "flags"}}` hold the numbers. Each vertex has `_GT3R_VERTEX`, its index in the road, and `_GT3R_LIGHT`, the bytes
  +0x0E and +0x0F (0 to 255, the sky's bit 7 included) as they are (Prologue's `GTRW`: its two 16-bit values).
- **The import** writes the road layer back into the road section: each triangle's material (+0x06 bits 0-4; bits
  5-7 kept) and flags (+0x07), each vertex's two light bytes; every other byte of the file stays. A triangle takes the
  surface its material's name gives (a 3D program's copy, "surface 2 wet.001", reads as "surface 2 wet"), else the
  one in its extras. The triangles are matched with the road's own by their corners' `_GT3R_VERTEX` (by position to
  1 mm without them) at their places (5 mm). A material over 31, a flag over 0x80 and a light value over 255 are
  refused.
- **A reshaped road** (a vertex moved, a triangle added or removed; the shared engine reads the layer as gltf.md "Road"
  says: the road's own vertices where the file puts them and new ones after them, the road's own triangles in their
  order and new ones after them, degenerate new ones dropped) makes the road section again (`runway_build.*`,
  `rnw4_build`; a Prologue course's `GTRW`: the shared engine's `gtrw_build`):
  - the vertices in that order; each of the road's own keeps its +0x0C (the lamp list on the night courses), a new one
    takes the nearest original vertex's (copied, never mixed); a new vertex's light bytes are the file's `_GT3R_LIGHT`,
    else the nearest original vertex's;
  - the triangles in that order, their surface the layer's (+0x06 bits 0-4, +0x07); each of the road's own keeps +0x06
    bits 5-7 and +0x08 (its run of the wall lookups), a new one takes +0x08 bits 5-7 from the nearest original triangle (by
    centre) and its walls by the rule of "The wall lookups' rule" below;
  - the bounds (the vertices'), the tree and its clusters by the rules of "How the trees are made" below; a cluster whose
    cell, triangles and their shapes are the original's keeps the original's order and checkpoint list; another's list is
    the lists of the original clusters its cell overlaps, and every stretch one of its triangles overlaps from above with
    the stretches before and after it; the checkpoint lookups are the original table when every list is the original's,
    else the checkpoints in order and the other lists after them (or where the table holds them already);
  - everything else as it was, the tables after the remade ones moved (the header's offsets, the float lists' and the
    sections' offsets with them): the start places, checkpoints, gadgets, lamps, walls, wall lookups, pit stops and
    sections. The drivers' file names no triangle (its points' surface is the race's to write) and stays.

  Made again from its own mesh this way, every road of the US and Japanese discs (110 each) is the same byte for byte
  (86) or answers the road queries the same (the other 24: the height, surface and triangle under every triangle's centre
  and corners, the start places and the drivers' lines' points, by `Runway::height_at` and by the physics' query); with
  every cluster's list made by the rule, the distance along the course is the same at every triangle's centre (1,630,521
  points), and the physics' query meets another triangle at 78 of 6.5 million points, where two triangles are met at once
  and the made order puts the other first. Prologue's 62 `GTRW` roads come back byte for byte (test
  `disc_road_build_own_road`, `disc_road_build_prologue_gtrw`). Autumn Ring with a stretch raised 1 m answers 1 m higher
  there and the same elsewhere; a triangle added past its edge is found by both queries (`disc_road_build_reshape`).

- **The layout layer** "layout" (`runway_layout.*`; a Prologue course's `GTRW`: the shared engine's layout layer) holds
  what is laid out along the road, in the shared engine's object names (layout_glb.h), positions in the course's frame:
  - "wall <n>": each wall chain as a line loop, `_GT3R_WALL_POINT` its vertices' numbers and `_GT3R_WALL_FLAGS` their
    tags' high halves;
  - "grid <n>" and "pit <n>" (from 1): the start places and pit stops as empties, their heading the empty's yaw, the
    record's x, y, z and heading also in the extras; "section <s> grid <n>" and "section <s> staff <n>": a section's own
    places (the count a section holds cannot change);
  - "checkpoints": each checkpoint a line from its left end to its right end (`_GT3R_CHECKPOINT` its number,
    `_GT3R_END` 0 or 1, `_GT3R_DISTANCE` its distance along the course);
  - "ai line <n>" (0 to 7, from the drivers' file, which the .glb carries as the blob "drivers"; `gt4tool course-glb`
    reads `crs/<course>.ad`, `course-import` writes `<out>.ad`): each line's points in order, at the road's height under
    them, `_GT3R_AI_POINT` its point's number and `_GT3R_AI_RADIUS` its radius (0 on a straight). A line closes on itself
    when its last point lies within 250 m of its first. The files of the older layout (above) have no lines here and
    refuse them.

  Untouched, the layer changes nothing: every road (US and Japanese discs, 110 each) and every drivers' file comes back
  byte for byte. An object moved, added or taken away makes its table again by the rules below; a point or place that
  did not move keeps its record's bytes (test `disc_course_layout_round_trip`, `disc_course_layout_edits`).
  With every object made by the rules (the layer read as a plain one, without the numbers), US disc: the walls of 98
  roads, the start places of 34 and the pit stops of 60 are the same bytes; every triangle's walls the same set at 99.29%
  of 1,630,614 (the lookup words the same at 86.33%); the checkpoints' middles the same at 99.94% (the others +0 for
  -0), their distances and the lap within 0.02 m, the distance along the course the same (1 m) at all 208,716 points
  tried; the drivers' lines' points in place at 100%, their headings the same bits at 64.4% (within 0.001 rad at 98.4%),
  their radii within 1 mm at 100%.
- **A road of the file's own** (none of the original's triangles with three corners kept): the original's triangles with
  a corner twice (which a .glb cannot hold) and the vertices no triangle uses are left out.

**A course of one's own** (test `disc_course_layout_new_course`): export a course (`gt4tool course-glb <disc> autumn
autumn.glb`), replace the road layer's meshes with the new road (a mesh "segment 0", material "surface tarmac"), and in
the layout layer draw the walls (closed lines), the start places (empties "grid 1" to "grid 6" behind the line), the
checkpoints (lines across the course numbered from the line, left end first as a driver sees them, wider than the
road) and the drivers' lines ("ai line 6", the main line, and the passing lines 1 and 2, with `_GT3R_AI_RADIUS` on the
arcs; > 0 turns left). Name it as a mod's course: `courses/<label>.ini` with `base = autumn` and `[parts] road =
<file>.glb`. A ring of 80 m on Autumn Ring's ground this way is raced from the start places, the cars on lap 0 at the
line, and lapped (four cars, three laps, 19 to 21 s each). Its scenery is a layer "scenery" of the .glb's own and the
recipe's `[parts] scenery = <file>.glb`: the road's own triangles in grey, grass inside and outside, red and white walls
1 m high (the test's model); the race draws it with the road where the cars drive (at 48 points round the ring the drawn
road's height is the driven road's within 1 mm).

### A scenery made in a 3D program

Code: `course_glb.*` (`plain_scenery`), `mdls.*` (`from_gtm1`), the shared engine's `plain_source`
([engine/gt3r/docs/formats/gltf.md](../../engine/gt3r/docs/formats/gltf.md), "A model of your own"). A course .glb's layer
"scenery" whose root carries no mark of a carried set is made into an `MDLS` scenery, a native section of the course file:

- **A model per mesh**, in the file's order, then one per mesh with blended faces, drawn after everything solid. Each is
  pre-lit: the material's picture times its vertices' colors, or the colors alone (glTF: `COLOR_0` times the base color);
  opaque, cut out or see-through as the material says; a double-sided material without backface culling. Normals and
  lighting are not taken.
- **Its textures** are written as the game's `Tex1` sets, one list: 256 or 16 colors, sides a power of two up to 1024, in
  sets no larger than the base scenery's largest where the pictures allow it.
- **Its draw settings** (each packet's GIF tag, its texture-and-material word, the shape's kind) and its material records
  are those of a pre-lit draw of the scenery the .glb carries (slot 1). A .glb without a scenery section is refused with a
  message, as is a Prologue course.
- **Its colors** are stored at 1 / the picture's scale (`Env0` +0x38, 2.0 on every disc course; "The picture's scale"),
  so the race shows the model's own colors.
- **The set** is written as the disc's sets are laid out (the 0x80-byte header, a model record per model with its
  bounding sphere and program, shapes with float vertex data: scale 0, no packed mark), its texture sets at 64-byte steps behind
  them, no script and no relocation list (+0x04 = the block's size, +0x08 = 0; the disc's lists are an encoding not established ❓).
- **The lists that name the old scenery's models are left out**: the visibility lists (slots 2, 3, 4, 7, 8) and the lamp
  glows (29). Without slot 2 the race view draws every model of slot 1 (as the original draws a course without slot 8 for
  its photos), the mirror and the two-player halves too; without slot 29 the course has no lamp glows. The other parts
  stay the base's: the cars' reflection scenery (5, 6), the road reflection (9-14), the backdrop (22), the skies and the
  billboards (30) are the base course's (Autumn Ring's hills stand behind the ring); a recipe's own parts replace them.

`gt4tool course-import` makes such a layer the same way. A course recipe takes it with `[parts] scenery = <file>.glb`
(the .glb's slots 1, 2, 3, 4, 7, 8, 29, 37 and 43, the lists absent).

## Course recipes

Code: `course_recipe.*`, `gt4tool course-recipe <disc> <mod>/courses/<label>.ini <out>`; the mods' INI keys in
[PLAYING.md](../PLAYING.md) "Mod courses". A recipe makes a course file from a start (a course, or a file of the mod),
parts of other courses or files, and conditions, and the course's drivers' file with it. The sections a recipe does
not name stay the start's, byte for byte and in the start's order (a part that brings a slot the start lacks puts it
after the others), so `base = X` alone gives `crs/X` and `crs/X.ad` unchanged (test `disc_course_recipe_identical`:
every course of the US, Japanese and Prologue discs). A Prologue course (48 slots) can be a base alone.

**The parts** (`[parts]`): each takes its slots from its source, absent where the source has none.

| Part | Slots | Why together |
|---|---|---|
| `scenery` | 1-4, 7, 8, 29, 37, 43 | the race view's models, their visibility lists (2-4, 7, and 8 for a photo), the `GTFX` lamp glows and their meshes, which name its nodes; 43 (`ss_snow` only) ❓ |
| `reflection_scenery` | 5, 6 | the cars' reflection picture's models and lists |
| `road_reflection` | 9, 10, 13, 14, 50 | the scenery mirrored below the road, the road's mask, their lists, and the reflection's sky |
| `after_cars` | 17-20 | the models drawn after the cars and their lists |
| `sky` | 21, 23, 24 | the sky dome, the reflection picture's sky, the mirror's sky |
| `backdrop` | 22 | the distant backdrop |
| `smoke` | 26, 42 | the tire smoke picture; 42, the picture of the ten loose-surface courses ❓ |
| `road` | 27, 33, 44-49, 51-53, 55, and `crs/<label>.ad` | the road (`RNW4`) and what is laid out along it: the driving line, the map and the race display's picture (49 ❓), the replay cameras and scenic shots, the cones and boards (the road's gadget records name them), the photo locations, the camera motions, and the drivers' lines and sets |
| `billboards` | 30 | |
| `environment` | 32 | `Env0`: the light, fog, sun and the wet settings below |
| `ambience` | 35 | the ambience emitters |
| `effects` | 38-40 | the sun glare, particle and lamp streak pictures |

A part from a file of the mod: a course file, or a course .glb (`gt4tool course-glb`; its sections, its road layer's
surfaces written back, or the road made again around the layer when it is reshaped, and its layout layer's objects
made into the road); its drivers' file is the mod's file of the same path with `.ad` added (for a .glb, with the layout
layer's drivers' lines written into it). Without a base the start
is the mod's own `files/crs/<label>` (and `files/crs/<label>.ad`).

**The conditions** (`[conditions]`). `road = wet` sets bit 1 of +0x07 (the wet flag) on every triangle of the road (slot
55), `road = dry` clears it; no other byte of the road changes, and the road query then reports each wet triangle's wet
surface (test `disc_course_recipe_parts_and_wet`: Autumn Ring made wet, every start place on a surface index of 20 or
more). The course's `COURSE` row's +0x10 becomes 1 (wet: [database.md](database.md)): what reads it (the tires the race
fits, the start) follows. `like = <course>` copies that course's wet settings into `Env0`: +0x10 bits 16 and 17 (mirrored
cars and lamp streaks in the road reflection), the tire smoke kind of the wet surfaces (kind 5, +0x624..+0x667: the
smoke table gives the wet surfaces 20 to 22 kind 5), the smoke picture's divisors and blend (+0x914..+0x91F), the road
reflection's color, gain, blend, buffer size, blur passes and fog (+0xC10..+0xC57) and its lamp streaks
(+0xE60..+0xE7F). The road reflection's models (slots 9, 10, 13, 14, 50) are the `road_reflection` part.

**What makes the wet Tsukuba wet** (`tsukuba` against `tsukuba_wet`, US disc). The road: 12,098 triangles against
12,100, laid out apart, every one of `tsukuba_wet`'s with bit 1 of +0x07 set (materials 0, 1 and 2 alike, the pit lane's
too), none of `tsukuba`'s. `Env0` (211
bytes differ): the settings `like` takes (flags 0x30000, kind 5 0 0 0 / opacity 1 against 1.04 1.04 1.04 / 0.07 and a
growth of 3.2, divisors 1 / 2, blend 0x44 / 0x48, reflection color 1 1 1 x 0.5 / 0.9 0.9 0.85 x 1.0 with blend 0x58 /
0x54, buffer 64 x 64 / 256 x 128, blur 0 / 2, the buffer's fog, streak sizes), and the overcast look, which belongs to
the `environment` part: the fog distance (+0x70, 120 / 150), the car lights (+0xE0..+0x108), the tarmac's smoke (kind 0,
+0x4D0..+0x4DC; unused on a road all wet), the sun (+0x9C0..+0x9E8), the shadows (+0xA6C, +0xA78), the shade factors
(+0xAB0, +0xACC) and the scene light (+0xAE0..+0xB08). The scenery, its lists, the reflection models, the skies, the
backdrop, the replay cameras and scenic shots, the cones, the map (2 bytes) and the drivers' file (32 bytes) differ too: a
course of its own, with slot 50 only on the wet one. The driving line, the billboards, the lamp glows and their meshes,
the ambience, the smoke, glare, particle, streak and race display pictures and the camera motions are the same. A dry course made to look like the wet Tsukuba takes
`sky` and `environment` from it as parts, and `like` for the wet settings alone.

**The weather** (`[weather]`; the shared engine's `formats/course/course_weather.*` and `race/weather.*`). Effects the
race draws and plays over a mod course, none of them in the course file: a recipe makes the same `crs/<label>` with or
without `[weather]` (`gt4tool course-recipe` leaves it out; test `course_recipe_small`), and the cars drive as they would
without it (a wet road is `[conditions] road = wet`). The database keeps it beside the course (`db::SpecDb::ModCourse::weather`,
`course_weather(label)`); a disc course has none, and nothing of it is loaded, drawn or played there.

| Key | Values | What the player sees and hears |
|---|---|---|
| `rain` | `off`, `light` (0.35), `heavy` (1), or 0..1 | streaks of rain falling round the camera, slanted by its movement; the rain's hiss |
| `lightning` | `on`, `off` | the picture flashing pale blue now and then, the sky most; a peal of thunder 1 to 6 s after each flash (the weaker the flash, the later) |
| `darkness` | 0..1 (0) | the picture darkened by that share, under the lamps' glows and the sun's glare |

A key the game does not know, or a value out of range, leaves the course out of the lists with its error in the log
(test `disc_course_recipe_mod`). The flashes come at times drawn from the course's label on the race's own clock, so a
run, its replay and its photos show them at the same moments. The overcast look itself is the recipe's: a sky and an
environment from an overcast course. The thunderstorm on Tsukuba:

```ini
[course]
name = Tsukuba Thunderstorm
base = tsukuba
[parts]
sky = tsukuba_wet           ; the overcast sky
environment = tsukuba_wet   ; its light, fog and sun
[conditions]
road = wet
like = tsukuba_wet
[weather]
rain = heavy
lightning = on
darkness = 0.35
```

Settings > Display > Weather effects (`[video] weather_effects`) chooses how much of it is shown: [race_flow.md](race_flow.md)
"What runs where".

## Scenery

The model sets are `MDLS` ([model.md](model.md)); positions are packed at a scale of 0.002 m.
Most shapes are pre-lit (vertex colors). The stored colors are darker than Gran Turismo 3's
(mean about 0.48 of full scale on Tsukuba, 0.38 on Grand Valley, 0.57 on the Nürburgring): the
game draws the whole 3D picture at half scale and multiplies the finished picture by `Env0`
+0x38, which is 2.0 on all 110 courses ("The picture's scale" below). Scaling the stored
colors by +0x38 gives the same picture.

Animated objects (flags, people) are driven by each set's script through registers ("Scripts"
below); a still scene reads every register as 0.

The programs' render state and the shapes' kinds are the shared engine's
([its course.md](../../engine/gt3r/docs/formats/course.md), "Render state", "Lighting"), and
the scenery is decoded with the same options as its own courses: cut-outs by the programs' alpha
test, the blended decals without depth writes, and the second pass of kind 4 over the road, the
curbs and the fences (blend 0x58: added where the frame's alpha, written by the pass under it,
lets it). Left as an ordinary pass that second pass covers what is under it: Tsukuba's noise
barriers come out black. The kind 4 pass is the shared engine's road sheen (the first scene light's
specular term, model.md "Lighting") seen from the camera itself, not from 2 m above it as in Gran
Turismo 3: with the engine's `DrawOptions::sheen_viewer_up` at 0 (as the race draws it), Tsukuba's noise barrier at the GS
dump's eye comes out 128 / 141 / 160 against the original's 140 / 153 / 174 (2 m above: 120 / 133 /
152), its white frames 203 .. 229 against 255. 🔎 The rest not found (the frame alpha the base pass
leaves above 0x80, a weight over 1 the engine keeps at 1, is a candidate).

## Env0 (slot 32)

0x1C00 bytes on every course. It is Gran Turismo 3's environment block
([engine/gt3r/docs/formats/course.md](../../engine/gt3r/docs/formats/course.md), "Env0") with
the same header (+0x04 u32 0x26E2C0, +0x0C u32 0x2D0) and **every field Gran Turismo 3 has at
the same offset**, grown from 0xF40 to 0x17CC bytes of fields. Bytes the game never reads hold
leftovers (pointers, pieces of other blocks), so a field map cannot be guessed from the data
alone: the table says how each row is known. *read*: the program reads the field at this
offset for this purpose (the routine was located through the course file's slot 32 pointer and
through the function map from Gran Turismo 3's program). *data*: no reader located; the values
on the 110 courses fit Gran Turismo 3's field. Values f32 unless noted.

| Off | Meaning | Known from |
|---|---|---|
| +0x10 | u32 flags (below) | read |
| +0x20 | far clip (m): 5000 on 65 courses, 600 to 3330 on the others (Prologue's 62: 200 to 5000, 29 at 5000); every course of the four discs has one (test `course_far_planes_disc`; without one the screen would keep its starting 750 m, 0x3FB430: `CourseScene::far_clip`). A two-player half uses half of it. The sun's glare reads it too (the shared engine puts the sun at far / 2), and the tire smoke whole in a half too (below) | read |
| +0x24, +0x2C, +0x40, +0x44 | ❓ no reader found (+0x24: 1.0 on 55 courses, 0.34 to 1.4; +0x44: 0 or 1). Gran Turismo 3's files have them too | |
| +0x28 / +0x48 | yaw / pitch (degrees) of the reflection picture's sky (slot 23) | read |
| +0x30, +0x34 | the reflection factors of the scenery's environment-mapped shapes: at the start of a model set's draw the two color factors of those passes are C0 = +0x34 and C1 = +0x34 x +0x30 (color = vertex color x (C0 + C1 min(cos, 0)), the shared engine's kinds 2 and 3, where cos is negative on a face turned to the camera). +0x30 is 0.8 on 87 courses and +0x34 1.0 on 87: such a shape reflects in full at a grazing angle and 20% head-on. Draw commands 0x56 (these two again) and 0x57 (C0 = 1, C1 = 0) switch within a program. Times Square (1.0, 0.85: nothing head-on) bears it out: its glass fronts show no reflection facing the camera in the original's photo. No course's program sets its own factors (0x32, 0x33, 0x36, 0x37, 0x56, 0x57 are on none) | read |
| +0x38 | the picture's scale, 2.0 on all 110 (below) | read |
| +0x3C | a second factor on what is drawn before the cars (below): 0.9999977 (0x3F7FFFDA) on 103 courses, 1.0 or a step over (1.00000024) on Paris, Route 5, its club layout (and their reverse layouts) and `ss_snow`; +0x38 is 1.999997 where +0x3C is 0.9999977 | read |
| +0x4C | brake disc glow gain (the car's wheel code reads it with +0x38) | read |
| +0x50 | texture-list threshold of the scenery ("The race view's frame"); 0 on all 110 | read |
| +0x54 | the size on screen above which a car is at its nearest level of detail, half of it for the followed car ([model.md](model.md)): 220 on 57 courses, 200 on 52, 440 on `ss_gion` (Prologue's 62: 200 on 33, 220 on 29) | read (0x340950) |
| +0x58 | headlamp pool strength (non-zero on 22 courses) | read |
| +0x60..+0x68 | fog RGB (0..1), in the finished picture's units | read |
| +0x70 / +0x74 | fog distance A / minimum visibility b, the shared engine's formula (per vertex from the view depth W: F = trunc(255 b + 0.1 + (255 - 255 b) min(W, A) / W)) | read |
| +0x80..+0xA4 | ❓ ten values shaped like a second sun (RGB, 1, elevation, azimuth, ...). No reader found; the same in Gran Turismo 3's files | |
| +0xB0..+0xC8 | heat haze: u32 lens count (400 everywhere), lens size, box half-width, vertical cap, distance ahead, drift ranges | read (the routine is unchanged) |
| +0xD0 + 0x80 i | car light i (4): direction towards the light, +0x10 ambient, +0x20 diffuse, +0x30 specular (RGB, w 1), then the rest of the shared engine's record (+0x40..+0x7C) | read |
| +0x4D0 + 0x44 i | six tire smoke / dust kinds (RGB, opacity, size, growth, ...) | data |
| +0x914 / +0x91C | i32 the smaller smoke picture's width and height divisors: 2 / 2 on `ss_gion` and `tsukuba_wet`, 1 / 1 on the other 108 (the Japanese disc the same; Prologue: 2 / 2 on `route5` and `route5r`, and `midfield` holds 1.0f, read as 1). Each counts as 1 under 1 or over 64 (test `course_smoke_divisions_disc`; "The tire smoke's picture" below) | read (0x3E7CC8) |
| +0x918 | i32 the puffs' blend: 0x48 (72) on `tsukuba_wet`, 0x44 (68) on the other 109 (the Japanese disc the same; Prologue: 0x44, and `midfield` holds 68.0f, also the normal blend). Test `course_smoke_blends_disc` | read (0x3E7F08) |
| +0x930..+0x938 | the depth of field: +0x938 the nearest focus (m); +0x930 an f-number and +0x934 a focal length (mm) with no reader: the lens is the camera's ("The passes of a replay") | read (+0x938) |
| +0x950..+0x974 | vignette: outer / inner radius, outer RGBA, inner RGBA | read |
| +0x980..+0x994 | color grade: a gamma per channel, black, white, saturation (the screen settings' correction with at most 235 a level, strobe.md "The pass") | read |
| +0x9C0..+0x9E8 | sun: RGB, occlusion weight, glare size, disc size, disc gain, elevation, azimuth (degrees), i32 style (0 on 96 courses, 2 on 12, 1 on 2), occlusion box | read |
| +0x9F0..+0xA1C | the cars' lamp glow type: RGB, intensity, glow size, halo size, halo gain, attenuation c / l / q, max distance, +0xA1C; with the new +0x17A0 | read |
| +0xA60..+0xA78 | car shadows: RGB, alpha scale, direction elevation / azimuth (degrees), length | read (+0xA70..+0xA78), data |
| +0xA90..+0xAA4 | the mirror's fog: RGB, +0xAA0 A, +0xAA4 b | read |
| +0xAB0..+0xACC | the cars' shade factors (below) | read |
| +0xAD0 + 0x50 i | scene light i (4): direction, +0x10 ambient, +0x20 diffuse, +0x30 specular | read |
| +0xC10..+0xC1C | **new**: the road reflection's color RGB and gain ("Road reflection") | read |
| +0xC20..+0xC2C | road reflection: u32 blend mode of the composite (0x58 on 104 courses, 0x54 on 6), buffer width / height (64 x 64 on most; 32 to 256), blur passes | read |
| +0xC40..+0xC54 | the reflection buffer's fog: RGB, +0xC50 A, +0xC54 b | read |
| +0xC60 + 0x40 i | lamp type i (8): RGB, intensity, glow size, halo size, halo gain, exponent, attenuation c / l / q, max distance, occlusion box, blink period | read |
| +0xE60..+0xE7C | lamp streaks of the road reflection: RGB, gain, widths, cap, length | read |
| +0xEA0 / +0xEA4 | wheel blur factors. The game overwrites +0xEA0 with 1.0 when it loads the course (the file has 0.8 or 1.0) | read |
| +0xEC0 / +0xEC4 | the two factors of the panoramic reflection mapping (4 / 0.25 or 15 / 0.3 on most courses) | read |
| +0xEF0..+0xEF8 | global ambient of the cars (0 by day; 0.02 to 0.3 on 13 night courses) | data |
| +0xF30 / +0xF34 / +0xF38 | u32 draw flags of the one-player view, the two-player halves and the mirror: bit 0 draws the billboards. 0xFFFFFFFE in the halves and the mirror on 38 courses | read |
| +0xF50 + 0x40 i | ❓ 32 records {RGB, f32, f32, f32, u32 1} with the shape of the color grade's values. No reader found | |
| +0x1750..+0x1764 | **new**: a glow filter on the finished picture, on when u32 +0x1750 bit 0 is set (`ss_gion`, `ss_sagano`, `ss_sanmarco`, `ss_shibuya`): a threshold a (+0x1754), b and c (+0x1758, +0x175C), a radius r (+0x1760 x the picture's diagonal / 781.22, that of 640 x 448) and a count n (+0x1764). 0x33F1C8 -> 0x3BADF8: for each of n x n offsets (i r / n, j r / n) the picture is sampled into one of (W / r) x (H / r) from that offset, 255 a taken off it (ALPHA 0x62 with a white box), and added into a picture of W / 2 x H / 4 at the offset at the GS weight min(trunc(128 c / ((1 - a) n^2)), 255) / 128 (held to 255 a level); that picture is then added over the frame at min(trunc(128 (1 - a) b), 255) / 128 (0x4A2808's fixed weights). Nothing for a < 0, r <= 0 or n <= 0. Values: `ss_gion` 0.8 / 2 / 20 / 24.9 / 3, `ss_sagano` 0.85 / 2 / 2 / 8.1 / 3, `ss_sanmarco` 0.7 / 1 / 0.2 / 20 / 4, `ss_shibuya` 0.73 / 1.9 / 1.9 / 30 / 5 (bit 1 of +0x1750 on the first two: ❓ no reader). Where it lands (checked in a PCSX2 GS dump of `ss_shibuya`'s photo page, whose finder runs it: 25 subtractions at FIX 93, copies at FIX 36, the sum at FIX 65): copy (i, j)'s (W / r) x (H / r) picture samples the frame from (x0 + 0.5, y0 + 0.5) every r pixels (TEX1 linear both ways; region clamp) and is drawn back into the sum (W / 2 x H / 4, in 32-pixel strips) from (x0 / 2, y0 / 4), every sprite half a pixel up and left as all the program's 2D draws, and the sum over the frame likewise: the sum at a place holds the picture around half a pixel right of and below it; and each copy, sampled r apart and stretched back linearly, weighs its points down linearly to nothing r away: the n copies at r / n steps add up to a tent reaching r on each side (2n - 1 points across). Ours (`race/glow_filter.*`): the engine's glow pass with those weights and that offset (DrawOptions::glow tent / offset), its sum picture at most 448 lines' worth (W / 2 x H / 4 of the picture scaled to 448 lines, as the original's). Its cost with MSAA (Mac, 3840 x 2160): +5.8 ms a frame on `ss_sanmarco`, +3.4 on `ss_shibuya` with the samples stored and loaded between the scene and the glow's pass; +2.4 / +2.7 with the engine's change that lays the resolved picture back instead (GT3R PR #501, the same picture: mean difference ≤ 0.001 levels); the glow's picture itself (n² or (2n - 1)² taps of the full-size picture) is about 0.8 ms of what is left. 🔎 Phones not measured | read |
| +0x1794..+0x179C | **new**: the strengths of the cars' three lamp lists' glows (`RaceCarModel::vf36` 0x3911D0): the lamps lit with the lights, the brake lamps (times the brake's ramp), the tail lamps (non-zero on 25 courses, most of them the night ones: 1.0 0.6 0.6 on route5, 1 1 1 on `ss_shibuya`, 0.75 0.5 0.5 on the Nürburgring) | read |
| +0x17A0 | **new**: the factor on the power of a car lamp's directional factor (the lamp's +0x60, [model.md](model.md); 0x3B8530): 1.0 on 91 courses, 4.0 on 10, so their glows narrow. 0 reads as 1.0 (0x397C38) | read |
| +0x17B4..+0x17C8 | **new**: an RGBA color and two size factors of the cars' exhaust flame (`race/after_fire.mdl`) 🔎. When the RGBA is all 0 the six read as 1.0 | read |

### Flags (+0x10)

| Bit | Meaning | Known from |
|---|---|---|
| 0-3 | car lights 0-3 (bit 0 on all 110; 1-3 on night courses) | read |
| 5 | heat haze (83 courses) | read |
| 6 | vignette (all 110) | read |
| 7 | color grade (`ss_sagano` only) | read |
| 8 | set on all 110; no reader: the camera asks for the depth of field | |
| 10 | sun disc and glare (85 courses) | read |
| 11-14 | scene lights 0-3 (bit 11 on 100 courses; 12 on hongkong and seattle) | read |
| 15 | night: the cars get time zone 1 (their models' script variable `timezone`: lamps on) and their lamp glows. 24 courses: route5, hongkong, seattle, lasvegas, paris_rally, the three motegi layouts, sarthe, sarthe24, sarthe_old24, seven `ss_` | read |
| 16 / 17 | mirrored cars / lamp streaks in the road reflection (13 courses each) | read |
| 19 | evening: time zone 2; it wins over bit 15. No course sets it | read |
| 20 | in the several-view draw (below) with two players: the cars' reflection picture is not redrawn (seoul, `ss_gion`) 🔎 | read |
| 21 | the `GTFX` lamp glows (18 courses) | read |
| 22 | in the several-view draw: no lamp glows at all (midfield, `ss_gion`) | read |
| 23 | read by the cars' draw (laguna, `ss_rialt`) ❓ | read |
| 24 | in the several-view draw: runs the road reflection pass. No course sets it | read |
| 4, 9, 18 | ❓ (18, 20 and 49 courses) | |

The time zone is 2 with bit 19, else 1 with bit 15, else 0, as in the shared engine; Gran
Turismo 4 hands it to one car model instead of picking a model file.

### The picture's scale (+0x38, +0x3C)

The race view draws the sky, the backdrop, the scenery and the cars with colors at 1 / +0x38
of their final strength, and multiplies the finished 3D picture by +0x38 before the glow
filter, the smoke and glows, the color grade, the vignette and the race display: one full-screen pass that
multiplies what is in the frame (GS blend fixed factor min(255, 128 x +0x38): 255 / 128 =
1.992 for 2.0). What the game does to keep each part in step:

- **Stored colors** (the vertex colors of the sky, backdrop and scenery) get nothing done to
  them: they come out doubled, and the files hold them at about half the strength of Gran
  Turismo 3's (means of the scenery's pre-lit vertices: 0.49 of 0x80 on Tsukuba, 0.38 on Grand
  Valley, 0.52 on `ss_shibuya`, 0.57 on the Nürburgring). 🔎 Some skies have vertex colors of
  0x80 throughout (Nürburgring, Grand Valley): their pictures were not looked at.
- **Fog color**: the color given to the GS is the `Env0` color x 1 / (+0x38 x +0x3C) while the
  backdrop and scenery are drawn and x 1 / +0x38 while the cars are drawn (the sky has no fog).
- **The scenery** is multiplied once more, by +0x3C, after it is drawn and before the cars: the sky, the sun's disc, the
  backdrop, the scenery and the road's reflection (0x342580 -> 0x4A2808: blend 0xA9, (Cd x FIX) >> 7 over the whole frame,
  FIX = trunc(min(max(+0x3C x 128, 0), 255)), the conversion toward zero). +0x3C is 0.9999977 on 103 courses, so FIX is
  **127**: every level of the half-strength picture but 0 loses one, two in the finished picture, by day and on every
  course but the seven at 1.0 (Route 5's night among them). ✔ In a PCSX2 GS dump of the original (Tsukuba, the race paused
  on the frame of a saved state; its draws played back in the software renderer with their targets saved): the strip
  sprites at FIX 127 right after the road's reflection and before the cars' shadows, and the picture before and after them
  2.0 levels apart in every part of it (sky, tarps, dirt, banner, rail). The mirror gets the same pass before its cars.
  Ours: `race::scenery_multiply` (the shared engine's `DrawItem::pre_fix`, the same two-instruction form as the picture's
  scale: ((c x 127) >> 7) x 255 >> 7 = 2 c - 3) on the items before the cars, the road's reflection and the mirror's
  course; nothing where the engine lacks it.
- **Car lights** (+0xD0) and the scene lights as the cars' and lit objects' renderer gets them
  are multiplied by 1 / +0x38, after the shade factors: for the car's shade s (0..1) and a
  second factor t, ambient x ((1 - (1 - s)(1 - [+0xAC8])) (1 - [+0xACC]) t + [+0xACC]) / +0x38;
  diffuse the same with +0xAB4 and +0xABC, specular with +0xAC0 and +0xAC4. This is the shared
  engine's shade rule with the division added.
- **The light on a car** (0x38E7F8; `race/car_light.*`). On a course without lamps s and t above are the
  road's two values under it (+0x0E / 255 and +0x0F / 127); the cast shadow's factor is
  ((+0xAB0 - +0xAB8) s + +0xAB8) t (0x3983E0). Times Square's road has 0 and 0 everywhere: its cars get only the
  floors +0xACC, +0xABC, +0xAC4 of the lights. The global ambient +0xEF0 (over +0x38) is not shaded. On a course with lamps the car
  is lit by the strongest four of those its triangle names: weight 1 / (c0 + c1 d + c2 d^2) of the lamp's record,
  x cos^e inside its cone; each casts a shadow away from itself (+0xA78 long, the record's +0x60 color over +0x38 and
  its +0x6C alpha times the strength; two or more lamps on the car, else the course's shadow: [model.md](model.md)), and
  up to six are drawn into the cars' reflection picture (next).
- **The lamps' highlights in the cars' reflection picture** (0x38E7F8 lists them; `RacePS2Base::vf112` 0x340950 ->
  0x38F5D0 -> 0x38F408 draws them). Only on 0x38E7F8's lamp path (a course whose road has lamps; it sets +0x238): down
  the same list of the triangle's lamps, strongest first, it passes over a lamp whose +0x1C is 0 (a direction) and keeps
  up to six records of 0x28 bytes from +0x140 (+0x234 the count): the lamp's place (its +0x10..+0x18), 1, the RGBA of its
  car-light record (`Env0` +0xD0 + 0x80 x kind, +0x70..+0x7C), the square root of the lamp's strength, the record's +0x40
  (the size). The cars' pass draws them for each car it draws, just before that car: a reflection camera
  (`DynamicEnvmapCamera`, 0x44EEA8 / 0x44EF18) at the car's place, an orthographic view of -0.9..0.9 (the sphere map's
  square), and per highlight, with p the lamp's place in that camera's space and u = p / |p|: the middle at
  (u.x, u.y) / |(u.x, u.y, u.z + 1)| (the sphere map's own projection, sin(phi / 2) from the map's middle for phi the angle
  from the camera's +z) and the radius size / |p| in the map's units (its edge at 1), with no limit on either. A fan of 10
  segments (36-degree steps): the middle the record's RGB x 255 with alpha the record's alpha x sqrt(strength) x 128, each
  rounded and held to 0..255 (0x4AA0D0), so the alpha reaches 255; the rim the same RGB with alpha 0. Blend ALPHA 0x44:
  (Cs - Cd) As / 128 + Cd, toward the lamp's color by As (beyond it where As is over 128), not an addition; the frame's
  alpha bits masked (0xFF000000). ❓ Not read: the depth test while the fans are drawn, and whether one car's discs stay in
  the picture for the cars drawn after it. On the disc every lamp of the nine files is a place (+0x1C = 1), and the
  records' sizes are 1 to 5 m with alpha 1 (lasvegas's kind 2 has red 2.0, so 255; kind 3 is black on lasvegas and
  paris_rally). Ours (`CourseScene::add_env_highlights`): the view's car only, into the engine's cube, an additive disc
  2 m from the eye whose angle is 2 asin(min(size / dist, 0.85)), at most 1.4 radians: the original's disc in the map
  only near its middle (a circle of radius r about a map point at angle phi covers about 2 r / cos(phi / 2) radially and
  2 r cos(phi / 2) across); matching it means placing the fan's 10 rim points c + r (cos, sin) through the map's inverse
  (angle 2 asin |q| from the camera's +z for a map point q, none past the map's edge) and blending toward the color.
- The brake disc glow reads +0x38 with +0x4C.
- **The sun's glare, the lamp glows and the tire smoke are drawn after the multiply** in the
  one-view draw, so their `Env0` numbers mean what they mean in the shared engine. (The
  several-view draw puts them in before its multiply and gives the smoke 1 / +0x38 as its color
  factor; 🔎 nothing of the kind was found for its glows.)
- The sun's disc is drawn right after the sky, before the multiply, by the shared engine's routine (0x398650 -> 0x4986D8:
  the sun's RGB x gain / 2, added at As / 128, no division): the same numbers give twice the strength they give in the shared
  engine. 🔎 Not compared with the original running (no capture with the disc in sight).
- **The fog color as the GS gets it** (0x4A3F98): FOGCOL = trunc(clamp(c, 0, 1) x 255) per channel, c the color above.
  The models' own programs change it per pass: command 0x21 (u32 R | G << 8 | B << 16) sets it for the draws after it,
  0x22 keeps the one in force, 0x23 puts the kept one back, and a program starts with the one it was entered with kept
  (the model interpreter 0x455708: 0x455C48 -> 0x4A4050, 0x455C60 / 0x455C70 with 0x4A7C00; 0x4558EC). The scenery sets 0
  before the passes that add to the frame (ALPHA 0x58 environment passes, 0x48 additions), so they are not fogged twice:
  on `ss_times` 317 sets, every one 0. Every scenery packet there has the PRIM fog bit (FGE) on.

**Ours** (`race/picture_scale.h`): where the shared engine multiplies the picture (`DrawOptions::picture_scale`) the
race view draws as the game does: the stored colors as they are, the fog colors over +0x38, the lights over +0x38
(each item's `light_scale`), the sun's disc once, the cars' reflection picture and the road's reflection picture at
the same strength without a multiply of their own, the mirror multiplied like the frame; the engine multiplies each
pixel of the scene as the GS's blend does, (Cd x 255) >> 7 on its 8-bit level, as it is drawn (no pass over the frame;
a pass that adds to the frame adds its share x 255 / 128). Every GS truncation (the texel, MODULATE, the fog) then
happens at half strength, as on the console, and the darkest levels come out as dark: the Times Square photo's red at
the 2 / 10 / 25 / 50 / 75 / 90 % levels 5 / 10 / 14 / 24 / 43 / 81 against the original's 4 / 10 / 14 / 22 / 41 / 79
(before: 7 / 12 / 19 / 27 / 45 / 84; the multiply alone 5 / 11 / 17 / 25 / 44 / 82, the programs' fog colors alone
7 / 11 / 16 / 26 / 45 / 83). The models' fog colors from their programs: `gtm1::Options::node_fog`. With an engine
without the multiply, the stored colors are scaled by +0x38 instead and the sun's disc drawn +0x38 times (the same
picture but for the dark levels' steps). Two things change with it beyond the darks, both as the program draws: the
materials' emission (not divided by +0x38, so doubled: the cars' lit lamp lenses reach 255 as in the original's Route 5
night capture, where ours stopped near 200 before), and the billboards' stored colors, which were not scaled before.
🔎 Still not as the GS does it: a blend's own arithmetic (the GPU rounds (Cs - Cd) As + Cd at full strength; the GS
truncates at half strength, about a level darker where a pass is blended).

### Gran Turismo 3 offset → Gran Turismo 4 offset

Every field the shared engine reads is at the same offset (checked field by field against the
program's readers above, and the values of five Gran Turismo 3 courses against these): the
flags and their bits, +0x20, +0x28 / +0x48, +0x4C, +0x50 / +0x54, +0x58, +0x60..+0x74, the haze
+0xB0..+0xC8, the car lights +0xD0, the smoke kinds +0x4D0 and +0x914 / +0x91C, +0x930..+0x938,
+0x950..+0x974, +0x980..+0x994, the sun +0x9C0..+0x9E8, the car lamp type +0x9F0..+0xA1C, the
shadows +0xA60..+0xA78, the mirror fog +0xA90..+0xAA4, the shade factors +0xAB0..+0xACC, the
scene lights +0xAD0, the road reflection +0xC20..+0xC54, the lamp types +0xC60, the streaks
+0xE60..+0xE7C, +0xEA0 / +0xEA4, +0xEC0 / +0xEC4, +0xEF0 and the view flags +0xF30..+0xF38. The
block can be handed over as it is; the differences are in values and rules:

| Field | Difference |
|---|---|
| stored colors, the sun's disc | the picture's scale +0x38 (above) |
| +0x30 / +0x34 | new use: the default reflection factors of environment-mapped scenery (the shared engine's default is C0 = 1, C1 = 0) |
| +0xEA0 | reads as 1.0 whatever the file holds |
| +0xC10..+0xC1C | new: the road reflection's color and gain; the pass runs on every course with slot 9 or 50, not only wet ones |
| +0x9F0 group | one more factor at +0x17A0 |
| flags 15 / 19 | the time zone goes to the car model's script, not to a model folder |
| +0x50 | 0 on every course: the full texture list always |
| far clip | 5000 on most courses against 1000 |

## The race view's frame

How the game draws a course, from its race class's draw routines (`RaceCourse` holds the
course file; the model sets are drawn through its `ModelSet2` callback). There are two paths:
the one-view draw of a normal race or replay, and a several-view draw (two players, linked
screens) that differs where noted.

1. Clear color and depth. Texture-list threshold, projection, then the environment:
   the scene lights (+0xAD0, flag bits 11-14, global ambient 0), the car shadows' direction,
   the fog (+0x60), the panoramic factors (+0xEC0), the reflection factors (+0x30 / +0x34).
2. **Sky** (slot 21): all its models, with the view's translation removed, no fog, and its own
   depth range (near 1, far 1000; 🔎 the near value). The dome needs that depth: its last shape
   is a flat top (Tsukuba: a square 40 m to each side at y = 32) whose corners lie behind the
   upper ring and are darker than it; drawn over the ring without a depth test, a dark corner
   shows in the sky. Then the sun's disc (flag bit 10), and the fog color is set for the
   scenery.
3. **Backdrop** (slot 22): the frame's alpha and depth are cleared; all its models are drawn
   with the scenery's fog at their true distance and the projection's depth term multiplied by
   100 (the depth of a point is that of a point 100 times nearer; Gran Turismo 3's 0.01
   modelview scale is gone). Depth is cleared again after it.
4. **Scenery** (slot 1), model by model from the `Vls0` list of the camera's place, in the list's
   order, then the billboards of the same models (view flag bit 0). The model's own bound (8
   box corners in the model record) culls it against the view. Texture list: **the first (full)
   list always in the one-view draw**; the several-view draw picks by the model's size on
   screen s against T = +0x50 (s > T: list 0, > T / 2: 1, > T / 4: 2, else 3, limited to the
   lists the set has; T is 0 everywhere, so list 0) and forces the last list with two players;
   the mirror forces list 1.
5. A model set the course object loads apart from the course file, when its switch is on
   (the driving line of `crs/bestline/`, below).
6. **Road reflection** (below), in the one-view draw.
7. The frame is multiplied by +0x3C.
8. The cones and boards (`GDGT`) lit by scene light 0 and the pit crews (🔎 both named from
   their neighbors in the program), the **cars** (fog color x 1 / +0x38), then **slot 17**,
   all its models (three photo locations have one: on `ss_shibuya` 16 models drawn with
   blending, within about 150 m of the origin).
9. The mirror's picture is drawn in the same way into its own buffer: its fog (+0xA90), its sky
   (slot 24), slot 1 by slot 3's list (slot 7's in a two-player half that has it) with view
   flags +0xF38 and texture list 1, the multiply by +0x3C, the cars.
10. The sun's glare, the cars' lamp glows (always called, with the night flag) and the `GTFX`
    lamp glows (flag bit 21) are collected: each is placed and its occlusion test is started;
    nothing of them is drawn yet.
11. The frame is multiplied by +0x38, then the glow filter (+0x1750) runs.
12. Heat haze (flag bit 5), the tire smoke, the collected glare and glows, the color grade
    (bit 7), the vignette (bit 6), then the race display.

**Distance limits of the parts** (what decides how far each is drawn): the scenery, its billboards and the lamp glows by the
lists (above; the billboards have no distance test of their own, 0x4506F0; the lamp glows the lamp type's own maximum distance,
"Lamp glows"); the cars' levels of detail by the size rule with the view's own factor (0x456918, set with factor 1 by the
one-view draw 0x33EBC0, the photo's pictures included, and recomputed for the mirror's projection, 0x341E50); the shadows go
with their car. The tire smoke (0x3E7F08): a puff is drawn while its centre's depth is over 0.01 m and under `Env0` +0x20 (the
whole far plane, a split half too), it is under two screen widths across and its square touches the screen (the shared
engine's test with these two planes).

### The tire smoke's picture

The smoke's draw (0x3E7CC8, from the one-view draw's 0x33F2E8 and the several-view draw `RacePS2Base::vf109` 0x33FD88) reads
`Env0` +0x914 / +0x91C as the divisors of a smaller picture (each 1 under 1 or over 64). With either over 1 and a target at most
256 lines high (its +0x0C), the puffs are drawn whole (no ground-line split) over black into a picture of the target's size over
the divisors, with a copy of the target's depth, and that picture is added to the target (ALPHA 0x68, FIX 1.0: Cs + Cd). Otherwise
they go straight into the target. The one-view draw's target is the display mode's frame (the table at 0x618588, 0x3C bytes a row,
the row by 0x618600): 640 x 448 in the original's saved races, so the one-player race and its replays draw the smoke at full size on
every course. The several-view draw's target is as wide as its view and twice its view's +0x1C high; ❓ its height in a split
screen's half is not measured (the table's next row, 0x618604, is 640 x 224). Gran Turismo 3's routine has no height test: its
Route 5 (the same divisors) always takes the smaller picture.

`Env0` +0x918 picks the puffs' blend in every view (0x3E7F08): 0x48 adds them weighted by their alpha (ALPHA 0x48: Cs x As + Cd)
and leaves them unsorted; anything else blends them normally (ALPHA 0x44) after 0x3E9018 has ordered them. Only `tsukuba_wet` has
0x48, so its spray brightens the picture, while `ss_gion`'s smoke, divided as it is, is blended as on every other course.

Ours: on the courses whose divisors are over 1 (`CourseScene::smoke_division`), the engine's off-screen particles
(`View3D::DrawOptions::offscreen_particles`) at a quarter of the view's width and height, in every view, with Settings > Display's
Tire smoke quality at Reduced. The disc's division is 2. The smaller picture can save GPU work in dense spray but requires an
extra depth pass. Automatic uses Full unless the device benchmark recommends Reduced. At Full and on every other course,
the smoke is drawn straight into the view.
The puffs' blend is +0x918's in every view and at either size (`course::smoke_blend`, passed to the shared engine's `TyreSmoke` as
`LoadOptions::blend`): added weighted by their alpha on `tsukuba_wet`, blended normally on `ss_gion` and every other course,
through the ground-line split as in the straight draw.

### The passes of a replay

Code: `race/replay_effects.*` (when, and the numbers), drawn by the shared engine's passes (`View3D::DrawOptions`). They belong
to the race's play modes but 0 (race +0xCC8: 1 a B-spec race, 2 / 3 a replay, 4 the scene behind the menus), in the one-view draw:

| Pass | When | What |
|---|---|---|
| Depth of field (0x33E520 -> 0x399998; `RacePS2Base::vf140` 0x3431B8) | the play mode is not 0 and the camera's flags have 0x4000 (a replay record's +0x10 over 0); **no flag of `Env0`** | Gran Turismo 3's pass, step for step (rechecked: 0x399998 with the lens 0x3993D0 / 0x399490 / 0x3994C0: near steps 1, far 2, near blur up to 4, far 8, f/2 and 35 mm as made; the composite multiplied by `Env0` +0x38, the picture's scale): near blurs of 4, 2, 1 lines at the levels 2, 1, 0 of the pyramid, the sharp picture, far ones 2^(k/2) up to 8; the blur unit film / the picture's lines. The lens: 24 mm x the screen's aspect (`CameraManager::vf13` 0x371CA8: 1 in a race) on the film 1.333 times as wide as high, the camera's f-number (its +0x150 / 100), its focus no nearer than `Env0` +0x938 |
| Heat haze (0x496638, the lenses' step 0x4965D8 every picture) | `Env0` bit 5 and the camera's flag 0x2000 (a record's +0x0C); any play mode | Gran Turismo 3's lenses; the vertex order differs, the arithmetic does not |
| Grade | the screen settings of the replays (`replay_color_correction`) unless the camera manager has its own (Dive's, its +0xBFD) or `Env0` bit 7 | [race_display.md](race_display.md) |
| Vignette (0x3BBBC0) | the play mode is not 0, `Env0` bit 6 and the race's `vf24` 0 (all but the linked races) | a ring of 32 steps over the 640 x 448 frame |
| Dissolve, then trail (`RacePS2Base::vf106` 0x33F890) | a cut's dissolve seconds; the trail only in Dive ([camera.md](camera.md)) | the frozen picture at 1 - t / T; the last picture shown at min(weight, 0.8) |

Seen in the original's saved states: the only states with flag 0x4000 (Tsukuba's shot at (-173, 11, -47), f/2.8) have 4.36, 11.43
and 14.80 degrees and the focus at 75.7, 34.5 and 21.4 m; ours there 76.0, 34.1 and 21.4, the pictures blurred the same. Of the 6,386
records 2,109 ask for the depth of field and 227 for the haze (Trial Mountain 84 of 98, Grand Valley East 10 ...); of the 475 scenic
shots 18 and none.

The player's switches ([video] `depth_of_field`, `heat_haze`, `replay_vignette`, `replay_trail`): all as the game's but the haze, off
unless chosen (in a sharp picture its lenses read as jitter). What runs where: the rules and numbers are Gran Turismo 4's, the
drawing the shared engine's (above 448 lines its blur follows the level's spread; the haze shifts the picture's field-sized part).

The several-view draw differs: no slot 17, no road reflection (flag bit 24), the glows without
occlusion tests, and the smoke and glows drawn before the picture is multiplied by +0x38 as it
is copied to its place on the screen.

The reflection picture of the cars is drawn before all this as in the shared engine: its sky
(slot 23) turned by +0x28 about the vertical and then +0x48, depth cleared, slot 5 by slot 6's
list of the car's place, all of it each picture (RacePS2Base::vf105 0x33DEA8 calls 0x33E960, which draws the three panels, with
no picture skipped; here all six of the cube's faces each picture). ✔ Its camera (`DynamicEnvmapCamera`, 0x44EEA8; the panels 0x44E660) has the shared engine's numbers: 0.8 m
above the car, tilted 15 degrees, three panels (79.975 degrees, 120 degrees apart) to 200 m from 0.005 m, warped at 0.9 into the
sphere map. The race's map is 128 x 256 pixels (race + 0xE330 = 256 from the race's start 0x33DD18, halved across; 512 for a photo's
exposure, 0x3338A8, back to 256 after it, 0x33393C) of 32-bit color (its frame's format 0): GT4 keeps no 5-bit steps in it. Here the
engine's cube (128 pixels a face, `env_gt3_lookup`), without `quantize_rgb5`; near the map's middle (what a body facing the camera
shows) a 128-pixel face holds about as many pixels a degree as the original's map up and down (1.1 against 1.2), twice as many across.
**Its reach**: the original's panels end at a far plane 200 m along each panel's axis, so it reaches 200 m on the axis and further
off it (about 1,150 m towards the pole, 200 / cos 80 degrees); ours drops slot 5's meshes lying wholly beyond 200 m of the map's
centre (`draw_distance`), which reaches no further than the original on any axis but draws a mesh that crosses 200 m whole and
leaves out what lies beyond 200 m towards the pole. 🔎 The panels' own plane needs the engine's cube drawn as the original's three
panels (an engine change, not made).

**The sky's lid** (0x44E528): the sky is drawn with the depth test on (enable 5) and the alpha test off (disable 4), between a clear
of color and depth and a clear of depth only. Many courses' slot 23 is a band of strips up to some 55-75 degrees with a flat quad laid
across under its top, farther out than the band. In some (Laguna Seca, Yosemite, 20r60r, the Paris courses, Route 5, Las Vegas,
the ice arena, smtsouth; Prologue's 20r60r and Grand Canyon) the quad comes after the band in the packet; in others (Suzuka, Grand
Valley and more) before it. ✔ The original's map shows the band's clouds over the quad either way (Laguna Seca's start, a roof seen
from above, PCSX2): the quad lies farther out than the band (Laguna Seca's corners 1.05 m from the centre, the band's 0.84-0.93 m)
and the sky is drawn with depth writes and the GEQUAL test (a GS dump of Laguna Seca's start: ZBUF unmasked, ZTST 2; the band's
depth the greater at every pixel of the three panels where both are drawn), so the band wins wherever both are seen. Ours: the lid is drawn first
(`reflection_sky_lids_first`, `CourseScene`), the sky without depth writes, so it fills only the band's open top; drawn last it covered
the band from about 47 degrees up with the one dark texel spot it samples, a dark square on the roof. A lid there is an opaque triangle
above the eye within 14 degrees of level, no corner higher than the band's top, the band's top below 85 degrees.

### Road reflection (slots 9, 13, 50)

Code: `race::road_reflection_course` (`CourseScene::reflection_course`) hands slots 9, 10, 13 and 14
to the shared engine's pass (`engine/gt3r/src/race/wet_road.*`) as a course file of its layout; slot
50's sky is drawn into the buffer first. Without slot 9 the sky's set stands in its place in that file
(the engine's pass loads only with one) and nothing is drawn from there. `race::RoadReflection` (`src/gt4r/race/road_reflection.*`) runs that pass
without its blur and does GT4's blur passes and composite (below), with the cars' lamp streaks
(`race::ReflectionStreaks`, `src/gt4r/race/reflection_streaks.*`) drawn into its buffer after the
mirrored cars. The engine lays the alpha clear and the composite
on quads just past 0.1 m from the camera (Gran Turismo 3's near plane); Gran Turismo 4's cameras other than a car's own move
their near plane out with the lens (`race::lens_near`: the replay cameras, the start and scenic shots, the scene behind the
menus), so `RoadReflection::add_frame_items` scales those quads about the camera past the view's own near plane.

The shared engine's wet-road pass, on every course that has slot 9 or slot 50 (no flag asks for
it; 85 courses have slot 9): dry roads get a faint mirror of the sky and the backdrop, wet ones
the full scenery. 14 courses have slot 50 alone (New York, the Circuit de la Sarthe's four, the
Nürburgring Nordschleife, Seoul, El Capitan, Cathedral Rocks, Tahiti Maze; Gran Turismo 4 Spec II's
Circuit Valencia as a fifteenth): their roads mirror the sky, brightest toward the sun.

- Slot 13 (the road, drawn by slot 14's list of the camera's place where there is one) writes
  the mask.
- A buffer of +0xC24 x +0xC28 pixels is cleared, its fog is +0xC40..+0xC54, and it gets slot 50
  (a sky, drawn like the sky dome) and slot 9 by slot 10's list: the scenery mirrored below
  the road. On dry Tsukuba slot 9 is three far models (the horizon, about 700 m below it) and
  the buffer 64 x 64; on wet Tsukuba it is 28 models, 256 x 128 with 2 blur passes; Grand
  Valley's is one model and a slot 50 sky.
- Mirrored cars (flag bit 16) and lamp streaks (bit 17, the picture of slot 40) go in, then the
  blur passes (+0xC2C). The race view mirrors each car (but the in-car view's own) in the plane
  of the road under its wheels (`CarVisual::add_mirror_items`, the shadows' plane without the lift).
- **The lamp streaks** (RacePS2Base::vf114 0x341A30, from vf111 after the mirrored cars when bit 17 is set): 13 courses
  (`lasvegas`, `paris_rally` and `r_paris_rally`, the four Route 5s, `ss_fremont`, `ss_gion`, `ss_sanmarco`, `ss_shibuya`,
  `ss_times`, `tsukuba_wet`). Their settings, Env0 +0xE60..+0xE7C (0x398918 -> 0x3B8DA0): a color (+0xE60..+0xE68) x a
  gain (+0xE6C), a half-width facing the eye and side on (+0xE70, +0xE74), the most the near end lies from the lamp
  (+0xE78) and the far end (+0xE7C). Most of the 13: 1 1 0.8 (Paris, Route 5) or 1 1 1 x 0.3 .. 0.4, 0.5 / 0.5, 1.0, 0.5;
  `ss_gion` 0.3 0.3 0.2 x 0.3, 0.69 / 0.5, 0.4, 1.8; `tsukuba_wet` 1 1 1 x 1.0, 0.3 / 0.25, 0, 0.06. Each car not skipped
  for the mirrored cars is mirrored in the plane under its wheels (RaceCarModel::vf35 0x3905B0) and its lamps listed
  (vf37 0x391470; none with its lamps off): the lit list at 1 (a flashing lamp at its pattern's strength, 0x3916E0), the
  brake lamps while the brake's ramp is above 0 (a fading lamp at the ramp, the others at 1 while braking; spoiler lamps
  not with the stock spoiler gone), the tail lamps at 0.3. Per lamp (0x3B8EA0), in eye space with L the lamp's place, U
  the car's y axis and D the lamp's third axis (+0x20): none when L.z + 0.5 > 0 or c = D . L / |L| < 0; a strip in the
  plane z = L.z + 0.5 about the lamp's point there, (L.x, L.y) (L.z + 0.5) / L.z, half-width ((+0xE70 - +0xE74) c +
  +0xE74) x the lamp's +0x40 across (-U.y, U.x), from min(the lamp's y, +0xE78) to +0xE7C along U (texture u 0 .. 1
  across, v 0 .. 1 along, 0x6A2660); its color the lamp's (+0x54) x its strength x c x the course's, held to 255 (128 =
  1.0) on slot 40's picture (a 32 x 64 Tex1), added (ALPHA 0x68, FIX 128) without depth writes.
- The buffer is put on the road with the blend mode +0xC20 and the color (+0xC10, +0xC14,
  +0xC18) x +0xC1C (gain 0.5 on 74 courses; dry Tsukuba 1 1 1 x 0.5, wet Tsukuba 0.9 0.9 0.85
  x 1.0 with mode 0x54).

**The program's pass** (RacePS2Base::vf111 0x3411D0, checked by the GS dump of dry Tsukuba,
`~/gt4re-out/daylight/gs/tkp.gs`):

- The buffer is a frame of +0xC24 x +0xC28 (0x1052E0) drawn with the race view's own camera and
  projection (the same angle and aspect: its picture's light falls where ours does to within 0.2
  of a texel). Its XYOFFSET is (2048 - w / 2) x 16 + 8 (0x4A2478, 0x4A2BC8: the frame's center
  fraction 0.5 in sixteenths), so the picture sits half a pixel off the GS's whole pixels and lines
  up with a GPU's picture of the same projection (Gran Turismo 3's is drawn on whole pixels).
- Each blur pass (0x3414C8) copies the buffer to the other one by a sprite over (0, 0) .. (w, h)
  with texture coordinates (0.5, 0.5) .. (w + 0.5, h + 0.5), color 0x80FFFFFF (0x4AA168: 255 is
  GS 128, a copy at full strength): every pass half a texel the same way, right and down
  (Gran Turismo 3 alternates).
- The composite (0x3415D0) is a strip of sprites over the whole frame with texture coordinates
  (0, 0) .. (w + 0.5 - n, h + 0.5 - n), n the blur passes (the dump: 0 .. 64.5 over 640 x 448),
  GS blend +0xC20 (0x58 on dry Tsukuba), no fog, color (+0xC10, +0xC14, +0xC18) x +0xC1C as GS
  bytes int(min(c x 128 + 0.5, 255)) (0x4AA1D8; the dump: 64 64 64), the buffer's texel modulated
  by it. The buffer itself holds the scenery at full strength. Over the 110 US courses: 64 64 64 on 72,
  90 90 90 on 9, 0 0 0 on 6; blur 0 on 74, 1 to 8 on 36 (test `road_reflection_courses_disc`).
- Ours: the buffer and mask are the engine's; the blur and the composite's texture coordinates and
  color are the program's (Gran Turismo 4's discs; Prologue's runs the engine's pass as it is, its Env0
  holding other values there: 0 0 0 on 60 of its 62 courses). Checked on dry Tsukuba at the dump's eye: the reflection's added light
  now lines up with the original's (best shift 0, 0; Gran Turismo 3's composite put it half a
  texel lower, 3.5 pixels at 448) and follows it as 1.006 x + 1.1 levels of the frame (rms 0.52;
  before 0.976 x + 0.8, rms 0.65). 🔎 The 1.1 levels left over are in the buffer (ours about 3
  levels lighter than the dump's buffer, the same shape) and the GS's truncations of the
  composite's blend; the engine filters slot 9's textures with the GPU's filter, not the GS's.

### Visibility lists

`Vls0` is unchanged and the lookup (grid cell under the camera, nearest point of the cell, its
list) is the same routine (0x4580F0). **Each picture draws its list as it is**: RacePS2Base::vf110 (0x3403B8, the one-view
draw's scenery) takes the list (0x396E10) and 0x396F00 draws its models in its order, then their billboards (0x4506F0, no
distance test), keeping nothing from one picture to the next: a model that joins the list appears at once and one that
leaves is gone at once. **Ours fades on purpose** (the shared engine's `SceneryFade`, test `scenery_fade_photo_whole`): a model
that joins the list is dithered in over 0.6 s and one that leaves is dithered out over 0.6 s on the pixels the joining ones leave
(`DrawItem::fade_leaving`: a few meters past Tsukuba's start line the lists swap the filling station's far model 345, 354
triangles, for its near one: 392, 385 triangles in the same box, and 465, 116 more of the canopy; they so cross-fade with every
pixel of the station drawn) (a cut of 20 m, the first picture and
a photo's pictures take the list whole). The lists were made for GT4's 4:3 picture at 640 x 448; our wider pictures (16:9 and
wider, at full resolution) show models at the sides and at a distance that the original's view never showed switching, so an
instant switch pops in far more visibly than on the console. For up to 0.6 s after a switch a leaving model can still show,
fading, where GT4 has already dropped it; a settled view draws exactly the list. The cars' reflection picture (slot 6's lists)
fades the same way, blended by weight instead of dithered: a dither's pixels are that picture's, 128 a face, and show as dots on
the paint. Checked by picture from the original's eye in
`07-courses/state_grand_canyon_chase` (`eye=`): the ridge, the trees and the far camper vans as the original's. Which
lists belong to which view, from the draw routines:

**Unlimited draw distance** (`[video] draw_distance = unlimited`, ours alone; one-view races and replays, not a photo's
pictures): the view's list is drawn whole as above, then every other slot 1 model of the course, less three kinds
(`CourseProxyFilter`, test `course_proxy_filter_rules`): models no slot 2 list names (another layout's, placeholders); the far
models of a place that also has a near one (two models whose boxes overlap by half or more of the smaller and that no list names
together; with slot 8, the one slot 8 never names; otherwise the one with fewer triangles against its rivals'); and the models
standing in for one the view's list names (the list's far model stays, its near rival is not added). So nothing the original
draws from the camera's place goes missing; the filter only picks what is added. Those lists fade as the game's own do. The
added models outside the view, or behind solid walls and hills within 250 m drawn into a 128 x 72 depth picture, are skipped;
the far plane and the cones' and boards' 400 m become 15,000 m; the billboards follow the models.

| Slot | For | View |
|---|---|---|
| 2 | slot 1 | the race view (and the `GTFX` lamp lists) |
| 8 | slot 1 | the race view when the race object's list switch (race +0xE334, 1 from the race's start, 0x33DD18) is off: a photo's exposure (0x334730, the race's photo pause and Photo Travel) and the race's photo finder (0x3C5430) turn it off for their pictures; Photo Travel's finder (mPhotoViewFace::vf71) leaves it on. A course without slot 8 then draws every model (0x397048), and the road reflection's slots 9 and 13 are drawn whole too (0x397098, 0x397130). Slot 8's lists are much longer: at slot 2's view points Tsukuba's hold 684 models on average against 212, Grand Valley's 238 against 96, Seattle's 74 against 72 |
| 4 | slot 1 | a two-player half |
| 3 | slot 1 | the mirror |
| 7 | slot 1 | the mirror of a two-player half (slot 3 without it) |
| 6 | slot 5 | the cars' reflection picture |
| 10 / 14 | slot 9 / 13 | the road reflection |
| 18 | slot 17 | (absent on the disc: slot 17 is drawn whole) |

## Scripts of the model sets

Code: `src/gt4r/formats/model/model_script.*` (the machine), `src/gt4r/race/animated_models.*`
(a course's models that pick a key shape and a blend weight: decoded once per key shape, blended
each frame), `gt4tool race <disc> script <course> [slot] [ms]`. A model whose program moves or
turns it whole by registers (0x44 .. 0x4B before its shapes) is moved so each frame: the turning
sign of seoul (model 44) and of lasvegas (41). Seoul's program: push, translate to the sign's
place, push, run the script, 0x48 by `builtin_ra` / `rx` / `ry` / `rz` (cells 0 .. 3: the angle in
degrees, then the axis; 90, (0, 1, 0) at 3 s), push, translate and scale the shape, draw, pop x 3:
the turn about the sign's own vertical axis (the race view takes the decoded shapes back through
the literal matrix at the first move, turns them and puts them back). Icerace's walkers have a second
register switch (`cb`, the person's clip): each pair of cases is a key shape.

**The animated skies** (seoul, tahiti_maze, sarthe24 and their reversed courses; slot 21): aeroplanes crossing with their
trails, 2, 2 and 8 of them, thin strips on the dome's scale (14 vertices: the aeroplane, the trail). Their model's program has
per aeroplane 0x4C (its weight, `builtin_tw`) and 0x4D (its switch, `builtin_br`, 4 cases), each case a shape with two keys of
position and colour (the alpha fades it in and out); the draw script sets both from `time`: 25 s a case and 12.5 s on seoul and
tahiti_maze. `AnimatedModels::Layer` decodes each layer's cases apart.

**Checked**: `gt4r_diff <disc> course_script <course> <eeMemory.bin>...` takes a set's registers out of a saved state (each
model's as its draw script left them when it was last drawn) and finds the time at which ours are the same: all 43 of Ice
Arena's models that do not ask about the cars (24 walk) in four of five states (`35-ice-arena`), all 19 flags of Tsukuba in
three. (The script's arithmetic is the EE's here; the states' last bits, an emulator's, are not judged.)

The sky, backdrop and scenery sets carry a small program per animated model: flags, people who
walk or step back from the road, turning signs. Counts on the US disc: 3,347 scenery models
with a draw script on 66 courses, 785 with a per-tick script on 19, six animated skies (seoul,
tahiti_maze, sarthe24 and their variants). Checked on all 110 courses: every script of slots 1
and 21 decodes with the commands below.

### Tables in the `MDLS` header

```
0x20 u16 cells of variable segment 0 (the registers the draw commands read)
0x22 u16 cells of segment 1 (0 on courses; 🔎 by its place between the two)
0x24 u16 host variables              0x4C u32 -> {u32 name, u16 cells (1), u16 cell} each
0x28 u16 named registers             0x54 u32 -> {u32 name, u16 cells (1), u16 cell} each
0x5C u32 script code
0x7C u32 -> the set's instance: {u32 (the set, filled at load), u32 -> segment 0,
            u32 -> segment 1, u32 -> segment 2 (the host variables), u32 -> a cell per host
            variable for the routine that fills it, u32 callback (filled by the game),
            u16 material variation}
```

A cell is 4 bytes (an i32 or an f32); the file holds them as 0. A model record's three entry
points (+0x1C, +0x20, +0x24; -1: none) are offsets into the code: **+0x1C runs once when the
course is set up, +0x20 once a tick for every model of the set, +0x24 when the model is drawn**
(draw command 0x43, once per draw).

**Host variables**, bound by name. A course knows two (every scripted course set names exactly
these, in segment 2): `time` (cell 0), an i32 of milliseconds that grows by trunc(1000 x the
tick's step) each tick, and `deltaT` (cell 1), the step in seconds as an f32 (1 / 60; 0 while
the race is paused). The race sets both to 0 at the start. (A car model's host variables are
`brake`, `dirtiness`, `engineRPM`, `pedalLeft`, `pedalRight`, `steering`, `steering_rot`,
`taillamp`, `time`, `timezone` and `wing`.)

**When they run.** The tick (0x397568: the clock, then the tick scripts of the sets) is called once a race step by the course's
own (0x394D80, from `RaceBase::vf75` 0x389B08), which steps the color animations (below) right after it. Nothing there asks
about the start's hold, so **the flags wave and the people move through the countdown**, as the start signal's lights do. Behind
the race's menus the race's word +0xD48 is 1 (`fn_001119A0`) and both are left out: the scenery stands still there.
Ours: `RaceWorld::step` in every step, and `animate_on` a step a picture in a replay that plays stored states (the split
battle's); a replay that runs the race again has them in its steps. A car that stands counts as never level with a person
(the callback's id 1).

**Named registers** of the courses, by what the draw programs do with them: `tw` / `builtin_tw`
(f32 0..1, the morph weight between two key shapes: draw command 0x4C), `br` / `builtin_br`
(i32, the key shape: command 0x4D's switch), `cb` (i32, which clip of a person: another 0x4D),
`mvx` `mvy` `mvz` (a translation, command 0x45) and `roy` (a turn about the vertical, 0x4A) of
the walking people of icerace, `builtin_ra` `rx` `ry` `rz` (a turn about an axis, 0x48: one
model each on lasvegas and seoul), and the people's own state (`PSip`, `PScm`, `PSmpx/y/z`,
`PSmvx/y/z`, `PSpt`, `PSle`, `PScc`), which only their scripts read.

### The machine

A stack of 4-byte cells (256), a frame pointer, at most 10,000 commands a run. A variable
operand is a u16: bits 14-15 the segment (0, 1, 2), bits 0-13 the cell; a missing segment reads
0. Locals are cells of the frame (s16 index; 0 and 1 hold the caller's frame and return place,
so a routine's own start at 2). Operands follow the command byte, little endian, unaligned.

| Command | Operands | Does |
|---|---|---|
| 0x10 / 0x13 | s16 | push / pop a local |
| 0x11 | u32 | push the value (an i32 or the bits of an f32) |
| 0x12 / 0x14 | u16 | push / pop a variable |
| 0x20 | u8 n | reserve n cells |
| 0x21 | | start a call: push the frame pointer and leave a cell for the return place |
| 0x22 | u8 arguments, u16 place | call the code at the place (from the code's start) |
| 0x23 | u8 n | return (the top cell is the result; in the outermost frame the run ends) |
| 0x24 / 0x25 | u16 / s16 | jump to a place / by an offset from the next command |
| 0x26 / 0x27 | s16 | pop; jump by the offset when 0 / when not 0 |
| 0x28 | | drop the top |
| 0x30-0x34 | | i32 add, subtract, multiply, divide, remainder (second from top by top) |
| 0x35-0x3A | | i32 <, <=, >, >=, ==, != (result 1 or 0) |
| 0x3B / 0x3C | | i32 negate / i32 to f32 |
| 0x40-0x42, 0x44-0x46 | | and, or, xor; shift left by 1, shift right by 1, not |
| 0x80-0x84 | | f32 add, subtract, multiply, divide, fmod |
| 0x85-0x8A | | f32 <, <=, >, >=, ==, != |
| 0x8B / 0x8C | | f32 negate / f32 to i32 (toward zero) |
| 0xA0 | | random: top x a random fraction in 0..1 |
| 0xA1-0xA4 | | sin, cos, tan (radians), square root |
| 0xA5 | | 0.5 - 0.5 cos(top) |
| 0xB0 / 0xB1 | | pow(a, b) / atan2(a, b), a second from top |
| 0xB2 | | the fraction of a / b (a / b less its whole part) |
| 0xC0 / 0xC1 | u16 id, u16 variable | ask the set's callback: an i32 / an f32 result, given the id and the address of the variable (0 without a callback) |

The courses use 0x10-0x14, 0x20, 0x23, 0x25, 0x26, the i32 and f32 arithmetic and compares, 0xA5,
0xB2 and 0xC1.

**The course's callback** (`RaceCourse::Callback`, command 0xC1; the variable is the first of
three cells x, y, z: a person's place):

| Id | Result |
|---|---|
| 0 | the distance (m) to the nearest car |
| 1 | the time (s) until a car is level with the place: over the cars, d² / (v . d) of the smallest size, d from the car to the place and v the car's velocity (negative when the car is leaving) |
| 2 | the bearing (radians) of the nearest car as seen from the place: atan2(dx s - dz c, dx c + dz s), with (dx, dz) from the place to the car and (c, s) the x and z of the three cells after the place (the person's facing) |

Used by the people of 19 loose-surface and city courses (assisi, capri, grandcanyon, icerace,
nursnow, paris_rally, tahiti_maze, yosemite_dirt, lasvegas and their variants).

**Camera flashes.** On grandcanyon (and the other people's courses) a spectator's camera flash is
an animated model of its own: a 64 x 64 picture of a star on black on a quad, drawn with GS ALPHA
0x48 (Cs x As + Cd: added to what is behind), the person's script picking its key. Drawn as an
ordinary blend it shows as a black square with a star in it (the Drive screen's "black square
near the horizon"); the race view adds those models' blended passes
(`race/animated_models.cpp`; the shared engine's model decode adds ALPHA 0x48 for cars only).

### Examples

- **Tsukuba's 19 flags** (slot 1 models 347-365, a draw script each): t = fmod(`time` / 1000 +
  phase, 1) x 10; `br` = the whole part (10 key shapes), `tw` = the fraction. One wave a
  second, each flag at its own phase (0.5, 0.1, ...).
- **A spectator of yosemite_dirt** (set-up script: its place; tick script): when a car is less
  than 0.7 s away (id 1) or nearer than 7 m (id 0) the pose runs forward at one unit a second,
  beyond 30 m it runs back; the pose p stays in 0..0.85 and gives `br` = whole part of p /
  0.142667 (6 key shapes) and `tw` = the fraction.
- **A walker of icerace**: a 16 s loop of `time`; each stretch sets the clip `cb`, the place
  `mvx` `mvy` `mvz` as start + speed x ms, the heading `roy`, and the key shape and weight
  from the ms within the stretch (a step of 201 or 251 ms per key shape).

### Draw commands the scripts feed

The registers of commands 0x44-0x4D and 0x54 / 0x55 ([model.md](model.md)) are cells of segment 0
(u16 index). Command 0x4D branches by an i32 register's value v through its table when 0 <= v <
n and goes on after the table otherwise. Command 0x0A (u8 n, n points of 12 bytes, s16 offset)
tests a box given in the program against the view and skips ahead when it is outside (icerace's
walkers, the skies); 🔎 0x0B ends the tested part. No course program uses the callback commands
0x59 / 0x5A or the switch on a callback 0x06 / 0x07.

A course set is drawn with material variation 0. The texture sets of slots 1, 21, 22, 5, 9 and
the billboards are stepped once a tick too (their color animations, below).

### Color animations

A set's `Tex1` may carry CLUT animations: timed palettes that rewrite some of its colors, in the shared engine's layout
and timing ([its FORMATS.md](../../engine/gt3r/docs/FORMATS.md), "CLUT animation": group 0 runs from the load, group 1 is
the start signal, timed to the start's hold). The textures they feed show the animations' colors, not the stored ones.
45 of the 110 courses carry them: 85 sets in slot 1 and 14 in slot 5 (none in slots 21 and 22); 35 of those courses
have group 1 animations. Slot 9 has one on the four Route 5 layouts (route5, route5_club and their reverse layouts); no
course's billboards have any, and no animated model (scripts, above) draws with an animated texture. Seattle Reverse's slot 1 has three such sets (12 animations of group 0, 6 of group 1); one of
them blinks the orange arrows above the barrier where the track leaves the overpass (set 2's texture 36, shown and gone
in turn about every half second). The colors it stores there are clear, so without the animations the arrows are not
drawn; the original shows them lit (a PCSX2 run under the overpass, reference `39-seattle-overpass`).

Ours: `CourseScene` plays the animations of slots 1, 21, 22 and 5, and `RaceWorld` those of the road reflection (slot 9)
and the billboards (the shared engine's `gt3r::race::ClutAnimations` each), from the start of every run with the
start's hold as the countdown, stepped with every race step (the hold's too), and uploads the recolored textures once
per drawn frame. A replay starts them again and steps them with its pictures (a picture is a step of the run).

## Billboards: `BLBd` (slot 30)

The shared engine's layout, unchanged (header counts at +0x10, lists per scenery model, sprite
types, the embedded `Tex1`), drawn by the same routines after the scenery's models. **Only the
four route5 files have sprites** (route5, route5_club and their reverse layouts: 289 sprites of
289 types in 56 or 52 lists, one texture, each sprite 7.2 to 10 m wide and high; read with the
shared engine's layout, every type index and texture index is in range); the other 106 courses
carry an empty 0x80-byte block. Trees and
crowds are models of the scenery set in this game. The two-player halves and the mirror leave
the billboards out on route5 (view flags 0xFFFFFFFE).

## Lamp glows: `GTFX` (slot 29), slot 37

`GTFX` is the shared engine's layout, unchanged: +0x10 u32 1, +0x14 the table (u32 list count,
list offsets, 0 = empty), a list u32 n and n 32-byte lamps {u32 type 0..7, f32 x3 position,
f32 x3 facing (unit length), f32 blink phase (0 on the whole disc)}. List i goes with model i
of slot 1 and is drawn when the camera's slot 2 list names that model; at most 100 lamps a
frame. Checked on all 110 courses: the types are 0..7 and the lists are fewer than the models.
On hongkong, `ss_tsukiji` and apricot every lamp lies inside its model's bound; on route5,
`ss_shibuya` and paris_rally many do not (a lamp is then shown when its list's model is, not
when a model near it is).

| Course | Lamps | Lists |
|---|---|---|
| paris_rally | 583 | 999 |
| ss_tsukiji | 216 | 4 |
| ss_shibuya | 138 | 21 |
| lasvegas | 118 | 19 |
| hongkong | 105 | 23 |
| route5, route5_club | 103 | 118, 110 |
| ss_sanmarco / ss_gion / ss_brooklyn / ss_fremont | 59 / 35 / 15 / 6 | |
| apricot | 9 (flag bit 21 is off: not drawn) | 70 |

seattle and `ss_times` set flag bit 21 with no lamps. The lamp types are `Env0` +0xC60 (the same
twelve values a type, read in the same order).

**The glow meshes come from slot 37**, not from a file: `u16 mesh count` at +0x0A, then at +0x10
per mesh {u32 offset, u16 quadwords, u16 0}; a mesh is a VIF packet of untextured strips
(positions V3-32 at 0x00, strip table at 0x40, RGBA V4-8 at 0x80), the layout of the shared
engine's `race/flare.bin` reader. Two versions exist on the disc: 14 of the 15 `ss_` photo
locations have three meshes, byte for byte the disc's `race/flare.bin` (64, 64 and 30
vertices: the last a ray shape 1.17 long); the other 96 courses, every one a race is run on,
have two (a disc of 62 vertices, 0.40 x 0.44, edge alpha 0, and a smaller one of 40 vertices,
0.16).

The draw rules are the shared engine's (read in this program, 0x3B88C8 with 0x498198 and 0x498398; the record of a car lamp
0x3B8530): the screen test, attenuation 1 / (c + l d + q d^2) at the lamp's depth d, the 100-lamp limit; a round lamp's glow
(|a - b| < 0.01) in its colour x attenuation x D x I (D the directional factor, I the list's strength); every lamp's halo,
when its gain and size are over 0 and it is further than 1 m, in its colour x attenuation x the halo gain x 0.5 (**not** D
or I), depth-tested; a bar lamp only the halo, drawn through the 2 x 2 matrix with columns H (x, y) and H b / |x| (-y, x) of
its projected axis x (scaled (a - b) + b / |x|), as Gran Turismo 3's. The glows are depth-tested at full visibility in the
several-view draw (race +0xA30) and weighed by the occlusion queries otherwise. Here the occlusion box is a grid of rays
against the scenery and the cars the view draws (`CarVisual::occluder`: the body's opaque triangles at its nearest level and
each wheel a closed cylinder where it stands), so a car hides the lamps behind it. ❓ The engine draws the bar halo as an ellipse
along the screen's axes (its own note), not turned with the lamp's axis. See "The picture's scale" for their strength.

## Cones and boards: `GDGT` (slot 47) and the road's gadget records

Code: `race/gadgets.*`, drawn by `course_scene.cpp`. The road file lists where they stand (RNW4
+0x44 u16 count, +0x70 -> 0x20 bytes each): `u32 kind, u32 0, f32 x, y, z, f32 a, b, c` (the
Euler angles of the shared engine's pylon records: Tsukuba's 18 cones turned by b only). The
`GDGT` block: `"GDGT"`, +0x08 u32 (0x102AD on tsukuba ❓), +0x10 u32 where the models
start (0x400 on Tsukuba, 0xC0 on the test courses' single kind), +0x1C u32 the kinds (6); from +0x20 a kind each 0xA0 bytes: u8 its number, u8 0, u8 flags (bit 0: a body
meets a car once, then no more: 0x3E3C48 sets its +0x45), u8 the hull's points (8 for the boards, 5 for the cone), f32 x3 inertia, the hull's points
from +0x10 (x, y, z, w = 1), +0x90 f32 radius, +0x94 f32 mass; then at +0x10's offset an `MDLS` of
2 x kinds models (🔎 model 2k a kind's shape, 2k + 1 its shadow, as the shared engine's pylon
sets), then its pictures. The cone (kind 5): radius 0.59 m, 15 kg. **A race on one of the road's sections** (a license
test's, a mission's: the course object's +0xB0) places the section's own records after the road's (0x395B60, from
RacePS2Base virtual 38: the section record's +0x0C u16 count, +0x1C -> the same 0x20-byte records): the gates and cones there
only for that test. Deep Forest's road has none of its own; B-3's section (2) has 25: a start gate (two posts of kind 2 and the
"Start" banner, kind 5, 4 m up), a finish gate at the goal (posts of kind 3, the "Finish" banner of kind 1) and a row of cones;
Tsukuba's sections add 13 or 14 to the road's 18. ✔ Ours places them (`Gadgets::parse` with the section; B-3's start and finish
gates by picture; the original's B-3 demonstration shows the same start gate, 34-b3-demo). The race view draws each
kind's shape where the road puts it (within 400 m). The cars knock them about (`race/gadget_bodies.*`, below). A record's
height is not where the body stands: the set-up drops it onto the road file's surface (below). Many records are placed
level above the road (Infineon's 26 at 25.83 or 20.42, over a road 1.2 to 29 m lower, Tsukuba's pit cones at 11.20 over 9.6 to
10.1, Laguna Seca's two boards at 0 over a road at -16.8 and -15.7); the program's bodies in the reference's saved
states (26-endurance `fc_pitwindow_00`, 24-arcade-grids `state_laguna_seca_ka_prerace`) sit on the road file's surface,
as ours do, within 5 mm on all 18 and 34. Their shadows (0x3E4A28, a body at a time): only while 0x621D24 is set, which
the race's course pass sets (0x33ED28 in the one-view draw, 0x340170 in the several-view draw) when `Env0` +0x10 bit 11
(0x800, scene light 0) is on and RaceOrganization +0xE0 is 0 (❓ what that is), storing `Env0` +0xAD0 (scene light 0's
vector) as their light (0x3E50E0); the car shadows' angles are not used. Model 2k + 1 is thrown along that vector onto the
road's plane under the body (0x3E4968: a projection from the plane and the negated vector, with the same w for every point,
so the vector's length and sign do not change where a point lands; no test of how glancing the light is), on the level it
stands on where that is above the road file's surface, with the projection change at 0.005 (0x49AB58). Its color factor is
(1, 1, 1, f) (0x4A60E0), f = ((+0xAB0 - +0xAB8) s + +0xAB8) t (0x3983E0) with s and t the road's two values under the body
as the set-up keeps them (0x3E29F8: x 255, held to 0..255, as bytes; read back / 255): not divided by +0x38 and not held
to 1 there. +0x38 is 2.0 on all 110 courses and +0xAB0 up to 2.0 (Tsukuba 2.0, Laguna Seca 1.8, Infineon 2.0), so f
reaches 2. ❓ How f becomes the shadow's opacity (the shadow model's vertex alpha; 0x49F0F0 hands the factor to the model
program with 255) is not read, so whether the opacity is f, f / 2 or f held at 1 is open. The body's lights are scaled by
s and t too (0x398058). Bit 11 is off on route5, paris_rally and lasvegas (no cone shadows there); +0xAD0 is of length 1 on
most courses but 0.047 on Laguna Seca, 11.3 on Infineon and 15.0 on `ss_shibuya` and `ss_times`. Prologue has the same
gate (0x37E7E0, 0x37F364).

### Cones and boards: the bodies

Gran Turismo 4's own routines (the shared engine's pylons are Gran Turismo 3's: the same impulses, another
turn and rest rule). A body (`0x3E2710` sets it from its record: kind, place, Euler angles): +0x04 the angles
a, b, c, +0x10 its place, +0x1C its velocity, +0x28 its turn rate in its own frame, +0x34 the road's plane
under it (n, d), +0x44 its kind, +0x45 a once-only kind's count after it met a car, +0x48 the road triangle,
+0x4C / +0x50 an added force and torque (none seen), +0x54 the step's impulses, +0x58 a count per hull point.
The turn matrix from the angles (0x3E24F0): rows (cb cc - sa sb sc, -ca sc, sb cc + sa sc cb), (cb sc + sa cc sb,
ca cc, sb sc - sa cc cb), (-ca sb, sa, ca cb), the body's axes in course space.

- **Set-up** (0x3E2710): at rest, hull points 0..2 counted 2 (resting), the road's plane found from 1 m above the
  record (0x3E29F8 → 0x3E5A30: the first road triangle straight down from the point, through the road's box to its
  bottom, however far; the step asks from the body's center);
  a kind with flag bit 1 stays as placed; else turned from up (0, 1, 0) onto the plane's normal (0x3E2268), the
  angles taken back from the matrix (0x3E2600), hull point 0 set on the plane.
- **Step** (0x3E2B28, every body each frame, 0x3E5040): a once-only kind that met a car counts steps and is
  removed when they pass 1.7 s; a kind with flag bit 1 never moves. A body with three hull points whose count is
  exactly 2 rests (not moved; the road and walls not met). Otherwise: the angles stepped by the turn rate
  (b' = (wx sc - wy cc) / ca, a' = -(wx cc + wy sc), c' = -(b' sa + wz)) and the turn rate by Euler's
  equations (I w' = (Iy - Iz) wy wz .. plus the torque), in stages: angles x 0.6756036 dt, then three times
  rates x 1.351207 / -1.702414 / 1.351207 dt (0x6A3960) and angles x -0.1756036 / -0.1756036 / 0.6756036 dt
  (0x8456B0, set on first use); the angles kept in 0 .. 2 pi; the place moved by the velocity, then gravity
  9.81 m/s². ✔ No damping and no cap but 0x3E3218: a turn rate over 20 rad/s about any axis is cut to a fifth
  (after a road or wall contact).
- **Walls** (0x395A38 over the box from the old to the new place → 0x3E26D0 → 0x3E44E8, the first wall met):
  a wall segment (RNW4 wall vertices, the next by +0x0C; +0x0E bit 1: skipped). Overlapping (the center within
  the kind's radius +0x90 of the segment): put at the radius on the side (ez, -ex). Else crossed this step from
  its negative side: back along the motion onto the line. Then (0x3E4708) the road impulse along the wall's
  level normal at a hull point (❓ its search starts from 0x6A396C, a NaN, so it is always point 0), and when
  the body's energy (sum I w² + m v²) rose, its velocity and turn stopped.
- **Road** (0x3E29F8 → 0x3E5A30 the triangle under it: its plane; 0x3E3748): each hull point below the plane:
  the deepest so far counts a step more, one above it counts 0; the body is lifted by the deepest depth
  (measured straight down) and gets the **impulse** 0x3E3840 there: K = 1/m + n . ((r x n_b / I) x r),
  restitution 0.25 (0 when the point moves slower than 0.9 m/s), j = -(1 + e) v_n / K (none when j < 0),
  friction 0.5 j / m against the point's sliding speed, at most all of it. ✔ The count rule seldom finds three
  counts of exactly 2 again (only the deepest point counts up), so a knocked body stays awake, all but still.
- **Cars** (0x3E3C48, not once a once-only kind met one): each car's five planes (0x3E5108 into 0x621D28,
  0x50 bytes a car: normals (0, 0.15, -1), (-1, 0.15, 0), (0, 0.15, 1), (1, 0.15, 0), (0, 1, 0) (0x6A3978) turned
  by the car's heading, through its box's corners: half width +0x494, rear +0x48C, front +0x490 of the car
  record, the top 1.5 m above its center); a car whose planes are all within the radius of the body's center,
  then the first hull point inside all five: pushed out through the nearest face (0x3E43B8), an impulse along
  that face's normal (0x3E3ED0) against the car's point velocity (its velocity and yaw rate), restitution 0.05
  for a once-only kind (flag bit 0) else 0.01, the moments of inertia x 1.5; the car feels nothing; the counts
  zeroed (awake); a contact of kind 2 (9) with the impulse reported to the car (0x350530); one car a step.
  Here the box's extents are the car's collision body's (❓ the car record's not read).

## Road: `RNW4` (slot 55)

Code: `runway.*`. All 110 roads read (`gt4tool runway-survey`). Offsets from the magic.

```
0x0C u32 flags          0x10 u32 version (4; 0 on some courses)
0x14 f32 lap length (m) 0x18 f32 start, 0x1C f32 goal: distances along the course
0x20 f32 x3 bounds min  0x2C f32 x3 bounds max
0x38 u16 checkpoint lists   0x58 u32 -> the lists
0x3A u16 grid places        0x5C u32 -> {f32 x, y, z, heading (radians)}
0x3C u16 checkpoints        0x60 u32 -> 0x28 bytes: left, middle, right (f32 x3 each), f32 distance
                                         (a point's y is not the road's height: Tsukuba's are 0 to 4.2
                                         where its road lies at 9.2 to 15.5)
0x3E u16 checkpoint lookups 0x64 u32 -> u16[]
0x40 u16 lamps              0x68 u32 -> 0x20 bytes each (below)
0x42 u16 lamp numbers       0x6C u32 -> s16[]; 0x50 u16 the numbers in a list
0x44 u16 gadgets            0x70 u32 -> 0x20 bytes each
0x46 u16 vertices           0x74 u32 -> 0x10 bytes: f32 x, y, z, s16, u8, u8
0x48 u16 triangles          0x78 u32 -> 0x0C bytes: u16 x3 vertices, u8, u8 kind, u32 its walls (below)
0x4A u16 clusters           0x7C u32 -> 0x10 bytes: u16 triangles, u16 lookup count, u16 lookup
                                         first, u16 0, u32 -> u16 triangle numbers[]
0x4C u16 tree depth         0x80 u32 -> the tree
0x4E u16 wall vertices      0x84 u32 -> 0x10 bytes: f32 x, y, z, u32 tag
0x88 u32 wall lookups       0x8C u32 -> s16[]: wall vertex numbers, in runs the triangles name
0x52 u16 pit stops          0x90 u32 -> as grid places (the pit's stands: the air hoses hang there, pit_scene.md)
0x54 u16 sections           0x9C u32 -> the sections, 0x20 bytes each: f32 start, f32 goal (distances along
                                         the course), then u16 ❓, u16 (a count of 1 on these) and three
                                         pointers: +0x18 -> the section's own start places, as a grid place
                                         {f32 x, y, z, heading}
```

- **A triangle's surface**: its byte +0x06, bits 0-4, is the material (US disc, all courses:
  0 on 57% of the triangles, the tarmac; 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12 the rest; 2, 3, 4
  and 6 are the soft ones, sand and grass, by the program's table). Its byte +0x07 is a set of
  flags: bit 0 the pit lane, bit 1 wet (the wheel is then on the material's wet variant:
  [specs/physics.md](../specs/physics.md) "The ground"), bit 2 the stopping box on license tests,
  bit 5 fallen leaves that a sliding wheel throws up ("The sparks and the leaves" there). ❓ Bits 3 and 4. Triangles are wound so
  that (b - a) x (c - a) points up.
- **A vertex's +0x0C** is -1 on the 101 roads without lamps; on the lamps' roads, where its lamp list begins (below).
- **A vertex's bytes** +0x0E / 255 and +0x0F (bits 0-6) / 127 are **the light on the road**, the sun's and the sky's: the
  road query interpolates them across the triangle (1 and 1 in the open, 0 under a roof). They scale the lights of a car on
  it ("The light on a car" above) and the shadow the light throws. 0x38E7F8; `Runway::light_at`, `race/car_light.*`. (Here: at
  the car's place; the program's value for a car with a driver's record ❓ a stored one.)
- On dry daytime courses, Full lighting also uses the sun byte for the extra road highlight. `CourseScene::apply_road_sun`
  builds the shared engine's height-checked map on the first eligible view. Desktop and mobile builds allow 128 MiB and 8192
  texels per side, enough for one metre per texel at the Nürburgring. Larger custom circuits can use up to four
  metres per texel to fit. The track colours already include the scenery shadows.
- **The lamps of the night's courses** (lasvegas, paris_rally, route5, route5_club and their reverses, ss_fremont,
  ss_shibuya: +0x40 u16 lamps, +0x68 -> 0x20 bytes each: u32 kind (a car-light record of Env0, 0xD0 + 0x80 x kind), f32 x3 its
  axis, f32 x3 its place, f32 1 (0: the place is a direction)). A vertex's +0x0C (s16, >= 0) is where its list begins in the
  numbers at +0x6C (+0x42 of them), +0x50 (6) to a list. A car takes the list of its triangle's first vertex: each lamp's
  strength 1 / (c0 + c1 r + c2 r²), times cos^exponent inside its cone, 0 outside; the four strongest light it (ambient,
  diffuse and specular times the strength), the Env0's global ambient with them. 0x38E7F8, 0x3E6C60. ✔ By eye: Special Stage
  Route 5's tunnel (`route5_night_chase`). Each throws a shadow (0x38F168), and up to six are drawn into the cars' reflection picture ("The lamps' highlights in the
  cars' reflection picture", above).
- **The tree** finds the triangles under a point. It is a full binary tree of the given depth
  stored one byte per node, depth first with the left subtree before the right: bits 0-5 a
  place p, bits 6-7 the axis (0 x, 1 y, 2 z). A node splits its box (the root's is the bounds)
  at min + (max - min)(p + 0.5) / 64; the leaves, left to right, are the clusters, each a list
  of triangles. Checked on every course: a triangle's centre leads to a cluster that lists it.
  The bounds (+0x20, +0x2C) are the vertices' own on all 110 roads.
  Where the tree splits by height, `Runway::height_at` checks every level in the ground cell
  and takes the highest surface below or at the query limit. At Mid-Field Raceway, around
  1,635 m into the lap, the sunlit approach to the tunnel crosses a shaded road about 23 m below.
- **How the trees are made** (measured on the US disc's 110 roads; `runway_build.*` `rnw4_tree`): a node holds the
  triangles whose bounding box reaches into its box. Its axis is the one along which those triangles' bounding boxes
  reach furthest (z, then y, then x when two reach as far; y is chosen at 64 nodes, on capri, midfield, route5 and their
  reverses); the
  triangles are put in order of their centres (the mean of the corners) along it, and the place is the 64th of the box
  below the middle of the centres, floor((m - min) / (max - min) x 64) held to 0..63, m the mean of the two middle
  centres, each first held inside the box. A triangle goes left when its least value along the axis lies below the
  split, right when its greatest lies at or above it (both when it straddles it), in the order the node put them, so a
  cluster lists its triangles by their centres along its last split. The depth is the least that leaves 30 triangles a
  cluster or fewer on average (the clusters' lists' lengths summed over their number: 19.0 to 30.0 on the disc, one
  level less 30.1 to 49.0). These rules, in double precision, give 92 of the 110 trees byte for byte (the others differ
  at 1 to 19 nodes, a split's place one 64th apart where the middle falls almost on a 64th, as single-precision
  sums would place it); 86 roads come out byte for byte with their clusters, the rest have ties among equal centres in
  another order, or the few clusters about those nodes.
- **The clusters' checkpoint lists** (cluster +0x02 count, +0x04 first, into the checkpoint lookups at +0x64) are the
  checkpoints whose stretch to the next one the distance along the course (`RoadGround::course_distance`, 0x3955E8)
  tries for a point in the cluster. The lookups start with every checkpoint in order (0, 1, ... n - 1), so a list of
  consecutive checkpoints is a run of them; the lists that are not (crossings, the lap's end) follow. Every stretch
  that one of the cluster's triangles overlaps seen from above is in the cluster's list, with more: often the stretches
  before and after and, where roads cross or run side by side, others (524 of Tsukuba's 1,024 lists hold more than the
  stretches their triangles overlap); ❓ the rule that gives exactly the disc's lists.
- **The section's layout** (all 110 roads): the header, then the tables in an order of their own per course, the float
  lists, start places, checkpoints, checkpoint lookups, gadgets, lamps and lamp numbers in various orders, then always
  the vertices, the triangles right after them, the tree right after those, the clusters 16-aligned (the table, then each
  cluster's triangle numbers in cluster order, one after the other), the wall vertices 16-aligned, the wall lookups, the
  pit stops and the sections (one road, ❓, puts the wall vertices and lookups after the sections). +0x08 is where the
  data ends (the section's size less its padding, which reaches 112 bytes). The words at +0x94 and +0x98 are small
  numbers, not offsets ❓. A section record's words +0x10..+0x1C are offsets into the section (to its places).
- **Walls** are closed chains of the wall vertices in order. A chain's first vertex has its
  length in the tag's low 16 bits, and its last vertex minus the length there (all 369 chains of the US disc), as in
  Gran Turismo 3's wall points, whose collision step reads these records as they are (the tag's high half its flags:
  bit 0 a corner vertex, bit 1 a sensor edge; 0 on 163,832 vertices of the US disc, 1 on 2,887). **The wall lookups** are the wall vertices near each triangle: a triangle's +0x08 holds its run of them, the
  first in bits 0-23, the count in bits 24-31 (0: none; 1,107,861 of the US disc's 1,630,614 triangles have one), and the
  collision step tests the walls that start at those vertices (0x3E6A58, `sim/collide.cpp`).
- **The wall lookups' rule** (`rnw4_triangle_walls`, `rnw4_wall_lookups`; measured on the US disc): a triangle lists
  wall vertex k when the wall from k to the chain's next vertex comes within 8 m of the triangle seen from above (its
  edges included), in ascending order: the same set for 99.29% of the 1,630,614 triangles. The table starts with every
  wall vertex in order (0, 1, ... n - 1; all 110 roads), so a run of consecutive vertices is found there; the other lists
  follow, each found where the table holds it already or added at its end (the disc's tables come out this way on 5
  roads, 82% of the runs at their places). A changed wall remakes the lists of the triangles within reach of the
  segments that moved, came or went; the others keep their runs (renumbered with their vertices).
- **The checkpoints' rules**: a checkpoint's middle is the mean of its ends, rounded once from double precision (all
  12,519 of the US disc); its distance is the previous one's plus the 3D distance between their middles (within 2 mm),
  from the checkpoint that had a distance before (or the first); the lap (+0x14) is the sum round the ring of middles on
  a course whose lap is that sum (within 1%), and stays the given one on the others (the gymkhanas, `fisco_slalom`,
  `lasvegas` and `ss_louisburg`, whose length is about half of it). With a new lap, the start and goal (+0x18, +0x1C),
  the float lists' values and the sections' start and goal keep their share of the lap: the first float list holds the
  split points, which put a car at the start on lap 0 only behind every one of them and behind the lap's half
  (`race::start_crossings`).
- **Checkpoints** are gates across the whole course, wider than the road (37 m on Tsukuba, up
  to 140 m on the Circuit de la Sarthe, with the pit lane and whatever lies beside the road
  inside), so their middles are not the road's middle. Their heights are not the road's
  (Tsukuba's are 0 .. 4 where the road is at 9 .. 15). The list starts mid-lap: the distances
  rise along it and fall back once, at the lap's end. Left and right are as a driver sees
  them: up x (right - left) points along the course.
- **The start grid**: most courses have 6 places that stand on the road; some list places
  that do not (❓ the sections name the places a layout uses). A place's heading h gives the
  direction (sin h, cos h) in (x, z). Its height is only rough on some courses (Laguna Seca's
  places are at 0 where the road is at -21): the road under it is found from above.

## The drivers' file: `crs/<name>.ad`

Code: `ai_line.*`; what the race does with it: [specs/ai.md](../specs/ai.md). One per course (110
on the US disc, `gt4tool ai <disc> survey`). A table of 32 u32 section offsets (slot 0 is 0, slot
1 starts right after the table at 0x80), slots 1 to 5 used:

- **Slot 1, the lines.** Usually "ADLN": +0x0C u32 the size, +0x14 u32 the line count (8), +0x18
  u32 the offset of the table of line offsets (from the magic; 0: no line). A line is a 0x40-byte
  header (u32 the point count, the rest 0) and its points, 0x40 bytes each:

  ```
  +0x00 u8 kind          0 a straight to the next point, 1 an arc
  +0x01 s8               the braking distance's adjustment, percent
  +0x02 s8               the arc's speed adjustment, km/h; -128 on 247 points: passed over
  +0x03 u8               0
  +0x04 f32 x, +0x08 f32 y   the place (the simulation's frame turned half round: (-x, -y) there)
  +0x0C f32              0 (the race writes the road's height)
  +0x10 u16              0xFFFF on all but 4 points (the race writes the surface at +0x12)
  +0x14 f32              0 (the race writes the distance along the course)
  +0x18 f32 radius       the arc's signed radius, metres (> 0 turns left); 0 on a straight
  +0x1C .. +0x23         0 (the race writes the slope and the bank)
  +0x24 f32 heading      radians, the direction (-sin h, cos h)
  +0x28 .. +0x3F         0 (the race's run-time words)
  ```

  17 files have the older layout of Gran Turismo 3's line section instead (+0x04 u32 8, then
  eight line offsets at +0x08, lines of a u32 count and 0x28-byte points: the kind and the two
  adjustments in the first word, x and y in 1/4096 m, the segment, the radius in 1/4096 m, the
  heading in the low half of the last word in 1/4096 of a turn). ✔ 14 of them (the special
  stages `ss_*` and `testcourse_100m`) carry the same line section, which does not lie on their
  roads; the other three are the gymkhanas' spirals'.
  **The lines' rules** (`runway_layout.*`, measured on the US disc's 93 ADLN files): a point's heading is the direction
  the line arrives at it: after a straight the chord from the point before (98.2% within 0.001 rad), after an arc its
  start heading mirrored about the chord (100%); the arc's radius is chord / (2 sin(half its turn)), signed by the turn
  (the 90th percentile within 1 mm, the sign at 100%). A point on the one before it has no heading (NaN, 0xFFC00000:
  Sarthe's pit line). The first point of a line that does not close takes the chord to the next point. The section:
  the header, the table of 8 line offsets at 0x30, the lines one after the other from 0x50, the section padded to 0x80
  ahead of the driver sets.
- **Slots 2 to 5, the driver sets**, 0x80 bytes each (only the first 0x30 used), one per
  driveline class. ✔ All 110 files have all four; the bytes are in [specs/ai.md](../specs/ai.md)
  §3.1.

Line roles and counts: [specs/ai.md](../specs/ai.md) §2.1. Every course has line 6, the main line.

## The license tests' lines: `crs/bestline/`

Model sets (`MDLS`), one per test of the B and A licenses, named as the test's event (`usl0b0001` ..: the
US disc's 128 are the regions jp, kr, uk, us x l0a, l0b x 16; the Japanese and Traditional Chinese discs have jp
alone, the Chinese one cn too): the driving line drawn on the road in the
license tests (the race view's step 5 above). Not used by the drivers.

The license race loads its test's (0x3BCAE0, into the course object's +0x18) and the race view draws all its models after the
scenery while the course object's +0xB4 is on (RacePS2Base::vf110, 0x3403B8); the mirror has its own scenery draw and no line.
Every start of the race, a replay's too, sets the switch to the race information's +0xF0 (RaceLicense::vf38 0x3BC208 →
0x33CE70): 1 in a demonstration watched from the test's page (0x11D270) and in a recording played from the title (0x10BBB0), else
0, the run behind the page (0x11D1B8) included. The best line's button (R3) turns it over in the race's step (0x33C5B0). Ours:
`CourseScene::load_driving_line`, the race screen's `start_driving_line` (a saved test's run played in the Replay Theater starts
without it); the button does nothing in a replay of the run just driven.
