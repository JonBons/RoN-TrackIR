#pragma once

#include "trackir/TrackingConfig.h"
#include "trackir/TrackingTypes.h"

namespace trackir
{
    // Converts raw TrackIR samples into a calibrated, sensitivity-scaled,
    // dead-zoned, clamped and smoothed pose. Engine-agnostic and deterministic,
    // which makes it directly testable without hardware.
    class PoseProcessor
    {
    public:
        explicit PoseProcessor(const TrackingConfig& config = DefaultConfig());

        void SetConfig(const TrackingConfig& config);

        // Records the current raw pose as the neutral reference. The next
        // processed pose will be zero for the same head position.
        void Recenter(const RawSample& raw);

        // Clears calibration and filter state.
        void Reset();

        bool HasCalibration() const noexcept { return hasCalibration_; }

        // dtSeconds is used for frame-rate independent smoothing.
        Pose Process(const RawSample& raw, double dtSeconds);

        const Pose& Current() const noexcept { return current_; }

    private:
        TrackingConfig config_{};
        Pose offset_{};
        Pose current_{};
        Pose lastRawPose_{};
        Pose candidateRaw_{};
        bool hasCalibration_ = false;
        bool hasRawPose_ = false;
        int candidateFrames_ = 0;
    };
}
