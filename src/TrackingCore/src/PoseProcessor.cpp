#include "trackir/PoseProcessor.h"

#include <algorithm>
#include <cmath>

namespace trackir
{
    namespace
    {
        constexpr double kDegreesPerUnit = kTirMaxRotationDeg / kTirMaxValue;
        constexpr double kCentimetresPerUnit = kTirMaxTranslationCm / kTirMaxValue;

        // Clamp an angle delta without wrapping it. A recenter offset plus a
        // large head turn can exceed 180 degrees; wrapping would send the view
        // to the opposite hard limit.
        double ClampAngleDelta(double value) noexcept
        {
            return std::clamp(value, -180.0, 180.0);
        }

        double ApplyDeadZone(double value, double deadZone) noexcept
        {
            if (deadZone <= 0.0)
            {
                return value;
            }
            if (std::abs(value) <= deadZone)
            {
                return 0.0;
            }
            return value - std::copysign(deadZone, value);
        }

        double ClampAxis(double value, double limit) noexcept
        {
            return std::clamp(value, -limit, limit);
        }

        double MoveTowards(double current, double target, double maxDelta) noexcept
        {
            if (maxDelta <= 0.0)
            {
                return target;
            }

            const double delta = target - current;
            if (delta > maxDelta)
            {
                return current + maxDelta;
            }
            if (delta < -maxDelta)
            {
                return current - maxDelta;
            }
            return target;
        }

        double ToDegrees(float raw) noexcept
        {
            return static_cast<double>(raw) * kDegreesPerUnit;
        }

        double ToCentimetres(float raw) noexcept
        {
            return static_cast<double>(raw) * kCentimetresPerUnit;
        }
    }

    PoseProcessor::PoseProcessor(const TrackingConfig& config)
        : config_(config)
    {
    }

    void PoseProcessor::SetConfig(const TrackingConfig& config)
    {
        config_ = config;
        config_.filtering.smoothing = std::clamp(config_.filtering.smoothing, 0.0, 0.95);
        config_.filtering.deadZoneDeg = std::max(0.0, config_.filtering.deadZoneDeg);
        config_.filtering.deadZoneCm = std::max(0.0, config_.filtering.deadZoneCm);
    }

    void PoseProcessor::Recenter(const RawSample& raw)
    {
        offset_.yawDeg = ToDegrees(raw.yaw);
        offset_.pitchDeg = ToDegrees(raw.pitch);
        offset_.rollDeg = ToDegrees(raw.roll);
        offset_.xCm = ToCentimetres(raw.x);
        offset_.yCm = ToCentimetres(raw.y);
        offset_.zCm = ToCentimetres(raw.z);

        current_ = Pose{};
        lastRawPose_ = Pose{};
        candidateRaw_ = Pose{};
        hasCalibration_ = true;
        hasRawPose_ = false;
        candidateFrames_ = 0;
    }

    void PoseProcessor::Reset()
    {
        offset_ = Pose{};
        current_ = Pose{};
        lastRawPose_ = Pose{};
        candidateRaw_ = Pose{};
        hasCalibration_ = false;
        hasRawPose_ = false;
        candidateFrames_ = 0;
    }

    Pose PoseProcessor::Process(const RawSample& raw, double dtSeconds)
    {
        const auto& rotation = config_.rotation;
        const auto& translation = config_.translation;
        const auto& filtering = config_.filtering;

        Pose rawPose{};

        rawPose.yawDeg = ClampAngleDelta(ToDegrees(raw.yaw) - offset_.yawDeg);
        rawPose.pitchDeg = ClampAngleDelta(ToDegrees(raw.pitch) - offset_.pitchDeg);
        rawPose.rollDeg = ClampAngleDelta(ToDegrees(raw.roll) - offset_.rollDeg);

        rawPose.xCm = ToCentimetres(raw.x) - offset_.xCm;
        rawPose.yCm = ToCentimetres(raw.y) - offset_.yCm;
        rawPose.zCm = ToCentimetres(raw.z) - offset_.zCm;

        if (filtering.enabled && hasRawPose_ && dtSeconds > 0.0)
        {
            bool spike = false;

            if (filtering.maxAngularJumpDeg > 0.0)
            {
                spike = spike || std::abs(rawPose.yawDeg - lastRawPose_.yawDeg) > filtering.maxAngularJumpDeg;
                spike = spike || std::abs(rawPose.pitchDeg - lastRawPose_.pitchDeg) > filtering.maxAngularJumpDeg;
                spike = spike || std::abs(rawPose.rollDeg - lastRawPose_.rollDeg) > filtering.maxAngularJumpDeg;
            }

            if (filtering.maxTranslationJumpCm > 0.0)
            {
                spike = spike || std::abs(rawPose.xCm - lastRawPose_.xCm) > filtering.maxTranslationJumpCm;
                spike = spike || std::abs(rawPose.yCm - lastRawPose_.yCm) > filtering.maxTranslationJumpCm;
                spike = spike || std::abs(rawPose.zCm - lastRawPose_.zCm) > filtering.maxTranslationJumpCm;
            }

            if (spike && filtering.maxRejectFrames > 0)
            {
                const double consistencyDeg = filtering.maxAngularJumpDeg * 0.5;
                const double consistencyCm = filtering.maxTranslationJumpCm * 0.5;

                const bool sameCandidate =
                    candidateFrames_ > 0 &&
                    std::abs(rawPose.yawDeg - candidateRaw_.yawDeg) <= consistencyDeg &&
                    std::abs(rawPose.pitchDeg - candidateRaw_.pitchDeg) <= consistencyDeg &&
                    std::abs(rawPose.rollDeg - candidateRaw_.rollDeg) <= consistencyDeg &&
                    std::abs(rawPose.xCm - candidateRaw_.xCm) <= consistencyCm &&
                    std::abs(rawPose.yCm - candidateRaw_.yCm) <= consistencyCm &&
                    std::abs(rawPose.zCm - candidateRaw_.zCm) <= consistencyCm;

                if (sameCandidate)
                {
                    ++candidateFrames_;
                }
                else
                {
                    candidateRaw_ = rawPose;
                    candidateFrames_ = 1;
                }

                if (candidateFrames_ < filtering.maxRejectFrames)
                {
                    return current_;
                }

                // The new pose has stayed consistent long enough to be real
                // motion rather than a tracking flip.
                candidateFrames_ = 0;
            }
            else
            {
                candidateFrames_ = 0;
            }
        }

        lastRawPose_ = rawPose;
        hasRawPose_ = true;

        Pose target = rawPose;

        if (filtering.enabled)
        {
            target.yawDeg = ApplyDeadZone(target.yawDeg, filtering.deadZoneDeg);
            target.pitchDeg = ApplyDeadZone(target.pitchDeg, filtering.deadZoneDeg);
            target.rollDeg = ApplyDeadZone(target.rollDeg, filtering.deadZoneDeg);

            target.xCm = ApplyDeadZone(target.xCm, filtering.deadZoneCm);
            target.yCm = ApplyDeadZone(target.yCm, filtering.deadZoneCm);
            target.zCm = ApplyDeadZone(target.zCm, filtering.deadZoneCm);
        }

        if (!rotation.enabled)
        {
            target.yawDeg = 0.0;
            target.pitchDeg = 0.0;
            target.rollDeg = 0.0;
        }
        else
        {
            target.yawDeg *= rotation.yawSensitivity;
            target.pitchDeg *= rotation.pitchSensitivity;
            target.rollDeg *= rotation.rollSensitivity;
        }

        if (!translation.enabled)
        {
            target.xCm = 0.0;
            target.yCm = 0.0;
            target.zCm = 0.0;
        }
        else
        {
            target.xCm *= translation.xSensitivity;
            target.yCm *= translation.ySensitivity;
            target.zCm *= translation.zSensitivity;
        }

        target.yawDeg = ClampAxis(target.yawDeg, rotation.maxYaw);
        target.pitchDeg = ClampAxis(target.pitchDeg, rotation.maxPitch);
        target.rollDeg = ClampAxis(target.rollDeg, rotation.maxRoll);

        target.xCm = ClampAxis(target.xCm, translation.maxX);
        target.yCm = ClampAxis(target.yCm, translation.maxY);
        target.zCm = ClampAxis(target.zCm, translation.maxZ);

        if (filtering.enabled && dtSeconds > 0.0)
        {
            // Frame-rate independent slew limit. A single bad TrackIR frame can
            // then move the view by at most one step instead of snapping.
            const double dt = std::clamp(dtSeconds, 0.001, 0.1);
            const double maxAngularStep = filtering.maxAngularRateDegPerSec * dt;
            const double maxTranslationStep = filtering.maxTranslationRateCmPerSec * dt;

            target.yawDeg = MoveTowards(current_.yawDeg, target.yawDeg, maxAngularStep);
            target.pitchDeg = MoveTowards(current_.pitchDeg, target.pitchDeg, maxAngularStep);
            target.rollDeg = MoveTowards(current_.rollDeg, target.rollDeg, maxAngularStep);

            target.xCm = MoveTowards(current_.xCm, target.xCm, maxTranslationStep);
            target.yCm = MoveTowards(current_.yCm, target.yCm, maxTranslationStep);
            target.zCm = MoveTowards(current_.zCm, target.zCm, maxTranslationStep);
        }

        if (filtering.enabled && filtering.smoothing > 0.0)
        {
            // `smoothing` is the fraction of the previous value retained after
            // 1/60 s. Scale it by the real frame time so behaviour is stable at
            // any update rate.
            const double frames = std::max(dtSeconds, 0.0) * 60.0;
            const double alpha = 1.0 - std::pow(filtering.smoothing, frames);

            current_.yawDeg += (target.yawDeg - current_.yawDeg) * alpha;
            current_.pitchDeg += (target.pitchDeg - current_.pitchDeg) * alpha;
            current_.rollDeg += (target.rollDeg - current_.rollDeg) * alpha;
            current_.xCm += (target.xCm - current_.xCm) * alpha;
            current_.yCm += (target.yCm - current_.yCm) * alpha;
            current_.zCm += (target.zCm - current_.zCm) * alpha;
        }
        else
        {
            current_ = target;
        }

        return current_;
    }
}
