# Playing GT4 Revisited

This guide uses the US version of Gran Turismo 4. The same startup steps apply to the other
[supported discs](../README.md#discs), including Gran Turismo 4 Prologue.

On the European disc, choose English, French, German, Italian or Spanish when starting a new game.
This choice also sets the units. An existing save restores your language. To change it, open *Options > Language*.

The Online Public Test starts with all cars and 110,000,000 credits. It has a separate save.
Choose *Online* on the title screen to open Online Battle. Course previews use still pictures.
The menus omit demo replays, license demonstrations, two-player races and LAN battles.

## Gran Turismo 4 Spec II

Gran Turismo 4 Spec II was originally created by TheAdmiester and the Spec II Mod contributors.
To play Spec II 1.10, apply the Spec II patch to your own image of the Online Public Test.
GT4 Revisited includes neither the disc image nor the patch. The first time you open Spec II,
read the notice and choose *I agree*. You can find the credits and issue tracker in *Settings > Disc & saves*.

Spec II in GT4 Revisited is an independent implementation of the game, not an emulator.
It runs an adaptation of the original mod, not the original code on the disc.
If you encounter a bug while playing Spec II in GT4 Revisited, please report it to
[matt-pulsipher/GT4-Revisited](https://github.com/matt-pulsipher/GT4-revisited/issues) on GitHub.
Please do not send these reports to TheAdmiester or the Spec II maintainers.

GT4 Revisited intentionally restores the driver in the Jay Leno Tank Car '03 using
[the driver on your Spec II disc](formats/spec_ii.md#assets). The steering wheel turns with the driver's
hands, and the gear lever moves between forward and reverse.

Spec II and the Online Public Test share a disc ID. GT4 Revisited keeps Spec II data under
`spec-ii/` in your save folder so the two games have separate saves, options, replays and photos.

In *Options → Monitor*, adjust *Zoom* or *Distance* to change the field of view. Higher values narrow
the view, most noticeably in the bumper and chase cameras. *Distance* measures how far you sit from the
screen in millimeters. For the display's aspect ratio and resolution, use *Options → Screen*.

Press Start on the Gran Turismo Mode map to open *Spec II Settings*. In *Online battle*, each
player keeps their own camera views, *Loose Chase Camera* setting, gauge mode and transmission volume.
The lobby also reads the saved settings for oversteer ASM, understeer ASM and traction control.

Choose *Driving assists* under *Your car* to set each assist separately. *Default* follows Spec II.
If Spec II leaves an assist to the car, an existing online *Off* setting still applies. Choose *Car setup*
to use the car's own level, *On* for level 1 or *Off* to disable it. The lobby remembers these choices
for Spec II online races and leaves your garage car and save alone. You can use these assists in a
*Stock settings only* lobby. Other tuning changes still count.

## Starting

1. Start `gt4r` and choose *Open disc image* (Enter or Cross). Select a Gran Turismo 4 or Gran Turismo 4
   Prologue ISO or CHD. On a computer you can also drop the file on the window. Android and iOS use the
   system file picker. The app reads the image in place, so keep the file and its drive available.
   You can reopen a recent disc from the list. If the file moved, select it again at its new location.
   If the app reports missing disc data, make a new image from your disc.

   On Vulkan and Metal, let **Building shaders** finish to avoid pauses during a race. The game prepares
   the 3D pipelines and enabled effects up front, including ray tracing when selected with Full lighting.
   **Skip** opens the game early. You may see temporary shadow maps or a brief pause when a car or
   course first needs a pipeline that is still compiling.
2. Follow the prompts to create a save and enter your name. Press any button to skip the opening movie.
   The app remembers your last disc. To choose one on the command line, run `gt4r <disc image>`.
3. By default, the app stores saves, options and replays in its data folder. On macOS, open
   `~/Library/Application Support/GT4Revisited/GT4Revisited/`. On iOS, open *Files > On My iPhone > GT4 Revisited*.
   With *Options > Miscellaneous > Autosave* enabled, the game saves after races and purchases.

   For a portable installation, place `portable.ini` next to the program. On macOS, put the file in
   the folder containing `gt4r.app`. Editing the app bundle would invalidate its signature.
   You can also set `GT4R_DATA_DIR` to choose another data folder. A launcher can set
   `RECOMPLAUNCHER_DATA`, which takes precedence over `portable.ini`.

   Open **Saved games** from the home screen, *Save Game* from the title screen or *Save* and *Load*
   in Prologue. You can load, create or delete saves. If a campaign is installed, **New game** lets you
   choose **Original GT Mode** or a [campaign](#gt-mode-campaigns). At the hub, choose **Edit**
   on a slot to open the [save editor](SAVE_EDITOR.md). Keep the matching campaign and its
   required packs enabled. PS2 card import and export are for original games.

   **Before updating**, finish any suspended race in the build that saved it. The career on your memory card carries
   over separately. If the home screen lists a *Suspended race* from an earlier format, you can check its details
   there. Opening the list leaves the race and your career untouched. Starting a new manual suspension asks before
   replacing the old one.

4. GT4 Revisited's own menu, the home screen, is underneath the game: press **Select** on the title (on a keyboard Tab),
   or click or tap the **GT4R menu** button beside it. The button and Select do the same on Gran Turismo mode's map (with
   Gran Turismo 4 Spec II only the button: Select opens its Quick Menu there). Leaving
   saves the game first, as it saves itself (Options, Miscellaneous, Autosave). (On Prologue's board, while a sign has the
   focus Select is the board's and the button is hidden. Triangle first goes back to its menu.) On a touch screen,
   **GT4R menu** has a larger target and stays clear of the on-screen controls. With a controller or keyboard it uses
   the game's button style and shows the binding for Select where available. Select on the map means the map's own
   button code can't be entered. The one on the Driving
   Missions page does the same (10,000,000 credits once more than 365 days have passed): Select, R2, Select, R2, L1, L2, L2,
   Select, L1, R1, Select, R1, Select.

   The Revisited home screen opens on *Play*. The left column holds *Quick race*, *Car database*
   and, when available, *Resume race*, *Online battle*, *Event creator* and *Campaign creator*. The right column holds
   *Settings*, *Controls*, *Mods*, *Saved games*, *Save editor* and *Developer tools*. To switch
   discs, choose the disc in the header. With a controller, move up from the first row to reach it.
   *Developer tools* includes viewers for cars, courses, menu pages and files. Use *Drive* to set up
   a race or *Show resolution with FPS* to add the current 3D resolution to the frame rate counter.
   Set *Settings > Disc & saves > Start screen* to *Home screen* to open this page at launch.

   On a touch screen, tap a row directly. Swipe a list to scroll, tap to stop it, or use a mouse
   wheel over the pane you want to move. Drag a slider sideways to adjust it. Choose **…** to see
   secondary actions, such as adding a binding. Choose **Back** in the header or right-click to
   return. The Revisited menus use the full landscape window and show the current keyboard or
   controller prompts when you use those devices.

   The game's pages take them too (ours, [formats/menu.md](formats/menu.md) "Mouse and touch"): a tap or click on an item
   moves the focus there and a second one chooses it (a mouse's hover focuses, so one click chooses); a list or a row of
   cars or courses follows a drag or the wheel, a scroll box's arrows step it, Gran Turismo mode's map follows a drag;
   the right button goes back, and a tap on a page with nothing to choose (the opening movie) is Start.
   In Spec II, move the right stick up or down (Page Up or Page Down on a keyboard) to zoom in or out on a showroom car.
   You can also scroll the wheel over the car or spread and pinch two fingers there. The view stays at that zoom until
   you move the stick or leave the page. Scrolling over the thumbnails still changes cars.
5. The *Car database* lists the cars on the loaded disc. *Search* (L2 or F) matches the maker,
   model or year. Choose the current sort field (Square or S) to change the field or reverse the
   order. Use L1 and R1 or Page Up and Page Down to jump ten cars.
   The list and details scroll separately. Up and down select a car, left and right change tabs,
   Cross enters the details and Triangle returns to the list. *Index* shows two columns of cars.
   On narrow screens the list opens a separate detail page with *Prev*, *Next* and *List*.

   *Specs* groups the disc's figures by system. *Power* charts power and torque. *Rated* is
   the dealer's figure. The chart shows the stock engine's output, which can differ from that
   rating. *Parts* lists tune shop upgrades and prices. *Events* shows which events the stock car can enter and which
   rules it breaks. Prologue has the first two tabs. Open *Export* for *Export car* (Start)
   and *Export wheels to shop* (Select) when available.
6. The *Save editor* changes a saved game: credits and the day, the garage (any car of the game, its paint, parts and
   settings), licenses, events, missions, prize cars, records, what Arcade mode has open. Nothing is written until you
   save, and the save as it was is kept in the save folder's `backups/` first. It also opens PlayStation 2 memory card
   images. [SAVE_EDITOR.md](SAVE_EDITOR.md).
7. *Quick race* races any event of the game with any car, with nothing to unlock and nothing saved to your game: every race
   of Gran Turismo mode's event lists (a championship's races one at a time), mod events' single races, the license tests
   (the test, or a free run on its course), the missions, and Arcade's single race on any course with Arcade's difficulty and laps. Choose the event,
   then the car (by maker or every car by name) and its color, the gearbox, **Tire wear** (`Default`, `1x`, `2x` or
   `4x`), **Fuel usage** (`Default`, `1x`, `2x` or `4x`), the event's opponents or none (you race alone, with the race's own rules: its fuel, tire wear and pit stops), and Start: the race runs with the game's own
   pages before and after it, and Exit there comes back to Quick race. `Default` keeps the race's own rule (including a mod event's
   `tire_wear_scale` and `fuel_usage_scale`); a numeric choice forces wear or fuel use on for eligible races and scales its rate.
   Dirt, snow and courses without pits stay without wear or fuel use under every choice. The event's entry rules are not asked for, and every
   license is held (an event that asks for one offers A-spec). The last
   choices are kept (`config.ini` `[quickrace]`). On Prologue, Quick race is its arcade's single race on any of its courses
   with any of its arcade's cars, at its three difficulties (no custom race).
   For events, Arcade and custom races on circuits, **Start type** lets you choose **Standing** from the grid
   or **Rolling** with the field already moving. **Default** keeps the event or course start. On dirt and snow
   circuits that normally start from the grid, choosing Rolling gives the field a shorter approach. License tests,
   missions and one-way courses keep their own starts. Saved custom races remember their start type.
   Its first item, *Custom race*, is your own race: any course, the laps, your car and color and your place on the grid, and
   no opponents (you race alone) or up to 31 opponents (32 cars including you). The starting grid adapts to the
   available space on the course. The race's own page and its results show six places at a time, in turn; left and right turn the
   results. Choose a car and color for each opponent. *Fill the grid like Arcade* draws the opponents as Arcade does for your car at
   its difficulty level (-10 to +10), up to the count you chose; then change any of them. The race is Arcade's
   single race (its tires and pages). Gran Turismo 4 sets no skill per driver (Arcade's difficulty only chooses which
   cars race), and no race of the game has a catch-up: the opponents drive as Arcade's do. The custom race has its own
   **Tire wear** and **Fuel usage** choices (`Default`, `1x`, `2x` or `4x`); saved races keep them. *Save as...* keeps a race under a
   name. Confirm before replacing a setup with the same name. Saved races follow *Custom race*.
   Choose **…** on a saved race or press Square to review the deletion before removing it.

   **Car** opens **Makers** with the current car and paint above the grid. Open a maker or choose
   **All makers** to browse across brands. Up and Down preview models. Left and Right change paint.
   Start lists the finishes. When a maker has just one model with several paints, its paints fill the list.
   L2 or F opens **Find**. Cross or **Use car** confirms the model and paint and returns to setup.
   Triangle returns to Makers. Triangle there cancels without changing the car.
   In a course list, preview a layout and press Cross or *Use course*. The search works the same way there.

## Controls

In the menus a pad works as the console's (the Gran Turismo layout of a DualShock 2: Cross and
Circle confirm, Triangle and Square go back). In races, unless you change it:

| | Pad | Keyboard | Steering wheel |
|---|---|---|---|
| Accelerate, brake | right, left trigger | Up, Down (or W, S) | the pedals |
| Steer | left stick (or the direction buttons) | Left, Right (or A, D) | the wheel |
| Shift up, down (manual gears) | Cross, Square (A, X) | E, Q | right, left paddle |
| Handbrake | Circle (B) | Space | Circle |
| Reverse | L1 | R | Triangle |
| Change view | Triangle (Y), Select | C, Tab | Select |
| Look back | right stick pressed | X | the direction buttons' Down; a touch screen's REAR (held) |
| Look around (in-car and chase views) | right stick | Home, End, Page Up, Page Down | a finger dragged sideways on a touch screen, clear of the buttons |
| Nitrous | R1 | F | R2 button (Controls: *Nitrous*); a touch screen's NOS |
| The driving line (the B and A license tests, Prologue's lessons 1 to 25) | direction buttons' Down (*Gran Turismo 4* controls: R3) | | R3; a touch screen's racing line button |
| Pause | Start | Escape, P | Start |

With a manual gearbox, Settings → Controls also lets you bind a **Clutch** pedal and **Gear R**, **Gear 1** through
**Gear 7** gates. Gear gates step through the gearbox one shift at a time; selecting reverse uses the throttle to back up
while Gear R is held. Gear controls are unbound by default. When a clutch is bound, the pedal controls the clutch's
open, slipping and engaged states. The **Clutch starts to grip at** and **Clutch fully engaged at** sliders set the
pedal's slipping range; without a clutch binding, GT4R operates the clutch for you. Cars without a gearbox of steps
(stepless, one-speed and hybrid boxes) and electric cars work their own clutch: on those the pedal does nothing.
The pedal works as in GT3 Revisited: pressed home it opens the clutch, let out it pulls the car away on the engine's torque,
and the engine never stalls. With a clutch bound and a manual gearbox the race display shows how far the clutch is pressed
in: a blue bar under the speed in *Gran Turismo 4*, and in *Prologue* the pedal monitor at the bottom left with a light blue "C" box beside the brake and the
throttle. Without a clutch binding, and in replays, the display is unchanged.

Menus on a keyboard: arrows move, Enter (or W) is Cross, Escape and Backspace Triangle, Space Circle, S Square,
Q and E L1 and R1, Z and C L2 and R2, P Start, Tab Select. On the name entry a keyboard types: each letter presses the
page's own key (the game's capital and small letters as its keyboard gives them), Backspace deletes, Enter is the page's
Enter; its keys can also be chosen with the arrows, or tapped on a phone (whose own keyboard stays closed). The app's own text fields (an event's
title, a race's or a camera's name) open a keyboard that the pad, the mouse or a finger types on; a real keyboard types in them too. F11 switches full screen (remembered), F12 saves a screenshot in `screenshots/` in the data folder. The
mouse's arrow goes after two seconds without it.

In **Settings** and the **Save editor**, Tab and Shift-Tab cycle through sections.
Escape closes an open dialog or detail page first. From a row, Escape moves to the
section list. Use Up and Down to browse, Return or Right to reopen the section,
or Escape again to go back. Reopening the same section keeps your place.

**The game's own Options** work as the console's, but for the controller pages: the button configurations (every pad's and
wheel's, both players'), *Vibration* and *Steering* show a **Controller Settings** button instead of their table (Cross,
Select, a click or a tap). It opens our Controls, which holds what those pages set: for that page's player (the first
from Vibration and Steering), at the wheel's rows from a wheel's page, the rumble from Vibration, the steering from
Steering. Triangle there comes back to the page, and Triangle on the page back to the Options. *Screen* (Wide 4:3 / 16:9,
the picture's place, 480p / 1080i) has a **Display Settings** button. **Settings > Display > Aspect ratio** controls
the racing view. The game's menu pages keep their 4:3 shape in the middle of the display. A saved 16:9 setting,
including the one Spec II enables, stays on the card and has no effect on the picture, even after resuming a race.
The online public test's *Network* (the console's connection, proxy and
ports) has an **Online Battle** button, which opens the same page as *Online* on its title: races with other copies, the
player's name and the relay server. The race's options: the
gearbox for Gran Turismo mode's races, license tests and missions; Arcade asks on its own pages.

**The home screen's Controls** (Select on the title, then Controls; player 2's in Settings > Controls; also the Options'
controller pages' **Controller Settings**) has
what a computer's devices need: which device drives; the race controls, Modern (the table above), Gran Turismo 4
original (the race reads the menu buttons, each doing what it does on the console's pad in a new game; the race controls
show which inputs drive what, and changing one makes Custom from it plus the change, asking first when that replaces a kept
Custom set) or
your own bindings (Custom, once there are any); the steering's dead zone and response; *Mouse steering* (computers: the
arrow's place across the window steers like a wheel, its middle straight ahead, and with the pedals the left button
accelerates and the right one brakes; it adds to the controls in use, and its width is how much of the window the mouse
crosses from lock to lock; while you drive the arrow stays in view and in the window, and a pause lets it go; the PIT STOP menu is then chosen with
the controller, the keyboard or a finger, not the mouse); the
rumble, Off (the game's own
vibration option), Modern (Automatic is Modern too: hits, rough ground, kerbs, slides, on both motors) or Gran
Turismo 4 original (the console's one level on the large motor, as the game sends it), and its strength (0 to 200 %); *Steering (the game's own
options)*: active steering, the GT FORCE and Driving Force steering type (Amateur to Simulation), the Driving Force
Pro's power assist and force strength; the triggers' effects (a
DualSense's brake resistance and a buzz under the throttle at the edge of grip, each with its strength, an Xbox pad's
impulse triggers); tilting a
controller to steer; for a wheel which of the console's wheels it is, how far it turns, and its force feedback (one
setting with the game's own); what
each control is bound to; the songs' controls; the menu buttons; and bars that show what the race reads. On a
control, Cross binds it, Square adds one more input to it, Select (Delete) clears it. *Songs*: the next song of the
race's music and the one before, on any buttons or keys held together (none to begin with). Every controller and the
keyboard work on this page, whichever device is chosen. The game's own options (rumble Off, the steering, the force
feedback, the original layout) are the game's: opened from the game they change the game being played, which saves
them as it saves the Options; from the home screen they change the saved game being played, written when you leave the
page (a backup first, in the save folder's `backups/`). The rest is kept in `config.ini` when you leave the page:

```
[player1]
race = modern            ; modern | original
mouse_steering = off     ; off | steer | pedals (computers)
mouse_steering_width = 0.50 ; the part of the window's width from lock to lock, 0.1 .. 1
rumble = auto            ; auto (Modern) | modern | original
rumble_strength = 1.00   ; 0 .. 2 (0: none)
[wheel]
kind = driving_force_pro ; driving_force_pro (900 degrees) | driving_force (200 degrees)
rotation = 900           ; how far your wheel turns, lock to lock, as its own driver has it
[ffb]                    ; wheel, wheel_mode (auto | modern | original), strength, steering, spring, understeer,
                         ; triggers, trigger_force, throttle_buzz, invert
```

## Settings

Open **Settings** from the home screen. Most changes take effect immediately and are saved in
`config.ini`. Changing the 3D renderer requires a restart. When you select *Automatic*, the menu
shows which renderer the app chose.

- *Display*: window or full screen; the aspect ratio (Fill the screen, the default on every platform: races and
  replays fill it whatever its shape, and the game's pages stay 4:3 in the middle; or 16:9 or 4:3 throughout); *Stretch images to 16:9*
  (Automatic, the default: on while an enabled mod has pictures drawn narrow for a TV that stretches the console's picture;
  or On, or Off. Each of the mod's pictures drawn narrow is drawn 4/3 wider about its middle, in its shape; the pages, the
  race display's layout and course map, the race's menus (pause, pit, results, Race Monitor), the 3D views and every other picture stay as they are); vsync; *Frame rate target* (30 fps, 60 fps, 90 fps, 120 fps or Unlimited); a frame
  rate counter; gamma over the whole picture; anti-aliasing; anisotropic filtering; the 3D views' resolution, and
  whether it is lowered while the GPU is too slow.

  *Tire smoke quality* affects wet Tsukuba and Gion. Automatic uses Full on every device unless the performance benchmark
  recommends Reduced. Reduced draws smoke at a quarter of the view's width and height. Choose Full or Reduced to override
  the recommendation. Smoke quality stays fixed as the spray changes.

  *Car reflection method* offers Per pixel (each spot of the paint
  and glass reflects as strongly as the game's own weight there says, for a little more GPU time; not on OpenGL ES, where they
  are drawn per triangle and the row says so) or Per triangle (that weight estimated over each triangle as the car loads),
  Automatic by default (per pixel on computers, per triangle on phones and tablets; the choice shows which). The cars in
  races and in the menus take it as they load; Per pixel chosen after a start with Per triangle takes effect at the next
  start; *Scenery draw order*: Grouped (the course's solid scenery drawn grouped by model and texture, less GPU and driver
  time on phones and tablets; distant surfaces at the same depth can show the other way around) or Game's order, Automatic
  by default (grouped on phones and tablets, the game's order on computers), taken at once; the menus' cars and prizes at the 3D resolution or the
  console's 640x448; *Menu car reflections* (the floor's reflection of the car, its shadow on the stage and the Arcade
  backdrop): Enhanced (the page's size, anti-aliased) or Original (at most 640x480, without anti-aliasing, as the console
  draws them: less work for the GPU), Automatic by default (Original on phones and tablets); *Weather effects* (the rain,
  lightning and storm light of mod courses that ask for them, "Mod courses" below): Full (as the course asks), Reduced
  (fewer raindrops, less work for the GPU) or Off (no rain, no flashes, no thunder, the course's own light), Automatic by
  default (Full on computers, Reduced on phones and tablets), from the next race; the draw distance in races (Original: the game's own; Unlimited: the rest of the course too, in races and replays, for
  more work each frame); showroom wheels in races (cars up close get the detailed rims and tires of the car menus; off: the race
  wheels, flat rims with painted spokes; on except on phones and tablets); the 3D renderer.

  The 90 and 120 fps targets appear when the display offers the corresponding refresh rate at its current
  resolution. A target saved on another display stays visible until you change it. On Android, choosing
  either high target asks the system to switch to that refresh rate.

  On Android phones and tablets, *Thermal control* defaults to *Automatic*. With *Unlimited* the game
  asks Android for the fastest display mode. Automatic limits drawing to that mode's refresh rate, even
  with *Lowest input delay*. As the phone warms up, Automatic can lower high targets in steps down to
  60 fps. It lifts the limit as the device recovers and leaves the 30 and 60 fps targets alone.
  For uncapped drawing, choose *Off*, *Unlimited* and *Lowest input delay*. Android and the device's
  performance can still limit the actual frame rate.

- *Audio* lets you select an output device, adjust music and effects separately, and choose how the app
  sends rear channels to a surround decoder. Both volume sliders default to 100%, which preserves the
  levels in the game options. See *Your music* below to add songs.
- *Controls* covers both players, controller input while another window is active and Xbox controller
  support on Windows.
- *Views & replays* controls the available views, camera shake and custom cameras. You can select a
  replay pause mode and adjust heat haze, vignette, motion blur and depth of field. These changes apply
  at race start and when you resume a paused race.
- *Disc & saves* shows the current disc and its release status. *Known release* means the disc ID, version,
  game program and archive indexes match a release the app recognizes. *Modified release* means the program
  or an index differs for a recognized ID and version. *Unknown release* means the app has no match.
  These checks do not verify every file. *Missing data* means the image ends before the size listed on the
  disc. Make a new image from your disc if you see this warning.

  In *Disc library*, press Cross to switch discs or Square to remove an entry from the list. The file stays
  on your device. *Save folder* lets you choose a folder for saved games, replays and photos, including a
  folder you sync between devices. Android uses the system folder picker. The app copies only missing
  subfolders and leaves existing saves in both locations intact. Press Square on *Save folder* to restore
  the default. *Saved games* opens the save manager.

  *Relay server* defaults to `gt3r.gameversions.com`. Choose *None* to turn it off or enter a different
  address in the lobby. *Start screen* selects *Game* or *Home screen*. *Data folder*, *Current log* and
  *Previous log* give you access to app data and the last two sessions (`gt4r.log` and `gt4r.prev.log`).
  Logs omit your account name from paths. Check the last line after an unexpected exit.

  *Check for updates* defaults to *At startup* and uses the selected relay server. Choose *Manually* to
  check only on demand. *Check now* uses the default server if you chose *None*. The page lists the
  installed version, latest version and minimum version for online play. A notice appears once per new
  release with *Download update*, *Later* and *Release notes*. Local and LAN play remain available.
  With `RECOMPLAUNCHER=1`, the launcher handles updates. *Online version check* only tells you when
  online play requires a newer version.
- *Mods* lets you install, enable and reorder mods. See below for file formats.

```
[video]
fullscreen = off         ; on | off
aspect = fill            ; fill | 16:9 | 4:3
stretch_images_to_16_9 = auto ; auto (on with a mod drawn for a 16:9 TV) | on | off
vsync = on               ; on | off
frame_rate_target = unlimited ; 30, 60, 90, 120 or unlimited. At 30 fps input still targets 60 Hz.
thermal = auto           ; auto | off (Android phones and tablets)
show_fps = off           ; on | off
fps_resolution = off     ; on: the frame rate counter shows the 3D resolution too (Developer tools)
gamma = 1.00             ; 0.50 .. 2.00
msaa = auto              ; auto (the benchmark's, else 4; phones and tablets: 2) | 1 | 2 | 4 | 8
anisotropy = 4           ; 1 | 2 | 4 | 8 | 16
texture_compression = off ; on: large textures without transparency (mod cars, texture packs) in a quarter of the video memory
                         ;   (tried on the GPU first: one that draws them wrong keeps them uncompressed)
render_scale = auto      ; auto | 0.5 .. 4.0
dynamic_resolution = off ; on | off
smoke_picture = auto     ; auto (benchmark recommendation, otherwise full) | full | smaller (Tire smoke quality: Full, Reduced)
car_reflection_method = auto ; auto (phones and tablets: triangle) | pixel | triangle
menu_models = screen     ; screen (at the 3D resolution) | console (640x448)
menu_car_stage = auto    ; auto (phones and tablets: smaller) | full | smaller (Menu car reflections: Enhanced, Original)
gpu = auto               ; auto | gles | gles_driver | off
texture_packs = on       ; on | off
car_detail = auto        ; auto (the benchmark's, else original) | original (the game's own rule) | high (more while the frame rate holds) | full (every car's nearest model)
generate_mod_lods = off  ; on: simpler far models made for detailed .glb mod cars without their own (car_detail original, high)
draw_distance = original ; original (the game's visibility lists and far plane) | unlimited (full course scenery, proxies filtered)
showroom_wheels = on     ; on | off (phones and tablets: off)
heat_haze = off          ; on | off (replays, as the three below)
replay_vignette = on     ; on | off
replay_trail = on        ; on | off
depth_of_field = high    ; off | standard | high
[cameras]
race_views = original    ; original | all
in_car_shake = on        ; on | off
last_view =              ; the last race's view (written by the game; with race_views = all, the next race starts in it;
                         ; one of your cameras: 1000 + its id)
preview_course =         ; the camera editor's course, car and paint: the last race's (written by the game)
preview_car =
preview_paint =
[audio]
device =                 ; an output device's name; empty: the system's
music_volume = 1.00
effects_volume = 1.00
rear_cue = on            ; on | off
interpolation = gaussian ; gaussian (the console's) | cubic | sinc (clearest, about 4x the mixing work per sound)
voices = 46              ; sounds at once: 46 (the console's) up to 256; only sounds playing cost mixing time
[music]
folder =                 ; empty: the data folder's music/
source = yours           ; game | yours | both (unset: yours, the game's until a song is found)
next_race = next         ; next | same
show_song = on           ; on | off (the song on the race's pause, L1 / R1 there)
race_song =              ; the song the last race ended on (disc:<piece> or yours:<id>)
list_position = 0        ; the place the game's music list has come to (written by the game; Quick race goes on from it)
[saves]
folder =                 ; empty: the data folder (Android: a picked folder's content:// tree URI)
[game]
start = game             ; game | hub
```

## RetroAchievements

Select **RetroAchievements** on the home menu and sign in. You can also
open **Settings → Disc & saves → RetroAchievements → Casual Mode**.
Open the same page to see each achievement's description and progress.
Use the first row to switch between **All**, **Locked** and **Unlocked**.
Hardcore and leaderboard submissions are disabled.

Use a US or European Gran Turismo 4 disc or
[Spec II 1.10](https://retroachievements.org/game/30930/hashes), which
has its own set. Prologue and the unmodified Online Public Test are unsupported.
RetroAchievements checks your [disc hash](https://retroachievements.org/game/20580/hashes)
and supplies the current set and your previous unlocks. Wait for the unlocked
count before starting a challenge. Live play counts once the set has loaded.
Built-in modes such as Family Cup and Spec II's Event Synthesizer use the
usual achievement rules. Races added by mods, replays and demonstrations
do not earn race achievements. Loading a save does not replay past wins.

**Custom campaigns turn off RetroAchievements for the entire session.**
This includes original events, licenses, the creator's **Test campaign**
and suspended races you resume. You stay signed in. Return to **Original
GT Mode** and wait for the set to load to earn achievements again. You can
leave your campaign mods installed.

Signing in shares game activity and unlocks with RetroAchievements.
**Remember me** saves your username and a login token on this device.
Your password is never saved. Use **Sign out** before sharing a desktop
profile or portable installation. If the connection drops, keep the game
open until pending unlocks sync. RetroAchievements may show an
[Unknown Emulator warning](https://docs.retroachievements.org/general/recomps-and-decomps#registering-your-user-agent)
until it recognizes this app's name.

Report problems specific to GT4 Revisited on the
[project issue tracker](https://github.com/matt-pulsipher/GT4-revisited/issues).
Include your disc region, game version and the name of the achievement.
Keep login files and account details private.

## GT Mode campaigns

A campaign replaces the events, progression, rewards and dealer stock in one GT Mode career.
RetroAchievements is off while you play or test a custom campaign.
Install its ZIP from **Mods**, enable the packs it needs and open the disc the author lists.
**Saved games → New game** shows each campaign's details. Choose **Start new game** for a new
slot. Select a saved game to return to its campaign. **Play** and startup return to the career
you last selected on that disc. You can have several saves for the same campaign.

Keep the campaign and its required packs installed while playing. If one goes missing, the
save stays on the list. Restore the required version to load it. **Original GT Mode** keeps
your ordinary saves and add-on events. Prologue keeps its School Mode.

Open **Campaign creator**. With no installed campaigns you go straight to **New campaign**.
Otherwise select **New campaign** or open an installed campaign to edit it. Choose **Current disc**
for the original events and dealer lists, **Empty campaign** to start from scratch, or
**Another campaign** to use an installed campaign as a base. Players need the base campaign too.

Name the campaign, check its permanent ID and choose **Create and edit campaign**.

- **Events** lists the halls. Open a hall and select an event. Choose **Prizes** for
  payouts and prize cars, or select a race to change its length and individual payouts.
  To give the winner an extra car, open **…** beside **Prizes** and choose **Add bonus car**.
  **Edit this event** opens the full editor for opponents, car rules and tracks.
  In an event from the disc, use **Add a race** to include a track from an enabled
  pack, open a race to move or remove it, or change **Format** to run a championship.
  See [Expand a disc event](design/campaigns.md#expand-a-disc-event).
- **Dealers** controls stock, prices and the weekly used lots.
- **Progression** covers starting credits, earlier save transfers, licenses, missions
  and the ending. Open **Milestone rewards** to change the cars players earn for
  licenses, missions and campaign progress. Empty campaigns start with transfers off.

**Check campaign** identifies broken references and unlocks. **Test campaign** opens a fresh
temporary game that is discarded on exit. **Export ZIP** saves a mod for another player.
See [Making a campaign](design/campaigns.md) for a worked example, the file format, save
compatibility and the rules for sharing.

## Mods

### Installed mod settings

In **Settings → Mods**, open an installed mod and choose **Mod settings**.
Use the mod name to open its details. The status switch still turns it on or off.
With a compatible mod highlighted, **L2** (keyboard **Z**) opens the same editor
directly. This works offline for local ZIPs, copied folders and RecompLauncher
installs. It does not require a GameBanana listing or change launcher records.

Status and script approval apply to this disc. Priority and mod options apply to all discs in
this profile. Use left/right to adjust the selected value. Open a dropdown
to choose one option. Switches are independent. Tap or drag a slider, use
minus and plus, or select the number to enter an exact value.

Gold values with dots differ from the defaults, even after saving. Highlight
a setting and press **L2** (keyboard **Z**) to restore just that value.
For pointer input, use **Default** on the number keyboard, **Reset to default**
in the dropdown, or flip the switch back.

**Reset all to defaults** (Square or **S**) asks for confirmation with **Cancel**
selected. Cancel or Back keeps your edits. Confirming resets priority and all
options for this mod in the draft. Status and script approval stay as selected. **Save changes**
(Start) applies the draft. **Cancel** in the editor discards it. Both return
to the previous page. The game writes priority and option values to the mod's
`mod.ini`. An external installer may replace this file.

GameBanana updates keep your adjustments and refresh the defaults from the new
package. For priority and legacy shader parameters, the game remembers the
values in the current `mod.ini` before your first edit. An external change to
that file starts a new baseline. Earlier values cannot be recovered this way.

### Author-defined settings

Any mod can declare controls in `mod.ini`. A setting takes effect when a
content rule, shader, Lua script or native loader uses it. For a working shader example,
see [Film Finish](../engine/gt3r/examples/mods/film_finish). Install its whole folder to try it.

```ini
[settings.badges]
type = toggle
label = Door badges
description = Show sponsor badges on the doors.
default = on

[settings.style]
type = choice
label = Paint style
options = Classic, Modern, Race
default = Classic

[settings.glow]
type = slider
label = Glow intensity
min = 0
max = 1
step = 0.05
default = 0.65
shader = glowAmount

[settings.requires]
files/graphics/badges.bin = badges:on
cars/classic.ini = style:Classic
cars/modern.ini = style:Modern
cars/race.ini = style:Race
```

- Use a stable section ID after `settings.` with 1–48 letters (A–Z, a–z),
  digits, hyphens or underscores. Reserve `requires` for content rules. Each mod can have up to 64 settings. Give each a
  `type` and a `default`. Optional `label` and `description` allow 80 and
  320 UTF-8 bytes respectively. Keep them on one line. Semicolons and hash
  signs start comments.
- A `toggle` takes `on` or `off`. A `choice` selects one of 2–16 distinct,
  comma-separated names, each up to 48 bytes. Keep names stable across releases.
  The menu reserves `Reset to default`. Use independent toggles for options
  that can be combined.
- A `slider` needs a minimum, maximum and positive step. Use a step of at
  least 0.000001 that divides the range into 1–10,000 equal intervals.
  The default must fall on a step. Numeric limits are −1 billion to 1 billion.
- Omit `value` when publishing. The game writes it into the setting's section
  on edit. It leaves the declared default intact. In-game updates carry forward
  nondefault values by ID when the type and value are still valid. An incompatible
  update stops before replacement. Reset that setting and save, or back up the
  mod before replacing it yourself.
- Optional `[settings.requires]` rules match exact, case-sensitive paths from
  the mod root with forward slashes. The example paths are illustrative.
  Each listed file loads only when its setting matches the stated value.
  Multiple rules for a path must all match. Rules filter files already supported
  by the game under `files/`, `cars/`, `makers/`, `courses/`, `events/`,
  `liveries/`, `wheels/`, `textures/`, `replacements/` or `shaders/`.
  They cannot open new paths or run commands. Restart the game if the content
  was already loaded.
- An optional `sound` binds a slider to a [sound effect](#sound-effect-volume).
  Its value is a percentage from 0 to 100.
- An optional `shader` names a parameter for the mod's shader passes. Switches
  supply 0 or 1, choices supply their zero-based index and sliders supply their
  number. Keep the option order aligned with the shader. The limit of 16
  parameters includes existing `[shader.parameters]` entries. Use unique names.
  Existing shader packages can keep their parameters, values and comments.
- The earlier `[setting.id]` spelling remains readable. Declare each ID only
  once. Use `[settings.id]` in new packages. An omitted toggle default means
  off and an omitted slider step means 1.

### Reading settings in Lua

An approved script receives its own table named `settings`. Toggles are Lua
booleans, sliders are numbers (integers for whole values) and choices are
strings containing the selected name. Use the stable key, even if the label
changes. For the declarations above, the script reads three values.

```lua
local show_badges = settings.badges
local race_paint = settings.style == "Race"
local glow = settings.glow
```

Use `settings["show-rpm"]` for a key containing a hyphen. Writing to the
table changes only that script's copy. Save through Mod settings to change
the profile. The game reloads the overlay when its settings change.
Priority, raw shader parameters, approval and other mods' values stay private.
An option with a `shader` binding can feed both Lua and the shader.
See [Shift Gauge](../engine/gt3r/examples/mods/shift_gauge) and the
[Lua overlay guide](../engine/gt3r/docs/OVERLAYS.md).

#### Cars converted in GT Auto

An approved script can [offer a swap in GT Auto](LUA_MENU.md#gt-auto-options-gt4-experimental).
Swaps work in Original GT Mode and custom campaigns. They affect only the current save.
Finish or retire from any championship in progress before swapping cars.
GT4 shows both cars and the price before you decide. **The swap is permanent.** You give up the old car,
including its parts, settings and mileage. The replacement starts with stock parts and no mileage.
If the model fails to load or an automatic save fails, you keep the original car and credits.
With Autosave off, save manually to keep the change.

If you disable the replacement car's mod, its garage slot stays reserved and counts toward the 1,000-car limit.
Enable the mod again to use the car.
Removing a mod cannot undo a swap or refund credits.

### GameBanana mods

Open **Settings → Mods → Browse Mods** to load the
[GT4 Revisited catalog](https://gamebanana.com/games/26837). The game makes no
GameBanana requests at startup. The catalog excludes rated content. Use **Sort**
for popular, new or recently updated submissions.

Select a category on the left to filter the cards. A parent category includes
its subcategories. The numbers count visible mods before search. A zero means
the category is available for new submissions. **Refresh** loads the latest
categories and mods for this game. If the category list is unavailable, you
can still browse categories found in the mod listings.

Use the search field or press Square to search the current category by title
or author. **Clear** removes the search. With a controller, press Left from the
first column for categories and Right to enter the results. Use L1 and R1 to
change pages or select **Previous** and **Next**. Select a card for screenshots,
files, credits and notes. Press Right to scroll the description and Left to
return to the files, or swipe either pane.

Pick the ZIP for your disc and game version. **Download & review** checks the
current scan, downloads to temporary storage and previews the destination under
`mods/`. Review the folders before confirming. Back cancels the operation.
Pending scans, unsupported formats and unsafe archives cannot be installed here.
**Open on GameBanana** opens the author's submission in your usual browser.
A clean scan cannot guarantee that a mod will work. Back up saves before testing.

After installation, select **Mod settings** on the submission. For a single
mod, you can also use **Settings** on the card or press **L2** (keyboard **Z**).
For a bundle, open the submission and choose a folder. Opening settings keeps
the current status. **R2** (keyboard **C**) on the card or settings row switches
the mod on or off immediately. For a standalone Lua mod, R2 opens settings
so you can review its permissions. A pack's status switch never grants script access.

This opens the [installed mod editor](#installed-mod-settings). The browser
also checks that the installation still matches its record. Manage external
or edited folders in **Mods**.

Return to **Mods** to reorder or remove a mod. ZIP import
and local management work offline. To look for newer files, choose **Check for
updates**, open the submission and review the new file. Check its description
before changing variants. The game keeps the existing folder for single-mod
updates, preserving per-disc preferences, priority and compatible mod settings.
If the contents changed locally or an update changes the package layout, back up
your edits and resolve the conflict before reinstalling.

Authors can expose numeric shader controls with `[shader.parameters]` in
`mod.ini`. An inline comment after a semicolon explains the selected value.
For example, `strength = 0.5  ; 0 for no effect, 1 for full strength`.
The game reads up to 16 parameters. The browser does not run setup scripts.

#### Using RecompLauncher

In Easy Setup, choose your ISO or CHD. The launcher passes it to the game on each
start, overriding the last disc. GT4 and Prologue share one launcher profile. Online
Public Test and Spec II have the same disc ID. Pick the exact image you want. The game
keeps Spec II progress under `spec-ii/`.

Desktop backups and cloud saves cover games, both memory cards, config.ini, Spec II
data, campaigns, replays, photos, USB files and menu options in the default profile.
Keep the default save folder for sync. A custom save folder outside the profile needs
its own backup.

Regular updates keep the same profile. When moving to a separate recomp, keep both
installs until you verify your progress. RecompLauncher 0.95 Beta 3's **Switch
Completely** can only transfer a single save location. This game uses several.

In RecompLauncher 0.95 Beta 3 on desktop, install **GameBanana** under **Settings →
Plugins → Get Plugins** to browse and update mods. Android only lists installed mods.
If you enable automatic updates, let the launcher manage those mods and avoid
installing the same submission in the game.

RecompLauncher uses its folder loader and the same `{data}/mods` directory as
the game in the selected profile. The launcher sets `RECOMPLAUNCHER_DATA`.
With `RECOMPLAUNCHER=1` the launcher manages game updates and Browse Mods remains
available. Standalone profiles use the regular game data folder. Developer data
directory overrides take precedence, so clear them when testing launcher profiles.

Use one installer per submission. The game records its installs separately in
`gamebanana/26837/<submission>.json` under the profile. It checks recorded
folders against disk before updating. A launcher install can have the submission
title and a suffix such as `(2)` instead of the ZIP name. A matching title is a
possible conflict, never proof of ownership. Reopen Mods after external changes.
Update or remove external copies in the installer that created them. The game
doesn't change launcher records. RecompLauncher can create a second copy after
an in-game install. Disable duplicates, back up edits and remove the extra copy
through its original installer before switching.

#### Publishing a compatible ZIP

See [Publish your mod](MODDING.md#publish-your-mod) for ZIP examples, categories and the upload form.

The launcher finds the shallowest folder containing
`mod.ini` or a supported content folder such as `shaders/`. Keep one mod per
archive so the launcher can identify it unambiguously. The in-game importer
also accepts supported manifestless layouts, and may derive the folder from the
ZIP basename. Keep that basename stable. Use a separate ZIP per variant. Avoid
executables, native plug-ins, links, absolute paths and external folder references.
The browser limits downloads to 512 MiB, expanded contents to 2 GiB and archives
to 30,000 entries. Very large individual files or extreme compression can also
prevent installation.

### Local installation

Mods live in `mods/` in the data folder. You can extract a ZIP there yourself. Keep each mod in
its own folder, with `mod.ini` directly inside it. Two courses may use the same filenames for
different scenery or roads. Merging their folders can overwrite those files. Reopen Mods after
changing files. You can also choose *Install mod* and select a ZIP file, or drop the ZIP on an
app menu. Enable or disable each mod separately for each disc. If two mods replace the same file,
the one higher in the list wins. *Move up* and *Move down* change its `priority`.

Each mod has a `mods/<name>/mod.ini` file with a `[mod]` section for `name`, `version`, `author`,
`description`, `priority` and `discs`. Put new or replacement files under `files/` using the same paths
as on the disc. Put texture replacements under `textures/` as PNG files. Each picture can be up to
8192 pixels on either side and contain up to 16,777,216 pixels in total. Both 8192 × 2048 and 4096 × 4096 fit.
*Export textures* saves car, course and character textures with the filenames the game expects.
Use `gt4tool textures <disc> <folder> car/lod/fdeu0006` to export a smaller selection.
Changes apply the next time the game loads a texture. Packs can replace
the textures of the 3D models, the menus' pictures and the race display's pictures; the fonts are not replaced. A menu or
race display picture drawn larger than the original takes the original's place on screen. Mods' cars, events and liveries are
below.

**Race display mods** start off. Install the ZIP, open the mod in *Settings → Mods* and turn on
the feature you want in *Mod settings*. Choose *Save changes*. For *TV Timing* and radar, choose *Show during races*. *Engine Curve Peaks*
uses *Show on Engine Curve* on the car database’s Power tab and in the enlarged graph in car settings. A pack with other content also has a *Status* switch.
You can use its cars or events while leaving the optional feature off.

*Race Director* asks you to *Allow camera changes* during offline B-Spec and replays.
Use the game’s camera controls to take over. *Sense of Speed* and *Car Framing* use the same switch to change a view’s
lens and eye slightly in offline races and replays: the driving views widen with speed, and trackside replay shots open
just enough to keep the whole car in view. *Race Report* offers *Save race results* after
offline races. Each finish replaces the previous report. Split screen keeps the original display.

*Collision Sparks* adds short bursts on hard impacts and a trail when bodywork scrapes a wall or another car.
Copy [the example folder](../engine/gt3r/examples/mods/collision_sparks) into `mods`, then turn on *Allow particle effects*
in *Settings → Mods → Collision Sparks*. Adjust *Spark intensity* there. It works in offline GT4 races and replays
with a running simulation. Turning it off leaves the original underbody sparks in place.

These features run code from the mod. Only turn them on if you trust the author. If the code or
the requested permissions change, review the mod again. Its settings and errors are on its own page.
The [shared guide](../engine/gt3r/docs/OVERLAYS.md) includes the API and examples for radar, lap delta, Engine Curve peaks, cameras and particle effects.

**Liveries** are folders `liveries/<name>/` in a mod: a `livery.ini` (`[livery]` with `name`, `author`, `model` the car's
label, a mod car's too, `paint` the car's paint it goes over, 0 for its first) and pictures named as a texture pack's, by the
textures of the car's body in that paint (*Save the game's textures* writes them under `car/lod/<model>/paintNN` and
`car/menu/<model>/paintNN`, NN the paint's number; a texture both the race and showroom models use has one name). A mod car
on its body car's model takes that model's names; one with a body of its own, its `.glb`'s images' (written under
`mods/<label>/`, in any of its paints). A
picture's transparency is how much of the paint shows through. A car's liveries follow its own paints in every list of
its colors (Arcade's color page, Gran Turismo mode's dealers, which sell the car in one, the online lobby, Quick Race, the event
creator), and the player's car and its opponents wear one in races (an opponent whose paint the race chooses draws among its paints and liveries), the lobby's picture and
the menus' showroom; its farther levels of detail take the livery from the nearest. A **color** is a `livery.ini` (or a
`liveries/<name>.ini`) with `color = #RRGGBB` and no pictures, and `finish = N` the car's paint whose finish it takes (none:
the paint nearest in color); it is that paint with its main color (the one most of the paint is, on a paint of two colors)
changed to the new one, shading and highlights kept. A livery with a `color` wears that color under its pictures. Online,
the others get the livery from you (Settings > Disc & saves > *Other players' liveries*: *Download*, *Ask first* or *Off*; until it
is there, or with *Off*, they see the livery's paint); a color needs no download: the others see it at once.

In Gran Turismo mode, a garage car keeps its livery by mod and folder name. Installing another livery
won't change the car. With the mod off, the car uses its factory paint. Save again if you like. The livery
returns when you re-enable the same mod. A livery beyond the menu's 127 paint limit also uses the factory
paint until it fits again.

The original memory card files contain the factory paint. When moving a save between Revisited installations,
copy the matching `<save>.modevents` file beside the save folder too. Campaign saves keep this information
in their campaign companion file.

**Shader mods** draw their own passes over the 3D picture (a color grade, a sharpen, a glow): `shaders/*.glsl` in a
mod's folder, GLSL fragment shaders compiled when the game opens them, on every platform. `[shader] passes` in `mod.ini`
lists them in the order drawn (without it, every `shaders/*.glsl` by name) and `[shader.parameters]` gives them named
numbers. You can preview the passes on cars in the garage and showrooms without starting a race. They also appear in
races, mirrors, replays, other 3D menus, photos and exported videos. The race display and 2D menu pages keep their original
colors. A pass that does not compile is left out, and the mod's page says why.

For distance fog and similar effects, call `gt_depth(uv)` for linear depth along the camera's forward axis or
`gt_depth_raw(uv)` for reversed Z. Check `gt_has_depth` to handle views without depth. The engine detects depth reads
automatically and shares one depth texture across passes. With MSAA this can require an extra draw of the scene.
See the [shader guide](https://github.com/matt-pulsipher/GT3-revisited/blob/78b9d010a1effb30358532413276a564108ad5f0/docs/MODDING.md#shader-mods)
for the full list of inputs and the distance fog example.

**Mod events** are `events/<name>.ini` files in a mod, in GT3 Revisited's format (its modding guide's "Adding events"). A
series joins the end of the Gran Turismo mode list selected by `[event] league`: `beginner` (default), `professional`
(`r/pro/pro` also works), `extreme`, `japanese`, `american`, `european`, `endurance`, `rally` or `dealer:<key>`.
For example `league = dealer:ford` enables the Event button even if Ford has no events on the disc. In the event
creator choose **Hall → One-make**, then **Dealer**. Placement does not restrict cars: set **Car rules** (`[entry] allowed`)
and the opponents separately. Rally uses the game's A-Spec layout without a banner. The game's own rally events are one
car against one rival on a dirt or snow course, with dirt or snow tires required: for one like them set `cars = 1` in
each race and choose a dirt or snow course (its tires are then required without a `tires` key). Every destination supports a championship
(`championship = yes`) or single races. The Mods screen lists each mod's events with their hall and number of races, or
why one is not in the game, and what of its file this game does otherwise.

- **The event**: `title`, `description` (the event's page), `picture` (its banner, 640 x 285 shown), `icon` (its ticket on
  the hall's page, 296 x 132 shown), `prizes` (credits by place), `bonus`, `points` (a championship's points by place; the
  default is 10, 6, 4, 3, 2, 1 for any grid size. A list can score up to 32 places. Unlisted places score zero)
  and `base` (a race of the disc whose rules fill what the file leaves out. Without
  one, the Clubman Cup in Professional, GT All Stars in Extreme, in Endurance and Rally the disc's first race of the hall run
  over a number of laps (Grand Valley 300 km and Citta d'Aria's first rally race on the US disc), and the Sunday Cup
  elsewhere). Without a `picture`, the event's flyer is its base race's. There is no
  entry fee, as for the game's own events. `prize_cars`: one to four cars, each `label` or `label:paint`
  (`paint`: its place in the car's list of colors, from 0, or the name of one of its paints or installed liveries, as in
  `car:Stripes`, or the livery's folder, in any case; without a paint, or with a name the game does not have, a random one of its paints and liveries), given on the map's present page. One car is given as the game's own events' cars are:
  on every win of a championship, once for single races. Two to four go to Gran Turismo 3's roulette, which this game's
  own events don't have: it stops on one of them, the car you get, on every win of the championship or of an event of one
  race (a car named twice comes up twice as often). With Spec II's prize car randomizer on there is no roulette: that draw
  gives the car, from all of the game's, as for its own events. Single races of more than one race give one car, the first. They may be
  mod cars of another mod, ones sold at no dealer (`[dealer] for_sale = no`) too: a car pack and an event pack together.
- **Languages**: `title.<code>` and `description.<code>` are the event's title and description in one language of the
  menus: `JP`, `US`, `GB`, `FR`, `DE`, `IT`, `ES`, `PT`, `KR`, `CN` or `TW` (GT3 Revisited's `BR`, `GR` and `SP` also work), in
  any case. The menus show the translation for the selected language when available. US and British English can fall
  back to each other. A missing translation uses `title` or `description`. The Mods screen warns about unknown codes.
  Save the file as UTF-8. GT3 Revisited reads the same keys.
- **`level`** (`easy`, `normal`, `hard`, Rally events only): the ticket and the event's page show the game's own translated
  difficulty label, as on the game's rally events, so the ticket's picture needs no text. In another hall it is left out
  with a warning. Files of one event at several levels (`edge_e.ini`, `edge_n.ini`, `edge_h.ini`) share its title. The
  Event creator edits `title` and `description` and keeps these keys when it saves.
- **Race codes and progress**: an event's results in the save go by its race codes, made from the mod's and the file's
  names (`rh_x_<mod>_<file>`, long names shortened with a hash). Adding or changing `level` changes them (a levelled
  event's end in `_e`, `_n` or `_h`), as renaming the file does: the event starts afresh, and its old results stay in the
  save unused. A file whose codes, or levelled title, come out the same as an earlier file's (`edge.ini` and `edge_e.ini`
  both at `easy`; `cup.ini` and `cup_h.ini` at `hard`) is not loaded: the first keeps its codes, and the Mods screen gives
  the other's reason.
- **`[entry]`**: `license` (this game has no R license: R asks for the S license), `drivetrain`, `aspiration`, `cars`
  (`stock` is production cars, `race` race cars; this game has no rule for tuned cars) and `allowed`. This game's own
  limits, which the event's page checks as it checks the game's events: `tires` (`any`, `standard`, `sports` for standard
  or sports tires, `dirt`, `snow`; without the key a race on a dirt course asks for dirt tires and one on snow for snow
  tires, as the game's rally races there do), `years` (model years: `1970-1979`, `-1979`, `1990-`), `min_power` (PS, in steps of 10),
  `max_weight` (kg, in steps of 10), `max_length` (mm, in steps of 100) and `country` (`japan`, `usa`, `uk`, `italy`,
  `france`, `germany`, `europe`). The file's limits replace the base race's.
- **The opponents**: `[field] opponents` and a single race's own `opponents` (a championship's races all race the field).
  A car label there is the car as sold, a label of the disc's opponents (`gt4sample_megane_20_ide_00`) that opponent with
  its parts and settings, `tune:<name>` the car of `[tune:<name>]` with its parts. Tune parts are GT3 Revisited's tune
  shop names, made this game's parts: suspension, exhaust, NA tune, turbine kit (`tbk_1` to `tbk_4`), intercooler,
  computer, port polish, engine balancing, displacement, clutch, flywheel, carbon driveshaft, transmission, limited-slip,
  weight reduction, racing brakes, brake controller, ASM (`sms_on`), TCS, and tires (GT3 Revisited's grades, or this game's
  `tir_n1` to `tir_r5`, `tir_dirt`, `tir_snow`); a part the car cannot take is left as it was. Without any opponent
  found, the base race's opponents race.
- **Opponent liveries** appear under **Opponents → pick a car → Color / livery** in the Event creator.
  Change the version or tune without losing the paint. Two cars of the same model can use different
  liveries. The creator saves a [stable reference](design/campaigns.md#opponent-liveries) and a factory
  color. The opponent page previews the design and shows the fallback color. If a livery goes
  missing, the editor identifies it and shows the car in its fallback color.
  The event ZIP leaves the livery images with their own mod.
- **`[race1]` to `[race10]`**: `course` (a course label of this disc), `laps`, `time_limit` (minutes, up to 1440: the
  race runs until the time is over, then ends as the leader next crosses the line, and its laps are not used; as the
  game's timed endurance races, fuel and tire wear count where the course counts fuel), `cars` (the opponents it draws: `0` races
  you alone, 0 to 31 for a single race or a championship, or omitted for five opponents; the stock save keeps a kept
  championship's first six entrants and the rest are kept beside the save), `skill` (the drivers' pace of Arcade's Easy, Normal or Hard race; `professional` is
  Hard's), `start` (`standing` from the grid, `rolling` at the course's speed or 80 km/h), `tire_wear_scale` (`default`, `1x`,
  `2x` or `4x`: a numeric choice forces wear on and scales its rate, overriding `tire_wear`; absent or `default` keeps
  the race's rule), `fuel_usage_scale` (`default`, `1x`, `2x` or `4x`: a numeric choice forces fuel use on and scales
  its rate; absent or `default` keeps the race's rule), `tire_wear` (`league`, `off` or `on`: `off` zeroes the race's wear curve and `on` gives it the standard
  curve; wear runs only on courses that count fuel), `catch_up` (`off`; no race of this game has catch-up, so `on` leaves none), `grid` (`listed`:
  the opponents in their list's order from the front; a championship's later races line up by the standings) and `place`
  (the player's starting position, from 1 on pole to `last`).

**Offline event rules** are optional sections of a mod race. The [shared event guide](https://github.com/matt-pulsipher/GT3-revisited/blob/4d2288229d228d539aa1384660e283628f443861/docs/EVENT_RULES.md)
covers required pit service, changing the displayed driver and AI profile, the refuel rate, ballast,
time penalties and corner-by-corner driving settings. Install *Two Stints (GT4)* and select *Two Stints*
in Beginner Events for a short example. Other events keep their usual settings.

In Original GT Mode, add-on events leave completion and hall unlocks unchanged. Their results and
prize claims are kept beside the save in `<save>.modevents`. A kept championship with more than six
entrants saves the rest of its field, and its opponents' liveries, beside the save too. Campaigns choose their own events and
which ones count toward completion.

**The Event creator** (on the home screen) makes these events without writing a file. Its events are a mod of their own,
`mods/my_events/`: one `events/<name>.ini` each, with the banner in `pictures/<name>.png` and the ticket in
`pictures/<name>_icon.png`. It offers what the open disc has: its courses, its cars (mod cars too), each car as sold, as
one of Gran Turismo mode's races fields it ("As in Sunday Cup") or tuned with the tune shops' parts that fit it, and each
race's room for opponents (none, or up to 31 for a single race or a championship). An event's page has its title, description, banner and ticket (any PNG,
cropped to fit), its hall, single races or a championship, its car rules (license, type, drivetrain, engine, tires (the course's by default), country,
power, weight, length, model years and a list of the cars allowed), its prizes (by place, the champion's bonus, championship points, a prize car, or up to four for the roulette, and their colors), its opponents and
its races. A race's page has its course, a time limit or laps, the drivers' skill, its own opponents or the event's, how many race you (None: you race alone),
the start, tire wear and fuel usage (`Default`, `1x`, `2x` or `4x`; dirt, snow and courses without pits stay without
wear or fuel use), the grid and your place on it. The editor saves changes as you work.
**Undo changes on this page** restores the settings you saw when you opened it. Gran Turismo mode lists the events once the creator is left.
**Export .zip** saves an event as a mod of its own that another player installs from the Mods page.

In the Event and Campaign creators, highlight a car to see its stock figures.
For a Japanese 4WD grid, open **Filter / Sort** (Square), choose **Country → Japan**
and **Drive → 4WD**, then **Show results**. You can also filter by engine layout
and aspiration or sort by power, weight or year. The picker remembers your
choices as you add opponents. These filters only affect browsing. Set entry
restrictions separately under **Car rules**.

For a championship, open **Prizes → Points system**. **Original** uses the game's points at any grid size.
**Top 10** gives 25, 18, 15, 12, 10, 8, 6, 4, 2 and 1 point from first through tenth.
Under **Custom**, adjust individual places through 32nd. Every round uses the same table.
Choosing Original removes the `points` list from the event file. Top 10 and Custom save the list in `[event]`.

See [Wheel packs](WHEEL_PACKS.md) for making a wheel mod.

**PCSX2 texture packs** can be added in Settings > Mods. **Choose folder** registers the folder containing
`replacements/` (or `replacements/` itself), so keep the folder available while the mod is on. **Choose ZIP**
unpacks an archive into Mods, with no `mod.ini` required. The ZIP can have `replacements/` at its root or inside its
only top-level folder. A ZIP of PCSX2's own `textures` folder works too: each `textures/<serial>/` holding
`replacements/` becomes a mod named after the serial, as does a `<serial>/` holding `replacements/` inside the ZIP's
only top-level folder. Only `replacements/` is unpacked; PCSX2's `dumps/` is left out. A pack's `replacements/` folder placed in a
mod's folder (`mods/<name>/replacements/`) works too. Both PCSX2's current picture names and its older ones are
recognized. At startup the game lists pictures only for mods enabled for this disc. It lists a disabled mod's pictures
when you enable it or open the Mods page to see the counts. The first visit can take longer with large packs.
The game reads each picture the first time its texture loads. A registered folder's mod keeps a list of its pictures.
When the pack is enabled, the game can use that list immediately while checking the folder for changes in the background. Besides the cars' and
courses' textures, a pack's pictures replace the menus' pictures, the fonts' letters, the race display (its pictures,
its text and the course map), the race's pause, pit, result and race monitor menus, and the pictures before the menus
and on the loading page; these keep the disc picture's place and size on screen. Where two mods replace the same texture the upper one
wins, whichever kind of picture each has; within one mod, a picture named the game's way wins over a PCSX2 one, and a
PCSX2 picture that does not fit its texture gives way to the next one down. The same size limits apply to PCSX2
pictures. If a picture replaces part of a texture, the whole texture at that scale must also fit for 3D use.
Menu, race display and font pictures larger than 4096 pixels on either side are scaled down for display.

`gt4tool pcsx2-pack` also turns a PCSX2 pack into a mod of pictures named the game's way. Give it the pack's folder in PCSX2's `textures` folder (named after the disc's serial, `SCUS-97328`), or that
`textures` folder itself. Only the pack's `replacements/` is needed: PCSX2 names a picture after the console's video
memory as the game leaves it to draw the texture, and the converter names each of the disc's textures the same way, so a
picture is recognized by its name (GT3 Revisited's MODDING.md, "PCSX2 texture packs", has the names' makeup). Pictures of
textures the game changes or makes while it runs have names the disc's data does not give; a pack's `dumps/`, if it has
one, adds those, each recognized by its original under the same name (turn on texture dumping in PCSX2 and play the parts
of the game the pack covers to make them). Checked against PCSX2's own dumps of a race, five in six of the pictures PCSX2
dumped are recognized by name. The pictures become the mod `pcsx2_<folder>`, turned on, whose `pcsx2-import.txt` lists the pictures
left out: menu pictures, fonts and race display art (the converter covers 3D assets), images the game composes or
changes while it runs that have no dump in the pack, another release's textures where they differ from the disc in use,
DDS pictures (PNG only) and mipmap levels (`-mip1`...). PCSX2's alpha (128 = opaque) is converted,
and a picture of part of a texture is placed into a picture of the whole at the same scale. From the command line:
`gt4tool pcsx2-pack <disc> <PCSX2 textures/<serial> folder> <mod folder>`.

<a id="mod-cars"></a>

**Mod cars** start with a car on the disc (the donor). In `mods/<name>/cars/<label>.ini`, name the donor and
write only what changes. The format follows GT3 Revisited's *Adding cars* guide.

To try it, copy the [club_edition folder](examples/club_edition) into `mods/` and enable *Club Edition* in
*Settings → Mods*. Look under Subaru in Arcade for an Impreza with a racing muffler and Sports S2 tires.
Edit [club_edition.ini](examples/club_edition/cars/club_edition.ini) to change the parts. Delete the `shop`
and `not_sold` lines to keep the full donor shop. The example needs no extra models, textures or sounds.

Here are the available settings for a car file.

```ini
[car]
label = my_coupe_26          ; a-z, 0-9 and _, at most 40; not a car of the disc
name = My Coupe `26          ; as the menus and the race show it
maker = Mazda                ; a maker of the game: its dealer sells the car (else the donor's maker); or a brand:
                             ;   a tuner (Spoon, HPA, Nismo, Mugen...) sells it among its complete cars, Pescarolo or
                             ;   Alpine among theirs; its maker's tune shop takes it only for Nismo, Mugen and TRD
year = 2026
price = 31500                ; credits (the donor's when left out)
category = tuning            ; normal | racing | tuning | concept
donor = impreza_wrx_sti_00   ; needed: every part the file leaves out is the donor's (gt4tool car <disc> lists the labels)
model = rx8_03               ; optional: another car of the disc whose body and paints it has (else the donor's)
engine_fits_donor = rx8_03   ; optional: another car of the disc whose NA/turbo/supercharger/intercooler upgrades
                             ;   the shop sells; the parts as sold stay the donor's
fit_body = yes               ; that body stretched to the dimensions below (no: drawn as it is)
driver_side = left           ; optional (own GLB): left | right, the driver's side (below); [model] driver wins
[body]
yaw_inertia = legacy         ; legacy (default), estimated, donor or a value in kg·m²
weight_kg = 1180             ; also front_weight_pct, length_mm, width_mm, height_mm, wheelbase_mm,
front_track_mm = 1500        ;   rear_track_mm, ride_height_mm, cd, frontal_area_m2;
                             ;   scale_suspension, scale_brakes = yes | no (springs and brakes for the new weight)
[powertrain]
power_kw = 220               ; or power_hp / power_ps: the donor's curve made this strong; or torque_nm / torque_lbft
max_rpm = 8000               ; the rev limit; also idle_rpm, output_pct, sound_id (an engine sound of the disc),
; curve = 1000:200 4000:260  ;   layout, displacement (the specs' texts); curve: rpm:Nm, up to 24 points
aspiration = turbo           ; na | turbo | supercharger, as sold (below; the donor's when left out)
boost_bar = 0.9              ; optional (turbo): its greatest boost, and boost_rpm = the engine speed it is reached at
[drivetrain]
drive = FR                   ; FF | FR | MR | RR | AWD; front_torque_pct for AWD
gears = 3.2 2.1 1.5 1.15 0.92 0.78   ; up to 11 (as sold; a racing donor's automatic setting moves them from there)
final_drive = 4.1            ; and reverse (only a racing gearbox, the donor's or [raw.GEAR] 0x22 = 3 with 0x25 = 1, lets it be set)
[tires]
front = 225/40R18            ; rear = ..., or size = ... for both; width and aspect in fives
grip_pct = 105               ; its tires as sold
[dealer]
for_sale = yes               ; at its maker's dealer in Gran Turismo mode
list = new                   ; which page: new (default), legendary (the Legendary cars) or both; a page the maker lacks appears
thumb = images/thumb.png     ; the car's icon (the car strips and save editor)
logo = images/logo.png       ; the car's name artwork (transparent PNG, 1008 x 360 recommended)
[model]
file = models/my_coupe.glb   ; a body of its own (binary glTF, as GT3 Revisited's MODDING.md "Car models" says); also
                             ;   menu = (the dealers' and showrooms'), race =, day =, eve =, night = (a race's by the time
                             ;   of day), each falling back to the others; lower_mm = moves it down
wheel = my_rim               ; optional: default rim, a disc wheel or enabled wheel pack label (also wheel_front, wheel_rear)
tire = models/tire.png       ; optional: the tires' own picture (PNG; below), tire_blur = the turning one (also
                             ;   tire_front, tire_rear, tire_blur_front, tire_blur_rear: one axle's own)
exhaust = 0.4 0.3 -2.1, -0.4 0.3 -2.1  ; optional (own GLB): exhaust ends in glTF frame (x y z [dx dy dz], up to 16)
wing = 0.0 1.1 -2.0 1.5      ; optional (own GLB): fitted GT Auto wing mount and width (m) in glTF frame
; Optional GLB variant: set extras.gt3r.layer on a scene root to "wing_body" for the complete
; body with stays but without the stock spoiler. It replaces the default body with a GT Auto
; wing fitted. Its optional moving poses use wing_speed_part_0 through wing_speed_part_3.
; Without that variant the default body and its poses are used in both cases.
camera_roof = 0 1.45 -0.5    ; optional (own GLB): a camera place, x y z [pitch [fov [yaw]]] in glTF frame; the others below
driver = left                ; left | right on a custom body, yes | no to show or hide the figure on any body
; Optional softer paint for a custom GLB. Uncomment the next five lines to try it.
; [material.paint]           ; matches body_paint
; ambient = 0.82             ; brightness in shade
; diffuse = 0.82             ; response to direct light
; specular = 0.48            ; highlight strength
; shininess = 8              ; highlight width (GT4 default)
[lamps]                      ; a body of its own's lamp glows (below)
head = 0.62 0.62 2.07, -0.62 0.62 2.07
tail = 0.62 0.86 -2.08, -0.62 0.86 -2.08
[paints]                     ; a body of its own's colors, in the menus' order: name = #RRGGBB
Carmine Red = #9B1B24
[opponent]
races = am_sunday_*          ; Gran Turismo mode's races whose opponents it may be drawn among (gt4tool ai <disc> events
                             ;   lists the labels; * at the end: every race whose label starts so), as sold
[raw.CHASSIS]                ; bytes of the car's own rows of BRAKE, BRAKECONTROLLER, SUSPENSION, CHASSIS, RACINGMODIFY,
0x1D = 120                   ;   STEER, DRIVETRAIN, GEAR, ENGINE, LSD, FRONTTIRE, REARTIRE, LIGHTWEIGHT, NATUNE, TURBINEKIT,
                             ;   PORTPOLISH, ENGINEBALANCE, DISPLACEMENT, COMPUTER, INTERCOOLER, MUFFLER, CLUTCH, FLYWHEEL,
                             ;   PROPELLERSHAFT, NOS or SUPERCHARGER (docs/formats/database.md),
                             ;   its stock rows; [raw.<TABLE>.all] the shop's parts too, [raw.<TABLE>.<n>] one of
                             ;   them (0 the stock part, then the rest in the disc's order):
                             ;   0x30:u16 = 1000; an error if the donor has no such part as sold
```

For the **car name logo**, use a **2.8:1** canvas to match GT4's 252 × 90 `car_logo2` artwork.
For a sharper logo, export from high-resolution artwork at 1008 × 360 or up to 2016 × 720.
The game accepts PNGs up to 2048 pixels per side for this setting.

A wider canvas can make the logo look too tall in the menu. Keep the artwork in proportion and
add transparent padding to the canvas. For example, add 17 transparent pixels above and below a
768 × 240 logo to get 768 × 274, almost exactly 2.8:1.

Yaw inertia controls how strongly the car resists turning about its vertical axis. In `[body]`, choose one of these
settings for a car built from a donor.

- Omit `yaw_inertia` or use `legacy` to keep existing handling. The donor's inertia scales with mass and size.
- Use `estimated` to scale it using a curve fitted to the European disc's cars. This helps when resizing a light
  car. The estimate has a minimum of 1,800 kg·m².
- Use `donor` to keep the original inertia even after changing weight, length or width.
- Set a value such as `yaw_inertia = 2400` for an exact inertia in kg·m². GT4 stores multiples of 100 from 100 to 25,500.

Both scaling modes keep the original byte when weight, length and width are unchanged. A `[raw.CHASSIS]` write
to `0x1D` takes precedence on that row. For online races, older builds ignore the new key. The lobby rejects a
car if the players build different physics from it.

**Factory equipment and upgrades** are optional. Put these sections in the car file. This car comes with a racing
muffler and Sports S2 tires. Its shop sells two mufflers, the three Sports tire grades and a stage 2 turbo kit
when the donor has them.

```ini
[parts]
stock = muf_racing, tir_s2
shop = muf_*, tir_s*, tbk_2
not_sold = muf_sports

[parts.prices]
muf_racing = 5432
tbk_2 = 100000
tir_s2 = 1234
```

- `stock` changes the equipment on a newly acquired car. Omitted types keep the donor's equipment.
  Use one item per type. `muf_stock` keeps the donor's original muffler. Tires come in pairs.
  Dirt and snow races can still use the car's dedicated tire sets when the shop sells no tires.
  The pit crew can replace the tires the car started on.
- A `shop` list replaces the donor's upgrade list. Leave out `shop` or include `all` to keep the donor's
  upgrades. Use `none` to sell no upgrades.
  `not_sold` removes items after the shop list is built. Standard parts remain available to switch back to.
  GT Auto services and body rigidity work follow the game's usual rules.
- `donor = rx8_03` in `[parts]` supplies missing upgrades specifically requested in `stock` or `shop`.
  For example, `shop = all, nat_2` adds that upgrade to the usual list. Tires always come from the main donor.
- Prices are in database credits. The maximum is 65,535, or 99,999,999 for NA tunes and turbo kits.
  A change applies only to this car. Wildcards work in the shop, exclusion and price lists. Later prices
  override earlier ones, so you can price `muf_*` and then give `muf_racing` a different price.

| Group | Names |
| --- | --- |
| Exhaust | `muf_sports`, `muf_semi_racing`, `muf_racing` |
| Brakes and suspension | `bkt_racing`, `bbl_on`, `sus_sports`, `sus_semi_racing`, `sus_racing`, `sus_original` |
| Engine | `nat_1` through `nat_3`, `ptp_on`, `egb_on`, `dsp_on`, `cpu_on` |
| Forced induction | `tbk_1` through `tbk_5`, `icl_sports`, `icl_racing_big` |
| Gearbox and clutch | `tms_close`, `tms_super_close`, `tms_variable`, `clt_high`, `clt_twin`, `clt_triple` |
| Flywheel and driveline | `fly_light`, `fly_cr_mo`, `fly_light_cr_mo`, `prp_on`, `vcd_on` |
| Differential | `lsd_1`, `lsd_15`, `lsd_2`, `lsd_variable`, `lsd_ayc` |
| Tires | `tir_n1` through `tir_n3`, `tir_s1` through `tir_s3`, `tir_r1` through `tir_r5`, `tir_dirt`, `tir_snow` |
| Weight and aids | `wtr_1` through `wtr_3`, `sms_on`, `tcs_on` |
| Shop only | `nos_on`, `spc_on` |

The disc, car and tuner determine which parts can be sold. If `stock` requests both an NA tune and a turbo
upgrade, the available turbo upgrade takes precedence. The car keeps the game's normal tuning rules.

**Car sounds** are optional. Each path in the car's `[sounds]` section starts at the mod folder.
A pack can share a file among cars. Leave out the lines you don't need.

```ini
[sounds]
engine = sounds/engine.engn
exhaust = sounds/exhaust.engn
exhaust_1 = sounds/sports.engn
exhaust_2 = sounds/semi_racing.engn
exhaust_3 = sounds/racing.engn
turbo = sounds/whistle.wav
blow_off = sounds/valve.flac
gear_whine = sounds/gears.ogg
backfire = sounds/pop.mp3
backfire_2 = sounds/crackle.wav
```

- The engine and exhaust use GT4 ENGN banks up to 16 MiB each. `exhaust` covers every muffler unless a
  Sports (`_1`), Semi-Racing (`_2`) or Racing (`_3`) bank overrides it. If no usable bank applies, the game
  uses the sound for the fitted parts and `[powertrain] sound_id`.
- Effects accept WAV, FLAC, Ogg Vorbis and MP3. Keep each file within 8 MiB and 20 seconds. Cut `turbo`
  and `gear_whine` as seamless loops. Their pitches follow turbine and shaft speed. A custom gear sound
  enables whine even on a quiet gearbox. The turbo and valve only sound when the simulation calls for them.
- `blow_off` and the two backfires play once per event. Supply either backfire for one pop or both for
  variation. These recordings leave the game's rules for triggering backfires and its camera mix intact.
  Other cars keep their own sounds. A bad recording falls back to the usual effect.

**Making a sound bank** takes one steady recording per engine speed. Name the files after the RPM,
for example `engine_900.wav`, `engine_2500.wav` and `engine_6000.wav`. Make a separate set for the exhaust.

1. Open *Settings → Mods → Car sound editor*. Choose *Add folder* on desktop or *Add recording* for individual
   clips. The editor reads the RPM from each name. Set *Loop fade on import* to zero for clips already looped.
2. Select a recording to adjust its RPM and volume. Use 1 to 64 distinct speeds from 200 to 32,000 RPM.
   *Play* holds the preview at the selected RPM. Move *Preview RPM* to listen between layers, or use
   *Sweep through layers* to hear the transitions automatically.
3. Choose the sound under *Export*. Save the bank to the mod's `sounds/` folder and put the line shown
   under `[sounds]` in the car file. If you rename the bank, change the path to match.

The same tools work from the command line without a disc. These commands build a bank with a 20 ms loop
fade, list its layers, render a six-second sweep using the race player, and extract its loops for editing.
Keep the original recordings. Rebuilding from extracted WAVs adds another round of ADPCM compression.

```sh
gt4tool soundpack bank recordings/engine engine.engn --fade 20
gt4tool soundpack info engine.engn
gt4tool soundpack preview engine.engn sweep.wav 900 6000 6
gt4tool soundpack unpack engine.engn extracted
```

**Paint chips** let the menus show up to four colors while the model keeps the tint in `[paints]`.
In the mod's `mod.ini`, match each chip to the paint name. A car file can override the pack's chip of the same name.

```ini
[chips]
Club Edition = #10345C, #FAFAF0, #C82010
```

For an individual livery, put `chip = #10345C, #FAFAF0, #C82010` under `[livery]` in its file.
Single-color lists use the first color.

If a car loads with a format warning, open it in *Settings → Mods* to see which settings were skipped.
`[exhaust_smoke]` has no effect. Cars with `[dealer]` keys `kit` or `kit_of` remain separate cars.

Whether GT Auto changes the wing is the donor's: each of the disc's cars says so, most racing cars refusing it.
A car with an always-open donor (`caterham_7_fb_02`, `prowler_02`) keeps its driver in a full field, and enters the event halls,
which the donor itself may not.
`[car] allow_wing = no` blocks replacement (for example, a spoiler baked into the body) and `yes` permits it, in any
category. For a road car with a removable spoiler, put the original spoiler only in the default body and model the
stays from the boot surface to the `wing` mount in `wing_body`.
The two roots can reuse unchanged meshes. GT4R does not identify a spoiler from mesh names.

`[model] driver = no` hides the driver in races and replays, even on a borrowed body. `yes` keeps the usual driver.
For a custom body, `[model] driver = left` or `right` sets the driver's side and takes precedence over
`[car] driver_side`. In races the driver figure then sits in the other seat, holding a steering wheel and pedals moved across with
it. A gear lever on the center console stays there, one beside the seat moves beside the new seat, and the driver
changes gear with the hand on the lever's side. A co-driver changes seats too. The in-car view stays where the body car
has it (on the car's centerline), and VR's *Match the car* seat follows the driver. A centered seat (single-seaters, the
handlebar cockpits) has no side and stays. Without a body of the mod's own the side stays the same and the log says
so: the body car's interior is drawn, with its own seat. If the body fails to load, the body car's body and seat are drawn.

The cameras on a body of the mod's own, in the race and in replays, are the body car's, stretched to the car's dimensions
(but the chase view, which keeps the body car's distance: the disc's cars have it 6 m back at nearly any length),
unless `[model] camera_<name>` places them: `x y z`, then optionally the pitch in degrees (positive looks up), the lens's
angle as the car files give it (20 to 120 degrees; the picture shows more: 52, the roof view's, shows about 71 degrees across
a 4:3 picture) and the yaw (positive looks right, 180 back), each the body car's when left out:

| Key | View |
|---|---|
| `camera_driver` | the in-car view's eye (also VR's and the player's own cameras'), which looks straight ahead with its own lens |
| `camera_driver_left`, `camera_driver_right` | a replay's look aside; at `camera_driver` when only that is given |
| `camera_chase` | the chase view, which keeps its own angle and lens |
| `camera_roof` | the roof view |
| `camera_bonnet`, `camera_interior` | Gran Turismo 4 Spec II's bonnet and interior views; no use on the other discs |
| `camera_front_bumper`, `camera_rear_bumper` | the bumpers |
| `camera_roof_ahead`, `camera_roof_back` | replays: over the roof, looking ahead (not on Spec II, whose roof view has its place) and back |
| `camera_side_left`, `camera_side_right` | replays: beside the cabin, looking back |
| `camera_wheel_left_ahead`, `camera_wheel_right_ahead`, `camera_wheel_left_back`, `camera_wheel_right_back` | replays: low beside the car, looking at its wheels |
| `camera_behind`, `camera_ahead` | replays: outside the car, behind (not on Spec II, whose interior view has its place) and ahead of it |

`[powertrain] aspiration` is how the car breathes as sold, whatever its donor: the garage's column, the events' entry rules,
the exhaust's sound, the boost gauge and the turbo's lag follow it. A turbo whose donor has one keeps the donor's boost unless
`boost_bar` or `boost_rpm` is given; otherwise it is 0.8 bar, reached at the engine speed of the greatest torque. `curve` is the torque with
the turbo at work, so the figures do not change. A kit of the shop's fitted by `[parts] stock` (`tbk_1`...) takes the place of this turbo,
boost and power included. The game marks supercharged cars but adds no part or sound for it: the
curve holds its effect. Any other text is only shown in the specs, and the donor's turbo stays. The game has no fuel type
(its one diesel, the BMW 120d, is a turbo like any other), and only its two Priuses and the Insight, as donors, are hybrids.

Use `[raw.SUSPENSION.all]` and `[raw.LSD.all]` for settings that must carry over to shop upgrades.
Without `.all` the values apply only to stock parts. Set the default and ensure it lies within the
minimum and maximum of each part, as the game clamps settings when equipping it. Leave the differential
type and adjustment limits specific to each upgrade unless you intend to replace those too.

`[car] tuners` names the tune shops besides its maker's that take the car (`tuners = Nismo, HKS`, or `none`). Left out, they are
the donor's if both are of one brand.

`[model] cockpit = <label>` puts the driver of a car of the disc in a body of the mod's own, in every race, whatever the donor and
the size of the field: an open one (`caterham_7_fb_02`, `cobra_67`, `formula_gran_turismo_04`...). `driver_seat = x y z` moves him,
with his steering wheel, pedals and lever, to that seat, and `steering_wheel = x y z [radius [tilt]]` puts the wheel his hands hold elsewhere
(meters from the ground, as `exhaust`; its radius in meters and its tilt in degrees, 0 upright, 90 flat, are that car's when left out).
The figure alone is drawn: the wheel itself is the body's.

The car uses the donor's database rows (docs/formats/database.md "Mod cars") for racing, sales, tuning, saves and replays.
The body model fits the car's length, wheelbase, width and height, with the wheel arches over the wheels. A custom glTF
body uses meters, +Y up, the car facing +Z and the origin on the ground midway between the axles. Materials are matched
by name as in GT3 Revisited, with paint materials using the chosen `[paints]` color.

The body car supplies the wheels unless `[model] wheel` chooses a rim, lamp glows unless `[lamps]` places them,
driver and camera positions, and pictures unless the mod supplies its own. Its cast and contact shadows fit the new
dimensions even for a custom body. The headlight projection moves with the nose and keeps its reach.
The dealer offers every color in `[paints]`. With borrowed paints, the dealer hides the last color only if the body
car does.

A mod car can choose its default rim with `[model] wheel = <label>`: a wheel from the disc or an enabled wheel pack.
The menus and races use it when no other wheel is fitted; a wheel selected in GT Auto or for a race entry takes
precedence. Without this setting the body car's wheels are kept. The wheel pack must also be installed and enabled.
A missing rim falls back to the body car's wheels, with a warning in the log.

`wheel` puts one rim on all four wheels. A car whose axles wear different rims (a narrow front rim and a wide rear one)
gives each axle its own, `[model] wheel_front = <label>` and `wheel_rear = <label>`. Either one takes the place of
`wheel` on its axle only; an axle with neither keeps the body car's rim. Each rim is sized to its own axle's tires
(`[tires] front` and `rear`), turns with its own spinning picture or turning rim, and keeps its own showroom wheel up
close. A wheel bought in GT Auto or chosen for a race entry goes on all four wheels, as on any car. A rear rim that is
not installed leaves the rear on the body car's rims (the log says so). At the farthest level of detail, where the body
car's model draws its own wheels, all four show the front rim's face.

A mod car can paint its tires with a picture of its own, `[model] tire = <png>` (grooved treads, lettered sidewalls,
rally tires), and `tire_blur = <png>` for the tires turning fast (without it, the still picture turns). The body car's
tire shape, size, shine and lighting stay; only the picture changes, in the menus, in races at every level of detail and
on the showroom wheels. The picture is laid out as GT3 Revisited's (its MODDING.md, "The tires' picture"), so one picture
serves a car in both games, whatever its body car:

- **Down the picture**, across the tire: the top half is the tread, from its inner edge (the top row) to its outer edge
  (the middle row); the next eighth is the shoulder; the bottom three eighths are the sidewall, down to the rim (the
  bottom row). The inner side shows the same rows as the outer.
- **Across the picture**, round the tire: as many times round as the body car's own picture goes (twice for most of the
  disc's cars, once for others, the Formula GT among them).
- No mipmaps, as the disc's tires (128 x 64 in races, 256 x 128 in the menus): a picture much larger than that shimmers.
  At most 2048 x 2048, PNG only. If the still picture fails to load, the car keeps the body car's tires. If only the
  turning picture fails, the still picture turns. The log names the file.

Each axle can wear a picture of its own, so the front and rear tires can have different treads (slicks on one axle, a
rain pattern on the other): `[model] tire_front = <png>` and `tire_rear = <png>`, with `tire_blur_front` and
`tire_blur_rear` for their turning pictures. `tire` still covers both axles, and `tire_front` or `tire_rear` takes its
place on that axle only, so a car can give `tire` and one of the two. On each axle:

- The still picture is the axle's own; if that is left out or fails to load, `tire`'s; else the body car's.
- The turning picture is the axle's own turning one (`tire_blur_front` or `tire_blur_rear`); else, on an axle that wears
  `tire`'s picture, `tire_blur`; else the axle's still picture turns. A turning picture without a still one changes
  nothing.

Each picture follows the layout above and is read once, however many axles wear it. The game keeps about 64 MiB of
decoded tire pictures (two cars' still and turning pictures at 2048 x 2048); a car with more large pictures than that
reads the others again when it is next built.

After editing or replacing a tire picture, reopen **Settings → Mods** to scan the files again. The next time you
view or race the car it uses the new pictures. All its tire pictures go with the car when another player downloads it
in Online battle. Each PNG must be at most 4 MiB for sharing. Players who already have the car keep their local copy.
Players on older builds see a substitute car if a download includes a picture named only by a per-axle key.
A car whose `tire`, `tire_blur`, `tire_front`, `tire_rear`, `tire_blur_front` or `tire_blur_rear` file is missing, not a `.png` file, not a PNG picture of at most 2048 x 2048, or named
twice in different capitals (`Tire.png` and `tire.png`, also with a dealer picture or body) still drives with the
fallback above on your own copy, but it is not shared: the lobby says why, and the other players see a substitute car.
Fix the file and reopen **Settings → Mods** to share it again.

Custom `.glb` bodies plug into GT4's race LOD system (mid-distance LOD 1, far and rear-view mirror LOD 2, and the
`Car detail` frame-rate budget): author your own levels under `LOD 0`, `LOD 1`, and `LOD 2` nodes in the `.glb`
(see GT3 Revisited's `MODDING.md` "Levels of detail (LODs)"). For single-LOD high-poly meshes (over 20,000 triangles)
that do not include authored LODs, players can opt into automatic LOD 1 and LOD 2 generation on load via **Settings →
Display → Generate LODs for mod cars** (`[video] generate_mod_lods = on`, off by default; used when **Car detail in
races** is `Original` or `High`), keeping LOD 0 untouched close up and in menus/photo mode.

**Rising spoilers and air brakes.** A body can use the same four moving-part values as a disc car.
The usual `.glb` roots show the car at rest. For each value used, add a root in the same scene with
`"extras":{"gt3r":{"layer":"speed_part_0"}}` (slots `0` to `3`). Its children show the whole body with
just that part fully out. Reuse the same meshes in the same order and change the moving nodes' transforms.
The game blends the changed triangles, including their reflections, and uses the rest pose's materials.
Authored LODs move too when each pose has the same ones: if the mesh topology differs, the car stays at rest and the log
says why. With **Generate LODs for mod cars** on, a body without authored LODs moves its parts close up, and the
generated far levels show them at rest.

The donor supplies the controller unless overridden. For example, `[raw.RACINGMODIFY]` with `0x18 = 1`,
`0x19 = 60`, `0x1A = 80`, `0x1B = 10` on separate lines raises slot 0 at 80 km/h and retracts it below
60 km/h, taking one second each way. This moves the model; it does not set downforce.
Type 6 uses slot 0 as an air brake (partly raised at speed, fully out under braking). Type 4 uses
slots 0 and 1 for the two directions of lateral acceleration, and 2 and 3 for the same movements
combined with braking. Give each slot its own moving vertices: the offsets from rest are added.

For a walkthrough, see [Painting and baking a mod car](CAR_TEXTURES.md). It shows how to build the sheen
into a body texture and tune the moving highlights and reflections separately.

`[material.<name>]` is the same section as GT3 Revisited's (its MODDING.md "Material settings"): the lighting
(`ambient`, `diffuse`, `specular`, `emission`, `shininess`) and the reflection pass (`reflection`, its weight from 0 to
1, 0 for none) of the body's materials whose names contain `<name>`, as the game's own car models set them per material.
The reflection passes are weighed as Gran Turismo 4 weighs a car's, by the course's factors, unless a section gives a
material's pass rows of its own (`reflection_c0`, `reflection_c1`), as a draw with its own factors keeps them.
A material without a section is lit as Gran Turismo 4's own cars most often light that kind of surface (measured over
the disc's 807 car files and each of their paints): paint with ambient 1, diffuse 1, specular 1, shininess 8 and a
reflection of 0.5; glass with ambient 1, diffuse 1, no highlight and a reflection of 0.5; chrome and metal the same with a
reflection of 0.3; lamps with emission 1 (a brake lamp's while braking); everything else ambient 1, diffuse 1 and no
reflection. These differ from GT3 Revisited's defaults, which are Gran Turismo 3's cars' (no highlight, a full
reflection). glTF colors are linear, as a 3D program exports them: they show as the program shows them.

For a `.glb` body with `extras.gt3r.lighting` on a material, `emission` sets its steady light and
`lampEmission` adds light as the brake comes on. This also works on additive materials and moving
body parts with both Original and Full lighting.

`[lamps]` is the same section as GT3 Revisited's (its MODDING.md "Lamps"): `head =` (every lamp lit with the lights on,
markers and a racing car's rear light too), `tail =` (the rear lamps lit with the lights on) and `brake =` (lit while
braking) list the glows' points, x y z in the body's glTF frame with a comma between them, each list in place of the body
car's. A list left out keeps the body car's, but `brake` takes `tail`'s points; a list written empty (`brake =`) is none.
A glow is lit as the body car's nearest lamp of its list, turned to its side of the car (its color, beam, size, flashing).
`head_scale =`, `tail_scale =` and `brake_scale =` size a list's glows against the course's lamp (1 = normal; two numbers:
a bar, wide and high). After its point a lamp can set any of `faces x y z` (the way it shines), `across x y z` (a bar's
long side), `scale a [b]`, `test x y z` (the point tested for being in sight, on or just outside the lens),
`color r g b` (0 to 1), `power n` (its beam's narrowness, 0 to 32: 16 a headlamp's, 4 a tail lamp's), `fade 0|1` (a
brake lamp lit only while braking, or fading with the brake), `flash n phase` (pattern 1 or 2; a pace car's beacons) and
`spoiler 0|1` (out with a wing fitted). A lamp giving `faces`, `color` and `power` takes nothing from the body car.
`gt4tool car-lamps <disc> <car label>` prints a disc car's lamps so, every field set, for a body standing where that car
does: the same lamps read back. A mod car is at the end of its maker's dealer and of its maker's page in Arcade (always available
there). The Mods page lists each mod's cars, and why one is not in the game (and, from launch, a car whose brand no dealer
sells: it is sold at its maker's); `gt4tool modcar <disc> <mods folder>
[disc:<label> ...]` also lists the factory upgrades and shop prices and compares the car's weight, power, gears
and tires with its donor's. A save keeps the car by a code its label
gives: with its mod removed (or switched off) the garage leaves the car out and the save keeps it as it was, the car driven
too (no car is driven meanwhile); with the mod back the car is there again. A mod installed while the game runs (the Mods
page, a download in a Multi-LAN Race) adds its cars to the dealers and pages at once; a mod switched off or removed while
the game runs takes its cars out of them at once, and the garage keeps a car of it as a game loaded without the mod does
(its place kept, the car back with the mod). In a Multi-LAN Race a player who lacks
another's mod car and has its donors can download the car definition, pictures, models and named sound banks and recordings.
The game checks the files and installs them as a mod of
their own (`mods/dl-<number>/`). Gran Turismo 4 Prologue takes no mod cars. In *Car database*, *Export > Export car* (Start) writes the car shown whole as a mod, `mods/cars_<disc>/`, for your other discs (it is
off on the disc it came from): its rows of the database in a records file, its models and pictures. A disc that has the
car makes it from its own; one that lacks it (the European disc's Vauxhalls on the American disc) takes the rows from
the file, the rows it has under the same names its own. The exported files are your disc's: keep them for your own use;
online, an exported car is never sent.

**Mod makers** are text files too, `mods/<name>/makers/<key>.ini` (the file's name is the maker's key: letters, digits and
`_`): a maker the game does not have, whose cars (`[car] maker =` its name or key) are its own. It gets a dealer on its
country's page of Gran Turismo mode after the disc's dealers and a button on its country's row of Arcade's makers' page,
with the mod's pictures, its name on the pages, the car picker and the Car database, and its line on the country page; the
Mods page lists each mod's makers, "in the game" or why not:

```ini
[maker]
name = Voltra                       ; what the pages show
country = US                        ; JP, US, GB, DE, FR, IT, AU, KR, BE, NL, SE or ES (GT3 Revisited's region = us .. works too)
description = Voltra: electric cars from a mod.   ; the country page's line about it (default: the name)
icon = images/voltra_icon.png       ; the country page's button, 128 x 84 (Arcade's at half its size)
logo = images/voltra_logo.png       ; the dealer page's logo, 378 x 135 (also its tune shop's button)
```

A maker the game has already is not a new one: its cars name it in `[car] maker`. The dealer page's moving picture at its top
is left empty unless the mod has one, `files/piece/tuner_screen/<key>.strb`, in the disc's format. Spec II's dealer page
fades between still pictures instead: `files/piece/tuner_screen/img/<key>_0.img`, `<key>_1.img` and so on without a gap,
each a 960 x 450 picture in the format of Spec II's own; one alone stays on the page. They are counted when Gran Turismo
mode starts and again when a mod is installed or switched on or off. A mod may have both. A file with `type = electric` is not loaded: the game has no drive without an engine (its motors,
the Priuses', the Insight's and the DN-X's, each work beside one; a car made from one of them keeps it), and a drive of
ours would behave as no car of the game does; one gear and a curve of your own come closest.

**Mod wheels** are text files in GT3 Revisited's format, `mods/<name>/wheels/<label>.ini` (its MODDING.md, "Adding
wheels"), sold at GT Auto's wheel shop for Cr. 500 like the disc's. A wheel whose `brand` is one of the shop's wheel makers
(Bridgestone, BBS, Dunlop, Enkei, Falken, OZ, RAYS, Speedline, Yokohama; "OZ" is enough) is on that maker's list. Any other
brand is a maker of its own, as in GT3 Revisited: a button after the disc's makers on the makers' page (the mod's `[brand]
logo`, shown 178 x 58, else the brand's name in the menu font), *Used Wheels* under them, and the page scrolls to follow the
cursor or a finger's drag. Its rim is a rim of the disc (`model = disc:<rim>`,
the files `wheel/lod/<rim>` and `wheel/menu/<rim>`), a file of the mod's in that format (MDLS), or a binary glTF rim made as
GT3 Revisited's MODDING.md says ("The rim model"), which a `[shape]` may reshape; the car wears it in the showroom and in
races. The shop shows the mod's `picture`, else the disc rim's own tile, else one drawn from the rim's face. A save keeps a fitted wheel by a code its label gives; with its mod off the car shows its own wheels.
With showroom wheels in races on (`[video] showroom_wheels`), a glTF showroom rim (`menu`) keeps its own texture up close in races, unless the
`[wheel]` section says `race_texture = yes`: then it takes the race rim's (`race`) colors, as a disc rim's showroom wheel does.
A disc rim has a turning face, its picture blurred, which the races draw once the wheel turns fast; a glTF race rim is the same
rim turning unless `race_blur = models/<rim>_blur.glb` names one for that (the mod folder's path, made as the race rim; a
`[shape]` does not reshape it).

Online battle can share wheels made with disc rim labels or `.glb` files. The package includes the wheel's
pictures and optional turning rim. A native MDLS file stays local. If you skip a
wheel or the owner can't share it, the car races on its stock wheels.

In *Car database*, *Export > Export wheels to shop* (Select) puts the shown car's stock wheels (its rim,
`wheel/lod/<the car's model>`) into this disc's wheel shop, under the car's maker (Acura's button, after the disc's makers),
named as the car: the mod `mods/wheels_<disc>/`, one file per car, `<rim>_stock`.
The button then reads *Remove wheels from shop* and takes them out again (a car wearing them keeps them in the save).

<a id="mod-courses"></a>

**Mod courses** are text files, `mods/<name>/courses/<label>.ini` (GT3 Revisited's keys, its MODDING.md "Course recipes";
the label: a-z, 0-9 and _, not a course of the disc). Each is a recipe: the course it starts from, parts of other courses
put in, and the road's conditions; the game makes the course's files (`crs/<label>` and its drivers' file
`crs/<label>.ad`) from the disc when a race reads them. Quick race lists the mods' courses after the disc's, under Arcade's
Single Race. Online battle lists them too. For a shareable course, keep its files in one mod and use labels for
parts on the disc. The host converts `.glb` sources to course files for the download. Keep the finished package
within 128 MiB for a direct download or 32 MiB for guests using the relay. The host measures
the course inputs and re-encoded pictures it packages, regardless of the original ZIP size or
how you installed the mod. A guest with the same course already installed can join over the
relay without downloading it. The host still has to build a package within 128 MiB.

```ini
[course]
name = Autumn Ring Wet      ; as the lists and the menus show it (else the label, also for letters the disc's fonts lack)
base = autumn               ; the course it starts from: a course of the disc (gt4tool db <disc> courses lists the labels),
                            ;   or a file of the mod (a course file, or a .glb gt4tool course-glb wrote); without a base
                            ;   the mod's own course file, files/crs/<label> (with files/crs/<label>.ad)
surface = tarmac            ; tarmac | dirt | snow: the tires the course asks for (else the base's)
cars = 6                    ; the most cars in a race on it, yours included, 1 to 6 (else the base's; 6 without a base)
[parts]                     ; in this order, each from a course of the disc or a file of the mod
sky = tsukuba_wet           ; scenery, reflection_scenery, road_reflection, after_cars, sky, backdrop, smoke, road,
                            ;   billboards, environment, ambience, effects (docs/formats/course.md "Course recipes")
[conditions]
road = wet                  ; wet | dry: every triangle of the road wet or dry; wet: the course's surface is wet (the
                            ;   wet tires, the wet surfaces' grip, sound and spray)
like = tsukuba_wet          ; the wet settings of that course: the road reflection, its lamp streaks, the spray
```

A course .glb's road layer may be reshaped in a 3D program (vertices moved, triangles added or taken away): the course's
road is made again around it, and the cars drive on the new shape (the scenery, the walls and the start places stay
where they were). A course .glb's "scenery" layer replaced by a model made in a 3D program (`[parts] scenery =
<file>.glb`) becomes the course's scenery: drawn whole, with its own textures (PNG pictures up to 1024 pixels a side, tiled, cut out or
see-through; GT3 Revisited's MODDING.md "Textures of your own scenery") and its vertex colors, without lighting (docs/formats/course.md "A scenery
made in a 3D program"). A part is the group of sections that only work together: the road part is the road with its walls, start grid and
checkpoints, the drivers' lines (the drivers' file), the map, the replay cameras and the cones. A file part takes only the
part's sections of the file. The course's row in the database is its base's (a course of the disc), else Tsukuba's
(a rolling start, fuel and B-spec), with the surface and the most cars the recipe gives. A recipe that names only its base gives that course's files byte for byte;
`gt4tool course-recipe <disc> <ini> <out>` writes what a recipe makes (and `<out>.ad`). What is wrong with a recipe is in
the log, and its course is left out of the lists.

Of two mods' courses of the same label the one of the mod with the higher priority is taken. A dirt or snow base keeps its
surface (it cannot be made wet). A mod's event may be raced on a mod course (`course = <label>`).

A mod course may also have **weather**, drawn and played over the race and not part of the course's files:

```ini
[weather]
rain = heavy                ; off | light | heavy | 0..1: rain falling round the camera, and its hiss
lightning = on              ; on | off: the picture flashing now and then, thunder a few seconds after each flash
darkness = 0.35             ; 0..1: the share of light taken from the picture (an overcast sky comes from [parts])
```

The flashes come at the same moments in a race, its replay and its photos. Settings > Display > *Weather effects* shows all
of it, fewer raindrops, or none (docs/formats/course.md "Course recipes" has a thunderstorm on Tsukuba).

A mod course stands in Arcade's course lists and on Gran Turismo mode's course pages beside the disc's, with the same
buttons there. What the menus show of it is in `[menu]`, all of it optional:

```ini
[menu]
category = world            ; world | original | city | dirt: the list it stands in (else dirt on dirt and snow, original on tarmac)
short_name = A Course       ; on Arcade's narrow buttons (else its name)
description = A course.     ; the line on Gran Turismo mode's page (description.ES, .FR, .DE, .IT, .JP...: in that language)
photo = images/course.png   ; a PNG of the mod's folder: the page's photo and Arcade's background (else piece/crs_pict's photo)
thumb = images/mini.png     ; the small picture on course lists
map = images/map.png        ; the course's outline (else drawn from its drivers' line)
logo = images/logo.png      ; its logo (else files/piece/crs_logo/<label>.img, else its outline)
length = 4011               ; meters (else its drivers' line's)
height = 33                 ; meters between its lowest and its highest place
week = 12                   ; opened after that many weeks of Gran Turismo mode, with the map's notice (else open from the start)
```

When a key is missing from `[menu]`, the game also looks for `category`, `short_name`, `description` and `height`
in `[course]` and for `photo`, `thumb`, `map` and `logo` in `[pictures]`. The categories `circuit` and `road`
mean `world` and `original` respectively.

Online battle includes the course's menu details and referenced PNGs in the download.
Keep the pictures inside the mod folder, at most 2048 pixels per side and 4 MiB each.
The game rewrites picture paths for the downloaded copy. Players on older builds may need
to update to join a race on a course with these settings.

A course `r_<label>` of a mod is the reverse of its course `<label>`, as the disc's.
A mod course's records (best laps, B-spec marks) are kept beside the save in `<save>.modcourses`; the save itself holds only the disc's courses.

## Sound effect volume

A mod can set a fixed gain or offer a slider in **Mod settings**. This example
halves the exhaust level and lets the player adjust gearbox whine.

```ini
[sound_effects]
exhaust = 0.5

[settings.gears]
type = slider
label = Gearbox whine (%)
sound = turbine2
min = 0
max = 100
step = 1
default = 100
```

Fixed gains range from 0 (silent) to 1 (original level). Sliders use 0 to 100.
Use the exact effect name, or `engine`, `exhaust` or `wind` for the three
vehicle sound banks. Run `gt4tool sound game.iso effects` to list effect names for your disc.
Custom car recordings use the same controls as the effects they replace.

Each sound can have one slider per mod. It overrides a fixed gain for the
same sound in that mod. The highest-priority enabled mod wins for each sound.
The game's overall sound effects volume still applies.

## Your music

Put MP3, FLAC, WAV or Ogg Vorbis files in `music/` in the data folder. Subfolders work too.
On Android, open *GT4 Revisited > music* in Files. To use a different location, choose *Settings > Audio >
Music folder*. On Android, grant music access and choose a local folder with the system picker. Cloud
folders are unsupported. Select *Songs* to scan again. The app counts and skips unreadable tracks and
unsupported formats such as AAC, Opus and WMA.

Set *Race music* to *Original soundtrack*, *Your songs* or *Both*. The jukebox on the Gran Turismo mode
map sets playback order for both lists. In order, *Both* alternates between them. In shuffle mode, the
chance of picking each list depends on how many unplayed songs it has left. *Custom playlist* lets you
include or exclude individual songs. New songs start enabled. The app measures each song as it first
plays and samples eight original tracks between races to match average volume. It adjusts the volume gradually.

*Music at race start* lets you pick *Next track* or *Repeat last track*. Enable *Show track on pause*
to see the title and artist. While paused, use L1 or R1 to skip, or hold either button to skip every
0.3 seconds. Playback resumes with the race. To skip while driving, assign buttons in *Settings > Controls*
or enable the song buttons in the touch layout. The new title appears briefly. Replay captions use the
song's tags.

A mod's recording of the menus' music plays in place of a piece of the sequenced music: `files/music/<region>/<piece>.wav`
(or `.flac`, `.ogg`, `.mp3`; also `files/music/<piece>.<ext>`), `<piece>` being the piece's file name in the disc's
`mid.inf` without `.mid` (`gt4mn-02` for the map's second piece, `gt4ac-01` for Arcade's: `gt4tool sound <disc> music`).
It loops at its own loop points (a WAV's `smpl` loop, or `LOOPSTART` with `LOOPEND` or `LOOPLENGTH` tags in a FLAC or Ogg
file), else from its start, at the level the game streams its music at; a fade out of the menus' music stops it at once.

A race pauses when its window loses the focus (unless the controller is set to keep driving) and when
the pad or wheel is unplugged. Rumble, triggers and force feedback are sent only while you drive: they
stop on a pause, a replay, the menus and the end of a run.

## Racing others (Online battle)

*Online battle* on the home screen, or Arcade's *Multi-LAN Race*, opens the online lobby: up to six copies of the game
race each other, each player with their own car. Every copy needs a disc of the same region: the US and Korean releases
race each other, and the European, Japanese, Simplified Chinese and Traditional Chinese releases each race only their own
(their cars handle differently), and so do the US online public test and Spec II. Another modified copy, or a release the game has not been tested with, meets only the same files.
Gran Turismo 4: Prologue has no such race. Leaving the lobby goes back to where it was opened.

1. The first page connects. *Create session* and *Join with code* go through a relay server, for players who are not
   on one network: the first time, the server's name is offered to confirm or change, and nothing is sent to any server
   before that. *Host a race* opens a lobby on the local network (UDP port 47634, or one of the next three); *Join by
   address* takes the host's address. Lobbies found on the local network are listed below the relay server: Cross joins one.
2. The header shows the session code or direct address and who is waiting. Select copies the code or the host's
   address with its port. If the host has several addresses, choose the one to share.
   The list shows drivers in starting order. Your position is gold. Select a driver to see car details and connection
   information. Select the circuit picture to change the course as host, or your car picture to choose another car
   before you ready up. Open *Race rules* below the list for laps, race settings and car restrictions.
   The host sets *Race display mods* before guests ready up. *Off* (the default) keeps them off for everyone.
   *Player only* allows local instruments and timing. *Full* adds opponent data for radar and timing towers. Each player
   still turns on their own mods. Everyone sees the rule and it stays fixed through the race.
   Camera cuts, results export and offline event rules remain disabled in online races.
   The host sets the course, laps, connection limit for contact, tire wear and boost. Open *Course* to preview
   disc and installed mod courses. L2 or F opens *Find*. Accept the search to filter the list, then press Cross or
   *Use course* to apply the highlighted layout. Triangle or *Back* leaves the race unchanged.
   If you need the host's **mod course**, choose **Download** or **Leave lobby**. Everyone needs the same
   course before the race can start. The game checks the download and keeps it for next time. If your own course
   has the same label but different contents, disable it before rejoining. The mod car rule only applies to cars.
3. *Car rules* opens a page with what may race: mod cars, tuned garage cars, changed settings, any car or each player's
   favorites (the game's own list, from Arcade's car pages; garage cars always), a type, a drivetrain, an aspiration and a power limit. *Allowed tires* opens the list of
   tire kinds. The host changes them; everyone sees them and how many of their own cars are allowed.
4. *CPU cars* adds cars the computer drives: players and CPU cars together fill up to six places, fewer on a course that
   holds fewer. Each has its car, color and skill (Beginner, Professional or Extreme, as the game's own events), and the
   host runs them. The players' starting place here applies to *Join order*.
   Select *Starting grid* at the top of the list to open the grid editor. Everyone can look. Only the host can change it.

   - **Join order** is the default. Players line up in the order they joined.
   - **Manual** lets the host move any driver, including a CPU car. On a controller or keyboard, use Left and Right
     to choose Manual, then Down to reach the drivers. Confirm a driver, choose a position with Up and Down, then
     confirm again. Back cancels a pending move. Left and Right on a driver move them one place. With a mouse or
     touchscreen, drag anywhere on a row with a six-dot handle or select a driver and then a destination.
     The highlighted position shows where the driver will land. Release outside the list to cancel a drag.
     New arrivals go to the back.
   - **Random** draws a grid for each race and redraws if the lineup changes.
   - **Results** puts the last race's winner first. **Reverse** puts the last finisher first. Both use join order
     until the room has a result. Drivers without a finish go behind the finishers.

   The host's mode is remembered. Each new room starts with fresh positions and results. If a player has an older
   build without grid support, the lobby shows the fallback and everyone uses join order.

5. Press Square or select your car picture. The current car stays visible above the makers and garage.
   Open a maker to browse its models. Left and Right change paint. Start lists the finishes. If there is just
   one model, its available finishes appear in the list. Triangle or *Back* returns to makers, where you can
   cancel. Cross or *Use car* confirms the selection and returns straight to the lobby.
   Open *Car setup* below the list for paint, tires, tuning, transmission and aids. Your online setup leaves your garage car unchanged. Tires and settings are kept for each car. A car the
   rules do not allow is marked with the reason, and you cannot ready up with it. On a dirt or snow course every car races on
   dirt or snow tires. On [Spec II](#gran-turismo-4-spec-ii), *Driving assists* lets you adjust the two ASM
   settings separately and choose how each assist follows your save.
6. Start focuses *Ready* or *Start race*. Cross confirms. Each guest readies up, and the host's *Start race* begins once everyone is ready and every car races on every copy (a car
   another copy's disc builds differently is named). The host can select a guest, choose *Remove player* and confirm. When a player races a mod car you do not
   have, the game asks before it downloads it. Choose *Skip* to see the donor car. When mods are
   allowed, the game lists missing rims together if they share a download source. Choose *Skip* to see stock
   wheels. A livery you do not have is offered according to Settings' *Other players' liveries*.
   Skip it to see the livery's paint. All three choices let you stay in the lobby.
7. The race goes on for nobody's pause: Start opens the pause window over it, and Select there a list with the view, the
   gearbox and *Retire*. The names stand over the cars, the map has the players' letters, the list at the right the order. A
   player whose connection goes leaves the race; the others race on.
8. Cross on the results goes back to the lobby for another race. When the host goes back, everyone does.

When the game knows a mod's original GameBanana file, choose **Download** and then **GameBanana**
to get that ZIP. You can also choose **Host** for a course or **Player**
for a car, wheel or livery. The size shown is the multiplayer package. The full ZIP can be larger.
If the car came from a pack, the game uses that exact file, even if the author also offers the car
separately. It keeps the most recent pack temporarily so you can get other items from it in the same
lobby without downloading it again. Only items you accept are installed, after the game checks each
one against the lobby's copy. If the file is unavailable or has changed, you can switch to the player
download when the connection allows it. Set *Other players' liveries* to *Ask* to choose a source for liveries.

The in-game mod browser records the original GameBanana file. Multiplayer passes that information
on with each installed course, car, wheel and livery, even when another player sends you the files
directly. If you share the mod in a later lobby, others can choose the same GameBanana file.
The mod browser still manages only the full submissions you installed through it.

Each course, car, wheel or livery package can be up to **128 MiB on a direct connection** or **32 MiB
through the relay**. Joining by code can still give you a direct connection. GameBanana downloads
bypass the relay and keep the 128 MiB package limit. If the relay cannot carry the package and
GameBanana is unavailable, install the matching course before joining or connect directly.
Optional downloads without an available source are skipped.

A link such as `gt4r://join/ABCD-2345` (opened from a browser, a chat or a web page) joins that session as *Join with a
code* does, starting the game when it is not running; `?server=relay.example.org:7650` after it joins through that relay
server, and when it is not your own the game shows its name and asks first. The game registers the link for you each time it starts on Windows, Linux and macOS.

Players joining by code need the same major and minor version. For example, 0.5 and 0.4 players
cannot race together. For LAN or direct connections, use the same patch version too. The lobby
shows who needs to update and keeps your choices in `config.ini`.

```
[online]
server =                 ; gt3r.gameversions.com while unset; empty: none (Settings > Disc & saves, or the lobby's first page)
port = 47634             ; the local network's (the next three are tried too)
name = Player1           ; what the others see
course = tsukuba         ; the host's
laps = 2
grid_order = 0           ; 0 join order, 1 manual, 2 random, 3 results, 4 reverse
ghost_ms = 150           ; contact up to this round trip; 0: always
tire_wear = 0
boost = 0                ; 0 none, 1 weak, 2 strong
max_power = 0            ; PS; 0: no limit
mods = 1                 ; 1 | 0: no mod cars
garage_cars = 1          ; 1 | 0: no cars with parts the car as sold does not have
stock_settings = 0       ; 1: no changed settings
any_car = 1              ; 1 | 0: each player's favorites, and garage cars
category = 0             ; 0 any; 1 .. one type alone
drive = 0                ; 0 any; 1 .. one drivetrain alone
aspiration = 0           ; 0 any; 1 .. one aspiration alone
allowed_tires = 8191     ; the tire kinds allowed, bit k for kind k (8191: all thirteen)
car = ...                ; your car, its paint, gearbox (at | mt), asm, tcs
; Spec II only. Omit a key to follow the save. Each accepts car (use Car setup), 0 (off) or 1 (level 1).
; spec_ii_asm_oversteer = car
; spec_ii_asm_understeer = car
; spec_ii_tcs = car
car_page_filter = allowed ; allowed | all: the cars the car page lists
liveries = ask           ; show (download) | ask | off: other players' liveries

[online_tune]            ; a car's tires and settings for online races
<car> = tires=7;settings=...

[online_cpu]             ; the host's CPU cars
opponents = 0            ; how many
place = 31               ; how many of them start ahead of the players (31: all)
opponent1 = <car>:<paint>:<skill> ; skill 0 Beginner, 1 Professional, 2 Extreme; to opponent5
```

## What works

- **The boot**: the logo, the opening movie, the title with its
  moving background. A game saved in Gran Turismo mode starts again on its map, as the console
  does.
- **Arcade**: Single Race (course categories, the course pages, every maker and car, paints, the
  driving options), the race's menus before and after a race, the race itself (A-spec with the pad,
  B-spec watching the computer drive), the results, the replay, back to Arcade for another race.
  Time Trial and the other race kinds reach their races the same way. The tires of the driving options are the race's, on
  every car of it (dirt and snow courses put on theirs).
- **2 Player Battle**: the course, each player's car, paint and driving options, the race on a split screen (one half above the
  other, or side by side: Settings > Display > **Two-player split**, beside the aspect ratio; side by side needs a picture of
  16:9 or wider, and a narrower one keeps the halves one above the other) with its handicap, boost, tire damage and laps from the options, the
  results, the replay. The second player's controller is the second one connected (Controls); without one, his keys of the
  keyboard. The first player's Start pauses.
- **Options**: every page opens and keeps its values in the data folder; the laps, the units and
  the race settings (the gearbox among them), the button configurations, the vibration and the wheel's
  settings take effect in the races. From the Arcade grid you can change the lap count, tire wear
  and penalties for the next single race. Changing the transmission or driving assists here updates
  Quick Tune. Editing other options keeps your Quick Tune choices.
- **Gran Turismo mode**: a new game (name, introduction), the map, the used car and new car
  showrooms (buying a car, getting in it), the events (the Sunday Cup and the others: the event
  page, the regulations, the pre-race page with the drawn field), racing them for real (A-spec or
  B-spec), the results, the prize page paying the prize, the day going by, the game saving itself
  when you come back to the map, and loading it at the next start.
- **Gran Turismo 3 save transfer**: on Gran Turismo mode's Game Status page (Home, Status), Start ("Transfer game data")
  takes the B and A licenses and up to 100,000 credits from a Gran Turismo 3 game, once each, as the game does from a memory
  card. A page lists the GT3 Revisited games on this computer (its own folder, or the save folder chosen in its Settings;
  the one it plays first) and *Choose a file* takes a GT3 Revisited save (`.sav`), a PS2 memory card image (`.ps2`, `.mcd`), a
  `.psu` or the save's data file, of the US Gran Turismo 3 A-Spec; a card's `BASCUS-97102GAMEDATA` folder or card image put in
  the data folder's `memorycard/` is offered too. On Android and iOS GT3 Revisited's folder is that app's own: choose its save
  with *Choose a file* (on Android the file picker shows GT3 Revisited's files; its saves are in `saves/`). The game then asks
  as it does with a card, naming the save; nothing is written to it. `GT4R_GT3R_DIR` names GT3 Revisited's folder.
  GT4 Prologue games count too for the licenses (B after its first six lessons, B and A after its first 25, as the Japanese and
  European games give them): the Prologue games saved in this app, or a Prologue card image, `.psu` or save file chosen. A
  Prologue game has no credits: the credits are then asked for from a Gran Turismo 3 game.
- **Races**: the courses drawn in full with the computer drivers racing, the three driving views,
  the race display (in the units the options set), the B-spec display and commands, the pause
  menu, the results, the replays through the course's cameras or the car's own.
- **License tests**: the License Center, a test's page, the test driven with its own display and
  trophy times, ended when the car stops in the box or fails (cones, walls, off the course), its
  results with Retry and Exit, the trophy on the license's grid.
- **Later in Gran Turismo mode**: the halls of Professional Events, a championship of five races
  (each race's pre-race page with the points so far, Session Results, Next Race, Abandon), the
  dealers' tune shops (buying a part and fitting it), the calendar going by a day a race.
- **Photo Travel and Photo Lab**: the 15 places with the car you drive; the map (place the car and the
  camera: select them with Cross, the left stick moves them, L2 / R2 turn the car, L1 / R1 zoom), the
  camera (hold Cross on a button, or L1, L2, R1, R2, with the left stick), lens, aperture, focus, filters,
  the wheels' angle, portrait, the aspect and quality options; the photo, saved (Start) with the game's save files in
  the original's format; Photo Lab's list, preview, renaming, deleting and the slide show.

## Watching a B-spec race

Press **R2** (*Display*) to hide the live race display, including the command panel. Press it again to
bring the display back. You can still issue commands and change cars while it's hidden. Pit choices,
refuelling prompts and the results stay visible.

**R1** opens the Race Monitor and returns to the live view with your display setting intact. **Up** and
**Down** follow the car ahead or behind, wrapping between first and last. In fields larger than six, the
six rows scroll with the car you're following. The range above the names shows which places are in view.
Each car keeps its starting letter from A through Z, then AA through AF. The map shows the other cars
as dots when they're outside the table or their letters would overlap.

Press **Cross** in the monitor to switch between the map and lap, pit and sector details. Hold **L1**
and press **Left** or **Right** to change the race speed from 1× to 3×.

## Watching a replay

Up and Down follow the car ahead or behind. Cross changes between the course's cameras and the car's own: there R1 goes through its
places, L1 looks back, L2 and R2 are the cameras beside the cabin, Left and Right held look to the sides. Triangle held zooms in.
Square changes the playback (without the race display, Dive, with it; on Prologue without the display, with it, with it and the pedals), Circle switches the music, L3 plays four times as fast (Dive cuts to the music, between all the cars; there Cross cuts),
Select holds the picture, Start leaves. *Settings > Views & replays* has the depth of field, the vignette, the heat haze and the
in-car camera's shake; its *Views* "All" adds a view without the mirror, the front bumper, a farther chase view and the course's
cameras to the race's views. With the Modern or custom race controls the right stick looks around in the in-car and chase views (Controls' *Look left / right* and *Look ahead / behind*, the stick's whole axes, and *Look left* and *Look right* for buttons and keys, after *Look back*: each can be bound to something else or cleared, as any race control).

With the replay held still (Select), a thin line just above "Press SELECT to resume" shows the time against the replay's
length: L2 and R2 step a frame back or on (held, they keep stepping), L1 jumps 10 seconds back and R1 5 seconds on, Circle
changes the speed (1x, 2x, 4x, 1/4x, 1/2x), Select plays again. The buttons' prompts show above the line from the first of
these and fade 3 seconds after the last. A click or a drag on the line moves to that moment; on a touch screen a tap on it
opens buttons for each of these (-10 s, -1 f, Play, +1 f, +5 s and the speed), which close 4 seconds after the last tap. A
move lands at once or within a few frames; the picture stays as it was until it does, and only a move that takes longer
(far on into a long replay, or on a slow device) shows how far it has come on the line. The race at the moment reached is
the one the replay plays to, lap counts and times with it. At
a speed other than 1x a small tag at the bottom says the speed and the cars are not heard; L3 does nothing meanwhile, and
its four times as fast, if on, is set aside until the speed is 1x again.

## Your own cameras

*Settings > Views & replays > Your cameras* lists custom views. Enabled cameras follow the built-in views
in the order shown. Choose *New camera* to open the editor or select a camera to rename it, change its
*Status*, *Edit the view*, *Move earlier*, *Move later*, *Duplicate*, *Export this camera* or *Delete*.
*Import cameras* appends cameras exported by GT4 Revisited or GT3 Revisited. *Export all cameras*
saves the whole list to one file. A race that ends in one of your cameras starts the next race in it.

From the pre-race screen, open *Options > Screen* and go to *Views & replays*. When you return to
the grid, you can use the updated cameras in the next run. If you disable or delete the camera you
were using, you start in the in-car view.

The camera editor holds a moment of a race still: the course and car of your last race (Tsukuba and the disc's first car
before any), driven by the computer for three seconds from a standing start. The picture is drawn through the camera being
edited, with its HUD and mirror. Its *Camera* page sets the anchor (*Follows the car*: level, trailing its turns as the
chase view does; *Fixed to the car*: pitching and rolling with it; *Hood*: a seat on the bonnet worked out from the car's own
body, with *Fore/aft*, *Sideways* and *Height* sliders; *Driver's seat*: the driver's eye, with the same sliders), then body
roll (how much of the car's roll the view rolls with; the held car rocks while it is set), tilt, field of view, whether your
car is drawn (shown, it is still left out while the camera sits on it looking back across it), the HUD layout (chase or
in-car), *Reset rotation*, *Reset* (the anchor's own starting place: the chase view, the roof view, the bonnet's middle
seat, the driver's eye) and *Undo changes*. Its *Mirror* page shows the rear-view mirror, which looks back from the in-car
view, and moves and sizes it on the picture (*Usual place*, *Usual size*). A drag rotates the camera round the car or
in place, the other button the other way; the middle button or Shift and a drag move it; the wheel moves it nearer or
farther (Ctrl and the wheel: the field of view). On a pad the left stick moves it, the right stick rotates it, L2 and R2 lower
and raise it, the D-pad picks the panel's rows, L1 and R1 turn the page, Select hides the panel, Start saves and Triangle
leaves (asking first when something changed). On a touch screen: one finger rotates, two move it and pinch.

```
[custom_camera1]         ; one section per camera, in the change-view order
id = 1                   ; the camera's number ([cameras] last_view keeps 1000 + it)
name = Camera 1
enabled = yes
mount = follow           ; follow | body | hood | incar
x = 0  y = 0.7  z = 6    ; metres from the driver's eye: right, up, back (hood and incar: the seat's nudge)
yaw = 0  pitch = 0  roll = 0 ; degrees: turned right, up, tilted clockwise
body_roll = 100          ; 0 .. 100
fov = 47.9               ; degrees, up and down
car = shown              ; shown | hidden
hud = chase              ; chase | incar
mirror = off             ; on | off
mirror_x = 0.5  mirror_y = 0.116  mirror_size = 1
```

## Photo mode (the free camera)

R3 opens it over a replay held still (Select), over the Replay Theater's and the photo drive's own photo mode, and over the
race's pause in any race but an online one. Look for "R3 photo mode" at the top, or above or below the pause menu
when B-spec commands are on screen. The camera moves freely around the paused scene. The left stick moves it
horizontally, the right stick turns it, L2 and R2 lower and raise it,
L1 and R1 zoom, Triangle held with L1 or R1 rolls, L3 moves faster. Square held half a second focuses where the crosshair
points (the marks flash red); a car there is the one the camera pans with while the shutter is open. Select shows the camera
menu: Camera (Roadside: stands by the road and pans with the focused car; Fixed to car: rides with it), Shutter (1/1000 to
1/8 s), Aperture (f/1.4 to f/22), Aspect (16:9, 4:3), Orientation (landscape, portrait) and Grid (thirds, square diagonals,
golden triangle). A second after the camera stops the photo builds from 64 pictures, the line along the bottom showing how far:
the cars blur across the shutter, the course's flags, people, signs and lights move on while it is open, and the depth of
field is a real lens's at that focal length and f-number. Cross saves the
picture alone as `screenshots/GT4R photo <date> <time>.png` in the data folder. Start hides the controls' legend; Circle goes
back. On a touch screen: a stick, UP and DOWN, ROLL, MENU, SAVE and BACK, the crosshair to focus, a finger on the picture to
aim and two to zoom. It is not available in a VR headset.

In the Replay Theater and the photo drive, R3 (or the button at the top) switches between the game's own photo pause and
this photo mode, and the one last used is the one Select opens next time (*Settings > Views & replays > Replay pause*). Opened in place of
the photo pause, the replay goes on when it closes; opened over a replay held still, it stays held.

Over a replay, this photo mode's "Video export" button (Triangle with Right on a pad) opens the video export's setup over
the held replay: the replay camera (Normal or Dive), output (MP4, or PNG frames with a WAV where there is no MP4 encoder),
frame rate, size, aspect, shutter angle, samples a frame, reflections a frame, sound and music, and with the music on the
song the video starts with (L1 / R1 or a tap on the song box's halves; heard at half its level while the setup is open).
Record plays the replay again from its start and writes `videos/gt4r-video-<date>-<time>.mp4` in the data folder; the
screen shows each frame above a progress panel. Choose *Stop* or press Circle or Start to keep the frames written so far. Back returns to the photo mode. The export is the shared engine's (GT3 Revisited's works the same way).

## Known problems

The ones a player meets first:

- Discs: the tested releases are Gran Turismo 4 US (SCUS-97328, v1.01 and v2.00) and its online public test (SCUS-97436,
  v1.00), Europe (SCES-51719, v1.00), Japan
  (SCPS-17001, v1.05), Korea (SCKA-30001, v1.00), China (Simplified Chinese, SCCS-60002, v1.00) and Asia (Traditional
  Chinese, SCAJ-30007, v1.01), and Gran Turismo 4 Prologue Japan (SCPS-15055, v1.01) and Asia (Traditional Chinese,
  SCAJ-20066, v1.00), and Gran Turismo 4 Spec II 1.10. The home screen flags unknown releases. Some features may not work with those discs.
  Each release races with its own rules where they differ from the US release's (the Traditional Chinese Gran Turismo 4's
  are Japan's). The European release races at 60 frames a second like the others.
- Photo Lab can develop film, but the printer page reports "Printer not connected."
  Photos saved to USB memory go to `photos/` in the data folder.
- Replay Theater's two USB flash drive commands (the online public test has them) use the data folder's `usb/`: the first
  copies the chosen replays there, the second brings the ones there back to the list.
- Mod cars with `type = electric` won't load. See [Mods](#mods) for supported powertrains.

## Scripted play (for checks)

The app can be driven without a pad, for pictures and long runs:

```
GT4R_DATA_DIR=<a scratch folder> SDL_AUDIODRIVER=dummy gt4r <disc> \
    --keys "wait120,left,cross,wait60,right,cross,wait700,start,wait150,shot:title" \
    --shot-frame 1200 --shot out.png --stats stats.txt
```

To check several points in the same script, use `--shot-frames 30,90,120 --shot menu.png`.
The app saves `menu-30.png`, `menu-90.png` and `menu-120.png` and exits on the last frame.
Give increasing positive frame numbers separated by commas. The list takes precedence over
`--shot-frame`. Captures do not consume key presses or wait steps. Add `--fast` for static
menus. Leave it out to check real-time playback, including menu movies.

- `--keys`: presses (`cross`, `down`, `start`, ...), `waitN` (N frames), `shot:<name>` (a
  picture beside `--shot`'s), `quit`; the mouse on the app's pages (`click:x:y`, `move:x:y`, `back:x:y`,
  `wheel:turns:x:y`, `drag:x:y:x:y`), `drop:<file>`, `f12`, `type:<text>` (typed on a keyboard;
  `typefile:<file>`: the file's text as it is when the key comes), `enter` (the Enter key); race controls held until changed: `gas=0..1`,
  `brake=0..1`, `steer=-1..1`, `reverse=0..1`, `handbrake=0|1`, `lx=` `ly=` `rx=` `ry=` (the sticks, -1..1),
  `l1=0|1` and any other button so (held), `release`; the second player's pad: `gas2=` `brake2=` `steer2=`
  `reverse2=` `handbrake2=` and `p2:<button>`; `@<file>` reads keys
  from a file (`#` comments; files may name files).
- Mouse coordinates use the current page's layout. In a 16:9 scripted run, Revisited menus use 928 × 522
  on desktop or 640 × 360 with `GT4R_TOUCH=1` to simulate a phone. The game's own widescreen menus use 640 × 360.
- With `--shot` a frame is a 60th of a second and the frames are held to that pace, so the
  movies keep step with the keys (`--fast`: not held).
- `--stats <file>`: a line a second: the frame, the seconds since launch, the frames' mean and
  longest work in ms, the resident memory in MB; without a window also the frames' mean wait for the GPU in ms,
  which the work is then without. With a window the work has the presenting in it, and in a run nothing paces that is
  the wait for the display.
- `GT4R_MENU="boot=1,photo=ss_times,car=ford_gt_05"` starts a photo shoot at once; `GT4R_MENU_LOG=1` logs
  what the menus do (`calls`: each script call too).
- `GT4R_MENU` and `GT4R_RACE` set up the menu pages and *Drive* screens for a check (the tops of
  `src/gt4r/app/screen_menu_viewer.cpp` and `screen_race.cpp`).
- `--screen eventcreator` opens the Event creator. `--screen campaigncreator` opens the Campaign creator.
- `--screen quickrace` with `GT4R_QUICKRACE="event=am_sunday_0002,car=ford_gt_05,start"` starts a Quick race at once
  (`event=arcade:tsukuba`, `license:l0b0001`, `mission:<label>`, `tire_wear=default|1x|2x|4x`,
  `fuel_usage=default|1x|2x|4x`, `start_type=default|standing|rolling`; a custom race
  `page=custom,course=tsukuba,grid=ka_01:2/cobra_67:0,place=1`; the top of `src/gt4r/app/screen_quick_race.cpp`).
- Scripted runs (`--shot`, `--sweep`, `--record`, `--keys`, `--stats`, or `GT4R_RACE`, `GT4R_MENU` or `GT4R_VIEWER` set) show
  nothing: no window, no Dock icon, nothing to take the focus; they play no sound (`SDL_AUDIODRIVER` names another
  driver), leave the display to sleep, and read no key, mouse, touch, pen or controller but the script's (no controller is
  opened, so none rumbles). The pictures are the same as with the window. They draw with the same GPU into the same
  size of picture; nothing is presented, so neither the display nor its rate holds them: `--shot` keeps its 60 frames a second, `--fast` and `--sweep` go as fast as the machine draws, and a
  run that goes by the clock (`--keys` or `--stats` alone) is held to 60 (`--pace 120`, `--pace display`: the display's rate,
  `--pace off`). A run whose script has no end stays until it is ended (`quit` among the keys, SIGTERM).
- `--visible` (`GT4R_VISIBLE=1`) shows a scripted run: a `--shot` or `--sweep` window is not made the active one, cannot
  take the keyboard's focus and reads no real input either; a window with `--keys`, `--stats` or `GT4R_RACE` alone is
  played as any other. `--headless` (`GT4R_HEADLESS=1`) hides a run that would have shown one; the command line
  comes before the environment.
- Scripted runs open no file windows, folders or full screen (`GT4R_DIALOG=<path>` is a file
  window's answer). `GT4R_WINDOW=1600x700` is the window's size, `GT4R_SHOT_GAMMA=1` takes the pictures with the
  gamma, `GT4R_CRASH_TEST=throw` (`segv`, `abort`) closes the app as a fault would.

## Sweeps (for checks)

- `gt4r <disc> --sweep <list> --sweep-out <dir>`: the races of a list, one after another in one
  window, a picture of each at the frames the list asks for. A line: `<name>` TAB `<GT4R_RACE's
  setup>` [TAB `<frames, ';' between>`]. `<dir>/results.tsv` gets a line a race: its status, the
  race screen's setup time, the frames' work, the memory after it, the warnings it logged. Started
  again with the same list, the run goes on after the last race it finished, and a race it ended
  inside is written as a crash and passed over (`src/gt4r/app/screen_sweep.cpp`).
- `gt4tool sweep <disc> courses [filter]`: every course file with a field of computer drivers for a
  lap: set-up time, lap times, spins (and where they began), contacts, cars stuck.
- `gt4tool sweep <disc> cars [filter] [course=..] [seconds=..]`: every car of the database driven
  by the course's computer driver: distance, top speed, 0-100 km/h, spins, stuck time.
- `gt4tool sweep <disc> pad [courses]`: the player's car driven through the pad's path (an analog
  stick and pedals following the road), with the automatic and the manual gearbox, the aids on and
  off, against computer drivers: lap times, contacts, shifts, the place at the end, spins, the time
  spent sliding.
- `gt4tool sweep <disc> stop [course=..] [car=..]`: the player's car driven, braked to a stop, stood
  and launched at full throttle: gear, speed and engine speed every quarter second.
- `gt4tool sweep <disc> wall [event=..] [car=..] [steer=..]`: a wall hit under an event's rules: the
  penalty's seconds and the speed after it.
- `gt4tool sweep <disc> grid [filter]`: where every course's grid places stand along the course.
- A Gran Turismo mode game played forward (every license, the Beginner and Professional events
  but the World Championship won, 26.8 % complete, the presents) for playing the
  later events: `gt4tool save <disc> progress <data folder> [name] [credits]`, then
  `GT4R_DATA_DIR=<data folder> gt4r <disc>`.

## Gameplay videos

`gt4r <disc> --record <out.mkv>` films a run (`src/gt4r/video/video_recorder.*`). A recorded run is a scripted one (no
window, no real input) whose frames are a 60th of a second each, as with `--shot`: each finished frame (the HUD and the
pages as drawn, at the window's pixel size: 2560 x 1440 for the 1280 x 720 window on a Retina display) goes through a pipe to
`ffmpeg` (on `PATH`), so the footage is even however long a frame takes to draw.

- The sound: the voice mixer (engines, tires, effects, the menus' sounds) is mixed in step with the frames, 800 samples a
  frame, into `<out>.sfx.wav` beside the video. No music: the run's Music volume is 0 (the sequenced music too) and the
  streamed music is never played. A recorded run opens no sound device, so nothing reaches the speakers. Mux the sound
  afterwards (`ffmpeg -i out.mkv -i out.sfx.wav -map 0:v -map 1:a -c:v copy -c:a aac out.mp4`).
- `--record-frames <n>` ends the run after n frames; `quit` among the keys ends it too.
- The frames are held to 60 a second (the menus' movies run by the clock); `--fast` does not hold them.
  `GT4R_RECORD_REALTIME=1` holds them to a 60 Hz schedule instead, a late frame made up by the next ones (the log says
  how late they got), for what goes by real time: an online race, which takes one step a frame while it is recorded (its
  machines' shared clock would otherwise give a late frame two). The machine must then draw faster than 60 a second.
  A second copy joins over a relay server on this machine: `GT4R_LOBBY_CODEFILE` and the `typefile:` key (specs/net.md
  "Scripted races").
- `GT4R_RECORD_CODEC` replaces ffmpeg's output options (default: the VideoToolbox H.264 encoder at 80 Mbit/s on macOS,
  x264 CRF 12 elsewhere; BT.709). Dynamic resolution is off as in every scripted run.
- `ai=1` in `GT4R_RACE` (and `GT4R_AUTODRIVE=1` for races the menus start): the computer drivers drive the player's car
  for the whole run; in the 2 Player Battle both players' cars (`drive=auto` / `drive2=auto` one of them).
- `GT4R_WINDOW=<w>x<h>` gives another size; `GT4R_DATA_DIR` keeps the run's saves and settings apart.

```bash
GT4R_DATA_DIR=<a scratch folder> GT4R_RACE="course=nurburgring,car=ford_gt_05,cars=6,ai=1,view=chase" \
  gt4r <disc> --screen race --record ring.mkv --record-frames 1800
```

## What runs where (the app's shell)

- The window, the frame loop, the screens, the scripted keys, the pictures, the sweeps and the recordings are the
  app's own (`src/gt4r/app/app.*`, `screen_sweep.cpp`, `src/gt4r/video/video_recorder.*`; which runs are scripted and what they do not read:
  `src/gt4r/settings/run_mode.h`); the home screen (its Developer tools too), the setup screen, the asset browser and the
  GT4R menu button beside the title and Gran Turismo mode's map and the Controller Settings, Display Settings and Online
  Battle buttons in place of the Options' controller, Screen and Network pages (which pages: `menu/app_button.h`; `screen_menu_viewer.cpp`
  `draw_menu_button`, `hide_key_table`, and `menu/game_natives.cpp` `build_option`, with `app/game_options.*` for the game's own options)
  are this app's, not pages of the game. The
  messages for a file that cannot be played are ours (`src/gt4r/disc/disc.cpp`).
- Quick race (`screen_quick_race.cpp`) and the car picker (`car_picker.*`) are the app's pages. What they list is the
  disc's, read by the game's own code (`menu/save_editor.h`: Gran Turismo mode's event lists, the license tests, the
  missions, the courses, the cars and makers, the colors). The race is the game's: menus of a new game of their own (never
  saved; the player's options read from the data folder) given the request the game's pages give: an event's race as the
  event page's entry (its race label, `solo_event`; tests `license`, missions `mission`, a test's course `freerun`), and
  Arcade's single race through Arcade's own script (`GameRoot.set_enemy_cars`, then `MCarData.ShiftCarCode` on each entry,
  as `doGame`); the race sequence's pages (quick-event, quick-arcade, ...) run before and after it. A custom race is
  Arcade's single race on its row `sample_entry_6` with the entry table set as `doGame` leaves it (the cars chosen, each
  through `ShiftCarCode`) and the grid's places ours (`RaceStart::grid_slots`); *Fill the grid like Arcade* runs
  `set_enemy_cars` at the level chosen (a mod's course is given an entry in the script's `CourseData` first, its road's
  length: a rolling start's draw reads it, `menu::draw_arcade_opponents`); the course's field is `MCourseData.GetMaxCarNum`. Ours (judged): the open
  car's two-car field is applied for model type 2 only, not to a mod's car (Arcade's open-top option page is not asked), and the tire is the
  setting page's default. Prologue's: its arcade's lists (the configuration script's `ArcadeCourseList`, `ArcadeCarList`) and
  its `setupRace` (the dirt race and the car's dirt version on a dirt course, else the car's own race; `_h` / `_p` after it at
  the second and third difficulty). Names the app's pages cannot show are the database's American names or labels.
- The data folder's place (GT4R_DATA_DIR, RECOMPLAUNCHER_DATA, a `portable.ini` beside the program or, on macOS, beside gt4r.app: the engine's
  `game::app_bundle_folder`, else SDL's preference folder) is ours (`app.cpp` `user_data_dir`). The update check and the
  online session's relay requests are the shared engine's (`net::VersionCheck`, `net::Session`) carrying our game tag
  (`gt4r` and this game's version: `net/version_check.*`), so a relay holds us to this game's versions.
- The pad, wheel and keyboard are read by the shared engine's input layer (`gt3r::InputManager`: devices,
  hot plug, bindings, the steering's dead zone and response); from its virtual pads on the race's frame is
  the game's own (the controller 0x43CF90, `src/gt4r/input`, equal to the program's), and so is what the
  step makes of it (0x349FD0). The original rumble's level and the wheel's force are the game's; the Modern
  rumble, the triggers and the Modern wheel force are the shared engine's, fed from the game's step
  (`docs/specs/input.md`).
- Mod cars are our addition (`formats/db/mod_cars.*`, `car_export.*`, `race/mod_car_body.*`): their rows are made of the
  game's own rows of the donor (or an exported car's), and they race, sell and draw through the game's code; a body of a
  mod's own is read by the shared engine's glTF loader and stretched bodies by its `fit_body`, both drawn by our GT4 car
  path with the course's reflection factors; no GT3 value enters (an electric drive is refused for that reason).
- Settings, Mods, Controls and the mouse are the app's own (`src/gt4r/settings`, `app_settings.cpp`, `page.*`,
  `screen_settings.cpp`, `screen_controls.cpp`) over the shared engine's parts: the GPU device's options, dynamic
  resolution, the gamma pass, the output devices, the log file and crash notes, the disc list, the mods' archives,
  the texture packs. The race display's place on a 4:3 picture is the program's, and its 16:9 push of the parts tied to a
  side (96 units) too; on a picture wider than 16:9 those parts go out with the picture's edge, and on one narrower
  than 4:3 (fill on a screen squarer than 4:3, down to 1:1) the display fits the width with its top and bottom parts at
  the picture's edges (ours: `race/game_area.h`, `RaceHud`'s EdgeScope; Prologue's display likewise: its own EdgeScope in `race_hud_prologue.cpp`, the middle's messages staying).
  Its texts are laid out by GT4's text renderer's rule and land on the original's frame pixels and lines through the display's
  projection (`race::text_start`; race_display.md "Where a text lands"); on a picture of another shape than 4:3 or 16:9 the
  frame's canvas is that picture's (ours).
  The 3D view of a race or replay shows more at the sides on a picture wider than 4:3 and keeps 4:3's width of the scene,
  showing more above and below, on a narrower one (ours: `ViewPose::fovy(aspect)`). With touch controls up, the chase
  panel's side groups move clear of them; where that would bring a group onto the sideways G meter it is drawn smaller about its
  outer bottom corner (down to 70 %), and if still too wide lifted above the meter (ours). The game's menus and pages stay 4:3
  in the middle at every shape, with bars beside or above and below them.
- Android (`android/`, [android/README.md](../android/README.md)): the APK's activity, the disc picker's lasting access,
  the save folder's documents and the user data folder in the Files app are the shared engine's Java, compiled from the
  submodule; the app is ours (`GT4Activity`, the manifest, `org.gt4revisited.gt4r`). The on-screen touch controls are the
  shared engine's (`input/touch_controls`, `app/screen_touch_overlay`): its D-pad and buttons over the game's menus and pauses,
  its driving controls while the player drives, the D-pad and buttons again while the PIT STOP menu is up and while the car is refueled (the button stops it) (`Screen::touch_layout`); the title's hint is a button there. Ours: NOS above
  shift down while the player's own car has nitrous (its meter shown), held the nitrous (`Screen::touch_nitrous`, the engine's
  extra button for kNitrousControl, `[touch] drive.extra`; always shown in the layout editor); a racing line button and, under
  it, a ghost button at the edge over the steering, which show or hide a test's driving line and the best lap's ghost, each only
  while the run driven has one (`Screen::touch_switches`, the engine's `TouchControls::set_switches`, `[touch] drive.line`,
  `drive.ghost`; one alone takes the upper place, each gray while what it switches is hidden; both always shown in the layout editor); Select and
  Start under L1 and R1 at the screen's sides over menus. On the track all four buttons share a row between the
  position and lap times. With B-spec commands showing, they sit below the pace numbers, on either side of the clock
  or below it. The Race Monitor uses the side margins when there is room and a row above the commands otherwise
  (`Screen::touch_top`). Any button placed by the player keeps its own position.
  The race display's lower corner parts (meters, signs, fuel) move
  sideways just clear of the controls (`race::set_touch_shift`; the upper blocks stay); the race's pause, PIT STOP menu and
  split-screen pause take a tap on a row (the first focuses it, the second chooses it; a mouse's hover focuses); their settings in Settings › Controls
  (the engine's TouchConfig, and its phone vibration; steering by the Left / Right buttons until another is chosen); Android's back button as one press of Start while driving (the pause),
  else of Triangle (`Screen::back_is_start`). The engine's layout editor on our screens (`app/screen_touch_editor.cpp`,
  Settings › Controls › Touch screen › Layout: drag, pinch or - / +, hide; a moved control may go up to the screen's edges, beside a
  cutout or into a rounded corner, which the default layout keeps clear of; kept in config.ini's [touch]). The controls fade
  3 s after the last touch while a replay, a demonstration or Prologue's guide film is watched (`Screen::touch_fades`, the
  engine's TouchControls fade); a tap brings them back and presses nothing. The game's pages take taps and drags
  (`menu/pointer.*`, `app/menu_pointer.h`; the hit test is the page drawer's boxes, `PageDrawer::boxes`).
  The 3D pipelines are built ahead of use on a background thread at start: the shared engine's list (`GpuContext::warm_pipelines`),
  checked against what races on every course draw with (`tests/test_pipeline_warm.cpp`). The Android build keeps them between runs
  (`vulkan_pipelines.cache` in the user data folder, the shared engine's SDL patch): a Pixel Fold (Mali-G710) built the engine's
  list in 3.8 s on a first start and in 0.3 s with the cache (several times longer while the system's file picker is in front:
  a background app's threads run on the slow cores).
  For testing, `GT3R_SHADER_WAIT=<ms>` adds a delay per pipeline and enables the shader wait in scripted runs.
  Meta Quest: the `-Pquest` app, as an immersive OpenXR app ([VR.md](VR.md)).
- iOS ([BUILDING.md](BUILDING.md#ios)): the app's bundle (`packaging/Info-iOS.plist.in`, `org.gt4revisited.gt4r`, the icon's
  asset catalog in `cmake/Packaging.cmake`) is ours; the Files app's pickers for the disc image, mods, memory card images and
  folders, their lasting access (bookmarks, and a moved install's folder) and the music folder's picker are the shared
  engine's (`platform/ios_files.*`, `music_folder.*`), called from ours (`App::show_open_dialog`, `FileWindow`,
  `App::init`). Ours: the data folder in Documents (`user_data_dir`), a file to write going into `exports/`, no Quit (the
  home screen, the disc-choice page), the game's keyboards without the system's screen keyboard unless a keyboard is
  connected (`screen_menu_viewer.cpp` `typing_frame`), and GT4R menu beside the title and the map clear of the camera
  housing (`menu_button_rect`, from the window's safe area). The touch controls are the shared engine's as on Android.
- VR headsets ([VR.md](VR.md)): the OpenXR session, its canvas and eyes, the controllers' virtual pad and pointer are the shared
  engine's (`src/xr`); the frame loop's use of them is ours (`app_xr.cpp`), and so is the race in stereo (`race_vr.cpp`,
  `RaceWorld::render_eyes`): GT4's own draw, from the head's place, per eye. Not on a headset yet.
- The movies are the shared engine's player (`video::MoviePlayer`, its MPEG-2 decoder and PSS demuxer); which of a movie's
  sound tracks plays is ours, as the game's player picks it (`formats/movie_tracks.*`, [formats/menu.md](formats/menu.md)
  "Sound tracks").
- The Car database (`app/screen_database.cpp`) is the app's page; its facts are the game's (`menu/car_database.*`): the
  spec sheet as the car's natives write it, the settings pages' chart, the tune shops' parts and prices and the events'
  regulations by Gran Turismo mode's own scripts run behind the menus' natives (formats/menu.md "The Car database").
  On the Japanese release the page's words are the database's American names and ours.
- The 2D drawing toolkit of the home screen, the setup screen and the browser is the shared
  engine's (`ui.cpp`, `ui_font.cpp`, `button_prompts.cpp`); the game's pages are drawn by the menu
  code (`src/gt4r/menu`, `screen_menu_viewer.cpp`). The toolkit's font has Latin letters alone: the kana, kanji and hangul of a
  Japanese, Chinese or Korean disc's texts are drawn from the disc's own menu font (`app/disc_letters.*`).
