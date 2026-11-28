# Third-Party Notices

RoNTrackIR itself is released under the MIT License (see `LICENSE`).

The standard release does not distribute the following third-party software.
They are installed separately by the user, and this project only interoperates
with them. The optional all-in-one release is the exception: it bundles the
unmodified official UE4SS 3.0.1 release under its MIT license.

## UE4SS

The in-game adapter is a UE4SS C++ mod. It is built against the public UE4SS
3.0.1 headers and the `UE4SS.dll` import library generated from the user's
installed copy.

UE4SS is not bundled in this repository or in the standard release archive.
The optional all-in-one release contains the unmodified official UE4SS 3.0.1
core files (`dwmapi.dll`, `UE4SS.dll`, `UE4SS-settings.ini`) plus
`Mods\RoNTrackIR`. The upstream example mods, shared Lua helpers, README, and
Changelog are omitted. Its MIT license and copyright notice are included in
that archive at `licenses/UE4SS-LICENSE.txt`, and its provenance is recorded
in `UE4SS-SOURCE.txt`.

- Version: 3.0.1
- Project: https://github.com/UE4SS-RE/RE-UE4SS
- Release: https://github.com/UE4SS-RE/RE-UE4SS/releases/tag/v3.0.1
- SHA-256 of `UE4SS_v3.0.1.zip`:
  `4B47D4BCEDDD2F561A4E395BFA00924CCFC945AF576A2D0C613E6537846C57EC`
- License: MIT (Copyright (c) 2022 Narknon; full text in
  `licenses/UE4SS-LICENSE.txt`). The official UE4SS archive also contains its
  own bundled components; their terms are governed by the UE4SS distribution.

## NaturalPoint TrackIR SDK / NPClient64.dll

`TrackingCore` loads `NPClient64.dll` from the TrackIR installation through the
documented NPClient ABI. The NaturalPoint SDK headers, DLLs, and documentation
are not vendored or redistributed here. Use of the TrackIR software and SDK is
subject to NaturalPoint's license terms.

- Vendor: NaturalPoint, Inc. (TrackIR)
- Your installed TrackIR software and `NPClient64.dll` remain subject to their
  own EULA.

## Ready or Not

Ready or Not, its Unreal Engine build, and its game content are property of
their respective owners. This project reads and writes reflected game
properties in the running game process. No game code or content is distributed.

## Other references

The design was informed by public TrackIR integrations and UE4SS documentation,
including:

- EFT `JBTrackIR` (reference behavior only; no code copied)
- OpenTrack NPClient documentation and the NaturalPoint `NPClientWraps.h`
  interface description
- UE4SS 3.0.1 source and hook documentation

No third-party source code is included in this repository beyond the build-time
UE4SS headers fetched by the user (which are ignored by version control).
