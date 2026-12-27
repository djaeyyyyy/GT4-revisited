# Wheel packs

A wheel pack is a mod that adds rims to GT Auto's wheel shop. Each wheel is a text file in the mod's `wheels/` folder,
in the shared engine's format ([Adding wheels](../engine/gt3r/docs/MODDING.md#adding-wheels)), so the same pack works
in GT3 Revisited too. Install a zipped pack with **Settings → Mods → Install a mod**, or put its folder in `mods/` in
the data folder.

```text
my_wheels/
  mod.ini
  wheels/
    mesh_racer.ini
    deep_dish.ini
  models/
    mesh_racer.glb
    deep_dish_menu
    deep_dish_race
  pictures/
    mesh_racer.png
    my_brand.png
```

`mod.ini` names the pack:

```ini
[mod]
name = My Wheels
version = 1.0
author = you
```

Each file in `wheels/` is one wheel. Paths are relative to the mod folder.

```ini
; wheels/mesh_racer.ini
[wheel]
label = mesh_racer                ; optional: the file name without .ini
brand = My Wheel Studio           ; the shop maker it is sold under
model = models/mesh_racer.glb     ; the rim
picture = pictures/mesh_racer.png ; its tile in the shop

[brand]
logo = pictures/my_brand.png      ; a new maker's button on the makers' page
```

## Where the wheel is sold

Every mod wheel costs Cr. 500, as the disc's do.

- **A maker of the disc.** A `brand` that names one of the shop's wheel makers (Bridgestone, BBS, Dunlop, Enkei,
  Falken, OZ, RAYS, Speedline, Yokohama) puts the wheel on that maker's list.
- **A maker of its own.** Any other brand adds a button after the disc's makers on the makers' page. The button
  shows the `[brand]` logo, drawn at 178 × 58, or else the brand's name in the menu font. With more makers than fit,
  the page scrolls.
- **Not for sale.** `for_sale = no` keeps a wheel out of the shop, for a mod car that wears it (`[model] wheel` in
  the car's file). Such a wheel needs no brand.

The shop's tile is the mod's `picture` (a transparent PNG; the shop's own tiles are 52 × 52), else the disc rim's
own tile, else one the game draws from the rim's face.

## The label

The label names the wheel in saves and replays: up to 32 lowercase letters, digits and underscores. A save keeps a
fitted wheel by a code made from its label, so keep the label the same from one release to the next. A label that is
one of the disc's wheels is not loaded (`build/gt4r <iso> --browse wheel/` lists them). When two enabled mods give
the same label, the one with the higher priority is used.

With the mod off or removed, a car fitted with its wheel shows its own wheels. Turning the mod back on brings the
wheel back.

## The rim

`model` gives the rim for both the showroom and races. `menu` and `race` give each its own, for example a simpler rim
on track; any one of the three is enough. A rim is one of:

- **A rim of the disc**, `model = disc:<rim>`: the disc's `wheel/menu/<rim>` and `wheel/lod/<rim>`. The pack then
  needs no model files.
- **A Gran Turismo 4 wheel model (MDLS)**, the format of the disc's `wheel/menu/` and `wheel/lod/` files. The game
  tells it apart from glTF by its contents, so any file name works.
- **A binary glTF rim (`.glb`)**, made as the engine's [rim model](../engine/gt3r/docs/MODDING.md#the-rim-model)
  section says: about one unit of radius, the axle along X, the outer face on x = 0 facing +X, textures embedded as
  PNG. The game sizes it to each car and supplies the tire. Only a glTF rim can be reshaped with `[shape]` (depth,
  dish and lip; see [Reshaping a rim](../engine/gt3r/docs/MODDING.md#reshaping-a-rim)).
  A file without the node names of [Different rims per axle or per wheel](#different-rims-per-axle-or-per-wheel) is one
  rim for all four wheels: the right wheels show it mirrored.

A wheel is not loaded when its model is missing or in neither format, its label is one of the disc's, or it has a
`[shape]` on a disc or MDLS rim.

### Different rims per axle or per wheel

One `.glb` can hold a rim per axle or per wheel, told apart by the names of its nodes:

| Node name starts with | The node's meshes are |
|---|---|
| `fl`, `fr`, `rl`, `rr`, or `front_left`, `front_right`, `rear_left`, `rear_right` (also `front_l`, `rear_r`, ...) | that wheel's rim |
| `front` or `rear` as the whole name, or after `wheel` (`wheel_front`, `wheel_rear_lip`) | that axle's rim |

- Each name may follow `wheel` and is read in any case with any separator: `wheel_fl`, `Wheel FL`, `wheel.rear.right.lip`
  and `rear-l` all count. Only the start of a name counts: `rim_front` and a material's `..._STYLE1_FL` do not.
  `front` or `rear` followed by another word is a part of a single rim, not an axle: `front_face` and `rear_barrel`
  stay one rim, while `wheel_front_face` is the front axle's.
- A node without such a name takes the name of the nearest node above it that has one, so a named empty node can hold
  the rim's parts. Meshes under no such name are the unnamed rim.
- Each rim is made as a single rim is: about one unit of radius, centered on the origin, the axle along X, the outer
  face on x = 0 facing +X. The nodes' own transforms are kept, so the rims overlap in the file; a rim moved aside (four
  rims laid out next to each other) is drawn that far from its hub.
- The game turns a right wheel's rim half a turn about the vertical axis so that its outer face looks out. A rim named
  for a right wheel (`fr`, `rr`, `front_right`, `rear_right`) is drawn as made, so it is modelled as that wheel's outer
  face looks, facing +X like the left ones. Every other rim drawn on the right is first mirrored front to back.
- A wheel without its own rim takes, in this order: its axle's rim (mirrored on the right); the rim of the other wheel
  on its axle, mirrored; the unnamed rim (mirrored on the right); the other axle's rims as they are drawn there.
- `[shape]` reshapes each rim on its own. The tire, the size and the turning rim (`race_blur`, which may be split the
  same way or be one rim) work as for a single rim.

## A car's stock wheels

The Car database's **Export wheels to shop** button (Select) needs no pack. It puts the shown car's stock rim into
this disc's wheel shop under the car's maker, named after the car, as the mod `mods/wheels_<disc>/`. The button then
reads **Remove wheels from shop**. The files it writes are ordinary wheel files (`model = disc:<rim>`), and they make
a starting point for a pack.

## Before publishing

Buy the wheel in the shop, fit it to a car, and check it in the showroom and on track. Save, reload, and check that
the car still wears it. Share only your own models and pictures; a pack that uses the disc's rims needs nothing but
its text files.
