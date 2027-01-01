# Painting and baking a mod car for GT4

Look at a stock Golf IV GTI's door. A broad strip of light runs below the windows,
the lower door falls into shadow and a fine bright edge picks out the sill. Much of
that sheen is already in the texture. As you drive, GT4 adds lighting and moving
reflections over it.

**Baking** means saving shading into a texture. For a first car, aim to make the
shape of the doors and fenders readable even when you look at the texture by itself.

## Look at the stock textures

With your own US GT4 v1.01 disc image, run these commands from the folder containing
the image, substituting its filename for `game.iso`:

```sh
gt4tool textures game.iso golf car/menu/vw__0001
gt4tool textures game.iso beetle car/menu/vw__0011
gt4tool textures game.iso vantage car/menu/asmt0002
```

In each output folder, open the PNG under the indicated path. The last part
of the filename is a texture key. These three side views are all 512 × 128 pixels.

| Car | PNG path | What to look for |
|---|---|---|
| Golf IV GTI '01 | `golf/car/menu/vw__0001/paint00/set0-15-*.png` | The soft gray gradient across both doors continues behind the side molding. |
| New Beetle 2.0 '00 | `beetle/car/menu/vw__0011/paint02/set0-15-*.png` | The light band bends up and over each rounded wheel arch. |
| V8 Vantage '99 | `vantage/car/menu/asmt0002/paint04/set0-25-*.png` | A narrower highlight follows the shoulder crease. Small bright edges define the side vents. |

The Golf is a useful model for selectable paint. Search its `textures.txt` for
`set0-15`. All 14 paints share the same key for this gray image. You can use
the same idea on a mod car by letting the chosen `[paints]` color tint one
shaded texture.

## Bake a paint texture in Blender

1. **Prepare a copy of the body.** Unwrap the painted panels onto one UV map
   so each has its own space on the image. Leave a margin between pieces.
   Keep the mirrors, handles and trim in place so they can shade the body.
2. **Light the broad surfaces.** In Cycles, give the panels a temporary white
   diffuse material. Place a large white area light above and to one side of
   the car. Add a second light on the other side. Adjust them until both
   shoulders catch the light and the lower doors are a little darker.
3. **Save the studio lighting.** In the Shader Editor, add an Image Texture
   node with a new blank image. Leave the node selected and unconnected.
   Select the body and open **Render Properties → Bake**. Choose **Diffuse**,
   enable **Direct** and **Indirect**, turn off **Color**, then bake and save
   the image. This gives you a starting gradient.
4. **Add the small shadows.** Select a second blank Image Texture node and
   bake **Ambient Occlusion** (AO). Save it separately. AO picks out recesses
   around handles and under mirrors. It does little for a wide, smooth door.
5. **Refine the sheen.** In an image editor, put the AO over the studio bake
   as a Multiply layer. Start at low opacity. Use a soft brush to carry the
   light band across panel seams and around the arches. Use thinner strokes
   for sharp edges like the sill. Leave out reflected scenery and sharp sun
   glints, which would stay fixed as the car turns.
6. **Make it tintable.** Keep the result grayscale. White shows the selected
   paint at full strength and gray darkens it. Restore the body material,
   name it `body_paint` and connect the finished PNG to **Base Color**.
   Export a binary glTF (`.glb`) with the PNG embedded and the same UV map.
   GT4 Revisited reads this shading from the base color texture. A separate
   AO map won't show up on the body.

For the grille, trim, badges, interior and lamp housings, multiply the shading
over the original colored textures. Use close-up photos for the lens ribs,
reflectors and dividers inside headlights and tail lights. Check the rear
lamps both with and without the brakes applied.

## Tune the paint in the car INI

For a softer highlight, try this optional community preset in the car's
INI after baking. It works on a custom GLB body in both menus and races.

```ini
[material.paint]
ambient = 0.82
diffuse = 0.82
specular = 0.48
shininess = 8
```

The section matches any material with `paint` in its name, including
`body_paint`. If yours is named `body`, use `[material.body]`. Matching
ignores case. If several sections match, only the longest match applies.

For ordinary GLB paint, GT4 Revisited starts with ambient, diffuse and
specular at 1, shininess at 8 and reflection near 0.5. The example keeps
the same highlight width and leaves the reflection weight alone. Remove
the section to restore the original finish.

- If the whole panel looks washed out, lower `ambient` in shade or
  `diffuse` in direct light.
- If the moving bright spot is too strong, lower `specular`. For a tighter
  spot, try `shininess = 16`.
- If reflected scenery hides the paint, try `reflection = 0.35` in the same
  section. The range is 0 to 1. Copying a value of 1 from a GT3 example
  would roughly double GT4's usual paint reflection weight.

## Check the result

Preview the texture without lighting in Blender. If the door looks flat,
work on the broad gradient first. If the handle recess looks like a black
hole, reduce the AO layer. Restore the lit material before exporting.

In the showroom, try a light paint and a dark one. Watch the car turn, then
compare it with a stock car on the same course. The soft bands should follow
the body lines while reflections move across them. If a bright stripe looks
stuck to the door, soften its edges and reduce its contrast.
