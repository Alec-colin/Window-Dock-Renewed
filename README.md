# Window Dock Renewed

**1.0.0** · OBS Studio 32 and 33 · Windows x64 · [GPL-2.0-only](LICENSE)

Bring desktop windows into OBS as interactive docks. Keep Streamer.bot Chat and Event Feed next to your preview, resize them with the OBS layout, and type directly into the dock. The plugin adds no scene source.

> [!WARNING]
> This plugin was developed with the help of AI. Please review the [source code](src/) before installing it.

![Window Dock Renewed showing the window picker in OBS](docs/images/window-dock.png)

## Install

1. Open **Releases** on GitHub and download `window-dock-renewed-win64-1.0.0.zip`.
2. Exit OBS completely, including the tray icon. Extract the ZIP and run **install.cmd**.
3. Choose your OBS folder. Start OBS and open **Tools → Window Dock Renewed**.

For portable OBS, manual installation, upgrades and removal, see the [installation guide](installer/INSTALL.md).

The Windows build is unsigned. Save your work and test each app before going live. Some applications restrict embedding or resizing. A stalled app can delay OBS shutdown.

## Create a dock

Open the window in its own application. In **New dock**, select the window, choose a reconnect rule and click **Add dock**. Use **Match application and title** to distinguish Chat from Event Feed. For an app with one window and a changing title, try **Match application only**.

| To do this | Use |
| --- | --- |
| Resize the OBS dock | Drag the narrow margin around the app |
| Change a name or remove a dock | Select a saved dock and press **F2** or **Delete** |
| Temporarily return a window to the desktop | **Pop out**, then **Dock again** |
| Pause reconnection across OBS restarts | **Disconnect** |
| Switch between layouts | **Profiles → Save as** and **Apply** |

The [user guide](docs/guide.md) covers hotkeys, import and export, startup, matching rules and recovery.

## Build

Use Visual Studio 2022 Build Tools with the C++ workload and Windows SDK. In PowerShell, adjust the OBS path if needed.

```powershell
.\build.ps1 -ObsRoot "C:\Program Files\obs-studio" -Download
.\package.ps1
```

The build verifies the pinned OBS and Qt downloads and writes the DLL to `.build\release`. Packaging creates source and Windows ZIPs plus SHA-256 checksums in `dist`. See [testing](docs/testing.md) for isolated checks.

## Credits and license

Based on [OVERKLOC’s Window Dock](https://github.com/OVERKLOC/window-dock) and includes code from that project. Alec-colin and contributors modified the docking, reconnect, profile and installation code on December 29, 2026. This is an independent community plugin for OBS Studio.

Copyright 2026 Alec-colin and contributors for their changes. Distributed under the [GNU General Public License version 2](LICENSE).
