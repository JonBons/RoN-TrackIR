#Requires -Version 5.1
<#
.SYNOPSIS
    Installs the RoNTrackIR UE4SS C++ mod into Ready or Not.

.PARAMETER GamePath
    Ready or Not install root. If omitted, Steam libraries are searched.

.PARAMETER ForceConfig
    Overwrite an existing Mods\RoNTrackIR\RONTrackIR.ini with the shipped default.

.PARAMETER DryRun
    Print actions without changing anything.
#>
param(
    [string]$GamePath,
    [switch]$ForceConfig,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

function Find-SteamLibraries {
    $libraries = @()
    $steamPath = (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if ($steamPath) {
        $libraries += $steamPath
        $vdf = Join-Path $steamPath 'steamapps\libraryfolders.vdf'
        if (Test-Path $vdf) {
            $content = Get-Content $vdf -Raw
            foreach ($match in [regex]::Matches($content, '"path"\s+"([^"]+)"')) {
                $libraries += ($match.Groups[1].Value -replace '\\\\', '\')
            }
        }
    }
    return $libraries | Select-Object -Unique
}

function Resolve-GameBinaries {
    param([string]$ExplicitPath)
    if ($ExplicitPath) {
        $candidate = Join-Path $ExplicitPath 'ReadyOrNot\Binaries\Win64'
        if (Test-Path $candidate) { return $candidate }
        $candidate = Join-Path $ExplicitPath 'Binaries\Win64'
        if (Test-Path $candidate) { return $candidate }
        throw "Could not find ReadyOrNot\Binaries\Win64 under '$ExplicitPath'."
    }
    foreach ($library in Find-SteamLibraries) {
        $candidate = Join-Path $library 'steamapps\common\Ready Or Not\ReadyOrNot\Binaries\Win64'
        if (Test-Path $candidate) { return $candidate }
    }
    throw 'Ready or Not was not found in any Steam library.'
}

$binaries = Resolve-GameBinaries -ExplicitPath $GamePath
Write-Host "Game binaries: $binaries"

if (-not (Test-Path (Join-Path $binaries 'UE4SS.dll'))) {
    throw "UE4SS.dll was not found in '$binaries'. Install UE4SS 3.0.1 first."
}
if (-not (Test-Path (Join-Path $binaries 'Mods'))) {
    throw "UE4SS 'Mods' folder was not found in '$binaries'. Start the game once with UE4SS installed."
}

$gameProcess = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'ReadyOrNot*' }
if (-not $DryRun -and $gameProcess) {
    throw 'Ready or Not is running. Close it before installing the adapter.'
}

$sourceDll = Join-Path $PSScriptRoot '..\build\src\RoNAdapter\Release\main.dll'
$sourceConfig = Join-Path $PSScriptRoot '..\config\RONTrackIR.ini'
if (-not (Test-Path $sourceDll)) {
    throw "Adapter DLL not found at '$sourceDll'. Build it first: cmake --build build --config Release --target RoNTrackIR"
}
$sourceDll = (Resolve-Path $sourceDll).Path
$sourceConfig = (Resolve-Path $sourceConfig).Path

$modDir = Join-Path $binaries 'Mods\RoNTrackIR'
$dllDir = Join-Path $modDir 'dlls'
$configDest = Join-Path $modDir 'RONTrackIR.ini'

if ($DryRun) {
    Write-Host "Would copy '$sourceDll' -> '$dllDir\main.dll'"
    if (-not (Test-Path $configDest) -or $ForceConfig) {
        Write-Host "Would copy '$sourceConfig' -> '$configDest'"
    }
    else {
        Write-Host "Would keep existing '$configDest' (use -ForceConfig to replace)"
    }
    Write-Host "Would create '$modDir\enabled.txt'"
}
else {
    New-Item -ItemType Directory -Path $dllDir -Force | Out-Null
    Copy-Item $sourceDll (Join-Path $dllDir 'main.dll') -Force
    if (-not (Test-Path $configDest) -or $ForceConfig) {
        Copy-Item $sourceConfig $configDest -Force
        Write-Host "Installed config: $configDest"
    }
    else {
        Write-Host "Kept existing config: $configDest (use -ForceConfig to replace)"
    }
    New-Item -ItemType File -Path (Join-Path $modDir 'enabled.txt') -Force | Out-Null
    Write-Host "Installed adapter to $modDir"
}

# Remove the retired file-bridge probe from older installs. It must never run
# alongside the native adapter. Removing enabled.txt alone is not enough: UE4SS
# scans every subfolder for it.
foreach ($probe in @('RONTrackIRProbe', 'RONTrackIRProbe.disabled')) {
    $probeDir = Join-Path $binaries "Mods\$probe"
    if (Test-Path $probeDir) {
        if ($DryRun) {
            Write-Host "Would remove retired probe '$probeDir'"
        }
        else {
            Remove-Item $probeDir -Recurse -Force
            Write-Host "Removed retired probe: $probe"
        }
    }
}

Get-Process -Name 'tir_diag' -ErrorAction SilentlyContinue | Stop-Process -Force

# Remove files left by the earlier file-bridge / experimental scaffold.
$legacyFiles = @(
    (Join-Path $binaries 'RONTrackIRNATIVE.ini'),
    (Join-Path $binaries 'RONTrackIRBridge.txt'),
    (Join-Path $binaries 'RONTrackIRGameLimits.txt'),
    (Join-Path $binaries 'RONTrackIRNative.log'),
    (Join-Path (Split-Path (Split-Path (Split-Path $binaries -Parent) -Parent) -Parent) 'RONTrackIRNative.log')
)
foreach ($file in $legacyFiles) {
    if (Test-Path $file) {
        if ($DryRun) {
            Write-Host "Would remove legacy file: $file"
        }
        else {
            Remove-Item $file -Force
            Write-Host "Removed legacy file: $file"
        }
    }
}

Write-Host ''
Write-Host 'Next: start Ready or Not. Log: Mods\RoNTrackIR\RONTrackIR.log'
