#Requires -Version 5.1
<#
.SYNOPSIS
    Builds an all-in-one RoNTrackIR release that includes UE4SS 3.0.1.

.DESCRIPTION
    The UE4SS payload is the unmodified official UE4SS_v3.0.1.zip. Its
    SHA-256 is pinned below and verified before packaging. The archive also
    includes the UE4SS MIT license and a provenance file.

.PARAMETER Version
    Release version. Defaults to the version in CMakeLists.txt.

.PARAMETER UE4SSZip
    Path to the official UE4SS_v3.0.1.zip. If omitted, the script looks in
    build\_deps, then downloads the pinned release asset.

.PARAMETER SkipBuild
    Package the existing Release build without rebuilding.

.OUTPUTS
    out\RoNTrackIR-<version>-UE4SS-3.0.1.zip
#>
param(
    [string]$Version,
    [string]$UE4SSZip,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$cmakeLists = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if (-not $Version) {
    $match = [regex]::Match($cmakeLists, 'project\s*\([^)]*VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)', 'IgnoreCase')
    if (-not $match.Success) {
        throw 'Could not read the project version from CMakeLists.txt.'
    }
    $Version = $match.Groups[1].Value
}

$ue4ssVersion = '3.0.1'
$ue4ssUrl = 'https://github.com/UE4SS-RE/RE-UE4SS/releases/download/v3.0.1/UE4SS_v3.0.1.zip'
$ue4ssSha256 = '4B47D4BCEDDD2F561A4E395BFA00924CCFC945AF576A2D0C613E6537846C57EC'

$buildDir = Join-Path $root 'build'
$dll = Join-Path $buildDir 'src\RoNAdapter\Release\main.dll'
$config = Join-Path $root 'config\RONTrackIR.ini'
$install = Join-Path $root 'INSTALL-ALL-IN-ONE.txt'
$license = Join-Path $root 'LICENSE'
$notices = Join-Path $root 'THIRD_PARTY_NOTICES.md'
$ue4ssLicense = Join-Path $root 'licenses\UE4SS-LICENSE.txt'

if (-not $SkipBuild) {
    $cachePath = Join-Path $buildDir 'CMakeCache.txt'
    $cmake = $null
    if (Test-Path $cachePath) {
        $cacheLine = Get-Content $cachePath |
            Where-Object { $_ -match '^CMAKE_COMMAND:INTERNAL=(.+)$' } |
            Select-Object -First 1
        if ($cacheLine -match '^CMAKE_COMMAND:INTERNAL=(.+)$') {
            $cmake = $matches[1]
        }
    }
    if (-not $cmake) {
        $cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
    }
    if (-not $cmake) {
        throw 'cmake was not found. Run from a Developer PowerShell or add CMake to PATH.'
    }

    if (-not (Test-Path $cachePath)) {
        & $cmake -S $root -B $buildDir -A x64 -DRON_BUILD_ADAPTER=ON
        if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
    }

    & $cmake --build $buildDir --config Release --target RoNTrackIR
    if ($LASTEXITCODE -ne 0) { throw 'Adapter build failed.' }
}

foreach ($required in @($dll, $config, $install, $license, $notices, $ue4ssLicense)) {
    if (-not (Test-Path $required)) {
        throw "Missing release file: $required"
    }
}

if (-not $UE4SSZip) {
    $depsDir = Join-Path $buildDir '_deps'
    $UE4SSZip = Join-Path $depsDir "UE4SS_v$ue4ssVersion.zip"
    if (-not (Test-Path $UE4SSZip)) {
        New-Item -ItemType Directory -Path $depsDir -Force | Out-Null
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Write-Host "Downloading UE4SS $ue4ssVersion..."
        Invoke-WebRequest -UseBasicParsing -Uri $ue4ssUrl -OutFile $UE4SSZip
    }
}

$UE4SSZip = (Resolve-Path $UE4SSZip).Path
$actualHash = (Get-FileHash $UE4SSZip -Algorithm SHA256).Hash
if ($actualHash -ne $ue4ssSha256) {
    throw "UE4SS zip hash mismatch.`nExpected: $ue4ssSha256`nActual:   $actualHash`nFile:     $UE4SSZip"
}

$outRoot = Join-Path $root 'out'
$stage = Join-Path $outRoot "RoNTrackIR-$Version-UE4SS-$ue4ssVersion"
$zip = Join-Path $outRoot "RoNTrackIR-$Version-UE4SS-$ue4ssVersion.zip"

if (Test-Path $stage) {
    Remove-Item $stage -Recurse -Force
}
if (Test-Path $zip) {
    Remove-Item $zip -Force
}

Expand-Archive -Path $UE4SSZip -DestinationPath $stage -Force

# Keep the UE4SS core files only. The official archive's example mods, shared
# Lua helpers, mods.txt, README, and Changelog are not needed by RoNTrackIR.
$stockMods = Join-Path $stage 'Mods'
if (Test-Path $stockMods) {
    Remove-Item $stockMods -Recurse -Force
}
foreach ($extra in @('README.md', 'Changelog.md')) {
    $extraPath = Join-Path $stage $extra
    if (Test-Path $extraPath) {
        Remove-Item $extraPath -Force
    }
}

$modsDir = Join-Path $stage 'Mods'
$modDir = Join-Path $modsDir 'RoNTrackIR'
$dllDir = Join-Path $modDir 'dlls'
New-Item -ItemType Directory -Path $dllDir -Force | Out-Null

Copy-Item $dll (Join-Path $dllDir 'main.dll') -Force
Copy-Item $config (Join-Path $modDir 'RONTrackIR.ini') -Force
New-Item -ItemType File -Path (Join-Path $modDir 'enabled.txt') -Force | Out-Null

@"
; RoNTrackIR is a C++ mod and loads through Mods\RoNTrackIR\enabled.txt.
; No Lua or example mods are included.
"@ | Set-Content (Join-Path $modsDir 'mods.txt') -Encoding ASCII

Copy-Item $install (Join-Path $stage 'INSTALL.txt') -Force
Copy-Item $license (Join-Path $stage 'LICENSE') -Force
Copy-Item $notices (Join-Path $stage 'THIRD_PARTY_NOTICES.md') -Force
New-Item -ItemType Directory -Path (Join-Path $stage 'licenses') -Force | Out-Null
Copy-Item $ue4ssLicense (Join-Path $stage 'licenses\UE4SS-LICENSE.txt') -Force

@"
RoNTrackIR $Version all-in-one release

UE4SS version: $ue4ssVersion
UE4SS source:  $ue4ssUrl
UE4SS SHA-256: $ue4ssSha256

The UE4SS core files (dwmapi.dll, UE4SS.dll, UE4SS-settings.ini) are the
unmodified official 3.0.1 release. The official example Mods, shared Lua
helpers, README.md, and Changelog.md have been removed. Additions are
Mods\RoNTrackIR, INSTALL.txt, LICENSE, THIRD_PARTY_NOTICES.md,
licenses\UE4SS-LICENSE.txt, and this file.
"@ | Set-Content (Join-Path $stage 'UE4SS-SOURCE.txt') -Encoding ASCII

Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -Force

Remove-Item $stage -Recurse -Force
Write-Host "Archive: $zip"
Write-Host "UE4SS:   $ue4ssVersion ($ue4ssSha256)"
