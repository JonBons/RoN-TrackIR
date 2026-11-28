#pragma once

#include <string>

namespace trackir
{
    struct RotationConfig
    {
        bool enabled = true;

        double yawSensitivity = 1.0;
        double pitchSensitivity = 1.0;
        double rollSensitivity = 1.0;

        double maxYaw = 90.0;
        double maxPitch = 60.0;
        double maxRoll = 30.0;
    };

    struct TranslationConfig
    {
        bool enabled = true;

        double xSensitivity = 1.0;
        double ySensitivity = 1.0;
        double zSensitivity = 1.0;

        double maxX = 5.0; // cm
        double maxY = 5.0; // cm
        double maxZ = 3.0; // cm
    };

    struct FilteringConfig
    {
        bool enabled = true;

        // 0 = no smoothing. Higher values retain more of the previous sample.
        // Clamped to [0, 0.95].
        double smoothing = 0.0;

        double deadZoneDeg = 0.0;
        double deadZoneCm = 0.0;

        // Maximum change per second. Guards against TrackIR spikes and keeps
        // motion blur sane. 0 disables the limit.
        double maxAngularRateDegPerSec = 900.0;
        double maxTranslationRateCmPerSec = 80.0;

        // A single frame that jumps farther than this is treated as an outlier
        // (typical of TrackIR losing the clip at extreme angles) and ignored for
        // up to maxRejectFrames frames. 0 disables spike rejection.
        double maxAngularJumpDeg = 45.0;
        double maxTranslationJumpCm = 10.0;
        int maxRejectFrames = 8;
    };

    struct TrackingConfig
    {
        bool enabled = true;
        std::string provider = "NaturalPoint";

        // Polling cadence of the engine pump thread.
        int pollRateHz = 240;

        RotationConfig rotation{};
        TranslationConfig translation{};
        FilteringConfig filtering{};

        bool recenterOnStart = true;
        bool recenterHardware = false; // also call NP_ReCenter on recenter
        std::string recenterKey = "F12";

        // How long to keep the last pose after the last frame, then how long to
        // fade it to neutral before declaring the tracking stale.
        int holdMs = 150;
        int decayMs = 250;

        struct DiagnosticsConfig
        {
            bool enabled = false;
            std::string logLevel = "Info";
        } diagnostics{};
    };

    TrackingConfig DefaultConfig();
}
