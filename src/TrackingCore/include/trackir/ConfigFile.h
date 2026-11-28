#pragma once

#include <string>
#include <vector>

#include "trackir/TrackingConfig.h"

namespace trackir
{
    struct ConfigLoadResult
    {
        TrackingConfig config{};
        std::vector<std::string> warnings{};
        bool fileFound = false;
        bool fileValid = true;
    };

    // Loads an INI file. Missing file yields defaults; malformed values are
    // clamped or ignored with a warning. Never throws.
    ConfigLoadResult LoadConfig(const std::string& path);

    // Writes the default configuration. Returns false and fills `error` on failure.
    bool WriteDefaultConfig(const std::string& path, std::string& error);
}
