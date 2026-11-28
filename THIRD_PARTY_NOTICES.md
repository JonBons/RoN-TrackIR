# Third-Party Notices

RoNTrackIR itself is released under the MIT License (see `LICENSE`).

This project does not distribute the following third-party software. They are
installed separately by the user, and this project only interoperates with them.

## UE4SS

The in-game adapter is a UE4SS C++ mod. It is built against the public UE4SS
3.0.1 headers and the `UE4SS.dll` import library generated from the user's
installed copy. UE4SS is not bundled in this repository or in the release
archive.

- Project: https://github.com/UE4SS-RE/RE-UE4SS
- License: MIT (see the UE4SS repository for the current copyright notice)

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
