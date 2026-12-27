# Revisited in landscape

**GT4 Revisited, GT3 Revisited and TT Revisited**

The native Revisited menus support touch, a controller, and a keyboard and mouse. The [offline prototype](revisited-touch.html) preserves the design study with sample data. See [Playing GT4 Revisited](../PLAYING.md) for the controls in the app.

## Launcher and mod menu

Play gets initial focus. It occupies the same space as the other actions. The left column holds game actions and the vehicle database. The right holds Settings, Controls, Mods and utilities. The active disc is a selector in the header. Show Resume race only when a suspension exists, and offer Quit on platforms that support it.

Keep a distinct Revisited identity across the three games. Color identifies the title. Typography, spacing, short labels and focus behavior identify the launcher. Leave the artwork, game captures and replicas of title screens out. The prototype uses only type, interface icons, color, controls and data graphics. Where the actual game would render a race, a replay or a model, the study leaves the frame neutral.

## Try the offline prototype

The strip above the menu belongs to the design review. It switches title, screen and input. The preview always shows a landscape layout. On a portrait phone, **Rotate** turns the whole frame so you can hold the phone sideways. The offline full-screen button hides the review strip and fits the available screen.

- **Controller** starts on Play. Move right for Settings, then down for Controls and Mods. Back returns to the item that opened the page. In the car database, move up or down for cars and left or right for tabs. Cross moves into the details. Triangle returns to the list. L1 and R1 jump ten vehicles. The offline study accepts a standard browser gamepad when the browser exposes one.
- **PC** uses the mouse wheel, click, drag and keyboard. Use the arrows, Enter and Escape. In the catalog, S opens sorting and Page Up or Page Down jumps ten vehicles. Keyboard equivalents work in Controller too.
- **Touch** uses direct targets without a controller legend. Swipe the list, then the specs. Choose Power and tap another car. Try Index, select a model and go back. Search for `NSX` to compare years. Change a value in the Save editor and back out to review the discard prompt.

### GT4 database density in the prototype

| Layout | Example canvas | Full vehicles visible at the top | Selection |
| --- | --- | ---: | --- |
| Original phone screenshot | 2,000 × 900 pixels | 13 | Updates the sheet |
| Controller | 768 × 432 | 12 | Updates the sheet |
| PC | 928 × 522 | 15 | Updates the sheet |
| Touch · Split | 800 × 360 | 6 | Updates the sheet |
| Touch · Index | 800 × 360 | 12 | Opens details with previous and next actions |

These counts use the opening GT4 rows and the indicated example sizes. The prototype measures in logical units before review scaling. Names can wrap. The PC and controller layouts use compact single-line rows. Touch stacks maker and model inside one 46-unit hit area. The facts stay compact in every mode.

**Split** is the default where both panes fit. Each side scrolls independently. Changing vehicles keeps the current tab. **Index** uses two columns to recover browsing density. A narrow landscape viewport can use a single list and a separate sheet. Keep the layout preference and restore the selected vehicle and list position when returning.

## Why the phone showed controller prompts

In the reported GT4 build, the car database accepted direct taps and drags. It requested no virtual pad. The separate prompt formatter still showed PlayStation button names on a phone with no active controller. The 640 × 360 canvas used 1,600 pixels of the 2,000 × 900 screenshot. That left 200 pixels unused on either side, and touch shared a 22-unit row with desktop. The report describes the database. It does not establish a fault in the driving overlay.

## Native layout and input

- [App layout](../../src/gt4r/app/app_settings.cpp) uses `Screen::landscape_ui()` on Revisited pages. The game keeps its own aspect ratio, original menus, HUD and driving controls. The menu fills the landscape window and keeps actions clear of the cutout and rounded corners.
- [Shared layout and gestures](../../engine/gt3r/src/app/landscape.cpp) use a 522-unit canvas height for keyboard and mouse and 468 for a controller at common landscape ratios. On ultrawide displays the working area is centered and capped at 1.89 times the canvas height. On narrower displays the keyboard and controller layouts retain at least 860 and 710 units of width respectively. Touch uses the display scale with a target height between 320 and 600 units. A standard list row is 46 units high for touch and 29 for desktop or controller. Text and read-only facts have their own spacing.
- [Pointer input](../../engine/gt3r/src/app/ui.cpp) separates a press from an activation. A finger can start a drag over a row or slider. The initial pane owns the drag. The last position on release counts even if only the down and up events arrive. A canceled touch cannot click or start momentum. The first tap in a moving pane stops it.
- [The launcher](../../engine/gt3r/src/app/launcher.cpp) and [the catalog](../../engine/gt3r/src/app/vehicle_catalog.cpp) share controls and navigation. Each title supplies the available actions and real disc data. [GT4 pages](../../src/gt4r/app/page.cpp) use the same gestures for choices, sliders, secondary actions and confirmation dialogs.
- The catalog switches to one list and a separate detail page below 600 usable units. A wider display offers **Split** and **Index**. Each remembers its scroll position. If the selection is off screen, switching layouts keeps the first visible vehicle in view. Search, sorting and layout changes retain the selected vehicle when it is present. Back from a detail page returns to the current list. The choice lasts for that visit to the catalog.
- The native app selects density and hints from deliberate input. Switching during a press waits until release. A mouse wheel, a key or a controller can take over from touch. The review strip and its rotation control exist only in the prototype.

## Online battle and race setup

### Host or join

GT3, GT4 and Tourist Trophy share [one lobby layout](../../engine/gt3r/src/app/online_lobby.cpp) for Revisited's IP networking. GT3 has no i.LINK support. Tourist Trophy keeps local split screen under **Arcade → 2-Player Battle**.

The desktop connection page groups sessions, direct connections, player details and driving aids in one column. Touch uses two scrollable columns.

- The header keeps the session code or direct address, readiness and **Start race** or **Ready** in view. A direct host can copy the address and actual port, choosing a network interface when there are several.
- The grid shows the player, vehicle, paint, status and connection. CPU rows show their difficulty under Status and can use the empty latency column for longer names. GT4 and Tourist Trophy fit all six players on a 16:9 controller display. GT3 shows seven of sixteen. R2 pages from 1–7 to 8–14 and then 10–16. L2 returns to 8–14. Dragging or paging the grid leaves the setup selection alone.
- The course and vehicle previews open the same pages as their corresponding rows. Locked previews have no arrow or tap action. CPU opponents and **Remove player** stay below the previews as people join and leave.
- Controller and desktop show **Race rules** and **Your car** or **Your bike** together. Up and Down skip headings and locked rows. Guests can inspect restrictions. Start focuses the main action and Cross confirms. Square opens the vehicle picker when editing is allowed.
- Touch puts the two sections on tabs. Tapping a tab shows its rows without activating the first one. Drag a list to scroll. The steppers keep separate 44-unit targets, with labels above values on narrow screens.

### Choose a course

The [course picker](../../engine/gt3r/src/app/course_pages.cpp) fits 14 complete rows at 16:9 with a controller and 16 with a keyboard. The controller header shows where Back leads. Focus stays in the list. Section titles never take a step.

| Action | Controller | Keyboard and mouse | Touch |
| --- | --- | --- | --- |
| Preview | Up or Down, L1 or R1 to jump ten | Arrow keys or click a row | Tap a row, drag the list to scroll |
| Find | L2, then use the on-screen keyboard and press Start | F or /, type and press Enter | Tap Find, type and tap Search |
| Show all courses | R2 | Click Clear | Tap Clear |
| Confirm | Cross | Enter or Use course | Use course or tap the selected row again |
| Cancel | Circle or Triangle | Escape or Back | Back |

Search filters the list. Only confirming changes the race. With no matches, Use course disappears. Canceling the search returns to the list. Canceling the picker leaves the original setting intact.

[Course pictures](../../src/gt4r/app/course_picker.cpp) come from the mounted disc. The picker keeps one decoded still, map and logo at a time. A missing picture never disables a course. The Prologue layout uses the extra room for a larger still. No artwork is distributed with the interface.

### Choose a vehicle

The [vehicle picker](../../engine/gt3r/src/app/lobby_pickers.cpp) opens on **Makers** from Quick race, custom races, the lobby and editors. The current vehicle and paint stay above the grid, with its maker highlighted. An empty slot opens the grid without a current vehicle. GT3 also offers **Classes**. L1 and R1 switch indexes. Reopening the picker in the same setup keeps the last index, even after canceling. A car available only by class opens at its class.

Open a maker to browse its models. Up and Down move between models, Left and Right change paint and Start lists finishes. A maker with one eligible model and several finishes shows the finishes in the list immediately. Garage vehicles keep their paint. The same hierarchy applies to opponents.

Back closes a paint dialog first, then returns from models or inline finishes to the index. The index highlights the maker you just browsed while the pinned vehicle and paint stay unchanged. Back on the index cancels in one step. Reopening highlights the equipped vehicle’s maker or class. Confirming a model or inline finish returns directly to the screen that opened the picker. The header, controller hints, Escape and Android Back follow the same hierarchy.

## What stays consistent

| Interaction | Design guidance |
| --- | --- |
| Space | Use landscape throughout. Measure the usable area after cutouts and system gestures. Two panes usually fit from about 600 usable units. Below that, present one task at a time in the same orientation. |
| Touch | Aim for 46–48 units per interactive row with a 44 × 44 minimum per action in the prototype. Validate in platform points or density-independent units on devices. Keep plain facts close together. Give each adjacent action its own non-overlapping region. |
| Lists | Use full rows, a visible pressed state, a slim proportional thumb and a small edge fade only when more content exists. Scroll from anywhere in a row. Keep the initial pane for the whole drag. A drag, a canceled contact or a tap to stop momentum must never activate a row. Restore position by item identity on return. |
| Values | Tap a choice to see its options. Tap a number to enter it, or use the adjacent minus and plus buttons. Keep a vertical drag available to the list even when it starts on a slider. A horizontal drag adjusts the value. |
| Secondary actions | Show a separate options button or a named group such as Export. Keep the controller shortcuts. Make a long press optional. Confirm a destructive action by naming the affected item and the consequence. Keep Cancel first and clear of the original tap. |
| Input changes | Give keyboard, mouse, controller and touch the same actions. Match the prompts to the last deliberate input. Preserve focus, the selected record and unsaved changes. Defer any density change until contacts are up. Keep Android Back, player assignment, wheel bindings and VR access. |
| Copy | Use the action as the label and show its current value. Reserve explanation for a consequence, a lock, a wait, or recovery. Keep required acknowledgments, compatibility warnings, units and version information where needed. |

## Title-specific choices

| Game | Palette and menu differences |
| --- | --- |
| GT4 | Navy surfaces, blue selection with a yellow edge, silver detail sheets. Keep output, mass, drivetrain and price near the model. Specs, Power, Parts and Events remain one tab away. |
| GT3 | Indigo surfaces, red selection and amber prompts. Time trial stays on the launcher. Music & movies leads to the jukebox and theater. Preserve regional units and bulk export. |
| TT | Graphite navigation, racing red selection and white detail sheets. Put Riders beside the bike database. Show displacement, weight, class and the published engine curve. Offer Finish for bikes with multiple paints. Keep Inspect and Quick race in reach. Online rooms show the disc release, bike setup and riding assists. |

## Screen coverage

Use this checklist when changing a page or checking a less common state. Some actions depend on the title, disc, hardware or current save.

| Area | Design and cases to keep |
| --- | --- |
| Launch and recovery | First run offers a disc image. Recent discs carry the region and release. An inaccessible image offers another file. Retain platform document pickers, update decisions, shader and device waits, benchmark fallback, unsupported builds and GT4's full Spec II acknowledgment. The press that opens a notice must never acknowledge it. |
| Launcher and title | Default to Play. Keep Controls, Mods and the database one selection away. Show the active save or rider, controller assignment and enabled mod count alongside their actions. Keep GT4's title and map shortcuts, GT3's title entry, TT's guarded return and platform-specific Quit behavior. |
| Database, showroom and pickers | Use the same row and search model for browsing, picking a vehicle and choosing an opponent. The picker returns directly to its caller. Separate camera gestures from list drags. Keep model loading, paint selection, unavailable exports, added cars and empty results explicit. Prologue has fewer fields and tabs. |
| Race setup and creation | Pin Start or Ride. Make the vehicle, course and lap count editable directly beside the grid. Keep saved setups, opponent pickers, split play, event rules, prizes and the user's optional event files. TT's creator is a ride setup with extra start and penalty rules. |
| Online | Show the grid, readiness and setup together. Keep joining, hosting, LAN discovery, room codes, host permissions, player limits, tuning, rejection and reconnect states. Respect game and disc compatibility. Preserve the online race's input priority. |
| Settings and controls | Use a section list and value rows. Include display, audio, songs, cameras, discs, saves, mods, device assignment, binding capture and cancellation, vibration, force feedback, tilt and layout editing. Keep advanced and hardware-specific options discoverable in their sections. |
| Saves, editing and suspension | Align names, progress, garage counts and dates in a list. Mark the active slot, separate backups and suspended races, and review edited values before saving. Keep the GT games' distinct save and card formats. TT uses .ttr rider files and handles compatible PCSX2 states in its editor. Preserve version gates and failed-save recovery. |
| Mods, files and tools | Keep installing, enabling and removing separate. Preserve archive errors, dependencies, livery tools, texture packs, replacement and export, paths and filename entry. Carry touch rules through asset lists, model, wheel, course and menu viewers, and GT3's sound, text and inspection tools. |
| In a race | The design concerns Revisited actions around the race. Keep original HUDs, pause and result flows, pits, refueling, B-Spec, licenses, split play and riding controls under their current owners. Make supplemental actions reachable with a finger and prevent taps from passing through a sheet into the race. |
| Replay, photo and media | Reserve the timeline for scrubbing and the image for camera work. Give transport, exposure, capture, camera editing and video export their own targets. Preserve replay seeking, GT3 analysis, music and movie controls, TT studio and best-shot flows, progress, cancel and return. |

## Verification

Use the [navigation checklist](navigation-checks.md) for the controller, keyboard and mouse, and touch passes in each game. It includes the expected return points for pickers, interrupted edits and a changing room list.

In all three games, the native checks used an SDL virtual controller, keyboard and mouse events, and touch events. Each pass followed Play to the original title and back, changed vehicles through Makers, and tested both host and guest returning first from a race. Interruption checks included a guest removed during Find and LAN rooms appearing or expiring during selection. On an Android 15 emulator, system Back canceled a button assignment and kept Controls open.

The native checks cover [GT4 page rows and confirmation](../../tests/test_landscape_pages.cpp) and [shared menus, catalogs and gestures](../../engine/gt3r/tests/test_landscape.cpp). Run the `landscape_` tests in both repositories. The TT desktop suite includes a touch path from the title through **Bike database**, **Finish**, **Quick race** and **Ride**. A second check starts a race with a single-finish bike and verifies that Select leaves the sheet unchanged. TT applies its landscape changes to staged copies of its pinned GT4 and GT3 engines.

An SDL virtual controller navigated from each launcher into its database. The checks included moving down the list, switching to **Power** on both GT games and selecting a single-finish racing bike in TT. On the GT Power tab, **Rated** identifies the catalog figure. The chart uses the stock engine curve. Its peaks can differ from the catalog rating.

On a 2,400 × 1,080 Android emulator at 420 dpi with a left cutout, the native GT4 catalog showed seven complete cars in Split and fourteen in Index. The checks used the US disc, no attached controller and Android touch events. They included independent scrolling, search, power curves and returning to a highlighted car. GT3 checks covered the catalog and scrolling a settings list from a slider, then adjusting the same slider horizontally. At 568 × 320 logical units the GT3 launcher scrolled to Developer tools and the GT4 catalog opened the selected car on a separate page. At 1,024 × 768 logical units GT4 showed 11 complete rows beside the selected car's specs.

On the same size of Android emulator, GT4 and GT3 each hosted a direct session using only touch. Searching for `suzuka` in GT4 left three layouts. Choosing Suzuka East changed the lobby course. In GT3, searching for `route` left six layouts. The selection of Special Stage Route 11, a Class B car and its second finish persisted on return to the lobby.

Local multiplayer checks filled all sixteen places in GT3 and all six in GT4 and Tourist Trophy. The [lobby tests](../../engine/gt3r/tests/test_online_lobby.cpp) cover guest navigation, locked previews, independent paging, the two touch tabs, compact controls, direct address copying, the maker index and paint choices. The same checks keep the course and vehicle shortcuts in place as the grid fills.

On a 2,400 × 1,080 Android emulator with a left cutout, each game hosted a room and joined a Mac host using the US release. In each game, tapping the course as a guest kept the host’s selection. Ready locked the vehicle preview. Unready restored access to Makers. The Android Back button returned from models to Makers and canceled the picker from the index. The checks also covered CPU difficulty labels, including mixed skills.

The offline study uses illustrative data. Its changes last until reload. The embedded Barlow fonts include their license at the end of the file.

The prototype was checked in Chromium with simulated touch and gamepad input, keyboard and mouse. Checks included every launcher destination, title-specific screens, directional focus, independent list scrolling, drag cancellation, switching inputs, search, sorting, save and discard paths, race setup, disc recovery and media controls. The layout checks included 568 × 320, 800 × 360, 844 × 390, 1,024 × 768 and 1,280 × 720 landscape viewports. On a 320-unit-high screen the longer GT3 launcher scrolls to its last pair of actions. A separate pass exercised Rotate and full screen on portrait review devices.

**Before shipping**, test the approved design on physical Android and iOS phones with cutouts on either side, a tablet, and a handheld with both a pad and touch. Start with no paired devices. Try a fast fling through the full catalog, stop it on a row, switch inputs, back out of a picker, and cancel an edit. Include a long translated name, system keyboard, interrupted touch, an unavailable disc and an incompatible suspension. Check the native overlay during driving and on the original menus separately.
