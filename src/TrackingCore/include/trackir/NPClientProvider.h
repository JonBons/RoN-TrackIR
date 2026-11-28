#pragma once

#include <memory>
#include <string>

#include "trackir/ITrackingProvider.h"

namespace trackir
{
    // NaturalPoint NPClient provider. Loads NPClient64.dll through the registry
    // location written by the TrackIR 5 installer, verifies the SDK signature,
    // registers a window handle and streams six-axis data.
    //
    // The window handle should be set before Initialize(). When unset, the
    // provider falls back to the console window, which is suitable for the
    // diagnostic tool but not for an in-game host.
    class NPClientProvider final : public ITrackingProvider
    {
    public:
        NPClientProvider();
        ~NPClientProvider() override;

        NPClientProvider(const NPClientProvider&) = delete;
        NPClientProvider& operator=(const NPClientProvider&) = delete;

        void SetWindowHandle(void* nativeHandle) noexcept;

        bool Initialize() override;
        void Shutdown() override;

        bool IsConnected() const override;

        bool Poll(RawSample& out) override;

        bool Recenter() override;

        std::string Version() const override;
        std::string LastError() const override;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
