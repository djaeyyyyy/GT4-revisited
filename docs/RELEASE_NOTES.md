# GT4 Revisited 0.5.1

Add a race to Sunday Cup, turn it into a championship or build a new grid from scratch. GT4 now saves passed license tests right away and restores the time limit when you resume an endurance race. Approved mods can offer permanent car swaps in GT Auto.

**Before updating**, finish suspended races in the build that saved them. Career saves carry over. Join by code with other 0.5.x players. For LAN or direct connections, use the same full version.

## Custom campaigns and GT Auto

- Start a campaign from **Current disc** and open **Sunday Cup → Edit this event**. [Add a race](design/campaigns.md#expand-a-disc-event) on a disc or mod track, move or remove rounds, and switch between single races and a championship. The campaign records which track packs it needs. Original GT Mode stays separate. Custom campaigns use separate saves and disable achievements (#1002).
- Open a campaign save in **Save editor** or **Saved games → Edit** without changing your active career. Campaigns that handle their own prizes now show earned single-race trophies. Custom event halls also handle longer lists and championship entry better (#980, #963, #969).
- An approved mod can [offer a conversion in GT Auto](PLAYING.md#cars-converted-in-gt-auto) in Original GT Mode or a custom campaign. GT4 shows both cars and the price before you confirm. **The swap is permanent.** The replacement starts with stock parts and zero mileage. Removing the mod won’t return the old car or refund the credits. Thanks to @MrGarapablo (#988).

## Licenses and races

- Thanks to @Alejandro-Suarez-Rincon for saving a pass before you leave the license results, making **RETRY** and **EXIT** clickable, and restoring pause and save messages in Spanish, French, German and Italian (#998, #999, #1000). Thanks to @michumichifu for making **Replay** work again after a license replay reaches the end (#996).
- Resuming a timed race restores its elapsed time and time limit. Race music continues without repeating the start signal (#1001).
- Choose **Standing** or **Rolling** in supported Quick Race, Arcade and custom events. **Default** keeps the original start. Press Square for **Filter / Sort** in the event and campaign car pickers. Compare stock specifications and keep your filters as you fill the grid (#981, #965).
- The car picker and save editor offer the special BLACK finishes. Home and Garage show the saved paint chip (#983, #990).
- In fields larger than six, cars ghost once all four wheels enter the pit lane. Race Monitor can follow all 32 cars and the B-spec display toggle leaves pit controls available (#984, #960).

## Mods, sound and online play

- @MrGarapablo’s race display work lets approved HUDs use the player’s car data, course layout, medal targets and split times. Mods can play bundled clips, drop stale calls and stay visible briefly under the results. Each mod has its own **Play sounds** switch (#958, #968, #987, #989).
- Mod authors can [set individual sound levels](PLAYING.md#sound-effect-volume) or expose sliders. Race previews use the active replay camera for audio levels (#997, #964).
- When a lobby has the original GameBanana source for a missing mod, you can download the full ZIP or transfer from the player. GT4 verifies that the content matches. A matching course installed locally can save a relay download (#982, #966).

## Graphics and performance

- Thanks to @Alexun78 for fixing lamp glows behind wheels and other cars, identifying the cost of reduced smoke on mobile, and fixing a Windows event test (#967, #977, #979). **Automatic** tire smoke now stays at Full unless the device benchmark recommends Reduced. You can still choose either setting yourself.
- Thanks to @ArakiW for improving fallback fonts and car names, fixing wide messages in Prologue, guarding the save editor against missing data and reducing work on animated figures and track collisions (#970–#975).
- With Full lighting, shaded parts of the road no longer catch the same sun highlights as exposed pavement (#1006).

[All changes since 0.5.0](https://github.com/matt-pulsipher/GT4-revisited/compare/v0.5.0...v0.5.1)

# GT4 Revisited 0.5.0

The built-in [GameBanana](https://gamebanana.com/games/26837) browser lets you find, install and update mods right in GT4. Earn RetroAchievements in Casual Mode and track your progress as you play. Online hosts can now set the starting grid for each race.

**Before updating**, finish suspended races in the build that saved them. Your career saves carry over. Everyone in an online lobby needs 0.5.

## Built-in GameBanana mod browser

- In [Settings → Mods → Browse Mods](PLAYING.md#gamebanana-mods), filter the GT4 catalog by category, search by title or author, and preview screenshots and files. **Download & review** shows the destination before installation. **Check for updates** finds newer files. Compatible single-mod updates keep your priority, preferences and settings (#947).
- Open [Mod settings](PLAYING.md#installed-mod-settings) for local, GameBanana and RecompLauncher installs. Adjust options and shader parameters, reset one value or all defaults, then save or discard the changes. Script permissions stay separate from the pack's on/off switch.

## RetroAchievements in Casual Mode

- Open [RetroAchievements](PLAYING.md#retroachievements) on the home menu or go to **Settings → Disc & saves → RetroAchievements → Casual Mode**. Sign in and wait for your unlocked count before starting a challenge. Return to the same page to check progress or filter by **All**, **Locked** or **Unlocked** (#948).
- US and European GT4 discs share a set. Spec II 1.10 has its own. Prologue and the unmodified Online Public Test are unsupported. Hardcore and leaderboard submissions are disabled.
- Live play counts. Loading a save cannot award past wins. Replays, demonstrations and mod races earn no race achievements. **Custom campaigns turn achievements off for the entire session**, including test runs.

## Host-selected starting grids

Open [Online battle](PLAYING.md#racing-others-online-battle) and select **Starting grid** above the driver list. The lobby now shows everyone in starting order beside the course and car previews. Your position is gold. Select a driver to see their car and connection details. Only the host can change the grid, with up to six places shared by players and CPU cars. Thanks to @STLcomet322 (#814).

- **Join order** is the default. Players start in the order they joined. The starting place on the **CPU cars** page sets how many computer drivers go ahead of them.
- **Manual** starts with the order on screen. Move any driver to any position. New arrivals go to the back.
- **Random** draws a new grid for each race and redraws if the lineup changes. Previewing the grid or pressing **Ready** keeps the same draw.
- **Results** puts the last race's winner on pole. **Reverse** puts the last finisher on pole. Both use join order for the first race. Drivers without a finish line up behind the finishers in either mode.

In **Manual**, press Down to reach the drivers. Confirm a driver, move with Up or Down and confirm the destination. Back cancels the move. For a one-place change, press Left or Right on a driver. With a mouse or touchscreen, select a driver and a destination, or drag a row and release it on the highlighted position. Release outside the list to cancel.

The game remembers the host's choice of mode. Each new room starts with fresh positions and results. Join by code with other 0.5.x players. For LAN or direct joins, use the same full version.

## GT Mode campaigns

- Open [Campaign creator](PLAYING.md#gt-mode-campaigns) to start with the disc's events, a blank career or another installed campaign. Arrange halls, set entry rules and prizes, change dealer stock and weekly used lots, and decide how licenses, missions, milestones and the ending unlock (#887).
- Under **Events → All races**, choose 1–31 opponents, your starting place, lap multipliers from 2x to 8x, tire wear and fuel use. Individual race settings take precedence. Timed and Endurance events keep their length. Later championship rounds still line up by standings (#923, #943).
- **Check campaign** finds broken references and unlocks. **Test campaign** opens a temporary career. **Export ZIP** packages it for other players. Installed campaigns have their own saves. Choose **Original GT Mode** to return to your regular career. See [Making a campaign](design/campaigns.md).

## Racing and championships

- Mod championships can now have up to 32 cars. In **Event creator → Prizes → Points system**, choose **Original**, **Top 10** or **Custom**. Set points through 32nd place, keep the same table across rounds and change the grid size without losing your scoring rules. Thanks to @19WAS85 (#931).
- Large grids and results show six cars per page. Drivers beyond sixth now have their own pit boxes. Thanks to @Alejandro-Suarez-Rincon and @Alexun78 (#848, #892).
- Quick Tune-up shows changes on your actual starting row. Championships now draw opponents from the correct race (#934, #884).
- Set **Tire wear** and **Fuel usage** independently in Quick race and Event creator. Choose **Default**, **1x**, **2x** or **4x**. Dirt, snow and courses without pits keep both off. Thanks to @19WAS85 (#830).
- Offline event authors can require service stops, change drivers at a stop, set refueling rates, add time penalties and adjust how computer drivers approach individual corners. Penalties affect the standings while recorded lap times stay as driven (#897).
- Installed courses appear alongside the disc's courses in Arcade and GT Mode. Best laps and B-Spec marks for mod courses stay beside the save. Dealers, opponents and prize cars can use installed liveries. Garage cars keep their designs when you install more. Thanks to @MrGarapablo (#852, #826).
- Guests can now download mod courses that use custom menu details in **Online battle**. The download keeps the host's course category, short name, translated descriptions, photos, thumbnails, map and logo. Older builds could refuse these courses (#950).

## Race displays, cameras and effects

- Approved Lua mods can add a shift gauge, lap delta, radar and timing tower, or label the peaks on an Engine Curve graph. Offline, they can direct B-Spec and replay cameras, adjust the field of view, save race results or add collision sparks when bodywork hits or scrapes a wall or car (#897, #924, #925).
- In **Online battle → Race rules**, the host sets **Race display mods** before guests ready up. **Off** is the default. **Player only** allows personal instruments and timing. **Full** adds opponent data for radar and standings. Each driver still installs and approves their own scripts.

## Mod cars, tuning and sound

- Open **Settings → Mods → Car sound editor** to import recordings by RPM, adjust volume and loops, sweep through the layers and export engine or exhaust banks. Cars can have different exhaust sounds by muffler and their own turbo, blow-off, gearbox and backfire sounds (#936).
- Mod authors can define factory equipment, available upgrades, prices, turbo or supercharger setup, eligible tuning shops and multicolor paint chips (#936, #941, #942).
- Fixed gearboxes keep their ratios locked. Adjustable gearboxes use the mod's own ratios for automatic setup. Only racing gearboxes allow final drive adjustments (#939, #940).
- Set camera positions for driving and replays, choose how yaw inertia is calculated and put a driver in an open body. Existing cars keep their previous inertia unless the author opts in. Chase cameras keep their distance, shadows fit the model and the last paint is available for sale. Thanks to @MrGarapablo (#869, #928, #929, #930, #942).
- Lobby downloads can include the new sounds. Version 0.4 rejects those files and can calculate different handling for the same mod car. This is why 0.4 and 0.5 race separately even though both use protocol 8.

## Controls, graphics and performance

- **Pedal minimum** sets the lowest throttle or brake input when using touch position or pressure. Thanks to @impzr (#944).
- Fixed dark patches on the Toyota Sera's windshield. On Vulkan and Metal, **Building shaders** prepares more car effects and enabled ray tracing before you drive (#945, #938).
- CHD images open faster. The home screen skips loading the contents of every save, the garage prepares just the cars on the page, and Replay Theater builds a playlist in one pass. Large mod collections cause fewer pauses when opening car pages.
- Restarting the same race reuses course and car models and large-grid positions. The game checks fewer road surfaces when placing cars and correcting driving lines. Pit crews and license staff also use less CPU time.
- B-Spec skips rendering the covered race while the Race Monitor fills the screen. Minimized races draw at ten frames per second. The game now builds on 32-bit ARM again. Thanks to @fsanches (#847).
- Online transfers adapt to the connection. Steady connections can start the countdown sooner, and joining by code can recover from a missed relay announcement.

[All changes since 0.4.1](https://github.com/matt-pulsipher/GT4-revisited/compare/v0.4.1...v0.5.0)

# GT4 Revisited 0.4.1

This patch fixes an Android issue that could hold the game at 30 fps with a higher target selected. You can now choose **90 fps** or **120 fps** in **Settings → Display → Frame rate target** when your display offers the matching refresh rate at its current resolution.

The GT4R menu shortcut now shows your mapped Select button when a controller is active, even if the touch controls are visible.

## Android frame rates

- With **Automatic** thermal control, **Unlimited** uses the fastest refresh rate the display supports. For example, a 144 Hz screen gets a 144 fps ceiling even if Android starts the game at 60 Hz.
- When the device heats up, Automatic can lower high targets to 60 fps and raise them again as it cools. Choosing 30 or 60 fps keeps that target.
- For uncapped rendering, choose **Unlimited**, turn **Thermal control** off and set **VSync** to **Lowest input delay**. Android can still limit performance.

# GT4 Revisited 0.4.0

The new Revisited menus use the full landscape screen. Browse cars by maker, preview colors and courses, and set up a Quick race with up to 32 cars. The original game menus are still there.

**Playing online?** Everyone in the lobby needs 0.4. Finish suspended races in the build that saved them before updating. Your career save carries over separately.

## Racing

- Quick race custom grids and single races in mod events can have up to 31 opponents. The grid adapts to the course and the cars that fit. Online races stay at six cars. Thanks to @19WAS85 (#818).
- Choose **SUSPEND** directly in the game's pause menu, then **Resume race** on the Revisited home screen. Thanks to @gtpdz (#824).
- Choose **30 fps**, **60 fps** or **Unlimited** under **Settings → Display → Frame rate target**. At 30 fps input still targets 60 Hz. VR follows the headset.
- This update restores wheel blur in motion, fixes pit crew animation and brings back the Monitor zoom and distance controls in Spec II.

## Online and mods

- The lobby shows each driver's car, paint, power and weight below their name. Thanks to @STLcomet322 for the two-line layout.
- Guests can download a required mod course before the race. The lobby checks that everyone has the same course and keeps conflicting local copies intact.
- Mod cars can use different wheels and tire images on each axle. Missing wheels are offered together when joining a race.
- Mod cars based on open-top donors can enter event halls. Thanks to @MrGarapablo (#827).
- Custom shaders can use scene depth. The game log now includes memory use and a breakdown of slow frames.

# GT4 Revisited 0.3.0

GT4 Revisited now supports the US Online Public Test and **Gran Turismo 4 Spec II 1.10**, created by TheAdmiester and the Spec II Mod contributors. You can also suspend a race, try custom shaders and fill an online grid with CPU drivers.

**Playing online?** Everyone in the lobby needs to update. Version 0.3 can’t race with 0.2 clients.

## Playing Spec II

Apply the [Spec II 1.10 patch to your own Online Public Test image](PLAYING.md#gran-turismo-4-spec-ii). Neither the patch nor the disc image is included. The two games share a disc ID, so GT4 Revisited keeps Spec II saves, options, replays and photos in a separate `spec-ii/` folder.

On the GT Mode map, Select opens the Spec II Quick Menu. Use the **GT4R menu** button to return to the Revisited home screen.

Please report issues with this adaptation to [GT4 Revisited](https://github.com/matt-pulsipher/GT4-revisited/issues). We maintain the adaptation independently of the original Spec II team.

## Racing and saves

- Suspend a single-player GT4 race and resume it later in the same build. Your career save carries over separately. Thanks to @aozerbe (#739).
- On a touchscreen, tap **Resume** or **Delete** on the suspended race screen (#749).
- Quick races and custom events can run without opponents (#729).
- The disc screen identifies more regional releases and flags untested images. See the [tested discs](https://github.com/matt-pulsipher/GT4-revisited#discs) and [player guide](PLAYING.md).
- The game can read more original replays and best laps from PS2 saves.

## Custom shaders and mods

- Use shader mods to adjust colors, sharpen the picture or add glow. Effects appear in races, mirrors, replays, 3D menus, photos and exported videos. The HUD and 2D menus stay unchanged.
- The same GLSL files work on every platform. If a shader fails to compile, the mod’s page explains why. See the [shader guide and examples](https://github.com/matt-pulsipher/GT3-revisited/blob/v0.10.0/docs/MODDING.md#shader-mods).
- Registered PCSX2 texture packs refresh in the background after the first scan (#737, #379).
- Mod courses can use custom AI lines. Thanks to @MrGarapablo (#687).

## Online battle

- Join local lobbies from the connection screen. Hosts can use **Manage CPU cars** to fill the grid with up to six cars total, depending on the course. Pick each CPU driver’s car, color and skill level.
- Hosts can restrict tires, tuning and eligible cars. Players can see why a car is ineligible before they ready up.
- Choose liveries on the Arcade color page and share them in a lobby. If you decline a livery download, you’ll see the base paint. The mod download prompt also names the mod and explains what happens if you skip it.
- Online races send more precise car motion data. Use the same game version on every device, including for direct connections.

## Graphics and diagnostics

- The **Building shaders** screen shows when the game prepares graphics pipelines for menus and races.
- Song titles can use system fonts for missing characters (#738).
- Replay benchmarking and the profiler help track down slow frames. Thanks to @aozerbe (#740), who also added the roof mount for custom cameras (#741).
- Rim highlights stay within range in races, and mod wheels can supply race and blur textures. Thanks to @gtpdz (#731, #732).
- Full lighting limits motion blur to race and replay cameras. Thanks to @Alexun78 (#707).
- The log and `--version` identify the game and engine builds. Include the log when reporting a problem.

# GT4 Revisited 0.2.2

Replay scrubbing and video export, a clutch pedal and H-pattern shifter, optional modern lighting with ray tracing, a benchmark that picks the graphics settings for your device, events in every hall, a package for the Steam Frame, faster races and menus, and many fixes, on GT3 Revisited 0.9.7's engine. How to start: [PLAYING.md](PLAYING.md).

0.2.2 races online with 0.2.0 and 0.2.1.

### New

- Replays: pause, step and jump. Select holds a replay still, with a timeline:
  - L2 / R2 step a frame, L1 jumps 10 s back, R1 5 s on
  - Circle changes the speed: 1x, 2x, 4x, 1/4x, 1/2x
  - Click, drag or tap on the timeline; on a touch screen, a tap opens a button for each action
- Replays: video export to MP4, with motion blur, smooth edges, depth of field and sound (thanks @gtpdz):
  - Open it from the photo mode over a replay: the Video export button, or Triangle + Right
  - 480p to 4K, 16:9 or 4:3, 30 or 60 fps; shutter angle, samples, reflections, replay camera (Normal or Dive), sound, music and its song
  - Saved in `videos/` in the data folder; PNG frames where there is no MP4 encoder
- Photo modes: R3 switches between Gran Turismo 4's photo pause and the free photo mode, and Select opens the one used last (Settings > Views & replays > GT4 photo pause); best lap replays have both (thanks @gtpdz)
- Clutch pedal and H-pattern shifter, for the manual gearbox (Settings > Controls, unbound until you bind them) (thanks @sxdot):
  - Pressed home, the clutch is open; let out, it pulls the car away, and the engine never stalls; two sliders set where it grips
  - Gear 1 to Gear 7 and Gear R, for a gated shifter or any buttons
  - The race display shows the clutch while one is bound, and Prologue's pedal monitor has a clutch box
- Lighting & shading (Settings > Display, Original by default; needs Vulkan or Metal and fast graphics hardware) (thanks @keylimesoda):
  - HDR & bloom: a wider range of brightness, with bright lights and the sky glowing softly
  - Full: also shaded paint and road, headlamps and street lamps that light what is around them, soft car shadows, and a shutter's motion blur in replays
- Ray tracing (Settings > Display, off by default; needs Lighting & shading at Full) (thanks @keylimesoda):
  - Shadows only: sun and headlight shadows
  - Standard: also reflections on car paint, glass and wet roads
  - Full: sharper shadows and reflections, and light bounced from the surroundings
- Tire spray & dust: Volumetric spray, dust and snow that swirl in the cars' wake (Settings > Display, Original by default) (thanks @keylimesoda)
- Performance benchmark (Settings > Display): runs part of a wet Tsukuba race and sets the Automatic graphics settings for 60 fps on your device, ray tracing included when it fits; settings you changed yourself are kept
- More graphics settings (Settings > Display), each Automatic by default, the lighter choice on phones and tablets:
  - Car reflection method: per pixel, as the game weighs it, or per triangle
  - Tire smoke quality, on the courses that draw their smoke smaller, such as wet Tsukuba (thanks @gtpdz)
  - Menu car reflections: Enhanced, or Original as the console draws them
  - Scenery draw order: grouped for speed, or the game's own order
- Linux: `gt4r-linux-arm64-vr.AppImage` for the Steam Frame and other arm64 devices, in VR or on a screen, and `gt4r-linux-x86_64.AppImage` beside the x86_64 archive
- The game's own file browser for discs, saves and mods, in VR and where the system's file window can't open
- PC VR: the computer's window is centered where your head looks (Settings > Display > Window during a race) (from an idea and code by @NMabel)

### Mods

- Mod events in more places, in the Event creator too (thanks @MrGarapablo; halls and limits also asked for by @IceDrifter4):
  - Japanese, American and European Events, Endurance, Rally and any maker's one-make events (`league`)
  - Timed races, up to 24 hours (`time_limit`)
  - Entry limits by tires, model years, power, weight, length and the car's country
  - Prize cars from another mod, such as a car no dealer sells
- Event files made for 0.2.1: one that names the Japanese, American, European, Endurance or Rally hall moves there from the Beginner hall, and its results start over; a race on a dirt or snow course now asks for dirt or snow tires unless `tires` says otherwise
- Mod cars (thanks @MrGarapablo):
  - A tuner as `maker` (Nismo, Spoon, HPA, Mugen...) puts the car at that tuner's dealer
  - Rising spoilers and air brakes that move on a `.glb` body, with Generate LODs on too
  - The car's own settings on parts bought later (`[raw.<TABLE>.all]`), and engine upgrades from another car (`engine_fits_donor`)
  - Where a GT Auto wing sits and how wide it is, a body for the car with the wing on, `allow_wing = no` for a fixed spoiler, and exhaust positions
- Mod events: championships of fewer than six cars end properly after the last race (thanks @MrGarapablo), and each race keeps its own start, rolling or standing (thanks @keylimesoda, reported by @IceDrifter4)
- Mod cars: a logo given as a game file shows in Arcade too (thanks @keylimesoda, reported by @NaufalFajri)

### Faster

- Races, Gran Turismo mode's map and Arcade's car pages take less GPU and driver time, most of all on phones, tablets and integrated graphics (thanks @keylimesoda, reported by @franciscogorosito204-cyber)
- No stall as a new car loads in the menus, when a gap's car picture first shows, at the finish line, or as a page's music starts (thanks @gtpdz)
- Wet Tsukuba and Gion: lighter tire smoke on phones and tablets (thanks @gtpdz)
- Large texture packs: a much faster start on Android with the pack in a picked folder (reported by @thefirefox12537)

### Fixes

Races:

- Pit stops (reported by @thefirefox12537):
  - The camera looks down on the car along the pit lane, and B-spec shows the whole stop
  - The pit menu and refueling have buttons on touch screens, and Cross ends refueling
  - START shows on the way out
- Wrong-way sign when you drive backward (thanks @keylimesoda, reported by @80T)
- Driving Missions 25 to 34: your own start counts down, with its beeps and START (thanks @keylimesoda, reported by @bnmv415)
- B-spec: the Race Monitor shows each car's latest lap, not its best twice (thanks @keylimesoda, reported by @Tomato2111)
- The opening shots dissolve into the driver's view, and the loading page fades out (thanks @gtpdz, reported by @thefirefox12537)
- Changing the view during the opening shots no longer changes the sound or the camera you start in (thanks @keylimesoda, reported by @80T)
- The course shots behind the race menu have no cars in them (thanks @keylimesoda, reported by @thefirefox12537)
- Rev counter: the red zone and needle as the original draws them, and the Lister Storm's red zone shows
- Results: car names in the race's language, with no blank rows on Japan's disc (thanks @gtpdz); the car pictures fade out with the page (thanks @keylimesoda, reported by @NaufalFajri)

Gran Turismo mode and Arcade:

- Opponents in many different cars and colors again after a license test's Next; some championships raced five of the same car (reported by @DrFitra)
- A championship you come back to has the same opponents, in the same colors, with their points (reported by @thefirefox12537)
- Free Run and Time Trial pages work with the Mazda MX-Crossport and the other cars whose drivetrain the catalog leaves out (reported by @R8CINQUE)
- License test demonstrations: the replay's cameras and sound, and no staff by the stopping box (thanks @keylimesoda, reported by @NaufalFajri)
- The menus before and after a race run at the same speed at any frame rate (reported by @NaufalFajri)
- Menus: going back from a car to the brands fades out once, and a message waits until its page has come in (thanks @keylimesoda, reported by @NaufalFajri)
- Menu movies play at their full rate, without combing (thanks @keylimesoda, reported by @NaufalFajri)
- Text fields: one keyboard on phones, the game's own, which takes taps and clicks (reported by @dddzap)

Replays and music:

- Replay Theater: a saved replay opens on the grid, with the start's jingle, count and sound (reported by @thefirefox12537)
- Europe's demo replays and license demonstrations run as they were driven; some cars left their line and got stuck (reported by @NaufalFajri)
- No script error as an older replay opens or closes (thanks @keylimesoda, reported by @80T)
- The Dive camera no longer zooms in and out along walls and kerbs (thanks @gtpdz)
- Music: online and Quick race go on to the next song, and the jukebox's Shuffle changes the order races play (reported by @jscanss5)

Picture:

- Car shadows in the original's color, and the street lamps' shadows as it chooses them (thanks @gtpdz)
- Street lamps shine in the cars' paint at night, and cones and boards throw their shadows the right way (thanks @aozerbe)
- Lamp glows and the sun's glare fade smoothly behind posts, trees and buildings; cars hide the sun, and light passes through fences and leaves (thanks @gtpdz)
- Trees, fences and crowds have softer, steadier edges with anti-aliasing (thanks @gtpdz)
- The Nürburgring's barriers have no seams in the distance (thanks @keylimesoda, reported by @OkurwaBobr and @shadowcla02)
- The Mazda RX-8 Concept LM's windshield has no light and dark bands with per-triangle reflections (thanks @keylimesoda, reported by @NaufalFajri)

Controls and the app:

- Nitrous fires only from the control it is bound to: R1 on a controller by default, no longer also D-pad Down or the left stick pressed; a button you chose yourself is kept (thanks @sxdot)
- The 3D renderer's Automatic names the renderer in use (thanks @sxdot)
- Screens close in a safe order when the game ends or the disc changes
- Crash logs list the last screens, menu pages and races, and the render scale

### Online

- A lobby whose host drops off the relay for a while comes back under the same code (thanks @sxdot)
- Long-lived lobbies no longer fill up with the relay channels of players who left (thanks @sxdot)
- A received mod car's wing, exhausts and engine upgrades are checked before it is accepted (thanks @MrGarapablo)

### From GT3 Revisited's engine (0.9.7)

The engine changes behind the above, and the rest that reach GT4 Revisited:

- Lighting & shading, Ray tracing and Volumetric spray. By @keylimesoda ([GT3 Revisited #724](https://github.com/matt-pulsipher/GT3-revisited/pull/724), [#746](https://github.com/matt-pulsipher/GT3-revisited/pull/746)); farther cars, brake glow and VR with them by Matthew Pulsipher ([#763](https://github.com/matt-pulsipher/GT3-revisited/pull/763), [#769](https://github.com/matt-pulsipher/GT3-revisited/pull/769))
- Less GPU and driver time in races and menus. By @keylimesoda ([GT3 Revisited #743](https://github.com/matt-pulsipher/GT3-revisited/pull/743), [#750](https://github.com/matt-pulsipher/GT3-revisited/pull/750))
- Replay scrubbing with keyframes. By @aozerbe ([GT3 Revisited #737](https://github.com/matt-pulsipher/GT3-revisited/pull/737)) and Matthew Pulsipher ([#751](https://github.com/matt-pulsipher/GT3-revisited/pull/751))
- Crash logs with the recent events. By @aozerbe ([GT3 Revisited #738](https://github.com/matt-pulsipher/GT3-revisited/pull/738)) and Matthew Pulsipher ([#745](https://github.com/matt-pulsipher/GT3-revisited/pull/745))
- A frame profiler and a replay benchmark. By @aozerbe ([GT3 Revisited #748](https://github.com/matt-pulsipher/GT3-revisited/pull/748))
- Photos and video exports blend in linear light, so highlights stay bright. By @gtpdz ([GT3 Revisited #744](https://github.com/matt-pulsipher/GT3-revisited/pull/744))
- Smoother light occlusion, smoke drawn in a smaller picture, models uploaded in steps, and softer cut-out edges. By @gtpdz ([GT3 Revisited #731](https://github.com/matt-pulsipher/GT3-revisited/pull/731), [#729](https://github.com/matt-pulsipher/GT3-revisited/pull/729), [#740](https://github.com/matt-pulsipher/GT3-revisited/pull/740), [#753](https://github.com/matt-pulsipher/GT3-revisited/pull/753))
- Car glass without sawtooth bands, and shared textures without seams in the distance. By @keylimesoda ([GT3 Revisited #732](https://github.com/matt-pulsipher/GT3-revisited/pull/732), [#733](https://github.com/matt-pulsipher/GT3-revisited/pull/733))
- Lobbies that come back, and relay channels closed. By @sxdot ([GT3 Revisited #767](https://github.com/matt-pulsipher/GT3-revisited/pull/767), [#768](https://github.com/matt-pulsipher/GT3-revisited/pull/768))
- The performance benchmark, the shared video export, the car reflection method, the file browser and arm64 VR package, the x86_64 AppImage, the VR window, faster folder listing on Android, movie fields, shared mod event limits and tuner dealers, smoke blended as each course says, and the order screens close in. By Matthew Pulsipher ([GT3 Revisited #759](https://github.com/matt-pulsipher/GT3-revisited/pull/759), [#754](https://github.com/matt-pulsipher/GT3-revisited/pull/754), [#749](https://github.com/matt-pulsipher/GT3-revisited/pull/749), [#725](https://github.com/matt-pulsipher/GT3-revisited/pull/725), [#755](https://github.com/matt-pulsipher/GT3-revisited/pull/755), [#742](https://github.com/matt-pulsipher/GT3-revisited/pull/742), [#726](https://github.com/matt-pulsipher/GT3-revisited/pull/726), [#752](https://github.com/matt-pulsipher/GT3-revisited/pull/752), [#727](https://github.com/matt-pulsipher/GT3-revisited/pull/727), [#728](https://github.com/matt-pulsipher/GT3-revisited/pull/728), [#735](https://github.com/matt-pulsipher/GT3-revisited/pull/735), [#770](https://github.com/matt-pulsipher/GT3-revisited/pull/770))

### For developers

- Tests run in parallel (`gt4r_tests -j auto`), and CI builds are cached
- The race log gives dynamic resolution's average and lowest share beside the frame times
- Nightly builds retry after a failure, and open an issue when they fail

### Thanks

Code in this release: @aozerbe, @gtpdz, @keylimesoda, @MrGarapablo, @NMabel and @sxdot. Reports and ideas: @80T, @bnmv415, @dddzap, @DrFitra, @franciscogorosito204-cyber, @IceDrifter4, @jscanss5, @NaufalFajri, @OkurwaBobr, @R8CINQUE, @shadowcla02, @thefirefox12537 and @Tomato2111. Thank you also to everyone who tested the nightly builds and reported problems.

# GT4 Revisited 0.2.1

Your own Gran Turismo mode events and championships, an Event creator, sparks and fallen leaves, the cars drawn and reflected as GT4 draws them, join links, much lighter detailed mod cars and many fixes, on GT3 Revisited 0.9.6's engine. How to start: [PLAYING.md](PLAYING.md).

0.2.1 races online with 0.2.0.

### New

- Mod events: your own Gran Turismo mode events and championships, from a mod's `events/*.ini` (GT3 Revisited's event format) (thanks @MrGarapablo):
  - In the Beginner, Professional and Extreme halls, with their own banner and ticket pictures, title and description
  - Entry rules: license, drivetrain, aspiration, car class and a list of allowed cars (disc cars and mod cars)
  - Opponents as sold, from the disc's races or tuned with the parts that fit; each race's course, laps, skill, start, tire wear, grid and your place
  - Prizes, championship points and bonus, and a prize car given on the present page; no entry fee, as the disc's events
  - Wins and results are kept beside the save; mod events stay out of the game's completion and the halls' locks
  - The Mods page lists each mod's events with their hall, races and any warnings
- Event creator (home screen): make those events in the app, without writing a file. Each change is saved as you go to `mods/my_events/` with its banner and ticket, and Export .zip writes an event as a mod of its own to share
- Mod cars: `[dealer] list = new | legendary | both` puts a car on the Legendary Cars page too, and a maker with no dealer list gets one (a mod Plymouth can now be bought) (thanks @MrGarapablo)
- Mod cars: lighting and reflection per material (`[material.<name>]`), and a body made in a 3D program (a plain glTF) is lit like Gran Turismo 4's own cars, in the colors it was made with
- Mod cars: a `.glb` body's own `LOD 0` / `LOD 1` / `LOD 2` levels, or simpler levels made as it loads (Settings > Display > Generate LODs for mod cars, off by default); detailed mod cars load faster with far less memory (thanks @keylimesoda)
- Texture compression (Settings > Display, off by default): large mod textures in a quarter of the memory (thanks @keylimesoda)
- Join links: `gt4r://join/<code>` opens Online battle and joins that session, from a browser, a chat or a Discord bot's page, on computers and Android (thanks @sxdot):
  - The game starts if it isn't running; a game already running takes the link (asking first if it is in another session)
  - `?server=host:port` joins through that relay server for this session only, after asking
- Races: particles as GT4 and Prologue make them (thanks @gtpdz):
  - Sparks from under a car whose floor touches a paved road at 100 km/h or more (794 of GT4's 807 cars have spark points)
  - Fallen leaves thrown up by a spinning or locked wheel at Autumn Ring and Autumn Ring Mini
  - Tire smoke takes the road's light (darker in tunnels and shade), and the course's fog thins it with distance on the 49 courses that ask for it
  - Replays and photos have them, and films keep them
- Car detail in races (Settings > Display) (thanks @gtpdz):
  - Original (the default): each game's own rule, by each car's size on screen against the course's limit; the followed car keeps each level twice as far; Prologue's cars now have all three levels
  - High: more cars at full detail, and more copies for turning showroom rims, while the game holds 60 fps; slow frames give it back at once
  - Full: every car at its nearest model
- Draw distance in races (Settings > Display): Unlimited draws the whole course's scenery to the horizon, without pop-in, with stand-in models filtered out and hidden scenery culled; Original (the game's own lists and far plane) by default (thanks @keylimesoda)
- Sound (Settings > Audio): sample interpolation, PS2 (Gaussian, the default), Cubic or Sinc (the clearest at high revs, about 4x the mixing work), and Sound voices from 46 (the console's) up to 256 (thanks @sxdot)
- Race display: the Prius's own hybrid panel and energy monitor (thanks @gtpdz)
- Wet roads: the cars' lamp streaks in the road's reflection, on the 13 courses that have them (thanks @gtpdz)
- Photo Travel on touch screens and with a mouse (thanks @gtpdz):
  - Hold and slide the round buttons (Pan, Roll, Orbit, Move, Climb) and the finder; move the camera and the car on the map, and pinch to zoom it
  - The shutter is held and let go like a button; a light rumble while focusing and a heavy one at the shutter
  - On every menu page, a drag that starts on a slider sets it
- Touch: a REAR button looks back, and looking around with a finger no longer accelerates or brakes
- The GT4R menu button is drawn as the game's own button, and Select opens it on Gran Turismo mode's map (thanks @gtpdz)
- Android: Settings > Disc & saves > Save folder picks any folder the system offers (for a sync app), and the save editor opens folders there too
- Developer tools: the 3D resolution beside the frame rate (thanks @gtpdz)

### Fixes

- Cars are drawn far to near, each in its model's order, as GT4 draws them: the Ford GT's plate sits under its stripes, and a car's glass no longer hides the cars or the ghost behind it (thanks @gtpdz)
- Car reflections are weighed per pixel as on the PS2: no more broken reflection polygons (Skyline GT-R R33, Altezza Gita, Alto Works, Legacy wagon and others), matte paint and dark glass reflect less, and the showroom's glass shows the cabin; not on OpenGL ES (thanks @gtpdz)
- Buildings fade in and out of the cars' reflections instead of popping
- Scenery that swaps a far model for a near one no longer flickers (Tsukuba's filling station) (thanks @gtpdz)
- No dark square in the cars' reflections on Laguna Seca, Yosemite, Paris, Route 5, Las Vegas and other courses (thanks @gtpdz)
- Route 5's street lamp flares show (thanks @keylimesoda); George V Paris has no white bands on the pavement (thanks @gtpdz)
- Brake discs glow orange at full strength, behind the caliper (thanks @keylimesoda); the right side's brake parts show on the Prowler, AC 427 and Shelby Cobra (thanks @gtpdz)
- Three-wheelers (Benz Patent Motor Wagen, Daihatsu Midget) draw all three wheels (thanks @keylimesoda)
- Showroom wheels in races: no colored patches on the rims, and the pit crew handles the showroom wheels (thanks @gtpdz)
- Photo modes: the wheels are drawn still, so only the shutter blurs them (thanks @gtpdz)
- Drivers: open-top cars' driver wears the original's orange suit, and a closed car's driver shows from behind (thanks @gtpdz)
- Japan's disc in other languages: the Lister Storm's and Gillet Vertigo's rev counters have their scale
- Stretch images to 16:9: menu icons no longer jump between sizes, boxes keep their outlines, a pack's picture widens by its art (the credits icon, the tickets' labels), and the race's menus keep their shapes (thanks @keylimesoda)
- Championships: a resumed championship races its next race's course, with the field it left; one left before its first race no longer shows as "nil" or crashes, and stays to continue or withdraw as in GT4; a retired race's points show in the standings (thanks @sxdot, @keylimesoda)
- One-make events read their whole car list (the NR-A Roadster Cup, Silvia, Skyline GT-R, Civic and other events let any car in or turned eligible cars away) (thanks @gtpdz)
- Dealers and Arcade: a car's color goes back to its first when you move to another car (thanks @keylimesoda)
- License tests: the section's own start camera and opening display; the coffee breaks show the bronze line with dashes; sector and finish gaps against your best run, the Lap Guide Runs included (thanks @keylimesoda)
- Free practice and qualifying: splits and laps against the session's best (thanks @keylimesoda); a gap with no car picture sits centered (thanks @keylimesoda)
- Options changed from the pre-race page reach the race and its replay (the Race and Replay music volumes) (thanks @gtpdz)
- Menus: a press during a page's fade no longer reaches the next page, and its music changes as it comes in; pages without music stop it (buying a car) (thanks @keylimesoda)
- Replay Theater demos play as replays: no PIT STOP menu, the replay's opening shots, the song caption, and the Replay volumes (no song with Race music at 0) (thanks @gtpdz)
- Replays: the finish jingle at the player's finish
- Sound: B-spec's place-change chime and command sounds, and the Doppler in replays and B-spec (thanks @keylimesoda); at 46 sounds a new one cuts another, as on the console
- Controllers: a USB controller that glitches comes back, to the same player
- A crash when the default sound output changed (Linux, PipeWire)

### From GT3 Revisited's engine (0.9.6)

The engine changes that reach GT4 Revisited:

- Automatic car detail (Original, High, Full) by the lens, handing slow frames to the dynamic resolution. By @gtpdz ([GT3 Revisited #679](https://github.com/matt-pulsipher/GT3-revisited/pull/679), [#680](https://github.com/matt-pulsipher/GT3-revisited/pull/680), [#709](https://github.com/matt-pulsipher/GT3-revisited/pull/709))
- Dynamic resolution steps down on devices whose slow frames never wait in present (an Adreno 650 tablet now holds 60 fps). By @gtpdz ([GT3 Revisited #690](https://github.com/matt-pulsipher/GT3-revisited/pull/690))
- Particles: each game's own spark constants and a smoke fade. By @gtpdz ([GT3 Revisited #682](https://github.com/matt-pulsipher/GT3-revisited/pull/682))
- Models drawn in model order with a depth pre-pass; car reflections on the frame alpha; a leaving scenery node fades on the other dither pixels; a mirrored draw's triangles turned. By @gtpdz ([GT3 Revisited #688](https://github.com/matt-pulsipher/GT3-revisited/pull/688), [#700](https://github.com/matt-pulsipher/GT3-revisited/pull/700), [#704](https://github.com/matt-pulsipher/GT3-revisited/pull/704), [#710](https://github.com/matt-pulsipher/GT3-revisited/pull/710))
- Course pieces without a texture are alpha tested. By @gtpdz ([GT3 Revisited #676](https://github.com/matt-pulsipher/GT3-revisited/pull/676))
- Billboards blend their failing fragments (Route 5's flares). By @keylimesoda ([GT3 Revisited #703](https://github.com/matt-pulsipher/GT3-revisited/pull/703))
- High-poly mod cars: uploads in pieces, `.glb` LODs, block-compressed textures. By @keylimesoda ([GT3 Revisited #693](https://github.com/matt-pulsipher/GT3-revisited/pull/693), [#695](https://github.com/matt-pulsipher/GT3-revisited/pull/695), [#696](https://github.com/matt-pulsipher/GT3-revisited/pull/696))
- Mod cars: ring lamps and tail lamps that glow in `[lamps]`. By @sxdot ([GT3 Revisited #705](https://github.com/matt-pulsipher/GT3-revisited/pull/705))
- Mod cars: lighting and reflection per material. By @deepforestfish ([GT3 Revisited #708](https://github.com/matt-pulsipher/GT3-revisited/pull/708))
- Car exports load back as the same car, and a plain glTF body's colors read as linear. By Matthew Pulsipher ([GT3 Revisited #712](https://github.com/matt-pulsipher/GT3-revisited/pull/712), [#714](https://github.com/matt-pulsipher/GT3-revisited/pull/714))
- Sound: sinc interpolation and a raisable voice limit. By @sxdot ([GT3 Revisited #694](https://github.com/matt-pulsipher/GT3-revisited/pull/694))
- Join links. By @sxdot ([GT3 Revisited #691](https://github.com/matt-pulsipher/GT3-revisited/pull/691))
- Touch: a look back button. By Matthew Pulsipher ([GT3 Revisited #715](https://github.com/matt-pulsipher/GT3-revisited/pull/715))
- Controllers: a USB pad that glitches is opened again. By Matthew Pulsipher ([GT3 Revisited #699](https://github.com/matt-pulsipher/GT3-revisited/pull/699))
- SDL 3.4.22: no crash when the default sound output changes. By Matthew Pulsipher ([GT3 Revisited #672](https://github.com/matt-pulsipher/GT3-revisited/pull/672))
- Android: the log names the sound device's setup. By @JeffVc06 ([GT3 Revisited #677](https://github.com/matt-pulsipher/GT3-revisited/pull/677))

# GT4 Revisited 0.2.0

Online races by region, a Discord Join button, your own race cameras, the Chinese releases and Prologue's Replay Theater, on GT3 Revisited 0.9.5's engine. How to start: [PLAYING.md](PLAYING.md).

**Online races need 0.2.0 on every machine.** Copies of 0.1.x cannot create or join a lobby and are told to update.

- Online: a lobby takes only discs of one region. The US (v1.01 and v2.00) and Korean releases race each other; the European, Japanese, Simplified Chinese and Traditional Chinese releases each race only their own, since their cars handle differently (a mixed lobby refused almost every car as "different on this disc"). A player turned away is told both discs' releases
- Online: Discord shows a Join button and invites for online battles, with an option to show the join code (Settings > Discord); `--host` and `--join <code>` start the game in an online session
- Online: messages over a race are up 2.5 s, and the same warning from several players joins one line
- Your own race cameras: the camera editor (anchor, place, rotation, tilt, body roll, field of view, the HUD layout and mirror), Settings > Views > Your cameras to rename, reorder, import and export them, and in races and split-screen races after the built-in views
- Race cameras: the places outside the wheels look in at the car (they faced away from it), and the replays' third ride-on camera is its own high chase view (it fell back to the in-car view)
- The Chinese releases: Gran Turismo 4 Simplified Chinese (SCCS-60002) and Traditional Chinese (SCAJ-30007), and Prologue Traditional Chinese (SCAJ-20066) (thanks @gtpdz)
- The app's pages (save editor, car picker, Quick race, online lobby) show Japanese, Chinese and Korean names in the disc's own letters (thanks @gtpdz)
- Prologue: the Replay Theater opens; Square in a replay goes through its own displays; its own race cameras and opening shots; showroom wheels in races; the arcade's car page skips locked cars, Grand Canyon races the chosen car, and up and down move on the settings page; School Mode's guide films are heard; its cars' mud flaps and rising spoilers move (thanks @gtpdz)
- Cars' moving parts: wipers, rising spoilers and air brakes, steering wheels and gear levers
- The driving line on the road in the B and A license tests and Prologue's lessons, shown and hidden with R3; on touch screens, a racing line button and a ghost button while a run has either (thanks @gtpdz)
- Ghosts and best laps: best lap replays and loaded time trial ghosts keep to their lap (they left the road); the ghost is drawn solid in half of each pixel's samples with its own shadow, and no longer jitters; best laps carry their run's picture, and a license test's has the license stripe; each game's Replay Theater lists its own replays (thanks @gtpdz)
- Japan: the time trial's and free run's Demonstration is the chosen car driven by the computer, shown as a replay, with the disc's spoken car narrations
- Race display: the tire diagram in the in-car views of a race that wears its tires, the driver's dials in the roof view, a mission's gap to the leader at its checkpoints and lap line
- Replays: a standing start's jingle and count, the free run's BGM ON plate, the followed car's name when Up or Down changes it, the dials on the in-car place, no song caption over the display, no gap car picture with the display off; Square through Dive leaves the car's cameras; leaving a replay goes back to the Replay Theater
- Replay Theater: no slowdown with large replays saved
- License tests: the replay ends as the run did, faded out with its jingle; licenses transferred from a Gran Turismo 3 save open the events that ask for them
- B-spec: the sound is heard from the car the camera follows
- Results: the winner's gap no longer covers the first row, and the fade to the replay and the Race Monitor's background cover a wide screen
- Menus: page transitions no longer show the next page twice; menu cars fade in evenly, with sharp reflections and their shadows on the floor; in a showroom, Down from the colors no longer goes back to the car row; the tick in Arcade's car list marks the favorites (the first one at once); the pause menu's words sit on their plates (thanks @gtpdz)
- Options: Screen asks, then opens Settings > Display; the controller tiles become one Settings tile that opens Controller Settings; on the race's menus too (thanks @gtpdz)
- Controls: Look left / right and Look ahead / behind rows for the right stick, so its look can be cleared or bound elsewhere
- Faster: open cars and single-seaters in the hood and chase views (B-8's Miata, B-13's Barchetta) cost about what closed cars do; the first frame after start, the first race's load and its music reads; menus keep only the last few showroom models, built two at a time (thanks @takamorita)
- Cars: the Mazda 787B's headlamp covers shine over the lamps (lamp glass on many cars); the Impreza's grille draws dark; the Celica ST185 rally car's rear window is whole; showroom wheels blur behind cut-out body panels (the Audi R8 Race Car, the Bentley Speed 8) (thanks @gtpdz)
- Mod cars: their `[model] wheel` default wheels in menus and races, and `[lamps]` places a body of its own's lamp glows (thanks @sxdot)
- Car Database and the save editor show the car's icon
- Photo mode: a tappable button on touch screens; Photo Travel shows the driven garage car with its fitted wheel
- Wide screens: the title's logo keeps its shape; the replay's small logo sits at the screen's right side; Stretch images to 16:9 widens each narrow picture of a texture pack, not the page
- Texture packs: font pictures over 4096 pixels are scaled down, not dropped (sharper race lettering with the HD HUD & UI pack)
- Courses: the flags and the people move through the countdown (thanks @gtpdz)
- Controllers: triggers on gas and brake respond from the first 2 % of travel, not 12 %
- Touch: the race display no longer hangs when a moved control sits against its corner groups
- The log names the display settings, for performance reports

### From GT3 Revisited's engine (0.9.5)

The engine changes that reach GT4 Revisited:

- Discord Join button and invites, and `--host` / `--join <code>`. By Matthew Pulsipher ([GT3 Revisited #665](https://github.com/matt-pulsipher/GT3-revisited/pull/665), [#667](https://github.com/matt-pulsipher/GT3-revisited/pull/667))
- Camera creator: a Roof anchor seated by each car's own shape. By Matthew Pulsipher ([GT3 Revisited #664](https://github.com/matt-pulsipher/GT3-revisited/pull/664))
- UI text: letters the embedded font lacks come from the app's own font. By @gtpdz ([GT3 Revisited #662](https://github.com/matt-pulsipher/GT3-revisited/pull/662))
- Touch controls: a ghost button and a racing line button. By @gtpdz ([GT3 Revisited #661](https://github.com/matt-pulsipher/GT3-revisited/pull/661))
- Car reflections: a glass cover's clear texels weigh by what lies behind it, a cut-out's holes keep one surface's alpha, and a blended cut-out's clear texels write no depth. By Matthew Pulsipher and @gtpdz ([GT3 Revisited #655](https://github.com/matt-pulsipher/GT3-revisited/pull/655), [#656](https://github.com/matt-pulsipher/GT3-revisited/pull/656), [#663](https://github.com/matt-pulsipher/GT3-revisited/pull/663))
- Mod cars: `[lamps]` places a body of its own's lamp glows. By @sxdot and Matthew Pulsipher ([GT3 Revisited #650](https://github.com/matt-pulsipher/GT3-revisited/pull/650))
- Triggers on gas and brake press from their first 2 %. By Matthew Pulsipher ([GT3 Revisited #647](https://github.com/matt-pulsipher/GT3-revisited/pull/647))
- Touch race display: corner blocks stop moving at a rounding hair. By Matthew Pulsipher ([GT3 Revisited #644](https://github.com/matt-pulsipher/GT3-revisited/pull/644))

# GT4 Revisited 0.1.5

Replays rebuilt, a free photo mode, faster race loads and fixes from testers' reports, on GT3 Revisited 0.9.4's engine. How to start: [PLAYING.md](PLAYING.md).

**Replays saved by 0.1.4 and earlier can't be played in 0.1.5.** The Replay Theater lists them as files it cannot open; keep 0.1.4 to watch them.

- Replays: every race's replay is the race run again from its inputs, whatever its length (an endurance race's whole), with its own collision, wheel and engine sounds and the pit crew (Grand Canyon's crowd too); saved replays are small
- Photo mode: R3 over a replay held still, over the photo pause or over an offline race's pause opens the free camera photo mode (camera, shutter, aperture, aspect, grid); the game's own photo pause stays as it is
- Photo pause runs the replay's next step, so photos taken in a replay have motion blur and L1 + Cross follows the car
- Faster race loads: the course is read and built while the menus are still up, and the cars are made on other threads while it is built
- Texture packs: **Add a PCSX2 texture pack** takes a ZIP as well as a folder, in PCSX2's own `textures` layout or a pack's wrapper folder; fonts, the course map, the race menus and the pictures before the menus use the pack's pictures
- Car Database: a car's stock wheels can be put on sale at GT Auto's wheel shop, and wheel packs can bring their own rims (native models or binary glTF; see [WHEEL_PACKS.md](WHEEL_PACKS.md)); the Export button sits above the tabs, finger-sized on touch screens
- Online lobby: a *Tires* row under Your Car, and the host's *Allowed tires* under Race Rules
- Settings > Display > **Two-player split**: top and bottom or side by side; the game's Options > Screen page opens Settings > Display
- Memory card images of 16, 32 and 64 MB are imported
- Launchers that install releases (RecompLauncher) keep the game's data in their folder and leave updates to the launcher
- Race display: the leader is shown its lead over the car behind; a standing start opens with the course's logo, then the display fades in before the start signal
- Free Qualify: the car starts in its pit box and is driven down the pit lane, the field starts 200 m apart, and no A-spec points are shown
- License tests: no ghost in the training tests; a section test's ghost starts at the hand-over (B-8 kept none); B-8's demonstration starts in its run-up instead of driving off the course; the passed test's trophy is drawn at its full size
- Cars: brake lamps light on the cars whose lenses are lamp materials (the Imprezas among them); wheels no longer come up through the fenders (the AC Cobra); showroom wheels in races take the race wheels' texture, without the painted light shimmering as they spin
- Race shadows thrown along the sun are as dark as the course makes them (about half as dark before); the road's reflection shows in replays and the scene behind the menus
- Menus: GT mode's page transitions and pointer play as the original's, with less stutter; cars and models in the menus follow Settings > 3D resolution; a car's color page keeps the car shown while another paint loads
- Replays: the opening's long shot shows the player's car under its card
- George V Paris: the pavement beside the camera no longer flashes white
- Pit: on the European disc the crew comes out at a stop and the license staff appear; "AUTO DRIVE" and the other pit messages clear after their time; a guest rejoining an online room after a race no longer leaves the host waiting
- Arcade races run the Options' Race laps
- Japan: a new game uses the console's language, so the speedometer and tachometer show their scales
- Touch: the on-screen CAM button changes the view on every control layout, and the buttons along the top have a full gap between them
- Faster frames in chase and roof views: rims hidden by the car's own body are drawn without their blur copies

### From GT3 Revisited's engine (0.9.4)

The engine changes that reach GT4 Revisited:

- PCSX2 texture pack ZIPs: replacement folders recognized, PCSX2's `textures` folder installs its packs, packs found in a wrapper folder. By @sxdot and Matthew Pulsipher ([GT3 Revisited #616](https://github.com/matt-pulsipher/GT3-revisited/pull/616), [#618](https://github.com/matt-pulsipher/GT3-revisited/pull/618), [#619](https://github.com/matt-pulsipher/GT3-revisited/pull/619))
- Car database: a car's stock wheels exported to the wheel shop, and exported disc rims loaded back as mod rims. By Matthew Pulsipher ([GT3 Revisited #621](https://github.com/matt-pulsipher/GT3-revisited/pull/621), [#626](https://github.com/matt-pulsipher/GT3-revisited/pull/626))
- Memory card images larger than 8 MB are read. By Matthew Pulsipher ([GT3 Revisited #623](https://github.com/matt-pulsipher/GT3-revisited/pull/623))
- Touch driving controls: the top row's buttons a full gap apart. By Matthew Pulsipher ([GT3 Revisited #622](https://github.com/matt-pulsipher/GT3-revisited/pull/622))
- Guard band: a triangle's vertices clipped in the order of their positions, so two passes over the same triangles are cut alike. By Matthew Pulsipher ([GT3 Revisited #629](https://github.com/matt-pulsipher/GT3-revisited/pull/629))

# GT4 Revisited 0.1.4

Fixes from testers' reports, on GT3 Revisited 0.9.3's engine. How to start: [PLAYING.md](PLAYING.md).

- PCSX2 texture packs load where they are: Settings > Mods > **Add a PCSX2 texture pack** asks for the pack's folder, with nothing copied or converted. A pack needs only its `replacements/` folder; PCSX2's dumps are not needed
- Races: an event's opponents are its own, not the last race's entries, and its laps are its own after a championship (a championship's 2 laps no longer carried into later events)
- License tests: a test chosen after **Next Test** drives its own car with its own parts and settings; the best run's ghost follows its run from a moving start (it drove off onto the grass)
- Race display: the suggested gear fades in before a corner and blinks while braking for it; the shift lamp lights at the gearbox's up-shift point and blinks; the speedometer's needle passes over the odometer
- Settings > Display > **Showroom wheels in races**: cars up close in races have the detailed rims and tires of the car menus, with a spinning rim blurred (on by default, off on phones and tablets)
- Cars: the Benz Patent Motor Wagen and Daimler Motor Carriage stand on their own wheels (a wheel stood off to the side); each wheel shows its own face (the Mazda 787B's gold rear wheels); wheels' reflections no longer flash white on the spokes
- Race: a car in the air leaves its shadow on the road under it, and car select's shadow is evenly dark under the tires
- Race: other cars hide the lamp glows behind them (headlamps, tail lamps and street lamps no longer shine through other cars)
- Race: the in-car view no longer draws its own car's shadow as a dark patch at the bottom of the picture
- Replays: the in-car and chase cameras no longer snap backward for a frame at the trackside cameras' cuts
- Tune shops tune their sub-tuners' cars: NISMO cars at Nissan's, TRD cars at Toyota's
- Arcade: opening another maker's cars after a long list no longer stops with a script error
- Sound: the map's music stops for the car purchase fanfare
- Japanese and Korean discs: the dealers' and garage's tool tip scrolls the car's description (L3 holds it)
- Europe: a saved game keeps its language, and Options' Language no longer leaves a black screen
- DualSense: the throttle trigger's buzz holds steady near the grip limit instead of kicking the trigger, with its own strength slider under Controls
- Android: the game tells the system each frame's work, so it can raise the CPU clocks when frames run late
- Discord: Settings > Disc & saves > *Show what you're playing* (desktop) shows "Playing GT4 Revisited"

### From GT3 Revisited's engine (0.9.3)

The engine changes that reach GT4 Revisited:

- PCSX2 texture packs: pictures recognized by their PCSX2 names, and packs loaded on demand. By Matthew Pulsipher and @sxdot ([GT3 Revisited #605](https://github.com/matt-pulsipher/GT3-revisited/pull/605), [#608](https://github.com/matt-pulsipher/GT3-revisited/pull/608))
- Throttle trigger: a held, lighter buzz and its strength setting. By Matthew Pulsipher ([GT3 Revisited #610](https://github.com/matt-pulsipher/GT3-revisited/pull/610))
- Car reflections over glass are weighted correctly where two masked passes cover a triangle. By @gtpdz ([GT3 Revisited #607](https://github.com/matt-pulsipher/GT3-revisited/pull/607))
- Replay picture (Film 448p / 720p) renders until each frame's time is up. By @gtpdz ([GT3 Revisited #600](https://github.com/matt-pulsipher/GT3-revisited/pull/600))
- Faster frames: the last picture is copied only when a draw reads it, and with MSAA on the post passes draw straight into the final picture. By @takamorita ([GT3 Revisited #601](https://github.com/matt-pulsipher/GT3-revisited/pull/601), [#602](https://github.com/matt-pulsipher/GT3-revisited/pull/602))
- PAL discs: the status bar's day counter stays in place while a popup opens. By Matthew Pulsipher ([GT3 Revisited #606](https://github.com/matt-pulsipher/GT3-revisited/pull/606))

# GT4 Revisited 0.1.3

Fixes from testers' reports, on GT3 Revisited's engine (0.9.2 and the changes after it). How to start: [PLAYING.md](PLAYING.md).

- Gran Turismo 4 Korea (SCKA-30001) runs as its own release: its region, memory card folder, units and music, in place of an unverified US disc
- Pit stops: the PIT STOP menu's tire and fuel choices reach the stop (the stop fitted the tires already on the car and took the default fuel)
- Races start in the view the last race was left in, and the saved game keeps it
- Endurance events run their full laps past 99 (the Suzuka 1000km's 172, the Fuji 1000km's 228)
- Arcade: a single race runs the laps set in Options
- Online: tuned garage cars race (the body's stiffness work, ASM or TCS off, a set final drive), and so does a car whose nitrous kit was taken off
- Cars: a fitted wing's stays show from both sides (the wing no longer looks like it floats); the suspension links' parts draw on the six open-wheel cars that have them (the Tank Car's front axle)
- Race: flames from the exhaust on a full-throttle upshift, with a glow on the road under them
- Race: a car's shadow stays whole on rough ground beside the road
- Race: the cars' reflections are drawn whole every frame (at speed they lagged and broke into patches, most on phones)
- Courses play their textures' color animations: blinking signs and lights, and the start signal
- Grand Canyon (license tests A-11 and B-11, its events) runs at full speed
- Replays: Display mode shows the race display, not only the meters
- Chase view: turning the right stick through straight down no longer swings the camera round past the car's side
- License tests: the information box's text scrolls with up and down
- Photo Travel shows the cars' showroom models and wheels
- Menus: the Nike One 2022 can be obtained, and script stand-ins that long menu flows reached are filled in
- Controls: a binding waits for every input to be let go, and Delete clears one

### From GT3 Revisited's engine (the changes after 0.9.2)

The engine changes that reach GT4 Revisited:

- Car models: an option that draws parts made with culling off from both sides, which the wing stays use. By Matthew Pulsipher ([GT3 Revisited #582](https://github.com/matt-pulsipher/GT3-revisited/pull/582))
- With anisotropic filtering on, long thin textures such as guard rails no longer go dark in a band when seen nearly end-on. By @gtpdz ([GT3 Revisited #594](https://github.com/matt-pulsipher/GT3-revisited/pull/594))
- With MSAA on, the cars' reflections no longer flicker on some phones and tablets (Adreno 650). By @gtpdz ([GT3 Revisited #590](https://github.com/matt-pulsipher/GT3-revisited/pull/590))
- Cars on some phones and tablets (Adreno 650, Vulkan) no longer show wrong shading across whole triangles and patchy reflections. By @gtpdz ([GT3 Revisited #596](https://github.com/matt-pulsipher/GT3-revisited/pull/596))

# GT4 Revisited 0.1.2

Fixes from testers' reports, on GT3 Revisited 0.9.2's engine. How to start: [PLAYING.md](PLAYING.md).

- Gran Turismo 4 US v2.00 opens without the "not a tested release" warning and races online with v1.01 players
- Time trials: a best lap's ghost drives the lap it recorded (it drifted off the line and into the walls)
- Convertibles race with the top down when the open top is chosen (in a race of two cars, off dirt and outside 2 Player Battle, as the game does), and cars that are always open race open
- License tests: Best Lap shows the visit's best graded run, also with the Ghost setting off; on a wide screen the gold, silver and bronze times sit under Best Lap at the right edge
- A game saved on a course's, dealer's or event's page opens on Gran Turismo mode's map (it stopped with a script error), and such saves load again
- Cars show their fitted wheels, in races and on the menus; the wheel shop shows the wheel being tried on
- Online races: each car has its own pit box (every car was sent to the same one)
- B-spec: the Race Monitor closes at the finish, and a championship race run in B-spec keeps its record on the event page
- The results page says "Running..." for cars still racing, and its rows move smoothly
- The driver's-view meter shows the car's odometer
- The roof and bumper views sound like the in-car view
- Music Theater lists its titles and plays the selection; the Japanese disc's races play their music in order
- Menus: the License center's cones and GT Auto's icons hop while focused; focusing an item clears the page's tool tip; a press made during a wait is not replayed after it (the tune shop's "you already installed this upgrade" after a double press)
- Menus: the Driving Missions page no longer stutters, and pages with much text draw faster
- Arcade: Triangle from Single Race goes back to Mode Selection
- Numbers the game's scripts write as text come out as on the console
- Online Battle uses the offered relay server without asking, until you choose another
- Controls: a tap, a click or 6 seconds without a key ends a key capture
- Save editor: Triangle in Add a car goes back one list (paint to car to maker), and the right mouse button no longer goes back twice
- Touch controls: a NOS button fires the nitrous, and the pit stop menu's items can be tapped
- No empty "The game could not start" message flashes as the menus start and end

### From GT3 Revisited's engine (0.9.2 and the changes after it)

The engine changes that reach GT4 Revisited:

- With vsync on, a key you let go no longer reads as pressed for a frame now and then. By @apex-late ([GT3 Revisited #573](https://github.com/matt-pulsipher/GT3-revisited/pull/573))
- Touch controls: a place in the driving layout for an extra button, which the NOS button uses. By Matthew Pulsipher ([GT3 Revisited #572](https://github.com/matt-pulsipher/GT3-revisited/pull/572))

# GT4 Revisited 0.1.1

Fixes from testers' reports, on GT3 Revisited 0.9.2's engine. How to start: [PLAYING.md](PLAYING.md).

- Online battle: its own lobby, shared with GT3 Revisited, in place of Arcade's LAN Battle pages: every course of the disc, whatever your saved game has open; your garage's cars; the host's rules and everyone's readiness on one page
- Start up: the game starts at the Polyphony Digital logo, and any button skips the opening movie
- Start up no longer crashes while the menus load the first car, and a game saved on an event's course page loads into Gran Turismo mode's map (it stopped with a script error)
- Menus step evenly at the display's rate (no more stutter), and the first car page opens without a hitch
- Gran Turismo mode's map: only the focused place's model spins
- License tests: Next Test goes on to the next test, also in a new game with no car; the results page writes times as M'SS.mmm; the page before a first run plays the test's demonstration behind it; the best lap and gaps are kept; the coffee breaks' cones and bronze times are right; Next Test runs the next test with its own cars (B-11 had B-10's pace car on the road)
- Championships: the last race pays its own prize, and the grand prize is paid once
- Gran Turismo mode: gearing set before a race (gear ratios and final drive) is the gearing the race drives with
- Nitrous works, and the remaining charge shows in the chase view and beside the tachometer in the driver's view
- License tests on the Japanese and European discs: the results page is the disc's own Gran Turismo 4 page in its language (it showed Gran Turismo 4 Prologue's)
- Japanese disc: credits, prices and prizes show at 100 times the stored sum, as that release writes them (a new game's 10,000 credits show as 1,000,000)
- Cars whose brake lamps light by script keep their rear plate and other parts with the brake off (the AC Cars 427 S/C's "427" plate showed only while braking)
- Tune shop: the "now working" wait takes one second, and its progress bar fills
- GT Auto's wing shop shows the wing on the car, and the menus show the car's fitted wing
- A course that can only be driven one way (the Nürburgring) no longer leaves a blank course page
- No autosave while an event's own menus run, so a game saved there no longer loads into a blank course page
- Race: no plain results page for a frame when the car finishes
- Race: wheel dust and smoke follow the simulation (dust off the road shows)
- Race HUD: the roof view shows the small panel; the gap's car picture is the front view at an angle
- Gran Turismo 4 Prologue's races show the picture as drawn, with no color grade or glow (its courses looked harsh and dark)
- Controls: races read only the bindings in Controls, so race keys bound there work on the keyboard; the original layout is a preset like Modern, and editing it makes it Custom
- Controls: analog throttle and brake reach the full pedal in every layout (the right stick in the original layout too)
- DualSense: a gentler throttle-trigger buzz for wheel slip
- GT4R menu: lists scroll with a finger's drag
- Mods: a PCSX2 texture pack becomes a mod from the Mods page (computers only), or with `gt4tool pcsx2-pack`
- Phones and tablets: the frame counter keeps clear of the screen's cutout and rounded corners

### From GT3 Revisited's engine (0.9.0 to 0.9.2, and the changes after it)

The engine changes that reach GT4 Revisited:

- Opponents in mod cars sit on the mod car's own wheel sizes and track (under a mod body they had the donor car's). By Matthew Pulsipher ([GT3 Revisited #564](https://github.com/matt-pulsipher/GT3-revisited/pull/564))
- Fades between pages end in black, with no faint picture of the page being left while the next one loads. By Takayoshi Kawamorita (@takamorita, [GT3 Revisited #558](https://github.com/matt-pulsipher/GT3-revisited/pull/558))
- Going from the title to Arcade or Options no longer holds the picture still at the end of the fade: the next page's layouts load while it runs. By Takayoshi Kawamorita (@takamorita, [GT3 Revisited #554](https://github.com/matt-pulsipher/GT3-revisited/pull/554))
- Car textures: a texture held to a region of its picture no longer shows the picture next to it at its edge (black streaks down the rear quarters of some cars, such as the European disc's Yaris RS Turbo). By Matthew Pulsipher ([GT3 Revisited #547](https://github.com/matt-pulsipher/GT3-revisited/pull/547))
- Mods: a .zip whose names are not in UTF-8 (Windows' compressed folders, older archivers) installs, and a mod archive's error ends the install with its message instead of closing the program. By Matthew Pulsipher ([GT3 Revisited #544](https://github.com/matt-pulsipher/GT3-revisited/pull/544))
- Loading: copies of a texture share their texels, and their content hash is made once and faster. Part of the race-load work by Takayoshi Kawamorita (@takamorita, [GT3 Revisited #532](https://github.com/matt-pulsipher/GT3-revisited/pull/532))

# GT4 Revisited 0.1.0

The first release. Gran Turismo 4 played from a disc image of your own copy, on GT3 Revisited's
engine. Nothing from the game is included. How to start: [PLAYING.md](PLAYING.md).

- The whole game from power on: the opening movie, the title, Gran Turismo mode and Arcade
- Gran Turismo mode: licenses, events, championships, Driving Missions, the dealers, used cars, tune shops, the garage and the calendar
- Arcade: Single Race, Time Trial and 2 Player Battle on a split screen
- Quick race: any event, license test or mission with any car, nothing to unlock and nothing saved
- Custom race: any course, laps, your car and grid place, opponents of your choice, saved by name
- The Car database: specs, power and torque, tune shop parts and the events each car may enter
- Multi-LAN Race: up to six players on a local network, or with a session code over the internet
- Replay Theater with play lists, Photo Travel, Photo Lab and films
- The Analyzer (data logger)
- Transfer game data, as the game does: credits from a Gran Turismo 3 game (GT3 Revisited's saves or a memory card image), licenses from Gran Turismo 3 (US release) or Gran Turismo 4 Prologue
- Gran Turismo 4 Prologue's School Mode
- Driving, the computer drivers and the race rules follow the game's own, checked against races recorded on a console
- Any resolution, widescreen, high refresh rates and anti-aliasing
- Saved games are files: several games, saved by themselves, no memory card questions
- PlayStation 2 memory card images in and out, and a save editor
- Controllers and wheels with force feedback, rumble for modern controllers, DualSense triggers, remappable controls
- Your own race music (MP3, FLAC, WAV, Ogg) beside or instead of the game's, songs skipped from the pause
- Mods over the disc's files and texture packs
- Mod cars: a text file over a car of the disc, its body stretched or a glTF model, as opponents too; fetched from the other players online; disc cars exported as mods
- Replay effects and extra views as options
- Mouse and touch on the game's own pages; on-screen controls with a layout editor
- Quick loading pages (or the original's, in Settings)
- GT4 Revisited's own menu from the title: Select, or the GT4R menu button beside it (beside Gran Turismo mode's map too)

Discs: Gran Turismo 4 US (SCUS-97328, v1.01), Europe (SCES-51719, v1.00) and Japan (SCPS-17001, v1.05), and Gran
Turismo 4 Prologue (Japan, SCPS-15055).
Download: macOS (Apple Silicon), Windows, Linux, Android, Meta Quest and PC VR (Windows).

## Known problems

- Photo Lab: no printer or USB memory
- Mods' events and liveries are not read yet; no electric drive for mod cars (the game has none)
