#Requires -Version 5.1
<#
.SYNOPSIS
    Removes the RoNTrackIR UE4SS C++ mod and retired probe files.

.PARAMETER GamePath
    Ready or Not install root. If omitted, Steam libraries are searched.

.PARAMETER DryRun
    Print actions without changing anything.
#>
param(
    [string]$GamePath,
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

$gameProcess = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'ReadyOrNot*' }
if (-not $DryRun -and $gameProcess) {
    throw 'Ready or Not is running. Close it before uninstalling the adapter.'
}

$targets = @(
    (Join-Path $binaries 'Mods\RoNTrackIR'),
    (Join-Path $binaries 'Mods\RONTrackIRProbe'),
    (Join-Path $binaries 'Mods\RONTrackIRProbe.disabled')
)

$removed = 0
foreach ($target in $targets) {
    if (Test-Path $target) {
        if ($DryRun) {
            Write-Host "Would remove '$target'"
        }
        else {
            Remove-Item $target -Recurse -Force
            Write-Host "Removed $target"
        }
        $removed++
    }
}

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

if ($removed -eq 0) {
    Write-Host 'RoNTrackIR is not installed.'
}
