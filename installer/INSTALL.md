# Installing Window Dock Renewed

Use the Windows x64 release ZIP with OBS Studio 32 or 33. Tested on 32.0.4 and 33.0.3.

1. Exit OBS, including the system tray. Extract the entire Windows ZIP outside the OBS installation.
2. Run **install.cmd**. Enter the OBS folder or the full path to `obs64.exe`. Check the detected version and mode. Use administrator privileges only if the destination requires them.
3. Start OBS. Choose **Tools → Window Dock Renewed**.

Keep the extracted folder. Run **uninstall.cmd** with OBS closed to remove the plugin. It preserves your saved settings.

## Upgrades

Run the same installer when changing OBS versions. It moves recognized plugin files to the appropriate folder and stops if it encounters an unknown build. The internal name `window-dock-next` preserves existing OBS hotkeys and configuration. Confirm the backup prompt to disable the original Window Dock. Uninstall restores the backup when the original filename is available.

## Portable OBS

Setup recognizes portable marker files. If you start OBS with only the `--portable` switch, use these commands from the extracted directory with your OBS folder. Run just the command you need.

```powershell
.\install.cmd -Portable -ObsRoot "D:\PortableOBS"
.\uninstall.cmd -Portable -ObsRoot "D:\PortableOBS"
```

Add `-WhatIf` to preview the changes. Standard installations share ProgramData. Portable installations keep the DLL under the selected OBS folder.

## Manual installation

With OBS closed, copy `window-dock-next.dll` to the appropriate folder below. Create the folder if necessary. Remove duplicate installations before restarting OBS.

| OBS | Standard | Portable, relative to the OBS folder |
| --- | --- | --- |
| 32 | `%ProgramData%\obs-studio\plugins\window-dock-next\bin\64bit` | `obs-plugins\64bit` |
| 33 | `%ProgramData%\obs-studio\plugins\window-dock-next` | `plugins\window-dock-next` |

Check that the plugin is enabled in OBS if the Tools menu entry is missing. For OBS 33, see the [OBS plugin folder guide](https://obsproject.com/kb/legacy-plugin-developer-info).
