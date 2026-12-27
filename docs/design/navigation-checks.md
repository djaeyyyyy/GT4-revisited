# Revisited navigation checks

Run each route in landscape in GT3, GT4 and Tourist Trophy. Use a fresh profile and two local players for the online checks. Repeat with each input method. A second device should never be necessary to leave a page.

| Input | Select and confirm | Go back |
| --- | --- | --- |
| Controller | D-pad and Cross. Start focuses the lobby action, Cross confirms it. | Triangle |
| Keyboard and mouse | Arrows and Enter, then repeat with clicks and the wheel. | Escape, right-click, or the header button |
| Touch | Tap a row, drag to scroll. Stop a moving list with a tap. | The labeled header button, then repeat using Android Back |

## Pickers

| Start here | Try | Expected result |
| --- | --- | --- |
| Online battle → Change car or Change bike | Back from Makers | Lobby, with the original vehicle and finish |
| Makers → a manufacturer → models | Browse finishes, cancel the finish list, then go back twice | Models → Makers → lobby. GT3 also supports Classes. |
| Models | Confirm a different model | Lobby with the new selection, without retracing the index |
| Quick race or custom race → Car or Bike | Cancel, reopen, open a maker, preview another model and go back twice | The first screen is Makers. Back on the grid cancels. Back on a model returns to the grid with the original vehicle and paint still visible. |
| A different maker | Open another maker, back out to the grid, cancel and reopen. Repeat and confirm a model. | Back highlights the maker you browsed. The pinned selection and the maker highlighted on reopening change only after confirmation. |
| GT3 → Classes | From Makers, switch to Classes. Open a class, go back twice and reopen the picker. | Back returns first to Classes, then to setup. Reopening shows Classes when the selected car has a class. Switch to Makers from the index. |
| A maker with one model and several finishes | Move down one paint, then cancel. Repeat and confirm. | Paints fill the list. Back goes to Makers. Confirm goes straight to the caller with the chosen paint. |
| Editor → add a vehicle | Open an empty slot. Choose a maker and go back twice. | There is no current vehicle shown. No entry is added. |
| Opponent → replace a vehicle | Open Makers and choose the same maker. Browse paints and cancel. | The original model and paint remain selected, including **Random paint** when the event draws the color at the start. |
| Course or vehicle list → Find | Cancel typing. Search for a nonexistent name, clear the filter, then cancel the picker. | Cancel closes the keyboard first. Clearing restores the list. The setup stays unchanged. |
| Course | Scroll from a row, stop the list, preview a different course, then use **Use course** | Scrolling and previewing leave the race unchanged. Confirmation updates it. |

## Online battle

- In Sessions, open and cancel Player name, Join with code, Join by address and Relay server. Cancel must leave the player on Sessions. Right-click once during typing and check that it only closes the editor.
- Introduce or remove a LAN room during a tap on Back or a driving aid. The tap still acts on its original target. Move a second room up a row while selected. Confirm should join that host. If the selected room disappears, stay in Sessions.
- Host a room. Open and cancel laps, ghosting, rules, tire restrictions, setup and CPU opponents. From an opponent's picker, return through its parent screens. Use each preview as well as its matching row.
- Fill the grid to 16 players in GT3 or six in GT4 and Tourist Trophy. Page or scroll the roster. The setup controls and selection stay in place. Open Remove player and have the selected player leave before confirming. The replacement stays in the room.
- As a guest, check the locked course and read the rules. Ready locks the vehicle. Unready restores the picker. Have the host remove the guest during Find. The keyboard closes, Sessions returns and a single Back reaches the launcher.
- Start a race together. Open the additional race options, resume, then retire to the lobby. Repeat with the host retiring while the guest has options open. Check that both players can leave the lobby.

## Other exits

- At the launcher, open Quit, choose **Keep playing** and check that the launcher still responds. Open the disc in the header and return from Settings.
- Choose **Play** and reach the original title screen. Return with Select, Tab or the Revisited menu button. Controller and keyboard focus should return to Play.
- In Settings, use Tab and Shift-Tab to change sections. Escape from a setting focuses its section. Right or Enter returns to the settings. Escape from the section list exits. On controller use L1 and R1. On touch, tap a section and scroll its contents separately.
- Open a binding, then cancel before and after releasing the input. Android Back must keep the binding and leave Controls open. A controller button pressed during active assignment must remain assignable.
- Open the database, search, clear, open details and return. Check the selected row after scrolling and after switching input devices. Interrupt a drag with focus loss. Releasing must leave the selection unchanged.
- Check each remaining launcher entry, including title-specific tools. Cancel a nested action and verify its parent before exiting to the launcher. Avoid saving over an existing profile.

The [layout notes](revisited-touch.md) cover title differences and the [shared lobby tests](../../engine/gt3r/tests/test_online_lobby.cpp) exercise the return paths, LAN updates and interrupted input.
