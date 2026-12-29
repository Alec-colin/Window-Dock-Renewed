<h1 align="center">Window Dock Renewed</h1>

<p align="center">
  Use Streamer.bot Chat, Event Feed and other desktop windows as interactive docks in OBS Studio.
</p>

<p align="center">
  <strong><a href="https://github.com/Alec-colin/Window-Dock-Renewed/releases/download/Release/window-dock-renewed-win64-1.0.0.zip">↓ Download for Windows</a></strong>
  &nbsp; · &nbsp; <a href="https://github.com/Alec-colin/Window-Dock-Renewed/releases/tag/Release">Release notes</a>
  &nbsp; · &nbsp; <a href="docs/guide.md">User guide</a>
</p>

> [!WARNING]
> This plugin was developed with the help of AI. Please review the [source code](src/) before installing it.
<details>
<summary><strong>⚠️ How AI was used</strong></summary>

- **Original project** — This plugin builds on [OVERKLOC’s Window Dock](https://github.com/OVERKLOC/window-dock).
- **Plugin code** — OpenAI Codex wrote and revised parts of the new C++ code for docking, window matching and reconnection.
- **Other AI contributions** — Codex helped with automated tests.

Automated tests used sample windows and temporary OBS profiles. [Review the source](src/) and test your apps before going live.

</details>

## Install

1. Close OBS completely, including the tray icon, and extract the [Windows ZIP](https://github.com/Alec-colin/Window-Dock-Renewed/releases/download/Release/window-dock-renewed-win64-1.0.0.zip).
2. Run **install.cmd** and select your OBS folder.
3. Start OBS and open **Tools → Window Dock Renewed**.

For portable OBS, manual installation, upgrades and removal, see the [installation guide](installer/INSTALL.md).

## Create a dock

Open the app window you want to dock. Select it in **New dock**, choose a reconnect rule and click **Add dock**. You can click, scroll and type inside the dock. The plugin adds no scene source.

> [!TIP]
> Choose **Match application and title** to keep Chat and Event Feed in separate docks. If an app has one window and its title changes, try **Match application only**.

<p align="center">
  <img src="docs/images/window-dock.png" alt="Window Dock Renewed showing the window picker in OBS">
</p>

<details>
<summary><strong>Dock controls and troubleshooting</strong></summary>

| To do this | Use |
| --- | --- |
| Resize the OBS dock | Drag the narrow margin around the app |
| Change a name or remove a dock | Select a saved dock and press **F2** or **Delete** |
| Temporarily return a window to the desktop | **Pop out**, then **Dock again** |
| Pause reconnection across OBS restarts | **Disconnect** |
| Switch between layouts | **Profiles → Save as** and **Apply** |

The [user guide](docs/guide.md) covers hotkeys, import and export, startup, matching rules and recovery.

The Windows build is unsigned. Save your work and test each app before going live. Some applications restrict embedding or resizing. A stalled app can delay OBS shutdown.

</details>

<details>
<summary><strong>Build and test</strong></summary>

Use Visual Studio 2022 Build Tools with the C++ workload and Windows SDK. In PowerShell, adjust the OBS path if needed.

```powershell
.\build.ps1 -ObsRoot "C:\Program Files\obs-studio" -Download
.\package.ps1
```

The build verifies the pinned OBS and Qt downloads and writes the DLL to `.build\release`. Packaging creates source and Windows ZIPs plus SHA-256 checksums in `dist`. See [testing](docs/testing.md) for isolated checks.

</details>

## Feedback

[Report a bug or request a feature](https://github.com/Alec-colin/Window-Dock-Renewed/issues/new/choose) · [Changelog](CHANGELOG.md) · [Contribute](CONTRIBUTING.md) · [Security](SECURITY.md)

## Credits

Window Dock Renewed includes code from [Window Dock](https://github.com/OVERKLOC/window-dock) by **OVERKLOC**. Alec-colin and contributors modified the docking, reconnect, profile and installation code on December 29, 2026. This is an independent community plugin for OBS Studio.

Copyright 2026 Alec-colin and contributors for their changes.

---

**v1.0.0** · Tested with **OBS Studio 32.0.4 and 33.0.3 on Windows x64** · [GPL-2.0-only](LICENSE)
