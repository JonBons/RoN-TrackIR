#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "trackir/ITrackingProvider.h"
#include "trackir/PoseProcessor.h"
#include "trackir/TrackingConfig.h"
#include "trackir/TrackingTypes.h"

namespace trackir
{
    // Owns a tracking provider, polls it on a dedicated thread and publishes a
    // processed snapshot. All provider access is serialised on the pump thread.
    class TrackingEngine
    {
    public:
        explicit TrackingEngine(const TrackingConfig& config = DefaultConfig());
        TrackingEngine(const TrackingConfig& config, std::unique_ptr<ITrackingProvider> provider);

        ~TrackingEngine();

        TrackingEngine(const TrackingEngine&) = delete;
        TrackingEngine& operator=(const TrackingEngine&) = delete;

        // Initialises the provider. Returns false when the provider fails; the
        // error is retained and available through LastError().
        bool Initialize();
        void Shutdown();

        void Start();
        void Stop();
        bool IsRunning() const noexcept { return running_.load(std::memory_order_acquire); }

        // Requests a recenter. Applied on the next valid sample.
        void Recenter();

        Snapshot GetSnapshot() const;

        const std::string& LastError() const noexcept { return lastError_; }

        // Runs a single poll/process step. Called by the pump thread; exposed for
        // tests and for hosts that prefer to drive the engine themselves.
        void UpdateOnce();

    private:
        void Pump(std::stop_token stopToken);
        void ApplyStale(double ageSeconds);

        TrackingConfig config_{};
        std::unique_ptr<ITrackingProvider> provider_;

        mutable std::mutex mutex_{};
        PoseProcessor processor_{};
        Snapshot snapshot_{};
        std::chrono::steady_clock::time_point lastFrameTime_{};
        std::chrono::steady_clock::time_point lastUpdateTime_{};

        std::atomic<bool> running_{false};
        std::atomic<bool> recenterRequested_{false};
        std::atomic<bool> hardwareRecenterRequested_{false};
        std::jthread pumpThread_{};
        std::string lastError_{};
        bool initialized_ = false;
        bool hasFrame_ = false;
        bool pendingRecenter_ = false;
        Pose lastGoodPose_{};
    };
}
