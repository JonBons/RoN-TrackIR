#pragma once

#include <string>

#include "trackir/TrackingTypes.h"

namespace trackir
{
    // Abstraction over a tracking source. Implementations must be usable from a
    // single polling thread; the engine serialises all calls.
    class ITrackingProvider
    {
    public:
        virtual ~ITrackingProvider() = default;

        virtual bool Initialize() = 0;
        virtual void Shutdown() = 0;

        virtual bool IsConnected() const = 0;

        // Returns true only when a new frame was produced. On true, `out` is
        // fully populated. On false, `out` is untouched.
        virtual bool Poll(RawSample& out) = 0;

        // Hardware recenter, if the provider supports it.
        virtual bool Recenter() = 0;

        virtual std::string Version() const = 0;
        virtual std::string LastError() const = 0;
    };
}
