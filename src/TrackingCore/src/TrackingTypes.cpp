#include "trackir/TrackingTypes.h"

namespace trackir
{
    const char* ToString(TrackingState state) noexcept
    {
        switch (state)
        {
        case TrackingState::Disabled:
            return "Disabled";
        case TrackingState::Error:
            return "Error";
        case TrackingState::NoData:
            return "NoData";
        case TrackingState::Tracking:
            return "Tracking";
        case TrackingState::Paused:
            return "Paused";
        case TrackingState::Stale:
            return "Stale";
        }
        return "Unknown";
    }
}
