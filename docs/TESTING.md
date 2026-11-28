# Testing Guide

The shipping path has three layers. Test them in this order; each isolates a
different failure mode.

## 1. Tracking core (no game required)

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target trackir_tests
ctest --test-dir build -C Release --output-on-failure
```

Covers configuration parsing/clamping, unit conversion, recentering, dead
zones, sensitivity, clamping, smoothing, rate/spike filtering, axis mapping,
and the engine state machine.

## 2. TrackIR hardware diagnostic

`tir_diag` is a source-build diagnostic for development and support; it is not
included in the release archive. The TrackIR software must be running and the
camera connected.

```powershell
.\build\src\Tools\tir-diag\Release\tir_diag.exe --config config\tir_diag.ini
```

- `R` recenters, `Q`/`Esc` quits.
- One-shot: `--once 5` prints the first fresh frame and exits (`0` data,
  `2` init failure, `3` no data).

Expected: `TrackIR software x.y`, then live yaw/pitch/roll/X/Y/Z values. Move
the head through all six axes and confirm each changes independently.

The NPClient DLL registers a window for liveness checks. `tir_diag` registers
its console window and pumps that thread's message queue. The in-game adapter
registers the game's `UnrealWindow` (which UE pumps) and polls on the UE4SS
event-loop thread.

## 3. UE4SS adapter (shipping path)

### Preconditions

- Exactly one game process.
- UE4SS 3.0.1 installed per `INSTALL.txt`: `UE4SS.dll`, `dwmapi.dll`,
  `UE4SS-settings.ini`, and `Mods\` next to
  `ReadyOrNotSteam-Win64-Shipping.exe`. Other UE4SS versions need an adapter
  rebuild against their headers/import library.
- Install with the game closed:

```powershell
.\scripts\install-adapter.ps1
```

The script verifies UE4SS is present, copies `main.dll` and `RONTrackIR.ini`
into `Mods\RoNTrackIR`, and creates `enabled.txt`. An existing config is kept
unless `-ForceConfig` is passed.

### Log

`ReadyOrNot\Binaries\Win64\Mods\RoNTrackIR\RONTrackIR.log`

A healthy start looks like:

```
RoNTrackIR adapter starting
config: ...\Mods\RoNTrackIR\RONTrackIR.ini
unreal initialized
game window: '...' class=UnrealWindow
tracking initialized
new pawn: BasePlayer_C ...
freelook limits: pitch[-85.000000, 85.000000] yaw[-150.000000, 150.000000]
applying: pitch=... yaw=... roll=...
```

There must be no `configuration file not found` and no repeated
`tracking init failed`. If `freelook limits` reports the game's narrower
defaults (`-20/50`, `-65/65`), the `FreelookSetting` write did not take;
tracking is still safely clamped to those values.

### In-game checklist

1. **Rotation** — look left/right and up/down. The view follows the head, the
   reticle stays on the same world point, and the view returns to center when
   the head returns.
2. **Recenter** — press `F12`; the current head pose becomes neutral. Change
   `RecenterKey` in `RONTrackIR.ini` if it conflicts.
3. **Startup arming** — tracking should start within a frame or two of the pawn
   ticking after a mission loads.
4. **Level transition** — restart the mission or load another level. The log
   shows `no pawn` / a new `new pawn`; there must be no crash and tracking
   resumes automatically.
5. **Focus** — alt-tab away; the log shows `tracking suppressed (game not
   focused)` and the view stops following. Refocus; `tracking resumed`.
6. **Death / unconsciousness** — the log shows `tracking suppressed (dead)` or
   `(unconscious)` and the death camera does not follow the head.
7. **Spectator** — the log shows `tracking suppressed (spectator)`.
8. **Respawn** — a new pawn is adopted; neutral is not recaptured during the
   spawn/load, so the TrackIR application's center is used. Press F12 if it is
   off.
9. **Stale/disconnect** — stop the TrackIR software or cover the camera. The
   view fades to neutral within `HoldMs + DecayMs` instead of holding the last
   pose.

### Diagnostics

Set `[Diagnostics] Enabled=true` in `RONTrackIR.ini` to log a `diag:` line
every 2 seconds with the tracking state, pose, TrackIR frame count, and
`maxApplyUs` (worst game-thread apply time including mutex wait). `maxApplyUs`
should be in the microsecond range. Leave diagnostics off for normal play.

Diagnostics also add one `netinfo:` line each time a pawn is adopted:

```
netinfo: FreeLookCache flags=... net=... repNotify=... repIndex=... |
  Server_UpdateFreeLookCache flags=... kind=... reliable=... validate=... |
  ControlRotation ... | ReplicatedControlRotation ...
```

These are UE reflection flags, not guesses from names. `net=1` means the
property has `CPF_Net` (declared replicated); `net=0` means it is local.
`kind=server` means the function is a client-to-server RPC. The adapter only
reads this metadata; it does not call the RPC.

### Result on v1.5.3 (build 142058)

```
FreeLookCache                   net=1 repNotify=0 repIndex=0
Server_UpdateFreeLookCache      kind=server reliable=0 validate=1
ControlRotation                 net=0
ReplicatedControlRotation       net=1 repNotify=1
```

- `FreeLookCache` is declared replicated, but has no RepNotify and reads
  `repIndex=0` at adoption. Treat `net=1` as "declared replicated"; the actual
  replication condition (owner / simulated / all) still has to be observed.
- `Server_UpdateFreeLookCache` is an unreliable, validated server RPC, which is
  the correct shape for a per-tick view update.
- In single-player the game already calls that RPC every tick, and the logged
  parameters match the adapter's `FreeLookCache` writes (for example
  `pitch=70.83 yaw=-149.99`). On a client, verify the same call is actually
  sent; if it is, the adapter does not need its own RPC, because the game
  carries the value it finds in `FreeLookCache` to the server.
- The per-tick rate is the game's, not the adapter's: roughly 160 calls per
  second at 160 fps. It is unconditional: during a suppressed period the log
  still showed ~150 calls per second with `pitch=0 yaw=0 roll=0`. Vanilla
  co-op already pays this cost; the adapter only changes the value. An
  unreliable `FRotator` RPC is about 30 bytes on the wire, so this is roughly
  5 KB/s per client. If an adapter-side send is ever needed, 20-30 Hz is
  enough for remote head motion and server-side awareness.

### Failure triage

| Symptom | Check |
|---|---|
| No tracking, log says `NoData`/`Error` | TrackIR software running, camera connected, `NPClient64.dll` present |
| `configuration file not found` | The config must be in `Mods\RoNTrackIR\RONTrackIR.ini` |
| View offset until F12 | Center the TrackIR application in the normal seating position, or press F12 |
| Game crashes at startup/level load | Disable the mod (`rename Mods\RoNTrackIR\enabled.txt`) and report the last log line plus the `Saved\Crashes\UECC-*` folder |
| View smears at extremes | Lower `MaxYaw`/`MaxPitch` in `RONTrackIR.ini` |
| No movement but log shows `Tracking` | Report the log; check the game/UE4SS version and the `FreeLookCache` reflection path |

## 4. Private co-op feasibility (experimental)

This is a test procedure, not a supported mode. Use only a private lobby where
all players have installed the same UE4SS/adapter versions and where mods are
permitted. Do not use it in public or anti-cheat-protected sessions.

Prerequisites:

- Use the **stable UE4SS 3.0.1** (`UE4SS_v3.0.1.zip`), not an experimental
  build. Experimental builds use a different folder layout/ABI and this adapter
  will not match them.
- Install UE4SS and the same RoNTrackIR build on **both host and client**.
- On the host, disable **Server Side Checksum** in the gameplay/server options
  so the clients' modded installs are accepted.

Both host and client:

1. Install UE4SS 3.0.1 and RoNTrackIR.
2. Set `[Diagnostics] Enabled=true` in `Mods\RoNTrackIR\RONTrackIR.ini`.
3. Join the same private lobby.

In each player's `RONTrackIR.log`, verify:

- `new pawn: ... local=1` appears for the local pawn only. Remote pawns should
  not be adopted.
- Record the `netinfo:` values for `FreeLookCache` (`net=0` or `net=1`),
  `Server_UpdateFreeLookCache` (`kind` and `reliable`), and
  `ReplicatedControlRotation`.
- The `diag:` line includes `cacheOverwrites=` and `serverRpc=`.
- On a client, `serverRpc` must be non-zero and the
  `server RPC Server_UpdateFreeLookCache ...` values must match the local pose.
  That is the game carrying the adapter's `FreeLookCache` to the server.
- On the host, look for `remote server RPC from <client pawn> sent ... ->
  cache ...`. The stored cache should match the sent value. If the line is
  absent, the client is not sending; if the cache stays zero or stale, the
  server rejected or ignored it.
- `cache changed outside adapter:` lines with a small pitch-only difference are
  the game's combined-pitch clamp. Lines where yaw jumps or the cache resets to
  zero indicate an authority overwrite.

Interpretation:

| Observation | Meaning |
|---|---|
| `FreeLookCache net=0` | Not replicated. A client-local write cannot be overwritten by property replication, so local tracking is safe. The server still needs the RPC if it should know where the head is looking. |
| `FreeLookCache net=1` | Declared replicated. Do not assume the local write is lost: check whether the game's RPC carries the value and whether the server echoes a stale value. |
| `Server_UpdateFreeLookCache kind=server` | The game has a client-to-server freelook path. On this build it already carries the adapter's `FreeLookCache` value. |
| `reliable=1` | If the adapter ever sends the RPC itself, throttle it. Reliable RPCs at frame rate can overflow the queue. |
| `cacheOverwrites=0`, local views work | The offset is effectively local-only for this build. Co-op may work client-side, but other players will not see head movement unless replication is active. |
| Frequent small pitch-only `cacheOverwrites` | The game is applying its combined-pitch clamp between adapter writes. This is expected and is not a server overwrite. |
| `cacheOverwrites` with yaw jumping or value reset to 0 | The server or another authority is overwriting the cache. A server-authoritative path is needed. |
| `serverRpc` events with values matching the local pose | The game is sending the adapter's value to the server every tick; no adapter RPC is required. |
| `serverRpc` ≈ tick rate while the cache is `0,0,0` | The game's call is unconditional. This traffic exists in vanilla co-op too; the adapter does not add RPCs. |
| `serverRpc=0` on a client | The game is not sending the value; the adapter may need a throttled RPC send. |
| Remote pawn adopted / `local=0` | Local-control gating needs investigation; do not continue. |

The game's own freelook range is narrower than the adapter's shipped
limits. The server may clamp or reject values outside its range. Test
mid-range angles first, then extremes; a yaw difference in
`cache changed outside adapter` on the client, or a client head that stops
turning on the host beyond a certain angle, indicates server-side clamping.

Also test aim/hit registration, death/spectator, respawn, level transitions,
and latency on both host and client.

On this build the game already calls `Server_UpdateFreeLookCache` with the
adapter's value, so the first co-op test should run with **no adapter RPC**.
Only add a throttled send if the client log shows `serverRpc=0`, or if the
server's copy disagrees with the client. A local-only camera hook remains the
fallback if owner-side replication echo causes visible jitter; neither the RPC
nor the camera hook is implemented.

Also test **Return to HQ**, **Try Again**, and map changes. UE4SS 3.0.1 itself
can freeze or crash on RoN map transitions; if the adapter log stops without a
new pawn or a cache/RPC line, check `UE4SS.log` and compare with the adapter log
before blaming the adapter.

## 5. Safety

- Single-player or a private modded lobby only. Multiplayer is not supported.
- Do not test native injection while EAC is active.
- The adapter writes `FreeLookCache` (view) and widens `FreelookSetting`; it
  does not touch movement, weapon aim, control rotation, or networked state.
- Do not call `Server_UpdateFreeLookCache`, `Client_SetControlRotation`, or any
  RPC.
