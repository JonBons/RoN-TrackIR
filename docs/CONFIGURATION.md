# Configuration Reference

Configuration is a plain INI file, loaded at startup by `TrackingCore`. Unknown
keys produce a warning. Invalid values are ignored (keeping the
previous/default value) or clamped, and every clamp is reported.

The tables below list the **shipped adapter defaults** (`config/RONTrackIR.ini`).
The built-in `TrackingCore` defaults are more conservative for programmatic use;
the shipped adapter file is authoritative for in-game behavior.

Units are degrees and centimetres in **TrackIR axes**:

- yaw positive = turn left
- pitch positive = look down
- roll positive = tilt left
- X positive = left, Y positive = up, Z positive = back

The game adapter converts these to engine axes.

## [General]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Enabled` | `true` | bool | Master switch. `false` leaves the engine in `Disabled` state with a neutral pose. |
| `Provider` | `NaturalPoint` | string | Informational provider name. Only the NPClient provider exists today. |
| `PollRateHz` | `240` | 30-1000 | Polling cadence. The adapter polls on the UE4SS event-loop thread; `tir_diag` uses the engine pump thread. |
| `HoldMs` | `150` | 0-2000 | How long the last pose is held after the last frame before fading. |
| `DecayMs` | `250` | 0-2000 | Fade duration from the held pose to neutral. After hold+decay the state is `Stale`. |

## [Rotation]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Enabled` | `true` | bool | Apply orientation. When false, yaw/pitch/roll are forced to zero. |
| `YawSensitivity` | `1.0` | 0-5 | Multiplier applied before clamping. |
| `PitchSensitivity` | `1.0` | 0-5 | |
| `RollSensitivity` | `1.0` | 0-5 | |
| `MaxYaw` | `150` | 0-180 | Symmetric limit in degrees. |
| `MaxPitch` | `85` | 0-180 | Symmetric limit in degrees. |
| `MaxRoll` | `0` | 0-180 | Set to `0` to disable roll without disabling yaw/pitch. |

## [Translation]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Enabled` | `false` | bool | Apply head translation. Experimental; off by default. |
| `XSensitivity` | `1.0` | 0-5 | TrackIR X (left/right). |
| `YSensitivity` | `1.0` | 0-5 | TrackIR Y (up/down). |
| `ZSensitivity` | `1.0` | 0-5 | TrackIR Z (forward/back). |
| `MaxX` | `50` | 0-100 cm | Symmetric limit. |
| `MaxY` | `50` | 0-100 cm | |
| `MaxZ` | `50` | 0-100 cm | |

## [Filtering]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Enabled` | `true` | bool | Enables dead zone, smoothing and slew limiting. |
| `Smoothing` | `0.1` | 0-0.95 | Fraction of the previous value retained after 1/60 s. Scaled by real frame time. `0` disables smoothing; higher is smoother but laggier. |
| `DeadZoneDeg` | `0.5` | 0-45° | Per-axis rotation dead zone. Values inside the zone are zero; outside, the zone width is subtracted so output is continuous. |
| `DeadZoneCm` | `0.2` | 0-50 cm | Per-axis translation dead zone, same behaviour. |
| `MaxAngularRateDegPerSec` | `3000` | 0-3600 | Slew limit. Caps how far the view can rotate per second, so one bad TrackIR frame cannot snap the camera. `0` disables. |
| `MaxTranslationRateCmPerSec` | `300` | 0-500 | Slew limit for translation. `0` disables. |
| `MaxAngularJumpDeg` | `45` | 0-180 | Spike threshold. A single frame that jumps farther than this on any rotation axis is treated as a glitch and ignored. `0` disables. |
| `MaxTranslationJumpCm` | `10` | 0-100 | Spike threshold for translation. |
| `MaxRejectFrames` | `8` | 0-120 | How many consecutive **consistent** frames a large jump must persist before it is accepted as real motion. A jump that keeps changing is rejected while inconsistent, so the view holds its last good pose instead of sweeping. `0` disables rejection. |

## [Calibration]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `RecenterOnStart` | `false` | bool | Treat the first valid frame as neutral. The shipped adapter disables this because the first frame is often a loading screen, not the player's normal pose. The adapter uses the TrackIR application's center instead. |
| `RecenterHardware` | `false` | bool | Also call `NP_ReCenter()` when recentring. This re-centres the TrackIR application itself and affects other TrackIR-aware apps. |
| `RecenterKey` | `F12` | string | Key the adapter polls (edge-triggered, only while the game is focused). Accepts `F1`-`F24`, `MiddleMouse`, `Mouse4`, `Mouse5`, `Home`, `End`, `Insert`, `Delete`, `PageUp`, `PageDown`, `Pause`, `ScrollLock`, `NumLock`, `CapsLock`, `Tab`, `Space`, `Backspace`, or `None`. `TrackingCore` itself does not poll the keyboard. |

Software recentering stores the current raw pose and subtracts it from
subsequent frames, so neutral is where the head was at the moment of
recentring. The filter state is reset at the same time to avoid a sweep.

## [Diagnostics]

| Key | Default | Range | Meaning |
|---|---|---|---|
| `Enabled` | `false` | bool | When true, the adapter writes a `diag:` line every 2 s with the tracking state, pose, TrackIR frame count, and `maxApplyUs` (worst game-thread apply time, including mutex wait). |
| `LogLevel` | `Info` | string | Reserved for the adapter logger. |

## Adapter behaviour

The adapter:

- widens `APlayerCharacter::FreelookSetting` toward `MaxYaw`/`MaxPitch` (it never
  narrows the player's range), reads the result back through
  `GetCurrentFreelookSettings()` when available, and clamps the applied
  `FreeLookCache` offset to that read-back. The game's limits always win. The
  read-back is refreshed every 5 s.
- suppresses and zeroes the offset while the game is **not focused**, while the
  player is **dead or unconscious**, and while **spectating** (spectator pawn,
  `bIsSpectator`, or `bIsReplaySpectator`). It resumes on the TrackIR
  application's center; F12 recaptures neutral.
- does **not** recapture neutral on pawn spawn or level load. Those moments are
  usually the loading screen and make the mission start off-center.
- applies on the **game thread** in a post-`ReceiveTick` callback. If the tick
  hook cannot be resolved, it applies on the pawn's other events instead.
- polls NPClient and pumps the host-thread message queue on the UE4SS event-loop
  thread at `PollRateHz` (the rate that matters is still the TrackIR frame rate).
- writes only `FreeLookCache` (view) and never calls `StartFreeLook`, an RPC, or
  changes `ControlRotation`.

## Validation behaviour

- Booleans accept `true/false`, `1/0`, `yes/no`, `on/off`.
- Numbers must parse completely and be finite.
- Out-of-range numbers are clamped and reported.
- Unknown sections/keys are reported but do not stop loading.
- A missing file is not an error; defaults are used and a warning is emitted.
- A UTF-8 BOM is tolerated.
- Inline comments start at `;` or `#`.

## Recommended starting points

| Scenario | Settings |
|---|---|
| First test | Shipped defaults (yaw 150, pitch 85, translation off) |
| Reduced nausea | `Smoothing=0.35`, `DeadZoneDeg=1.0`, `MaxRoll=15` |
| Smaller range / geometry | `MaxYaw=110`, `MaxPitch=70` |
| Translation-sensitive ADS | Keep `Enabled=false` under `[Translation]`, or `MaxZ=1` |
| Debugging jitter | `[Diagnostics] Enabled=true`; check `Mods\RoNTrackIR\RONTrackIR.log` |
