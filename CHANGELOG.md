# Changelog

## 1.0.0 - 2026-11-28

First release.

### Added

- Portable C++20 `TrackingCore`: NPClient provider, recentering, dead zone,
  sensitivity, frame-rate-independent smoothing and slew limiting, spike
  rejection, config parser, and diagnostics CLI (`tir_diag`).
- UE4SS C++ adapter for Ready or Not (`Mods/RoNTrackIR/dlls/main.dll`).
- View-only head rotation through `APlayerCharacter::FreeLookCache`; weapon aim
  and control rotation are not modified.
- Game-thread application through UE4SS's `ProcessEvent` post-callback.
- Pawn discovery from the live `ProcessEvent` context, with per-class
  `FreeLookCache` caching. No `PlayerController.Pawn` reads and no object-array
  scans.
- Automatic adoption on the pawn's first event and on level transitions;
  `ReceiveEndPlay` and a 2 s timeout clear stale pawns.
- Spectator/dead/unconscious suppression, window-focus suppression, and F12
  recenter.
- Freelook limit widening with `GetCurrentFreelookSettings()` read-back and
  clamping. The game's reported limits always win.
- Installer and uninstaller scripts, sample configuration, and release
  packaging script.

### Changed

- TrackIR limits: yaw ±150°, pitch ±85°, roll disabled, translation off by
  default.
- Recentering uses the TrackIR application's center; automatic capture during
  level loads is disabled. F12 recaptures.

### Fixed

- Stale-pawn crash during level switches (`GetFullName` on a destroyed pawn).
- Game-thread stalls caused by periodic object-array scans (15–52 ms down to
  microseconds).
- Tracking arming delay after level loads.
- Configuration not loading when the game working directory differed.

### Known limitations

- Single-player and private lobbies only. Multiplayer is not supported.
- Translation is experimental and disabled by default.
- Extreme yaw/pitch angles can push the first-person camera into character
  geometry.
- Rebuild the adapter after a UE4SS or game update changes the reflected API.
