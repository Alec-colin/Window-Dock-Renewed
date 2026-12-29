# SPDX-License-Identifier: GPL-2.0-only
param([Parameter(Mandatory)][string]$ObsRoot,[string]$Work,[string]$PreviousReleases)
$ErrorActionPreference='Stop'
$project=Split-Path -Parent $PSScriptRoot
if (!$Work) {$Work=Join-Path $project '.build'}
$Work=(Resolve-Path -LiteralPath $Work).Path
$sandbox=Join-Path $Work ('setup-test-'+[guid]::NewGuid().ToString('N'))
$oldProgramData=$env:ProgramData
$major=(Get-Item -LiteralPath "$ObsRoot\bin\64bit\obs64.exe").VersionInfo.FileMajorPart
if ($PreviousReleases) {Add-Type -AssemblyName System.IO.Compression.FileSystem}
function Assert-Result($Passed,$Label) {
    if (!$Passed) {throw "Failed $Label"}
    Write-Output "PASS $Label"
}
try {
    $env:ProgramData="$sandbox\ProgramData"
    $plugin='window-dock-next'
    $folder="$sandbox\$plugin"
    $app="$folder\OBS Studio"
    $old="$app\obs-plugins\64bit"
    $modern="$env:ProgramData\obs-studio\plugins\$plugin"
    $dll="$plugin.dll"
    $target=if ($major -eq 32) {"$modern\bin\64bit\$dll"} else {"$modern\$dll"}
    $other=if ($major -eq 32) {"$modern\$dll"} else {"$modern\bin\64bit\$dll"}
    $entry="$folder\setup.ps1"
    $original="$old\window-dock.dll"
    New-Item -ItemType Directory -Path "$app\bin\64bit",$old,"$modern\bin\64bit" | Out-Null
    Copy-Item -LiteralPath "$ObsRoot\bin\64bit\obs64.exe" -Destination "$app\bin\64bit"
    Copy-Item -LiteralPath "$project\installer\setup.ps1","$Work\release\$dll" -Destination $folder
    Copy-Item -LiteralPath "$folder\$dll" -Destination $old
    Copy-Item -LiteralPath "$folder\$dll" -Destination $other
    Set-Content -LiteralPath $original -Value 'fixture'
    $hash=(Get-FileHash -LiteralPath "$folder\$dll").Hash
    & $entry -ObsRoot $app -ReplaceLegacy -WhatIf
    Assert-Result (!(Test-Path $target) -and (Test-Path "$old\$dll")) "$plugin dry run"
    & $entry -ObsRoot $app -ReplaceLegacy
    Assert-Result (((Get-FileHash -LiteralPath $target).Hash -eq $hash) -and !(Test-Path "$old\$dll") -and !(Test-Path $other)) "$plugin migrates both alternate locations"
    Assert-Result (!(Test-Path $original) -and (Test-Path "$original.disabled-by-next")) "$plugin handles original correctly"
    & $entry -ObsRoot $app -ReplaceLegacy
    & $entry -ObsRoot $app -Uninstall
    Assert-Result (!(Test-Path $target) -and (Get-Content -LiteralPath $original) -eq 'fixture') "$plugin repeat install and rollback"
    Set-Content -LiteralPath "$old\$dll" -Value 'different'
    $refused=$false
    try {& $entry -ObsRoot $app -ReplaceLegacy} catch {if ($_.Exception.Message -notlike 'Different build*') {throw};$refused=$true}
    Assert-Result ($refused -and (Get-Content "$old\$dll") -eq 'different' -and !(Test-Path $target)) "$plugin preserves other builds"
    $refused=$false
    try {& $entry -ObsRoot $app -Uninstall} catch {if ($_.Exception.Message -notlike 'Different build*') {throw};$refused=$true}
    Assert-Result ($refused -and (Get-Content "$old\$dll") -eq 'different') "$plugin uninstall preserves other builds"
    Copy-Item -LiteralPath "$folder\$dll" -Destination "$old\$dll" -Force
    & $entry -ObsRoot $app -Portable -ReplaceLegacy
    $portable=if ($major -eq 32) {"$old\$dll"} else {"$app\plugins\$plugin\$dll"}
    Assert-Result (((Get-FileHash -LiteralPath $portable).Hash -eq $hash) -and !(Test-Path $target)) "$plugin portable"
    New-Item -ItemType File -Path "$app\portable_mode.txt" | Out-Null
    & $entry -ObsRoot $app -Uninstall
    Assert-Result (!(Test-Path $portable) -and (Test-Path $original)) "$plugin portable marker"
    & $entry -ObsRoot "$app\bin\64bit\obs64.exe" -Uninstall
    Assert-Result ((Get-Content $original) -eq 'fixture') "$plugin idempotent uninstall and executable path"
    Remove-Item -LiteralPath "$app\portable_mode.txt"
    $original2="$env:ProgramData\obs-studio\plugins\window-dock\window-dock.dll"
    New-Item -ItemType Directory -Path (Split-Path -Parent $original2) | Out-Null
    Set-Content -LiteralPath $original2 -Value 'fixture2'
    & $entry -ObsRoot $app -ReplaceLegacy
    Assert-Result (!(Test-Path $original2) -and !(Test-Path $original)) 'Back up both original locations'
    $locked=[IO.File]::Open("$original2.disabled-by-next",'Open','Read','None')
    $refused=$false
    try {& $entry -ObsRoot $app -Uninstall} catch {$refused=$true} finally {$locked.Dispose()}
    Assert-Result ($refused -and (Test-Path $target) -and !(Test-Path $original)) 'Roll back failed uninstall'
    & $entry -ObsRoot $app -Uninstall
    Assert-Result ((Get-Content $original2) -eq 'fixture2' -and (Get-Content $original) -eq 'fixture') 'Restore both original locations'

    # Optional upgrade tests read prior release archives without executing any of their code.
    if ($PreviousReleases) {
        $packages=@(Get-ChildItem -LiteralPath $PreviousReleases -File -Recurse -Filter 'window-dock-*-win64-*.zip')
        if (!$packages.Count) {throw 'No prior release archives found.'}
        foreach ($package in $packages) {
            $archive=[IO.Compression.ZipFile]::OpenRead($package.FullName)
            try {
                $item=$archive.GetEntry($dll)
                if (!$item) {throw "Missing $dll in $($package.Name)"}
                [IO.Compression.ZipFileExtensions]::ExtractToFile($item,$target)
                & $entry -ObsRoot $app -ReplaceLegacy
                Assert-Result ((Get-FileHash -LiteralPath $target).Hash -eq $hash) "Upgrade from $($package.Name)"
                [IO.Compression.ZipFileExtensions]::ExtractToFile($item,$other)
                & $entry -ObsRoot $app -Uninstall
                Assert-Result (!(Test-Path $other) -and !(Test-Path $target)) "Mixed uninstall with $($package.Name)"
            } finally {$archive.Dispose()}
        }
    }
} finally {
    $env:ProgramData=$oldProgramData
    if ((Split-Path $sandbox -Parent) -eq $Work -and (Split-Path $sandbox -Leaf) -match '^setup-test-[0-9a-f]{32}$' -and (Test-Path -LiteralPath $sandbox)) {
        Remove-Item -LiteralPath $sandbox -Recurse -Force
    }
}
