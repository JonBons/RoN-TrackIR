# Building

## Core only

Requirements:

- Windows 10/11 x64
- Visual Studio 2022 or newer with the MSVC C++ workload
- CMake 3.20+

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

This builds `TrackingCore`, the `tir_diag` hardware diagnostic, and the unit
tests. No Unreal or UE4SS headers are needed.

## In-game adapter

The adapter is a UE4SS 3.0.1 C++ mod and needs two build-time dependencies that
are **not** committed (they are under `third_party/`, which is gitignored):

1. The UE4SS 3.0.1 source tree, for `UE4SS/include` and
   `deps/first/File/include`.
2. An import library generated from the user's installed `UE4SS.dll`.

### 1. UE4SS source

Install UE4SS 3.0.1 into Ready or Not, then clone the matching source:

```powershell
git clone --branch v3.0.1 https://github.com/UE4SS-RE/RE-UE4SS.git `
  third_party/RE-UE4SS-3.0.1
```

If you use a different checkout, pass `-DUE4SS_SRC=<path>` to CMake.

### 2. Import library

The adapter links against the installed `UE4SS.dll`. Generate an import library
from its export table:

```powershell
.\scripts\generate-ue4ss-import-lib.ps1 `
  -UE4SSDll "S:\SteamLibrary\steamapps\common\Ready Or Not\ReadyOrNot\Binaries\Win64\UE4SS.dll"
```

This writes `third_party/ue4ss-lib/UE4SS.lib`. Pass
`-DUE4SS_IMPORT_LIB=<path>` to CMake if you store it elsewhere.

### 3. Build

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DRON_BUILD_ADAPTER=ON
cmake --build build --config Release --target RoNTrackIR
```

The output is `build/src/RoNAdapter/Release/main.dll`.

### 4. Install

With Ready or Not closed:

```powershell
.\scripts\install-adapter.ps1
```

The script finds the Steam library, verifies UE4SS is installed, copies
`main.dll` and `RONTrackIR.ini` into `Mods\RoNTrackIR`, and creates
`enabled.txt`. An existing `RONTrackIR.ini` is preserved unless `-ForceConfig`
is passed.

### 5. Package a release

Standalone adapter archive:

```powershell
.\scripts\package-release.ps1
```

The archive is written under `out/` and contains a `Mods\RoNTrackIR` tree that
can be extracted directly into `ReadyOrNot\Binaries\Win64`.

All-in-one archive with the official UE4SS 3.0.1 release:

```powershell
.\scripts\package-all-in-one.ps1
```

This verifies the pinned `UE4SS_v3.0.1.zip` SHA-256 (downloading it if needed),
extracts the UE4SS core files, removes the stock example mods, adds
`Mods\RoNTrackIR`, and includes the UE4SS MIT license, notices, and
`UE4SS-SOURCE.txt`. The output is
`out\RoNTrackIR-<version>-UE4SS-3.0.1.zip`. Pass `-UE4SSZip <path>` to use a
local copy instead of downloading.

## Notes

- The adapter and UE4SS must use the same runtime (`/MD`, Release). The CMake
  target enforces the DLL runtime.
- Rebuild the adapter after a UE4SS update or a game update that changes the
  reflected API.
- The import library and UE4SS source are development dependencies and are not
  committed. The standard release does not redistribute `UE4SS.dll`. The
  optional all-in-one release bundles the unmodified official UE4SS 3.0.1
  core binaries and settings with their MIT license, with the example mods
  omitted; do not substitute a modified `UE4SS.dll`.
