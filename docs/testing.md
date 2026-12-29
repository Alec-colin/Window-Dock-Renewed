# Testing Window Dock Renewed

Run these tests on Windows x64 in a disposable copy of OBS. The integration build creates temporary docks, writes sample data, takes example screenshots and closes its OBS process. Never put the test DLLs in your regular OBS installation.

## Installer

Run the release build first. The installer suite uses a temporary copy of `obs64.exe` and a private ProgramData folder. It checks standard and portable paths, migration, protection of unrelated files, backup restoration and rollback.

```powershell
$obs = 'C:\Program Files\obs-studio'
.\build.ps1 -ObsRoot $obs -Download
.\tests\test-setup.ps1 -ObsRoot $obs
```

For additional upgrade coverage, pass `-PreviousReleases` with a local directory of prior Windows release ZIPs. No prior releases are needed for the normal test run.

## Dock integration

Make a separate portable OBS installation. Copy `bin` and `data` together with `core` for OBS 33 or `obs-plugins` for OBS 32. Start it once with `--portable --multi`, complete or skip first-run setup, and exit. Use an empty scene, no existing saved docks and no confirmation prompt on exit.

Build the test plugin and fixture from the repository root. Use a fresh test directory and close any previous test fixture to ensure a single match.

```powershell
$portable = 'C:\Temp\OBS-test'
$bin = "$portable\bin\64bit"
.\build.ps1 -ObsRoot $portable -Download -TestBuild
$test = (Resolve-Path .build\test).Path
$major = (Get-Item "$bin\obs64.exe").VersionInfo.FileMajorPart
$dest = if ($major -eq 32) {"$portable\obs-plugins\64bit"} else {"$portable\plugins\window-dock-next"}
New-Item -ItemType Directory -Path $dest -Force | Out-Null
Copy-Item -LiteralPath "$test\window-dock-next.dll" -Destination $dest
$fixture = Start-Process "$test\dock-fixture.exe" -WorkingDirectory $test -PassThru -WindowStyle Hidden
try {
    $env:WDN_FIXTURE_PID = "$($fixture.Id)"
    Start-Process "$bin\obs64.exe" -WorkingDirectory $bin -ArgumentList '--portable','--multi','--disable-shutdown-check','--disable-updater' -WindowStyle Hidden -Wait
} finally {
    $env:WDN_FIXTURE_PID = $null
}
Get-ChildItem "$portable\config\obs-studio\logs" | Sort-Object LastWriteTime -Descending |
    Select-Object -First 1 | Select-String -SimpleMatch '[Plugin test]'
```

Expect 128 passes and no failures. The fixture checks text input, resizing, docking, profile changes, offline editing, matching, locking, hotkeys and import/export. It deliberately stalls for 1.4 seconds during resize, disconnect and reconnect. The fixture exits on its own after 55 seconds.

## Restart and recovery

For the following checks, replace the test plugin with the release DLL. Put `test-close.dll` in its own `plugins\test-close` folder for portable OBS 33 or in `obs-plugins\64bit` for portable OBS 32. Set `WDN_SMOKE_TEST=1` in the test process environment.

- **Restart** — Copy `dock-fixture.exe` next to `obs64.exe`. Create one saved dock in the disposable configuration with ID `wdn-recovery-test`, the fixture executable path, class `WDNIsolatedFixture` and `reconnect`, `flexible` and `locked` enabled. Leave the global OBS lock off. Run with `WDN_RESTART_TEST=first` and then `WDN_RESTART_TEST=second` on the same profile. Expect two passes on the first launch and three on the second. Verify floating geometry, lock state and automatic reattachment.
- **Launch** — In an empty profile, copy the fixture as `wdn-launch-fixture.exe` next to OBS. Create two docks with IDs `wdn-launch-first` and `wdn-launch-second`, that same path and class, `launch` and `reconnect` enabled, rule 4, delay 1 and title patterns `Track test*` and `Other app window*`. Clear `WDN_RESTART_TEST` and set `WDN_LAUNCH_TEST=1`. Expect two passes for launching one process and attaching the matching window.

Clear test variables after each scenario. Test on both OBS versions. Check the logs for load errors, failed assertions and the final OBS memory count. Compare unusual results against the same disposable profile with no plugin installed.

## Manual checks

Use a non-sensitive test app. Verify typing, scrolling, moving between monitors, hiding and showing a dock, changing profiles, and restoring the window on exit. Confirm that a hidden floating dock returns at its saved size. Check that the release ZIP contains only the production DLL, setup files, license and corresponding source.
