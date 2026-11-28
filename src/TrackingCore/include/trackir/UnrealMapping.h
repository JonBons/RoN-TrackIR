#pragma once

#include "trackir/TrackingTypes.h"

namespace trackir
{
    // Conversion from TrackIR's hybrid left-handed basis to Unreal's
    // left-handed basis (X forward, Y right, Z up).
    //
    // TrackIR: +X left, +Y up, +Z back; +yaw left, +pitch down, +roll left.
    // Unreal:  +X forward, +Y right, +Z up; +yaw right, +pitch up, +roll right.
    //
    // Rotation signs are confirmed in-game (2026-11-28); the adapter applies
    // the same signs directly. Translation remains experimental.
    struct UnrealOffset
    {
        double yawDeg = 0.0;
        double pitchDeg = 0.0;
        double rollDeg = 0.0;

        double forwardCm = 0.0;
        double rightCm = 0.0;
        double upCm = 0.0;
    };

    inline UnrealOffset ToUnrealOffset(const Pose& pose) noexcept
    {
        UnrealOffset out{};
        out.yawDeg = -pose.yawDeg;
        out.pitchDeg = -pose.pitchDeg;
        out.rollDeg = -pose.rollDeg;

        out.forwardCm = -pose.zCm; // +Z is back
        out.rightCm = -pose.xCm;   // +X is left
        out.upCm = pose.yCm;
        return out;
    }
}
