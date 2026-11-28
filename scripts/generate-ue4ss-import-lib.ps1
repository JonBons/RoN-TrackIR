#Requires -Version 5.1
<#
.SYNOPSIS
    Generates a linkable import library from an installed UE4SS.dll.

.DESCRIPTION
    The adapter links against the user's UE4SS.dll. This script reads its export
    table with dumpbin and builds a .lib with lib.exe. It requires a Visual
    Studio installation with the C++ build tools.

.PARAMETER UE4SSDll
    Path to the installed UE4SS.dll.

.PARAMETER Output
    Destination .lib. Defaults to third_party\ue4ss-lib\UE4SS.lib.
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$UE4SSDll,

    [string]$Output = (Join-Path $PSScriptRoot '..\third_party\ue4ss-lib\UE4SS.lib')
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $UE4SSDll)) {
    throw "UE4SS.dll not found: $UE4SSDll"
}
$UE4SSDll = (Resolve-Path $UE4SSDll).Path

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw 'vswhere.exe not found. Install Visual Studio with the C++ workload.'
}

$vsPath = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath
if (-not $vsPath) {
    throw 'No Visual Studio C++ toolchain found.'
}

$vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found under '$vsPath'."
}

$outDir = Split-Path $Output -Parent
if ($outDir -and -not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}
$Output = [System.IO.Path]::GetFullPath($Output)

Write-Host "Reading exports from $UE4SSDll"
$dump = & cmd.exe /c "call `"$vcvars`" >nul && dumpbin /nologo /exports `"$UE4SSDll`""
if ($LASTEXITCODE -ne 0) {
    throw "dumpbin failed with exit code $LASTEXITCODE."
}

$names = foreach ($line in $dump) {
    if ($line -match '^\s*\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)\s*$') {
        $matches[1]
    }
}
$names = @($names | Select-Object -Unique)
if ($names.Count -eq 0) {
    throw 'No exports found in UE4SS.dll.'
}

$def = Join-Path $outDir 'UE4SS.def'
$defLines = @('LIBRARY UE4SS', 'EXPORTS') + $names
$defLines | Set-Content -Path $def -Encoding ASCII

Write-Host "Writing $($names.Count) symbols to $Output"
& cmd.exe /c "call `"$vcvars`" >nul && lib /nologo /def:`"$def`" /machine:x64 /out:`"$Output`""
if ($LASTEXITCODE -ne 0) {
    throw "lib.exe failed with exit code $LASTEXITCODE."
}

if (-not (Test-Path $Output)) {
    throw "Import library was not created: $Output"
}

Write-Host "Created $Output"
