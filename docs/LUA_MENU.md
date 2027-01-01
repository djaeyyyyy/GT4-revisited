# GT4 menu hooks for Lua mods

See the [overlay API](../engine/gt3r/docs/OVERLAYS.md) for installation, permissions and script limits.

## GT Auto options (GT4, experimental)

Use API 2, `type = hud` and `gtauto = on` in `[extension]`. Define both functions below. They run only on GT Auto's
page in offline Gran Turismo mode, including custom campaigns. Each swap uses the current career's garage and credits.
GT Auto hides these services while a championship is in progress, including between rounds. The HUD callback is optional.

`on_gtauto_items()` returns a list of up to eight buttons. GT Auto shows one or two services directly on the page.
With three or more across all approved mods, **Additional Services** opens a scrolling list. Each row
shows the service label and the mod ID. The selected service's help text appears below the list.
Cancel returns to GT Auto without calling the selection hook.

Each entry has these fields.

| Field | Meaning |
| --- | --- |
| `id` | Required. 1 to 32 characters from `a-z`, `0-9`, `_` and `-`, once in each mod. |
| `label` | Required. Up to 32 characters. |
| `tooltip`, `icon` | A help line and one of the mod's `[images]`. |

`on_gtauto_select(id, garage)` runs when the player presses one. `garage` has the current car's label in `car`, its name in
`car_name`, the player's `credits` and `has_car(label)`, which tells whether a car exists. Return nil to do nothing, or a
table with a `message` to show or a car to offer:

| Field | Meaning |
| --- | --- |
| `replace_car` | The new car's label. |
| `cost` | Credits, 0 to 100,000,000. Defaults to 0. |
| `paint` | The new car's paint number, from 0. |
| `title`, `working_message` | One of the mod's `[images]` and a help line for the workshop scene. |
| `done_message` | A notice once the car is ready. |

The script never changes the game itself, and it cannot add to the question. The game always shows both cars and the price, and
says that parts, settings and mileage are not kept. It then plays the oil change's scene and loads the new car. Once
that car is on the screen, the game takes the credits, replaces the car and saves in one step. If either car does not
appear in about ten seconds, or the save fails, the player goes back to GT Auto with a notice. Nothing is charged or changed.

The new car starts with standard parts and no mileage.

A confirmed swap is permanent. GT4 retains only the replacement. If its mod is absent, its slot remains reserved until the mod returns.
