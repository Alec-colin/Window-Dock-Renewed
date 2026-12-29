# SPDX-License-Identifier: GPL-2.0-only
param(
    [Parameter(Mandatory)][string]$ObsRoot,
    [string]$Work,
    [switch]$Download,
    [switch]$TestBuild
)
$ErrorActionPreference = 'Stop'
if (!$Work) {$Work = Join-Path $PSScriptRoot '.build'}
$version = (Get-Content -LiteralPath "$PSScriptRoot\VERSION" -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Invalid VERSION file.'}
$bin = (Resolve-Path -LiteralPath "$ObsRoot\bin\64bit").Path
New-Item -ItemType Directory -Path $Work -Force | Out-Null
Push-Location -LiteralPath $Work
try {
    function Get-Dependency($Name, $Url, $Hash, $Destination) {
        if (Test-Path "$Name.ready") {
            if ((Get-Content "$Name.ready" -Raw).Trim() -ne $Hash) {throw "Different SDK in $Work. Use a clean -Work directory."}
            return
        }
        if (!(Test-Path "$Name.zip")) {
            if (!$Download) {throw "Missing $Name.zip. Pass -Download to fetch the OBS SDK files."}
            curl.exe -fsSL --retry 2 -o "$Name.zip" $Url
            if ($LASTEXITCODE) {throw "Could not fetch $Name"}
        }
        if ((Get-FileHash "$Name.zip").Hash -ne $Hash) {throw "Unexpected $Name hash"}
        if (!(Test-Path $Destination)) {New-Item -ItemType Directory -Path $Destination | Out-Null}
        tar.exe -xf "$Name.zip" -C $Destination
        if ($LASTEXITCODE) {throw "Extraction failed"}
        Set-Content "$Name.ready" $Hash
    }
    $release = 'https://github.com/obsproject/obs-deps/releases/download/2025-08-23'
    Get-Dependency obs-src 'https://codeload.github.com/obsproject/obs-studio/zip/refs/tags/32.0.4' '5E17F2E99213AF77EE15C047755EE3E3E88B78E5EEE17351C113D79671FFB98B' .
    Get-Dependency qt6 "$release/windows-deps-qt6-2025-08-23-x64.zip" 'C62E82483BC7C0BF199E8AC3220C66A85A6E8A0CD69A05B6D44F873B830E415F' qt6
    Get-Dependency prebuilt "$release/windows-deps-2025-08-23-x64.zip" '8DE229CFF6F1981508C0EB646B35E644633A5855787B9F5D3B90AE2AEB87FFC1' prebuilt
    if (!$env:VCToolsInstallDir) {
        $finder = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
        $vs = & $finder -latest -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (!$vs) {throw 'VS 2022 C++ build tools required'}
        cmd.exe /d /c "call ""$vs\VC\Auxiliary\Build\vcvars64.bat"" >nul && set" | ForEach-Object {
            if ($_ -match '^([^=]+)=(.*)$') {[Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')}
        }
    }
    foreach ($module in 'obs','obs-frontend-api') {
        $exports = dumpbin.exe /nologo /exports "$bin\$module.dll" | ForEach-Object {
            if ($_ -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\w+)') {$Matches[1]}
        }
        if (!$exports) {throw "Could not read exports from $module.dll"}
        @("LIBRARY $module.dll",'EXPORTS') + $exports | Set-Content "$module.def" -Encoding Ascii
        lib.exe /nologo "/def:$module.def" /machine:x64 "/out:$module.lib"
        if ($LASTEXITCODE) {throw 'Import library failed'}
    }
    @('#pragma once','#define OBS_RELEASE_CANDIDATE 0','#define OBS_BETA 0') | Set-Content obsconfig.h -Encoding Ascii
    $src = 'obs-studio-32.0.4'
    $flags = @(
        '/nologo','/utf-8','/EHsc','/std:c++20','/permissive-','/Zc:__cplusplus','/MD','/O2',
        '/DNOMINMAX','/DUNICODE','/D_UNICODE','/DWIN32_LEAN_AND_MEAN','/DQT_NO_KEYWORDS','/DQT_NO_DEBUG',
        '/Iqt6\include','/Iqt6\include\QtCore','/Iqt6\include\QtGui','/Iqt6\include\QtWidgets',
        "/I$src\libobs","/I$src\frontend\api","/I$src\deps\w32-pthreads",'/Iprebuilt\include','/I.'
    )
    ('constexpr auto version = "' + $version + '";') | Set-Content release-version.hpp -Encoding Ascii
    # Keep the module ID stable so OBS reuses the existing docks and hotkeys.
    $targets = [ordered]@{'window-dock-next' = 'src\window-dock-renewed.cpp'}
    $flags += "/I$PSScriptRoot\src"
    if ($TestBuild) {
        $flags += '/DPLUGIN_TEST',"/I$PSScriptRoot\tests"
        $targets['dock-fixture'] = 'tests\dock-fixture.cpp'
        $targets['test-close'] = 'tests\test-close.cpp'
    }
    $out = if ($TestBuild) {'test'} else {'release'}
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    foreach ($name in $targets.Keys) {
        $kind = if ($name -eq 'dock-fixture') {'/DTEST_EXE'} else {'/LD'}
        $source = Join-Path $PSScriptRoot $targets[$name]
        cl.exe @flags $kind $source "/Fe:$out\$name" /link /Brepro /LIBPATH:qt6\lib Qt6Core.lib Qt6Widgets.lib Qt6Gui.lib obs.lib obs-frontend-api.lib user32.lib dwmapi.lib
        if ($LASTEXITCODE) {throw "$name build failed"}
    }
    Set-Content -LiteralPath "$out\VERSION" -Value $version -Encoding Ascii
} finally {Pop-Location}
