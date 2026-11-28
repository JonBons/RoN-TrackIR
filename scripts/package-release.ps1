#Requires -Version 5.1
<#
.SYNOPSIS
    Builds and packages a RoNTrackIR release archive.

.PARAMETER Version
    Release version. Defaults to the version in CMakeLists.txt.

.PARAMETER SkipBuild
    Package the existing Release build without rebuilding.

.OUTPUTS
    out\RoNTrackIR-<version>.zip
#>
param(
    [string]$Version,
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

$buildDir = Join-Path $root 'build'
$dll = Join-Path $buildDir 'src\RoNAdapter\Release\main.dll'
$config = Join-Path $root 'config\RONTrackIR.ini'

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

foreach ($required in @($dll, $config, (Join-Path $root 'INSTALL.txt'))) {
    if (-not (Test-Path $required)) {
        throw "Missing release file: $required"
    }
}

$outRoot = Join-Path $root 'out'
$stage = Join-Path $outRoot "RoNTrackIR-$Version"
$modDir = Join-Path $stage 'Mods\RoNTrackIR'
$dllDir = Join-Path $modDir 'dlls'

if (Test-Path $stage) {
    Remove-Item $stage -Recurse -Force
}
New-Item -ItemType Directory -Path $dllDir -Force | Out-Null

Copy-Item $dll (Join-Path $dllDir 'main.dll') -Force
Copy-Item $config (Join-Path $modDir 'RONTrackIR.ini') -Force
New-Item -ItemType File -Path (Join-Path $modDir 'enabled.txt') -Force | Out-Null
Copy-Item (Join-Path $root 'INSTALL.txt') (Join-Path $stage 'INSTALL.txt') -Force

$zip = Join-Path $outRoot "RoNTrackIR-$Version.zip"
if (Test-Path $zip) {
    Remove-Item $zip -Force
}
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -Force

Remove-Item $stage -Recurse -Force
Write-Host "Archive: $zip"
