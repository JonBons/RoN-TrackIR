#include "trackir/ConfigFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace trackir
{
    namespace
    {
        std::string Trim(std::string value)
        {
            const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
            value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
            value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
            return value;
        }

        std::string Lower(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return value;
        }

        bool ParseBool(const std::string& raw, bool& out)
        {
            const std::string value = Lower(Trim(raw));
            if (value == "true" || value == "1" || value == "yes" || value == "on")
            {
                out = true;
                return true;
            }
            if (value == "false" || value == "0" || value == "no" || value == "off")
            {
                out = false;
                return true;
            }
            return false;
        }

        bool ParseDouble(const std::string& raw, double& out)
        {
            const std::string value = Trim(raw);
            if (value.empty())
            {
                return false;
            }

            try
            {
                std::size_t consumed = 0;
                const double parsed = std::stod(value, &consumed);
                if (consumed != value.size() || !std::isfinite(parsed))
                {
                    return false;
                }
                out = parsed;
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        bool ParseInt(const std::string& raw, int& out)
        {
            const std::string value = Trim(raw);
            if (value.empty())
            {
                return false;
            }

            try
            {
                std::size_t consumed = 0;
                const long parsed = std::stol(value, &consumed);
                if (consumed != value.size())
                {
                    return false;
                }
                out = static_cast<int>(parsed);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        void WarnInvalid(std::vector<std::string>& warnings, const std::string& key, const std::string& raw)
        {
            warnings.push_back("invalid value for '" + key + "': '" + raw + "' (ignored)");
        }

        double ClampWarn(std::vector<std::string>& warnings, const std::string& key, double value,
            double low, double high)
        {
            if (value < low || value > high)
            {
                const double clamped = std::clamp(value, low, high);
                std::ostringstream message;
                message << "value for '" << key << "' clamped from " << value << " to " << clamped;
                warnings.push_back(message.str());
                return clamped;
            }
            return value;
        }

        int ClampWarn(std::vector<std::string>& warnings, const std::string& key, int value, int low, int high)
        {
            if (value < low || value > high)
            {
                const int clamped = std::clamp(value, low, high);
                std::ostringstream message;
                message << "value for '" << key << "' clamped from " << value << " to " << clamped;
                warnings.push_back(message.str());
                return clamped;
            }
            return value;
        }
    }

    TrackingConfig DefaultConfig()
    {
        return TrackingConfig{};
    }

    ConfigLoadResult LoadConfig(const std::string& path)
    {
        ConfigLoadResult result{};
        result.config = DefaultConfig();

        std::ifstream file(path);
        if (!file)
        {
            result.warnings.push_back("configuration file not found: " + path + " (using defaults)");
            return result;
        }

        result.fileFound = true;

        std::string section;
        std::string line;
        bool firstLine = true;

        while (std::getline(file, line))
        {
            if (firstLine && line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF)
            {
                line.erase(0, 3);
            }
            firstLine = false;

            const std::size_t comment = line.find_first_of(";#");
            if (comment != std::string::npos)
            {
                line.erase(comment);
            }

            line = Trim(line);
            if (line.empty())
            {
                continue;
            }

            if (line.front() == '[' && line.back() == ']')
            {
                section = Lower(Trim(line.substr(1, line.size() - 2)));
                continue;
            }

            const std::size_t equals = line.find('=');
            if (equals == std::string::npos)
            {
                result.warnings.push_back("ignoring malformed line: " + line);
                continue;
            }

            const std::string key = Lower(Trim(line.substr(0, equals)));
            const std::string value = Trim(line.substr(equals + 1));
            const std::string full = section.empty() ? key : section + "." + key;

            auto& config = result.config;

            if (full == "general.enabled")
            {
                if (!ParseBool(value, config.enabled))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "general.provider")
            {
                config.provider = value;
            }
            else if (full == "general.pollratehz")
            {
                int parsed = config.pollRateHz;
                if (!ParseInt(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.pollRateHz = ClampWarn(result.warnings, full, parsed, 30, 1000);
                }
            }
            else if (full == "general.holdms")
            {
                int parsed = config.holdMs;
                if (!ParseInt(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.holdMs = ClampWarn(result.warnings, full, parsed, 0, 2000);
                }
            }
            else if (full == "general.decayms")
            {
                int parsed = config.decayMs;
                if (!ParseInt(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.decayMs = ClampWarn(result.warnings, full, parsed, 0, 2000);
                }
            }
            else if (full == "rotation.enabled")
            {
                if (!ParseBool(value, config.rotation.enabled))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "rotation.yawsensitivity")
            {
                double parsed = config.rotation.yawSensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.yawSensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "rotation.pitchsensitivity")
            {
                double parsed = config.rotation.pitchSensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.pitchSensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "rotation.rollsensitivity")
            {
                double parsed = config.rotation.rollSensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.rollSensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "rotation.maxyaw")
            {
                double parsed = config.rotation.maxYaw;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.maxYaw = ClampWarn(result.warnings, full, parsed, 0.0, 180.0);
                }
            }
            else if (full == "rotation.maxpitch")
            {
                double parsed = config.rotation.maxPitch;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.maxPitch = ClampWarn(result.warnings, full, parsed, 0.0, 180.0);
                }
            }

            else if (full == "rotation.maxroll")
            {
                double parsed = config.rotation.maxRoll;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.rotation.maxRoll = ClampWarn(result.warnings, full, parsed, 0.0, 180.0);
                }
            }
            else if (full == "translation.enabled")
            {
                if (!ParseBool(value, config.translation.enabled))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "translation.xsensitivity")
            {
                double parsed = config.translation.xSensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.xSensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "translation.ysensitivity")
            {
                double parsed = config.translation.ySensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.ySensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "translation.zsensitivity")
            {
                double parsed = config.translation.zSensitivity;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.zSensitivity = ClampWarn(result.warnings, full, parsed, 0.0, 5.0);
                }
            }
            else if (full == "translation.maxx")
            {
                double parsed = config.translation.maxX;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.maxX = ClampWarn(result.warnings, full, parsed, 0.0, 100.0);
                }
            }
            else if (full == "translation.maxy")
            {
                double parsed = config.translation.maxY;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.maxY = ClampWarn(result.warnings, full, parsed, 0.0, 100.0);
                }
            }
            else if (full == "translation.maxz")
            {
                double parsed = config.translation.maxZ;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.translation.maxZ = ClampWarn(result.warnings, full, parsed, 0.0, 100.0);
                }
            }
            else if (full == "filtering.enabled")
            {
                if (!ParseBool(value, config.filtering.enabled))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "filtering.smoothing")
            {
                double parsed = config.filtering.smoothing;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.smoothing = ClampWarn(result.warnings, full, parsed, 0.0, 0.95);
                }
            }
            else if (full == "filtering.deadzonedeg")
            {
                double parsed = config.filtering.deadZoneDeg;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.deadZoneDeg = ClampWarn(result.warnings, full, parsed, 0.0, 45.0);
                }
            }
            else if (full == "filtering.deadzonecm")
            {
                double parsed = config.filtering.deadZoneCm;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.deadZoneCm = ClampWarn(result.warnings, full, parsed, 0.0, 50.0);
                }
            }
            else if (full == "filtering.maxangularratedegpersec")
            {
                double parsed = config.filtering.maxAngularRateDegPerSec;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.maxAngularRateDegPerSec = ClampWarn(result.warnings, full, parsed, 0.0, 3600.0);
                }
            }
            else if (full == "filtering.maxtranslationratecmpersec")
            {
                double parsed = config.filtering.maxTranslationRateCmPerSec;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.maxTranslationRateCmPerSec = ClampWarn(result.warnings, full, parsed, 0.0, 500.0);
                }
            }
            else if (full == "filtering.maxangularjumpdeg")
            {
                double parsed = config.filtering.maxAngularJumpDeg;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.maxAngularJumpDeg = ClampWarn(result.warnings, full, parsed, 0.0, 180.0);
                }
            }
            else if (full == "filtering.maxtranslationjumpcm")
            {
                double parsed = config.filtering.maxTranslationJumpCm;
                if (!ParseDouble(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.maxTranslationJumpCm = ClampWarn(result.warnings, full, parsed, 0.0, 100.0);
                }
            }
            else if (full == "filtering.maxrejectframes")
            {
                int parsed = config.filtering.maxRejectFrames;
                if (!ParseInt(value, parsed))
                {
                    WarnInvalid(result.warnings, full, value);
                }
                else
                {
                    config.filtering.maxRejectFrames = ClampWarn(result.warnings, full, parsed, 0, 120);
                }
            }
            else if (full == "calibration.recenteronstart")
            {
                if (!ParseBool(value, config.recenterOnStart))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "calibration.recenterhardware")
            {
                if (!ParseBool(value, config.recenterHardware))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "calibration.recenterkey")
            {
                config.recenterKey = value;
            }
            else if (full == "diagnostics.enabled")
            {
                if (!ParseBool(value, config.diagnostics.enabled))
                {
                    WarnInvalid(result.warnings, full, value);
                }
            }
            else if (full == "diagnostics.loglevel")
            {
                config.diagnostics.logLevel = value;
            }
            else
            {
                result.warnings.push_back("unknown setting ignored: " + full);
            }
        }

        return result;
    }

    bool WriteDefaultConfig(const std::string& path, std::string& error)
    {
        std::ofstream file(path);
        if (!file)
        {
            error = "could not open '" + path + "' for writing";
            return false;
        }

        file << "; Ready or Not TrackIR - TrackingCore configuration\n"
             << "; Values are validated and clamped on load.\n\n"
             << "[General]\n"
             << "Enabled=true\n"
             << "Provider=NaturalPoint\n"
             << "PollRateHz=240\n"
             << "HoldMs=150\n"
             << "DecayMs=250\n\n"
             << "[Rotation]\n"
             << "Enabled=true\n"
             << "YawSensitivity=1.0\n"
             << "PitchSensitivity=1.0\n"
             << "RollSensitivity=1.0\n"
             << "MaxYaw=90\n"
             << "MaxPitch=60\n"
             << "MaxRoll=30\n\n"
             << "[Translation]\n"
             << "Enabled=true\n"
             << "XSensitivity=1.0\n"
             << "YSensitivity=1.0\n"
             << "ZSensitivity=1.0\n"
             << "MaxX=5\n"
             << "MaxY=5\n"
             << "MaxZ=3\n\n"
             << "[Filtering]\n"
             << "Enabled=true\n"
             << "Smoothing=0.3\n"
             << "DeadZoneDeg=0.5\n"
             << "DeadZoneCm=0.2\n"
             << "MaxAngularRateDegPerSec=900\n"
             << "MaxTranslationRateCmPerSec=80\n"
             << "MaxAngularJumpDeg=45\n"
             << "MaxTranslationJumpCm=10\n"
             << "MaxRejectFrames=8\n\n"
             << "[Calibration]\n"
             << "RecenterOnStart=true\n"
             << "RecenterHardware=false\n"
             << "RecenterKey=F12\n\n"
             << "[Diagnostics]\n"
             << "Enabled=false\n"
             << "LogLevel=Info\n";

        if (!file.flush())
        {
            error = "failed while writing '" + path + "'";
            return false;
        }

        return true;
    }
}
