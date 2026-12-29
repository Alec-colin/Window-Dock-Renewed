# SPDX-License-Identifier: GPL-2.0-only
[CmdletBinding(SupportsShouldProcess)]
param([string]$ObsRoot, [switch]$Portable, [switch]$Uninstall, [switch]$ReplaceLegacy)
$ErrorActionPreference='Stop'
# The module ID also identifies the OBS settings directory and hotkey bindings.
$name='window-dock-next'
$displayName='Window Dock Renewed'
$src=Join-Path $PSScriptRoot "$name.dll"
if (!(Test-Path -LiteralPath $src -PathType Leaf)) {
    throw 'Extract the Windows release ZIP and run setup from the folder containing window-dock-next.dll.'
}
$hash=(Get-FileHash -LiteralPath $src).Hash
Write-Host "$displayName setup"
if (!$ObsRoot) {
    $key=Get-Item 'HKLM:\SOFTWARE\OBS Studio' -ErrorAction SilentlyContinue
    $default=if ($key) {$key.GetValue('')} else {"$env:ProgramFiles\obs-studio"}
    if ($default -and (Test-Path -LiteralPath "$default\bin\64bit\obs64.exe")) {
        $ObsRoot=Read-Host "OBS folder (press Enter for $default)"
        if (!$ObsRoot) {$ObsRoot=$default}
    } else {$ObsRoot=Read-Host 'Paste the OBS Studio folder or the full path to obs64.exe'}
}
if (!$ObsRoot) {throw 'No OBS folder selected.'}
$root=(Get-Item -LiteralPath $ObsRoot.Trim().Trim('"')).FullName.TrimEnd('\')
if ($root -like '*\bin\64bit\obs64.exe') {$root=Split-Path -Parent $root}
if ($root -like '*\bin\64bit') {$root=Split-Path -Parent (Split-Path -Parent $root)}
$exe=Get-Item -LiteralPath "$root\bin\64bit\obs64.exe"
$version=$exe.VersionInfo
$major=$version.FileMajorPart
if (!$Uninstall) {
    if ($major -notin 32,33) {throw "OBS $major detected. This build supports OBS Studio 32 and 33 for Windows x64. No files changed."}
    $reader=[IO.BinaryReader]::new([IO.File]::OpenRead($exe.FullName))
    try {
        $reader.BaseStream.Position=60
        $reader.BaseStream.Position=$reader.ReadInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {throw 'This build requires x64 OBS Studio.'}
    } finally {$reader.Dispose()}
}
foreach ($marker in 'portable_mode','portable_mode.txt','obs_portable_mode','obs_portable_mode.txt') {
    if (Test-Path -LiteralPath "$root\$marker" -PathType Leaf) {$Portable=$true}
}
if ($Portable) {
    $base="$root\plugins"
} else {
    if (!$env:ProgramData -or ![IO.Path]::IsPathRooted($env:ProgramData)) {throw 'Windows ProgramData is unavailable.'}
    $base="$env:ProgramData\obs-studio\plugins"
}
function Get-PluginPaths([string]$Id) {
    "$base\$Id\$Id.dll"
    "$base\$Id\bin\64bit\$Id.dll"
    "$root\obs-plugins\64bit\$Id.dll"
}
$paths=@(Get-PluginPaths $name)
$dest=if ($major -ge 33) {$paths[0]} elseif ($Portable) {$paths[2]} else {$paths[1]}
$dir=Split-Path -Parent $dest
$mode=if ($Portable) {'portable'} else {'shared ProgramData'}
Write-Host "OBS $($version.FileVersion) | $mode | $root"
if (!$Uninstall) {Write-Host "Destination: $dest"}
# Always check the selected installation. Other OBS copies can share ProgramData.
foreach ($process in Get-Process -Name obs64 -ErrorAction SilentlyContinue) {
    if (!$process.Path -or $process.Path -eq $exe.FullName -or
        (!$Portable -and @($process.Modules | Where-Object {$_.FileName -like "$base\*"}).Count)) {
        if ($process.HasExited) {continue}
        throw "Exit OBS (PID $($process.Id)) before changing this installation."
    }
}
function Assert-SafePath([string]$Path) {
    $item=$Path
    while ($item) {
        if (Test-Path -LiteralPath $item) {
            if ((Get-Item -LiteralPath $item -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "Refusing to modify a link at $item"
            }
        }
        $item=Split-Path -Parent $item
    }
}
# Only replace or remove the current file and known previous Window Dock builds.
$known=@(
    $hash
    # Published 1.0.0 window-dock-next.dll, independent of the ZIP metadata.
    'B51FC549376292DA600588476F7F6B582AAD33E39F735C538E2E0DFBB171073A'
    '6A8EAF4BF6AF541F29F5244DB594235287929B991942B0D2EDCF05797F4D841B'
    '6CF3054F2F23F6EFC62B5184597D4C19AFD68A5F8652A3A20D234E7F445A2ECE'
    '7D86187985D5F509474C470D0D0ACD8009E3CE05D3616AED3C64470C3FF7F588'
    'A0A8C42F32283C0E5582D2E154EA0DFADC0D21E8972EAE5F26E090417BEA39C1'
    '1D6DA0822158FD5044973434E128B50156B16FB0F4045D8BC9A784CC0013F1A7'
    '5CBCDC62E14B8BBC371DD3A530A5F6D8A0D4B66A19E44077108015BF7E85F6E5'
    'B6721D8C4D440AA0835834F94BD85E09383AC21C4EA71D8B2D836D0E2F0D600E'
    'CB88FC0610567B63054D796107DD351BACB3645C411C5722F3DFC79982A304DA'
    '8C739B21CB1CD9EAE5229115EFA644FAB06147BBB58EC9E896EC8356AADE6A75'
    '8D3726B0BCFDED1C8E904711DA5222EF9093331CBFC561EF3C2F28148901B82C'
    'EC8DFEEE433813C06A3A254ACC08F2C61CD927CFA60021BCB4D753D759056C32'
)
$found=@{}
foreach ($path in $paths) {
    Assert-SafePath $path
    if (!(Test-Path -LiteralPath $path)) {continue}
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) {throw "Expected a file at $path"}
    if ($path -eq $src) {throw 'Run setup from the extracted ZIP outside the plugin directory.'}
    $digest=(Get-FileHash -LiteralPath $path).Hash
    if ($digest -notin $known) {throw "Different build found at $path. Back it up or use its matching uninstaller. No files changed."}
    $found[$path]=$digest
}
$originals=@{}
foreach ($legacy in Get-PluginPaths 'window-dock') {
    $backup="$legacy.disabled-by-next"
    Assert-SafePath $legacy
    Assert-SafePath $backup
    $active=Test-Path -LiteralPath $legacy -PathType Leaf
    $saved=Test-Path -LiteralPath $backup -PathType Leaf
    if ($Uninstall) {
        if ($saved -and !$active) {$originals[$backup]=$legacy}
        elseif ($saved) {Write-Warning "Original exists. Kept backup at $backup"}
    } elseif ($active) {
        if (Test-Path -LiteralPath $backup) {throw "Both the original and a backup exist at $legacy. No files changed."}
        $originals[$legacy]=$backup
    }
}
if ($Uninstall -and !$found.Count -and !$originals.Count) {
    Write-Host "No matching $displayName installation found in this mode. Settings retained."
    return
}
foreach ($path in $found.Keys) {Write-Host "Detected: $path"}
foreach ($path in $originals.Keys) {Write-Host "Rename: $path -> $($originals[$path])"}
$operation=if ($Uninstall) {'Remove known copies and restore original backups'} else {'Install and migrate known copies'}
if (!$PSCmdlet.ShouldProcess($dest,$operation)) {return}
if (!$Uninstall -and $originals.Count -and !$ReplaceLegacy) {
    if ((Read-Host 'Disable the original Window Dock copies shown above until uninstall? Type YES to continue') -ne 'YES') {
        throw 'Cancelled. No changes made.'
    }
}
# Stage on the destination volume. Store every change in reverse order until
# installation, migration and backup restoration have all succeeded.
$undo=[Collections.Generic.Stack[object]]::new()
$trash=@()
$temp="$dest.$([guid]::NewGuid().ToString('N')).tmp"
$write=!$Uninstall -and $found[$dest] -ne $hash
try {
    if ($write) {
        [IO.Directory]::CreateDirectory($dir) | Out-Null
        [IO.File]::Copy($src,$temp,$false)
        if ((Get-FileHash -LiteralPath $temp).Hash -ne $hash) {throw 'Staged DLL failed verification.'}
    }
    foreach ($path in $found.Keys) {
        if (!$Uninstall -and $path -eq $dest -and !$write) {continue}
        if ((Get-FileHash -LiteralPath $path).Hash -ne $found[$path]) {throw "File changed during setup at $path"}
        $stash="$path.$([guid]::NewGuid().ToString('N')).old"
        [IO.File]::Move($path,$stash)
        $undo.Push(@($stash,$path))
        $trash+=$stash
    }
    foreach ($path in $originals.Keys) {
        [IO.File]::Move($path,$originals[$path])
        $undo.Push(@($originals[$path],$path))
    }
    if ($write) {
        [IO.File]::Move($temp,$dest)
        $undo.Push(@($dest,$temp))
        if ((Get-FileHash -LiteralPath $dest).Hash -ne $hash) {throw 'Installed DLL failed verification.'}
    }
} catch {
    $failure=$_
    while ($undo.Count) {
        $move=$undo.Pop()
        try {[IO.File]::Move($move[0],$move[1])}
        catch {Write-Warning "Manual recovery needed: $($move[0]) -> $($move[1])"}
    }
    throw $failure
} finally {
    if (Test-Path -LiteralPath $temp -PathType Leaf) {Remove-Item -LiteralPath $temp -ErrorAction Continue}
}
foreach ($path in $trash) {Remove-Item -LiteralPath $path -ErrorAction Continue}
if ($Uninstall) {Write-Host 'Uninstall complete. Settings retained.'}
else {Write-Host "Installed $displayName. Start OBS and open Tools > $displayName."}
