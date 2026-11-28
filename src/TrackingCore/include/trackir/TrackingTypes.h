#pragma once

#include <chrono>
#include <cstdint>

namespace trackir
{
    // TrackIR SDK unit constants (see NPClient.h).
    inline constexpr double kTirMaxValue = 16383.0;
    inline constexpr double kTirMaxRotationDeg = 180.0;
    inline constexpr double kTirMaxTranslationCm = 50.0;

    // Native TrackIR data request bit mask.
    enum : std::uint16_t
    {
        kFieldRoll = 1,
        kFieldPitch = 2,
        kFieldYaw = 4,
        kFieldX = 16,
        kFieldY = 32,
        kFieldZ = 64,
        kAllSixAxes = kFieldRoll | kFieldPitch | kFieldYaw | kFieldX | kFieldY | kFieldZ,
    };

    // TrackIR NPStatus values.
    enum : std::uint16_t
    {
        kStatusRemoteActive = 0,   // device ready, data is usable
        kStatusRemoteDisabled = 1, // mouse emulation mode, data is not usable
    };

    // One frame exactly as delivered by the NPClient API.
    //
    // TrackIR uses a hybrid left-handed basis, from the user's point of view:
    //   +X = left, +Y = up, +Z = back
    //   Pitch increases looking down, Yaw increases turning left,
    //   Roll increases tilting left.
    // Rotation units span +-16383 -> +-180 degrees.
    // Translation units span +-16383 -> +-50 cm.
    struct RawSample
    {
        std::uint16_t status = 0;
        std::uint32_t frameSignature = 0;

        float roll = 0.0f;
        float pitch = 0.0f;
        float yaw = 0.0f;

        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        bool paused = false; // true when TrackIR reports mouse-emulation mode

        std::chrono::steady_clock::time_point timestamp{};
    };

    // Calibrated, filtered pose in the same TrackIR axis convention as RawSample,
    // but in degrees and centimetres. Conversion to engine axes belongs to the
    // game adapter.
    struct Pose
    {
        double yawDeg = 0.0;
        double pitchDeg = 0.0;
        double rollDeg = 0.0;

        double xCm = 0.0;
        double yCm = 0.0;
        double zCm = 0.0;
    };

    enum class TrackingState
    {
        Disabled, // feature turned off in configuration
        Error,    // provider failed to initialise
        NoData,   // provider ready but no frame received yet
        Tracking, // fresh data
        Paused,   // TrackIR in mouse-emulation mode
        Stale,    // no fresh frame within hold + decay window
    };

    struct Snapshot
    {
        Pose pose{};
        TrackingState state = TrackingState::NoData;
        bool connected = false;
        std::uint32_t frame = 0;
        std::chrono::steady_clock::time_point timestamp{};
    };

    const char* ToString(TrackingState state) noexcept;
}
