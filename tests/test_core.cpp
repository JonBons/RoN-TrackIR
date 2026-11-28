#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "trackir/ConfigFile.h"
#include "trackir/PoseProcessor.h"
#include "trackir/TrackingEngine.h"
#include "trackir/UnrealMapping.h"

namespace
{
    int g_failures = 0;

    void Check(bool condition, const char* expression, const char* file, int line)
    {
        if (!condition)
        {
            ++g_failures;
            std::cerr << file << ":" << line << ": CHECK failed: " << expression << "\n";
        }
    }

    void CheckNear(double actual, double expected, double epsilon, const char* expression, const char* file, int line)
    {
        if (std::abs(actual - expected) > epsilon)
        {
            ++g_failures;
            std::cerr << file << ":" << line << ": CHECK_NEAR failed: " << expression
                      << " (actual " << actual << ", expected " << expected << ")\n";
        }
    }

#define CHECK(expr) Check((expr), #expr, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, epsilon) CheckNear((actual), (expected), (epsilon), #actual, __FILE__, __LINE__)

    constexpr double kUnitsPerDegree = trackir::kTirMaxValue / trackir::kTirMaxRotationDeg;
    constexpr double kUnitsPerCm = trackir::kTirMaxValue / trackir::kTirMaxTranslationCm;

    trackir::RawSample SampleDegrees(double yawDeg, double pitchDeg = 0.0, double rollDeg = 0.0)
    {
        trackir::RawSample sample{};
        sample.yaw = static_cast<float>(yawDeg * kUnitsPerDegree);
        sample.pitch = static_cast<float>(pitchDeg * kUnitsPerDegree);
        sample.roll = static_cast<float>(rollDeg * kUnitsPerDegree);
        sample.timestamp = std::chrono::steady_clock::now();
        return sample;
    }

    trackir::RawSample SampleCm(double x, double y, double z)
    {
        trackir::RawSample sample{};
        sample.x = static_cast<float>(x * kUnitsPerCm);
        sample.y = static_cast<float>(y * kUnitsPerCm);
        sample.z = static_cast<float>(z * kUnitsPerCm);
        sample.timestamp = std::chrono::steady_clock::now();
        return sample;
    }

    void TestDefaults()
    {
        const trackir::TrackingConfig config = trackir::DefaultConfig();
        CHECK(config.enabled);
        CHECK(config.provider == "NaturalPoint");
        CHECK(config.pollRateHz == 240);
        CHECK(config.rotation.enabled);
        CHECK_NEAR(config.rotation.maxYaw, 90.0, 1e-9);
        CHECK_NEAR(config.rotation.maxPitch, 60.0, 1e-9);
        CHECK_NEAR(config.rotation.maxRoll, 30.0, 1e-9);
        CHECK_NEAR(config.translation.maxX, 5.0, 1e-9);
        CHECK_NEAR(config.filtering.maxAngularRateDegPerSec, 900.0, 1e-9);
        CHECK_NEAR(config.filtering.maxTranslationRateCmPerSec, 80.0, 1e-9);
        CHECK_NEAR(config.filtering.maxAngularJumpDeg, 45.0, 1e-9);
        CHECK(config.filtering.maxRejectFrames == 8);
        CHECK(config.recenterOnStart);
        CHECK(!config.recenterHardware);
    }

    void TestConfigRoundTrip()
    {
        const std::string path = "trackir_test_config.ini";

        std::string error;
        CHECK(trackir::WriteDefaultConfig(path, error));

        const trackir::ConfigLoadResult loaded = trackir::LoadConfig(path);
        CHECK(loaded.fileFound);
        CHECK(loaded.warnings.empty());
        CHECK_NEAR(loaded.config.rotation.maxYaw, 90.0, 1e-9);
        CHECK_NEAR(loaded.config.translation.maxZ, 3.0, 1e-9);

        std::remove(path.c_str());
    }

    void TestConfigValidation()
    {
        const std::string path = "trackir_test_invalid.ini";
        {
            std::ofstream file(path);
            CHECK(file.good());
            file <<
                "[General]\n"
                "PollRateHz=99999\n"
                "UnknownKey=1\n"
                "[Rotation]\n"
                "MaxYaw=abc\n"
                "MaxPitch=500\n"
                "[Filtering]\n"
                "Smoothing=2.0\n";
        }

        const trackir::ConfigLoadResult loaded = trackir::LoadConfig(path);
        CHECK(loaded.fileFound);
        CHECK(!loaded.warnings.empty());
        CHECK(loaded.config.pollRateHz == 1000);
        CHECK_NEAR(loaded.config.rotation.maxYaw, 90.0, 1e-9); // invalid -> unchanged
        CHECK_NEAR(loaded.config.rotation.maxPitch, 180.0, 1e-9);
        CHECK_NEAR(loaded.config.filtering.smoothing, 0.95, 1e-9);

        std::remove(path.c_str());
    }

    void TestMissingConfig()
    {
        const trackir::ConfigLoadResult loaded = trackir::LoadConfig("does_not_exist_trackir.ini");
        CHECK(!loaded.fileFound);
        CHECK(!loaded.warnings.empty());
        CHECK_NEAR(loaded.config.rotation.maxYaw, 90.0, 1e-9);
    }

    void TestConversions()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.rotation.maxYaw = 180.0;
        trackir::PoseProcessor processor(config);

        const trackir::Pose pose = processor.Process(SampleDegrees(90.0, -45.0, 30.0), 0.0);
        CHECK_NEAR(pose.yawDeg, 90.0, 1e-4);
        CHECK_NEAR(pose.pitchDeg, -45.0, 1e-4);
        CHECK_NEAR(pose.rollDeg, 30.0, 1e-4);
    }

    void TestRecenter()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        trackir::PoseProcessor processor(config);

        processor.Recenter(SampleDegrees(20.0, -5.0));
        CHECK(processor.HasCalibration());

        const trackir::Pose same = processor.Process(SampleDegrees(20.0, -5.0), 1.0 / 60.0);
        CHECK_NEAR(same.yawDeg, 0.0, 1e-4);
        CHECK_NEAR(same.pitchDeg, 0.0, 1e-4);

        const trackir::Pose moved = processor.Process(SampleDegrees(30.0, -5.0), 1.0 / 60.0);
        CHECK_NEAR(moved.yawDeg, 10.0, 1e-4);
    }

    void TestRecenteredYawDoesNotWrap()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.rotation.maxYaw = 90.0;
        trackir::PoseProcessor processor(config);

        // Neutral was captured while looking 90 degrees left. Turning 185
        // degrees relative to that neutral must clamp to the right limit, not
        // wrap to the left limit.
        processor.Recenter(SampleDegrees(-90.0));
        const trackir::Pose right = processor.Process(SampleDegrees(95.0), 0.0);
        CHECK_NEAR(right.yawDeg, 90.0, 1e-4);

        processor.Recenter(SampleDegrees(90.0));
        const trackir::Pose left = processor.Process(SampleDegrees(-95.0), 0.0);
        CHECK_NEAR(left.yawDeg, -90.0, 1e-4);
    }

    void TestDeadZone()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.filtering.deadZoneDeg = 3.0;
        trackir::PoseProcessor processor(config);

        const trackir::Pose inside = processor.Process(SampleDegrees(2.0), 0.0);
        CHECK_NEAR(inside.yawDeg, 0.0, 1e-6);

        const trackir::Pose outside = processor.Process(SampleDegrees(5.0), 0.0);
        CHECK_NEAR(outside.yawDeg, 2.0, 1e-4);
    }

    void TestSensitivityAndClamp()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.rotation.yawSensitivity = 2.0;
        config.rotation.maxYaw = 90.0;
        trackir::PoseProcessor processor(config);

        const trackir::Pose pose = processor.Process(SampleDegrees(100.0), 0.0);
        CHECK_NEAR(pose.yawDeg, 90.0, 1e-6);
    }

    void TestTranslationClamp()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.translation.maxX = 5.0;
        trackir::PoseProcessor processor(config);

        const trackir::Pose pose = processor.Process(SampleCm(40.0, -40.0, 0.0), 0.0);
        CHECK_NEAR(pose.xCm, 5.0, 1e-6);
        CHECK_NEAR(pose.yCm, -5.0, 1e-6);
    }

    void TestDisabledAxes()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.rotation.enabled = false;
        config.translation.enabled = false;
        trackir::PoseProcessor processor(config);

        const trackir::Pose pose = processor.Process(SampleDegrees(30.0), 0.0);
        CHECK_NEAR(pose.yawDeg, 0.0, 1e-9);
        CHECK_NEAR(pose.xCm, 0.0, 1e-9);
    }

    void TestSmoothing()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.filtering.smoothing = 0.5;
        trackir::PoseProcessor processor(config);

        const trackir::Pose first = processor.Process(SampleDegrees(10.0), 1.0 / 60.0);
        CHECK_NEAR(first.yawDeg, 5.0, 1e-4);

        const trackir::Pose second = processor.Process(SampleDegrees(10.0), 1.0 / 60.0);
        CHECK_NEAR(second.yawDeg, 7.5, 1e-4);
    }

    void TestRateLimit()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.filtering.smoothing = 0.0;
        config.filtering.maxAngularRateDegPerSec = 60.0;
        config.filtering.maxTranslationRateCmPerSec = 60.0;
        trackir::PoseProcessor processor(config);

        const trackir::Pose first = processor.Process(SampleDegrees(30.0), 1.0 / 60.0);
        CHECK_NEAR(first.yawDeg, 1.0, 1e-4);

        const trackir::Pose second = processor.Process(SampleDegrees(30.0), 1.0 / 60.0);
        CHECK_NEAR(second.yawDeg, 2.0, 1e-4);

        // dt <= 0 bypasses the slew limit.
        const trackir::Pose immediate = processor.Process(SampleDegrees(30.0), 0.0);
        CHECK_NEAR(immediate.yawDeg, 30.0, 1e-4);
    }

    void TestSpikeRejection()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.filtering.smoothing = 0.0;
        config.filtering.maxAngularJumpDeg = 45.0;
        config.filtering.maxRejectFrames = 3;
        trackir::PoseProcessor processor(config);

        processor.Process(SampleDegrees(0.0), 1.0 / 60.0);

        // A one-frame 120 degree flip is a TrackIR tracking glitch, not motion.
        const trackir::Pose spike = processor.Process(SampleDegrees(120.0), 1.0 / 60.0);
        CHECK_NEAR(spike.yawDeg, 0.0, 1e-6);

        // The next sane sample is accepted.
        const trackir::Pose back = processor.Process(SampleDegrees(5.0), 1.0 / 60.0);
        CHECK_NEAR(back.yawDeg, 5.0, 1e-4);
    }

    void TestAlternatingSpikeRejection()
    {
        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.filtering.smoothing = 0.0;
        config.filtering.maxAngularJumpDeg = 45.0;
        config.filtering.maxRejectFrames = 3;
        trackir::PoseProcessor processor(config);

        processor.Process(SampleDegrees(0.0), 1.0 / 60.0);

        // Alternating +120 / -120 is not stable, so it must never be accepted.
        for (int i = 0; i < 12; ++i)
        {
            const double angle = (i % 2 == 0) ? 120.0 : -120.0;
            const trackir::Pose out = processor.Process(SampleDegrees(angle), 1.0 / 60.0);
            CHECK_NEAR(out.yawDeg, 0.0, 1e-6);
        }
    }

    void TestUnrealMapping()
    {
        trackir::Pose pose{};
        pose.yawDeg = 10.0;   // left
        pose.pitchDeg = 5.0;  // down
        pose.rollDeg = 2.0;   // left
        pose.xCm = 3.0;       // left
        pose.yCm = 4.0;       // up
        pose.zCm = 5.0;       // back

        const trackir::UnrealOffset offset = trackir::ToUnrealOffset(pose);
        CHECK_NEAR(offset.yawDeg, -10.0, 1e-9);
        CHECK_NEAR(offset.pitchDeg, -5.0, 1e-9);
        CHECK_NEAR(offset.rollDeg, -2.0, 1e-9);
        CHECK_NEAR(offset.rightCm, -3.0, 1e-9);
        CHECK_NEAR(offset.upCm, 4.0, 1e-9);
        CHECK_NEAR(offset.forwardCm, -5.0, 1e-9);
    }

    class FakeProvider final : public trackir::ITrackingProvider
    {
    public:
        bool initResult = true;
        bool connected = false;
        bool hasSample = false;
        trackir::RawSample sample{};

        bool Initialize() override
        {
            connected = initResult;
            return initResult;
        }

        void Shutdown() override { connected = false; }

        bool IsConnected() const override { return connected; }

        bool Poll(trackir::RawSample& out) override
        {
            if (!hasSample)
            {
                return false;
            }
            hasSample = false;
            out = sample;
            return true;
        }

        bool Recenter() override { return true; }

        std::string Version() const override { return "fake"; }
        std::string LastError() const override { return initResult ? "" : "fake failure"; }
    };

    void TestEngineTracking()
    {
        auto provider = std::make_unique<FakeProvider>();
        FakeProvider* view = provider.get();
        view->sample = SampleDegrees(10.0);
        view->hasSample = true;

        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.recenterOnStart = false;

        trackir::TrackingEngine engine(config, std::move(provider));
        CHECK(engine.Initialize());
        engine.UpdateOnce();

        const trackir::Snapshot snapshot = engine.GetSnapshot();
        CHECK(snapshot.state == trackir::TrackingState::Tracking);
        CHECK(snapshot.connected);
        CHECK_NEAR(snapshot.pose.yawDeg, 10.0, 1e-4);
    }

    void TestEngineRecenterOnStart()
    {
        auto provider = std::make_unique<FakeProvider>();
        FakeProvider* view = provider.get();
        view->sample = SampleDegrees(25.0);
        view->hasSample = true;

        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.recenterOnStart = true;

        trackir::TrackingEngine engine(config, std::move(provider));
        CHECK(engine.Initialize());
        engine.UpdateOnce();

        const trackir::Snapshot snapshot = engine.GetSnapshot();
        CHECK_NEAR(snapshot.pose.yawDeg, 0.0, 1e-6);
    }

    void TestEngineStale()
    {
        auto provider = std::make_unique<FakeProvider>();
        FakeProvider* view = provider.get();
        view->sample = SampleDegrees(10.0);
        view->sample.timestamp = std::chrono::steady_clock::now() - std::chrono::seconds(2);
        view->hasSample = true;

        trackir::TrackingConfig config = trackir::DefaultConfig();
        config.recenterOnStart = false;
        config.holdMs = 100;
        config.decayMs = 100;

        trackir::TrackingEngine engine(config, std::move(provider));
        CHECK(engine.Initialize());
        engine.UpdateOnce();

        engine.UpdateOnce();
        const trackir::Snapshot snapshot = engine.GetSnapshot();
        CHECK(snapshot.state == trackir::TrackingState::Stale);
        CHECK_NEAR(snapshot.pose.yawDeg, 0.0, 1e-6);
    }

    void TestEngineInitFailure()
    {
        auto provider = std::make_unique<FakeProvider>();
        provider->initResult = false;

        trackir::TrackingEngine engine(trackir::DefaultConfig(), std::move(provider));
        CHECK(!engine.Initialize());
        CHECK(!engine.LastError().empty());
        CHECK(engine.GetSnapshot().state == trackir::TrackingState::Error);
    }
}

int main()
{
    TestDefaults();
    TestConfigRoundTrip();
    TestConfigValidation();
    TestMissingConfig();
    TestConversions();
    TestRecenter();
    TestRecenteredYawDoesNotWrap();
    TestDeadZone();
    TestSensitivityAndClamp();
    TestTranslationClamp();
    TestDisabledAxes();
    TestSmoothing();
    TestRateLimit();
    TestSpikeRejection();
    TestAlternatingSpikeRejection();
    TestUnrealMapping();
    TestEngineTracking();
    TestEngineRecenterOnStart();
    TestEngineStale();
    TestEngineInitFailure();

    if (g_failures != 0)
    {
        std::cerr << g_failures << " check(s) failed\n";
        return 1;
    }

    std::cout << "All TrackingCore checks passed\n";
    return 0;
}
