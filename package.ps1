# SPDX-License-Identifier: GPL-2.0-only
param(
    [string]$Work,
    [string]$Destination
)
$ErrorActionPreference = 'Stop'
if (!$Work) {$Work = Join-Path $PSScriptRoot '.build'}
if (!$Destination) {$Destination = Join-Path $PSScriptRoot 'dist'}
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem

$version = (Get-Content -LiteralPath "$PSScriptRoot\VERSION" -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Invalid VERSION file.'}
$release = (Resolve-Path -LiteralPath "$Work\release").Path
if ((Get-Content -LiteralPath "$release\VERSION" -Raw).Trim() -ne $version) {
    throw 'Version mismatch. Run build.ps1 before packaging.'
}
$dll = 'window-dock-next.dll'
if (!(Test-Path -LiteralPath "$release\$dll" -PathType Leaf)) {throw "Missing $dll. Run build.ps1 first."}

# Only publish the files needed to build, test, document or install Window Dock Renewed.
$source = @(
    '.clang-format', '.gitattributes', '.gitignore', 'LICENSE', 'README.md', 'VERSION',
    'build.ps1', 'package.ps1', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md',
    'src/common.hpp', 'src/dock-actions.hpp', 'src/dock-tools.hpp', 'src/windows.hpp',
    'src/window-dock-renewed.cpp',
    'installer/install.cmd', 'installer/uninstall.cmd', 'installer/setup.ps1', 'installer/INSTALL.md',
    'tests/test-setup.ps1', 'tests/dock-fixture.cpp', 'tests/dock-test.hpp', 'tests/test-close.cpp',
    'docs/guide.md', 'docs/testing.md', 'docs/images/window-dock.png',
    'docs/images/window-dock-options.png', 'docs/images/window-dock-saved.png',
    'docs/images/window-dock-profiles.png', 'docs/images/window-dock-settings.png'
)
foreach ($file in $source) {
    if (!(Test-Path -LiteralPath "$PSScriptRoot\$file" -PathType Leaf)) {throw "Missing project file $file"}
}
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$Destination = (Resolve-Path -LiteralPath $Destination).Path
$srcZip = "window-dock-renewed-source-$version.zip"
$winZip = "window-dock-renewed-win64-$version.zip"
foreach ($file in $srcZip, $winZip, 'SHA256SUMS.txt') {
    if (Test-Path -LiteralPath "$Destination\$file") {throw "File exists: $file. Choose an empty destination."}
}

function Add-ZipFile($Archive, $Path, $Entry) {
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, $Path, $Entry)
}

# Use forward slashes for archives that can also be opened on non-Windows hosts.
foreach ($file in $srcZip, $winZip) {
    $zip = [IO.Compression.ZipFile]::Open("$Destination\$file", [IO.Compression.ZipArchiveMode]::Create)
    try {
        $prefix = ''
        if ($file -eq $winZip) {
            Add-ZipFile $zip "$release\$dll" $dll
            Add-ZipFile $zip "$PSScriptRoot\LICENSE" 'LICENSE'
            foreach ($item in 'install.cmd', 'uninstall.cmd', 'setup.ps1', 'INSTALL.md') {
                Add-ZipFile $zip "$PSScriptRoot\installer\$item" $item
            }
            $prefix = 'source/'
        }
        foreach ($item in $source) {Add-ZipFile $zip "$PSScriptRoot\$item" "$prefix$item"}
    } finally {$zip.Dispose()}
}

$checksums = foreach ($file in $srcZip, $winZip) {
    $digest = (Get-FileHash -LiteralPath "$Destination\$file" -Algorithm SHA256).Hash
    "$digest  $file"
}
$checksums | Set-Content -LiteralPath "$Destination\SHA256SUMS.txt" -Encoding Ascii
$checksums
