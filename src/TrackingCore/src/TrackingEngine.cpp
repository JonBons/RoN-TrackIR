#include "trackir/TrackingEngine.h"

#include <algorithm>
#include <chrono>

#include "trackir/NPClientProvider.h"

namespace trackir
{
    TrackingEngine::TrackingEngine(const TrackingConfig& config)
        : TrackingEngine(config, std::make_unique<NPClientProvider>())
    {
    }

    TrackingEngine::TrackingEngine(const TrackingConfig& config, std::unique_ptr<ITrackingProvider> provider)
        : config_(config)
        , provider_(std::move(provider))
        , processor_(config)
    {
    }

    TrackingEngine::~TrackingEngine()
    {
        Shutdown();
    }

    bool TrackingEngine::Initialize()
    {
        if (!config_.enabled)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.state = TrackingState::Disabled;
            snapshot_.connected = false;
            return true;
        }

        if (!provider_)
        {
            lastError_ = "no tracking provider configured";
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.state = TrackingState::Error;
            return false;
        }

        if (!provider_->Initialize())
        {
            lastError_ = provider_->LastError();
            if (lastError_.empty())
            {
                lastError_ = "tracking provider failed to initialise";
            }

            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.state = TrackingState::Error;
            snapshot_.connected = false;
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.state = TrackingState::NoData;
            snapshot_.connected = provider_->IsConnected();
        }

        initialized_ = true;
        lastUpdateTime_ = std::chrono::steady_clock::now();
        return true;
    }

    void TrackingEngine::Shutdown()
    {
        Stop();

        if (provider_ && initialized_)
        {
            provider_->Shutdown();
        }

        initialized_ = false;
        hasFrame_ = false;

        std::lock_guard<std::mutex> lock(mutex_);
        snapshot_ = Snapshot{};
    }

    void TrackingEngine::Start()
    {
        if (!initialized_ || running_.load(std::memory_order_acquire))
        {
            return;
        }

        running_.store(true, std::memory_order_release);
        pumpThread_ = std::jthread([this](std::stop_token stopToken) { Pump(stopToken); });
    }

    void TrackingEngine::Stop()
    {
        if (!running_.exchange(false, std::memory_order_acq_rel))
        {
            if (pumpThread_.joinable())
            {
                pumpThread_.request_stop();
                pumpThread_.join();
            }
            return;
        }

        pumpThread_.request_stop();
        if (pumpThread_.joinable())
        {
            pumpThread_.join();
        }
    }

    void TrackingEngine::Recenter()
    {
        if (!initialized_)
        {
            return;
        }
        recenterRequested_.store(true, std::memory_order_release);
    }

    Snapshot TrackingEngine::GetSnapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return snapshot_;
    }

    void TrackingEngine::UpdateOnce()
    {
        if (!initialized_ || !provider_)
        {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        double dtSeconds = 0.0;
        if (hasFrame_)
        {
            dtSeconds = std::chrono::duration<double>(now - lastUpdateTime_).count();
        }
        lastUpdateTime_ = now;

        if (recenterRequested_.exchange(false, std::memory_order_acq_rel))
        {
            pendingRecenter_ = true;
            if (config_.recenterHardware)
            {
                provider_->Recenter();
            }
        }

        RawSample raw{};
        const bool fresh = provider_->Poll(raw);

        std::lock_guard<std::mutex> lock(mutex_);

        if (fresh)
        {
            const bool needsCalibration = pendingRecenter_ || (config_.recenterOnStart && !hasFrame_);
            if (needsCalibration)
            {
                processor_.Recenter(raw);
                pendingRecenter_ = false;
            }
            else
            {
                processor_.Process(raw, dtSeconds);
            }

            lastGoodPose_ = processor_.Current();
            lastFrameTime_ = raw.timestamp;
            hasFrame_ = true;

            snapshot_.pose = raw.paused ? Pose{} : lastGoodPose_;
            snapshot_.state = raw.paused ? TrackingState::Paused : TrackingState::Tracking;
            snapshot_.frame = raw.frameSignature;
            snapshot_.timestamp = raw.timestamp;
            snapshot_.connected = provider_->IsConnected();
            return;
        }

        if (!hasFrame_)
        {
            snapshot_.state = TrackingState::NoData;
            snapshot_.connected = provider_->IsConnected();
            return;
        }

        const double ageSeconds = std::chrono::duration<double>(now - lastFrameTime_).count();
        const double holdSeconds = static_cast<double>(config_.holdMs) / 1000.0;
        const double decaySeconds = static_cast<double>(config_.decayMs) / 1000.0;

        if (ageSeconds <= holdSeconds)
        {
            snapshot_.state = TrackingState::Tracking;
            snapshot_.connected = provider_->IsConnected();
            return;
        }

        snapshot_.state = TrackingState::Stale;
        snapshot_.connected = provider_->IsConnected();

        if (decaySeconds <= 0.0 || ageSeconds >= holdSeconds + decaySeconds)
        {
            snapshot_.pose = Pose{};
            return;
        }

        const double remaining = 1.0 - (ageSeconds - holdSeconds) / decaySeconds;
        const double factor = std::clamp(remaining, 0.0, 1.0);

        snapshot_.pose.yawDeg = lastGoodPose_.yawDeg * factor;
        snapshot_.pose.pitchDeg = lastGoodPose_.pitchDeg * factor;
        snapshot_.pose.rollDeg = lastGoodPose_.rollDeg * factor;
        snapshot_.pose.xCm = lastGoodPose_.xCm * factor;
        snapshot_.pose.yCm = lastGoodPose_.yCm * factor;
        snapshot_.pose.zCm = lastGoodPose_.zCm * factor;
    }

    void TrackingEngine::Pump(std::stop_token stopToken)
    {
        const int rate = std::clamp(config_.pollRateHz, 30, 1000);
        const auto interval = std::chrono::microseconds(1000000 / rate);
        auto next = std::chrono::steady_clock::now();

        while (!stopToken.stop_requested() && running_.load(std::memory_order_acquire))
        {
            UpdateOnce();

            next += interval;
            const auto now = std::chrono::steady_clock::now();
            if (now > next + std::chrono::seconds(1))
            {
                // Recover from a long stall without a catch-up burst.
                next = now;
            }

            std::this_thread::sleep_until(next);
        }
    }
}
