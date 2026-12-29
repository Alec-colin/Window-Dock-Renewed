# Window Dock Renewed user guide

The dock contains the actual application window. Click, scroll and type directly inside it.

![New dock in the OBS Classic theme with sample windows](images/window-dock.png)

1. Open **Tools → Window Dock Renewed → New dock** and select a window.
2. Under **Reconnect**, choose **Match application and title** to fill the dock name with the current window title. You can type your own name. Clear it to use the window title again.
3. Choose **Add dock** or **Save changes**. The plugin reads the title again when saving and uses that exact text for future reconnections. Hover over **Exact title** under **Saved docks** to see the stored title.

For windows whose titles change often, choose **Match application only**. Choose **Manually** to connect on demand. Both modes default to the application name. Automatic reconnect requires a unique match.

To edit a disconnected dock or an app that is closed, choose **Edit → Keep saved window (settings only)**. Save changes to options such as launch, margin and reconnect delay without opening the app or resuming a paused connection. Select a running window to capture a new exact title.

Use **Ctrl+F** to search, **F5** to refresh, and **Enter** to accept the selection.

Select a window and choose **Highlight** for a brief outline or **Check** for compatibility information. If the app is minimized, restore it first.

## Matching and advanced options

![Advanced controls for a dock](images/window-dock-options.png)

All automatic modes check the application path and window class. Choose a title rule when the app has several windows. When selecting a live window, the pattern must match its title.

| Rule | Example | Behavior |
| --- | --- | --- |
| Title contains | `chat` | Matches anywhere, ignoring case |
| Title wildcard | `Chat*` | Matches the whole title, ignoring case. Use `*` for any text and `?` for one character |
| Title regular expression | `(?i)^chat( .*)?$` | Searches the title, case-sensitive unless you add `(?i)` |

Patterns are limited to 512 characters. **Advanced options** lets you override the default margin, crop up to 120 logical pixels from the top of the app to hide a custom title bar, or delay automatic connection by 0–120 seconds after a unique window appears. Crop also hides any controls in that area. Set it to Off to get them back.

**Launch app when OBS starts** is optional and requires an automatic matching rule. Confirm the selected local executable and save the dock. At OBS startup, the plugin skips paused docks and already running apps, and tries each missing executable once, without arguments. Imported and duplicated docks have launching disabled. Only authorize trusted programs. A secondary window such as Chat may still need to be opened in the app.

![Managing a saved dock](images/window-dock-saved.png)

## Saved docks

Drag rows to change their saved order with alphabetical sorting off. Press **F2** to rename a selected dock, **Delete** to review a removal, or **Enter** to show it. Removal requires confirmation. These shortcuts are local to the saved list, so the embedded app keeps its keyboard controls.

For global shortcuts, open **OBS Settings → Hotkeys** and search for **Window Dock Renewed**. Each dock has actions to show or hide, reconnect or disconnect, lock or unlock, and pop out or dock again. Stream Deck can send a key combination you assign here.

- **Reconnect all** tries every unconnected dock once, including manual, disconnected and popped-out windows. It shows matched docks, leaves connected windows alone and reports missing or conflicting matches. Use **Reconnect** on a single row to choose a window. Open the applications yourself first.
- **Export** saves all dock names, matching rules, pause and lock settings, and fallback positions in a JSON file. Check for private window titles and application paths before sharing it. OBS manages tabs and splitters separately.
- **Import** adds new docks and skips matching IDs or names. On a fresh installation, use **Import docks** on the New dock tab. Only import trusted files. Automatic rules can attach matching windows as soon as the docks are visible. If an application moved, use **Edit** to select its new window.

Right-click the dock title bar or the narrow edge around the app for dock actions. You can also right-click a row under **Saved docks** or choose **More**. Inside the application, right-click still belongs to the app.

| Action | Result |
| --- | --- |
| Drag an edge or corner | Drag the resize margin to resize the OBS dock. The app follows the dock size. |
| Lock dock | Prevent moving, undocking, closing via the title bar and directly resizing this dock. Mouse and keyboard input still work inside the app. Uncheck to unlock. OBS can still adjust the shared layout when space changes. |
| Disconnect | Send the app back to the desktop and pause reconnection, including across OBS restarts. Keep the matching rule. |
| Reconnect | Return to the same open window or find a unique saved match. Double-click the empty dock for the same action. If the match is missing or ambiguous, the window picker opens. |
| Pop out | Temporarily return the app to the desktop. Use **Dock again** to bring it back. Automatic matching resumes on the next OBS launch. |
| Rename | Change the label without detaching the window or changing the matching rule. |
| Edit | Choose a different window or matching rule. |
| Duplicate settings | Start a copy with a new name and the same matching and display options. Pick a different window and save. |
| Reset dock position | Bring a lost floating dock back to the right of OBS. |
| Check compatibility | Review connection errors, permission and scaling warnings or missing and ambiguous matches. |
| Remove dock | After confirmation, delete the saved entry and leave the application open. |

During a temporary stall, the dock defers resizing or disconnecting until the app responds. A failed manual reconnect keeps a paused dock paused. Use **Retry** once the app responds. Automatic matching retries available windows.

If an app closes unexpectedly, a visible dock with automatic matching waits for the app to reopen. It reconnects when one window matches. **Waiting**, **Multiple matches**, **Disconnected**, **Popped out** and **Failed** distinguish the reasons a dock is empty.

Closing the dock hides it with its contents. Use **Show** to reveal it again. OBS manages the main layout. The plugin also remembers the last dock area, dimensions and floating position as a fallback. Available space and display changes can affect placement. On normal exit the plugin restores the app's original frame, owner and position.

## Profiles

![Profiles](images/window-dock-profiles.png)

Arrange the docks, then choose **Profiles → Save as**. Use **Update** to replace a saved layout and **Apply** to switch. Each layout remembers the saved docks' order, visibility, positions, sizes, locks and margins. Applying it hides later additions and skips removed docks. It leaves OBS scenes and other plugins alone. OBS controls shared splitters and tab groups. Profiles are local to `profiles.json` and separate from dock exports.

## Settings

![Manager settings, shortcuts and version](images/window-dock-settings.png)

- **Resize margin** adjusts the draggable edge for all docks from 2 to 12 logical pixels. The default is 6. Changes take effect immediately.
- **Sort saved docks alphabetically** keeps the active selection as names change. Uncheck to return to the original order.
- **Notify me when an app disconnects unexpectedly** shows a brief on-screen message. Intentional disconnects and pop-outs are quiet. On-screen messages and window outlines may be visible in display captures.
- The manager remembers its last tab. These preferences are stored locally in `manager.json` beside `docks.json` and stay separate from exported docks.
- **About Window Dock Renewed** shows the version, license and GitHub links.

When a dock moves between monitors, the plugin measures the native window again after Windows and Qt update the scale. If the display or usable screen area has changed, the floating dock fallback uses the saved relative position and logical dimensions.

**Crash recovery** is best effort. The plugin marks windows it embeds with their original frame and bounds. At the next OBS startup, it checks marked desktop windows and attempts to restore survivors whose previous OBS process has exited. Normal automatic reconnect may then dock them again. Windows may destroy a child window when its host crashes. The plugin cannot restore a destroyed window or unsaved work.

Window Dock Renewed uses [Windows child windows](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setparent), following [OVERKLOC’s original approach](https://github.com/OVERKLOC/window-dock). The app may still draw its own title bar or enforce minimum sizes. Cross-process docking can affect DPI scaling or cause an incompatible app to hang or close. Save any work before docking and check compatibility before streaming. If Windows blocks the connection, check that both apps are running with the same permissions, then choose **Retry**. The dock adds no scene source.

The plugin stores dock names, layout, connection state and application paths locally in `plugin_config/window-dock-next/docks.json` under the OBS config folder. Exact and manual matching also store the window title. Check for private data before sharing settings or logs.
