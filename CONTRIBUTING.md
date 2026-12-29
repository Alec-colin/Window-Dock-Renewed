# Contributing to Window Dock Renewed

Search [existing issues](https://github.com/Alec-colin/Window-Dock-Renewed/issues) first. Use a [bug report or feature request](https://github.com/Alec-colin/Window-Dock-Renewed/issues/new/choose) for new questions about behavior. For sensitive reports, see [SECURITY.md](SECURITY.md).

## Test a change

1. Follow the [build instructions](README.md) on Windows x64. The commands are under **Build and test** in the README.
2. Use a disposable OBS setup and sample windows. Run the relevant [tests](docs/testing.md). Keep test DLLs out of your normal OBS installation.
3. For dock changes, try typing, scrolling, resizing, disconnecting and reconnecting. Close OBS and confirm the application returns to the desktop.
4. For installer changes, check standard and portable installations, upgrades from the previous release, rollback and uninstall. Confirm that unknown DLLs remain untouched.

## Open a pull request

Describe the problem, what changed, what you tested and which versions you used. Keep changes focused and follow the existing C++ formatting. Use sample data in screenshots. Leave build output, logs and personal configuration files out of commits.

The plugin uses the internal ID `window-dock-next` to preserve saved settings and hotkeys. Keep this ID stable during updates.
