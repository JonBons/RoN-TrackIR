# RON-TrackIR

TrackIR 6DOF head tracking for **Ready or Not**, with the tracking layer kept
independent of the game.

**Version 1.0.0 — single-player only.**

## Status

| Phase | State |
|---|---|
| 0 — Reconnaissance | **Complete** — see `docs/` |
| 1 — Camera proof of concept | **Complete** — `FreeLookCache` is view-only and persisted |
| 2 — Shared tracking core | **Working** — native NPClient provider, filtering, calibration, config, diagnostics |
| 3 — Ready or Not adapter | **Working in single-player** — UE4SS C++ mod, in-game rotation, level transitions |

The tracking core has been validated against real TrackIR 5 hardware outside the
game. The adapter has been verified in single-player, including level switches
and focus loss. Private co-op is experimental and not yet claimed; public
multiplayer is not supported. See `docs/TESTING.md` for the co-op feasibility
procedure.

## Install

Requirements:

- Ready or Not (tested on v1.5.3, build 142058)
- UE4SS **3.0.1** installed in the game
- TrackIR software and hardware

Full UE4SS setup and troubleshooting: [`INSTALL.txt`](INSTALL.txt).

An optional all-in-one archive bundles the official UE4SS 3.0.1 release with
the adapter. If you use it, skip the UE4SS step and follow
[`INSTALL-ALL-IN-ONE.txt`](INSTALL-ALL-IN-ONE.txt) instead.

### 1. Install UE4SS 3.0.1

1. Download **`UE4SS_v3.0.1.zip`** from the official release:
   <https://github.com/UE4SS-RE/RE-UE4SS/releases/tag/v3.0.1>
2. Open `ReadyOrNot\Binaries\Win64` (the folder containing
   `ReadyOrNotSteam-Win64-Shipping.exe`). In Steam: right-click Ready or Not →
   Manage → Browse local files, then open `ReadyOrNot\Binaries\Win64`.
3. Extract the zip contents directly into that folder. You should get
   `dwmapi.dll`, `UE4SS.dll`, `UE4SS-settings.ini`, and `Mods\` next to the
   game executable.
4. Launch the game once and confirm `UE4SS.log` is created. If you are
   upgrading UE4SS, keep your `UE4SS-settings.ini` and delete any old
   `xinput1_3.dll`.
5. If the game crashes at startup, set `bUseUObjectArrayCache = false` in
   `UE4SS-settings.ini` and try again.

### 2. Install RoNTrackIR

From a release archive:

1. Close Ready or Not.
2. Extract the `Mods` folder into `ReadyOrNot\Binaries\Win64`, merging with the
   existing `Mods` folder.
3. Start the game in single-player.

From a source checkout:

```powershell
.\scripts\install-adapter.ps1
```

The script finds the Steam library, verifies UE4SS, installs
`Mods\RoNTrackIR\dlls\main.dll` plus `RONTrackIR.ini`, and creates
`enabled.txt`. An existing config is preserved unless `-ForceConfig` is passed.
`.\scripts\uninstall-adapter.ps1` removes the mod.

UE4SS 3.0.1 loads exactly `Mods\RoNTrackIR\dlls\main.dll`, so the DLL name must
remain `main.dll`.

The runtime log is `Mods\RoNTrackIR\RONTrackIR.log`.

## Layout

```
INSTALL.txt                   player setup (UE4SS + adapter)
docs/                         building, configuration, and testing guides
config/RONTrackIR.ini         adapter configuration (shipped)
config/tir_diag.ini           tir_diag configuration
src/TrackingCore/             portable C++20 library (no Unreal dependency)
src/Tools/tir-diag/           hardware diagnostic CLI
src/RoNAdapter/               UE4SS C++ mod (links TrackingCore)
scripts/                      install, uninstall, build and package helpers
tests/                        unit tests and engine tests
```

## Requirements

Runtime:

- Windows 10/11 x64
- TrackIR software and hardware (the provider loads `NPClient64.dll` from the
  registry path written by the TrackIR installer)
- UE4SS 3.0.1 injected into Ready or Not

Build:

- Visual Studio 2022 or newer with the MSVC C++ workload
- CMake 3.20+
- UE4SS 3.0.1 source and an import library generated from the installed
  `UE4SS.dll` (adapter only; see `docs/BUILDING.md`)

## Build

Core, diagnostic, and tests only:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

The in-game adapter additionally needs the UE4SS build dependencies:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DRON_BUILD_ADAPTER=ON
cmake --build build --config Release --target RoNTrackIR
```

See `docs/BUILDING.md` for the UE4SS source and import-library setup. Visual
Studio 2022 users can substitute `"Visual Studio 17 2022"`.

## Test

```powershell
cmake --build build --config Release --target trackir_tests
ctest --test-dir build -C Release --output-on-failure
```

The tests cover configuration parsing and validation, unit conversion,
recentering, dead zones, sensitivity, clamping, smoothing, axis mapping, and the
engine state machine.

## Diagnostic (source builds only)

`tir_diag` is a standalone hardware diagnostic for development and support. It
is not included in the release archive; build it from source if needed.

The TrackIR software must be running and the camera connected.

```powershell
.\build\src\Tools\tir-diag\Release\tir_diag.exe --config config\tir_diag.ini
```

- `R` recenters in the console, `Q`/`Esc` quits.
- One-shot: `--once 5` prints the first fresh frame and exits (`0` data,
  `2` initialisation failure, `3` no data).
- `--write-default` writes a default configuration.

The in-game adapter uses **F12** to recapture neutral (`RecenterKey` in
`RONTrackIR.ini`).

## Configuration

See `docs/CONFIGURATION.md`. The shipped adapter defaults are:

- yaw ±150°, pitch ±85°, roll disabled (set `MaxRoll=30` to enable)
- translation **disabled by default** (set `Enabled=true` under `[Translation]`
  to enable; limits are ±50 cm)
- smoothing 0.1, dead zone 0.5° / 0.2 cm, slew limit 3000°/s and 300 cm/s
- spike rejection: 45° / 10 cm, hold for up to 8 frames
- automatic recenter **disabled**; the adapter uses the TrackIR application's
  center, and **F12** recaptures it in-game
- tracking is suppressed while the game is unfocused, while dead/unconscious,
  and while spectating

## Architecture

```
NPClient64.dll  →  NPClientProvider  →  PoseProcessor  →  TrackingEngine  →  Snapshot
                                        (calibration,
                                         dead zone,
                                         sensitivity,
                                         clamp,
                                         smoothing)
                                                                     │
                                      UE4SS event-loop thread │ poll + message pump
                                                                     ▼
                                             game thread (post-ReceiveTick)
                                                                     │
                                             FreeLookCache (view only)
```

- `RawSample` is the SDK frame in TrackIR's own axis convention.
- `Pose` is calibrated and filtered, still in TrackIR axes (degrees/cm).
- The adapter negates yaw/pitch/roll and maps translation to `forward = -Z`,
  `right = -X`, `up = +Y`.
- The local pawn is discovered from the live `ProcessEvent` context, with a
  per-class `FreeLookCache` cache. There are no `PlayerController.Pawn` reads
  and no object-array scans.
- `FreelookSetting` is widened toward the configured `MaxYaw`/`MaxPitch` and the
  result is read back; the applied offset is clamped to that read-back. The
  game's own limits always win.
- `ReceiveTick` is applied through UE4SS's `ProcessEventPostCallback`; if the
  hook cannot be resolved the adapter applies on the pawn's other events.

## Known limitations

- Single-player is supported. Private co-op is experimental and local-only
  unless replication support is added; public multiplayer is not supported.
  For co-op, install the stable UE4SS 3.0.1 on both host and client and disable
  Server Side Checksum on the host. Do not use injected mods in
  anti-cheat-protected public sessions.
- Translation writes `FirstPersonCameraComponent.RelativeLocation`; it is
  experimental and off by default because it overrides crouch/ADS camera offsets.
- The adapter widens the game's freelook limits toward ±150° yaw / ±85° pitch.
  Extreme angles can put the camera into the character geometry; lower `MaxYaw`
  or `MaxPitch` if the view smears.
- F12 is the default recenter key; change `RecenterKey` if it conflicts.
- The adapter is built against UE4SS 3.0.1 and must be rebuilt after a UE4SS or
  game update changes the reflected API.

## Documentation

Start at [`docs/INDEX.md`](docs/INDEX.md).

- [`docs/BUILDING.md`](docs/BUILDING.md) — core and adapter build setup
- [`docs/CONFIGURATION.md`](docs/CONFIGURATION.md) — every configuration key
- [`docs/TESTING.md`](docs/TESTING.md) — hardware, adapter, and safety checks
- [`CHANGELOG.md`](CHANGELOG.md) — release notes
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — third-party terms

## License and third-party notices

RoNTrackIR is released under the MIT License; see `LICENSE`.
Third-party components and their terms are listed in `THIRD_PARTY_NOTICES.md`.
NaturalPoint SDK headers and `NPClient64.dll` are not redistributed. UE4SS is
not in the standard release; the optional all-in-one archive bundles the
official UE4SS 3.0.1 core files under its MIT license.

---

AI disclaimer: This project was built with the assistance of large language models (LLMs).
