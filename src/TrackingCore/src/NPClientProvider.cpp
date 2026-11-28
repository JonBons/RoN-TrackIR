#include "trackir/NPClientProvider.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

namespace trackir
{
    namespace
    {
        // ABI mirror of the NaturalPoint TRACKIRDATA structure.
        // NPClient.h declares it under #pragma pack(1); the layout must match
        // exactly because instances are written by the vendor DLL.
        #pragma pack(push, 1)
        struct NPData
        {
            std::uint16_t status;
            std::uint16_t frameSignature;
            std::uint32_t ioData;

            float roll;
            float pitch;
            float yaw;

            float x;
            float y;
            float z;

            float reserved[9];
        };

        struct NPSignature
        {
            char dllSignature[200];
            char appSignature[200];
        };
        #pragma pack(pop)

        static_assert(sizeof(NPData) == 68, "NPData must match the SDK layout");
        static_assert(sizeof(NPSignature) == 400, "NPSignature must match the SDK layout");

        constexpr std::uint16_t kDeveloperId = 1000; // NaturalPoint test ID

        constexpr int kOk = 0;
        constexpr int kErrNoData = 5;

        constexpr char kExpectedDllSignature[] =
            "precise head tracking\n put your head into the game\n now go look around\n\n Copyright EyeControl Technologies";
        constexpr char kExpectedAppSignature[] =
            "hardware camera\n software processing data\n track user movement\n\n Copyright EyeControl Technologies";

        using PFN_RegisterWindowHandle = int(__stdcall*)(void*);
        using PFN_UnregisterWindowHandle = int(__stdcall*)();
        using PFN_RegisterProgramProfileId = int(__stdcall*)(std::uint16_t);
        using PFN_QueryVersion = int(__stdcall*)(std::uint16_t*);
        using PFN_RequestData = int(__stdcall*)(std::uint16_t);
        using PFN_GetSignature = int(__stdcall*)(NPSignature*);
        using PFN_GetData = int(__stdcall*)(NPData*);
        using PFN_Recenter = int(__stdcall*)();
        using PFN_StartDataTransmission = int(__stdcall*)();
        using PFN_StopDataTransmission = int(__stdcall*)();

        std::wstring RegistryDllPath()
        {
            wchar_t buffer[1024]{};
            DWORD size = static_cast<DWORD>(sizeof(buffer));

            const LSTATUS status = RegGetValueW(
                HKEY_CURRENT_USER,
                L"Software\\NaturalPoint\\NATURALPOINT\\NPClient Location",
                L"Path",
                RRF_RT_REG_SZ,
                nullptr,
                buffer,
                &size);

            if (status != ERROR_SUCCESS)
            {
                return {};
            }

            std::wstring directory(buffer);
            if (directory.empty())
            {
                return {};
            }

            if (directory.back() != L'\\' && directory.back() != L'/')
            {
                directory += L'\\';
            }

            return directory + L"NPClient64.dll";
        }

        std::wstring ProgramFilesDllPath()
        {
            wchar_t buffer[MAX_PATH]{};
            const DWORD length = GetEnvironmentVariableW(L"ProgramFiles(x86)", buffer, MAX_PATH);
            if (length == 0 || length >= MAX_PATH)
            {
                return {};
            }

            std::wstring path(buffer);
            path += L"\\NaturalPoint\\TrackIR5\\NPClient64.dll";
            return path;
        }

        HMODULE LoadNPClient(std::string& error)
        {
            std::array<std::wstring, 3> candidates{
                RegistryDllPath(),
                ProgramFilesDllPath(),
                L"NPClient64.dll",
            };

            for (const auto& candidate : candidates)
            {
                if (candidate.empty())
                {
                    continue;
                }

                HMODULE module = LoadLibraryW(candidate.c_str());
                if (module != nullptr)
                {
                    return module;
                }
            }

            error = "could not load NPClient64.dll (checked registry path, Program Files and search path)";
            return nullptr;
        }

        template <typename T>
        T Resolve(HMODULE module, const char* name, std::string& error)
        {
            const auto address = GetProcAddress(module, name);
            if (address == nullptr)
            {
                error = std::string("NPClient64.dll is missing export ") + name;
                return nullptr;
            }
            return reinterpret_cast<T>(address);
        }

        std::string VersionToString(std::uint16_t version)
        {
            const unsigned major = version >> 8;
            const unsigned minor = version & 0xFF;
            return "TrackIR software " + std::to_string(major) + "." + std::to_string(minor);
        }
    }

    struct NPClientProvider::Impl
    {
        HMODULE module = nullptr;
        void* windowHandle = nullptr;

        bool connected = false;
        bool windowRegistered = false;
        bool transmissionStarted = false;

        std::uint32_t lastFrame = 0;
        std::uint16_t sdkVersion = 0;

        PFN_RegisterWindowHandle registerWindowHandle = nullptr;
        PFN_UnregisterWindowHandle unregisterWindowHandle = nullptr;
        PFN_RegisterProgramProfileId registerProfileId = nullptr;
        PFN_QueryVersion queryVersion = nullptr;
        PFN_RequestData requestData = nullptr;
        PFN_GetSignature getSignature = nullptr;
        PFN_GetData getData = nullptr;
        PFN_Recenter recenter = nullptr;
        PFN_StartDataTransmission startTransmission = nullptr;
        PFN_StopDataTransmission stopTransmission = nullptr;

        std::string version;
        std::string error;
    };

    NPClientProvider::NPClientProvider()
        : impl_(std::make_unique<Impl>())
    {
    }

    NPClientProvider::~NPClientProvider()
    {
        Shutdown();
    }

    void NPClientProvider::SetWindowHandle(void* nativeHandle) noexcept
    {
        impl_->windowHandle = nativeHandle;
    }

    bool NPClientProvider::Initialize()
    {
        if (impl_->connected)
        {
            return true;
        }

        impl_->error.clear();

        impl_->module = LoadNPClient(impl_->error);
        if (impl_->module == nullptr)
        {
            return false;
        }

        auto& impl = *impl_;

        impl.registerWindowHandle = Resolve<PFN_RegisterWindowHandle>(impl.module, "NP_RegisterWindowHandle", impl.error);
        impl.unregisterWindowHandle = Resolve<PFN_UnregisterWindowHandle>(impl.module, "NP_UnregisterWindowHandle", impl.error);
        impl.registerProfileId = Resolve<PFN_RegisterProgramProfileId>(impl.module, "NP_RegisterProgramProfileID", impl.error);
        impl.queryVersion = Resolve<PFN_QueryVersion>(impl.module, "NP_QueryVersion", impl.error);
        impl.requestData = Resolve<PFN_RequestData>(impl.module, "NP_RequestData", impl.error);
        impl.getSignature = Resolve<PFN_GetSignature>(impl.module, "NP_GetSignature", impl.error);
        impl.getData = Resolve<PFN_GetData>(impl.module, "NP_GetData", impl.error);
        impl.recenter = Resolve<PFN_Recenter>(impl.module, "NP_ReCenter", impl.error);
        impl.startTransmission = Resolve<PFN_StartDataTransmission>(impl.module, "NP_StartDataTransmission", impl.error);
        impl.stopTransmission = Resolve<PFN_StopDataTransmission>(impl.module, "NP_StopDataTransmission", impl.error);

        if (!impl.error.empty())
        {
            Shutdown();
            return false;
        }

        if (impl.queryVersion(&impl.sdkVersion) == kOk)
        {
            impl.version = VersionToString(impl.sdkVersion);
        }
        else
        {
            impl.version = "TrackIR software (version query failed)";
        }

        NPSignature signature{};
        if (impl.getSignature(&signature) != kOk ||
            std::strncmp(signature.dllSignature, kExpectedDllSignature, sizeof(signature.dllSignature) - 1) != 0 ||
            std::strncmp(signature.appSignature, kExpectedAppSignature, sizeof(signature.appSignature) - 1) != 0)
        {
            impl.error = "NPClient signature verification failed";
            Shutdown();
            return false;
        }

        void* window = impl.windowHandle;
        if (window == nullptr)
        {
            window = GetConsoleWindow();
        }
        if (window == nullptr)
        {
            window = GetDesktopWindow();
        }

        // Clear any stale registration left by a previous process that did not
        // shut down cleanly.
        if (impl.unregisterWindowHandle != nullptr)
        {
            impl.unregisterWindowHandle();
        }

        if (impl.registerWindowHandle(window) != kOk)
        {
            impl.error = "NP_RegisterWindowHandle failed";
            Shutdown();
            return false;
        }
        impl.windowRegistered = true;

        if (impl.requestData(kAllSixAxes) != kOk)
        {
            impl.error = "NP_RequestData failed";
            Shutdown();
            return false;
        }

        if (impl.registerProfileId(kDeveloperId) != kOk)
        {
            impl.error = "NP_RegisterProgramProfileID failed";
            Shutdown();
            return false;
        }

        if (impl.startTransmission() != kOk)
        {
            impl.error = "NP_StartDataTransmission failed";
            Shutdown();
            return false;
        }
        impl.transmissionStarted = true;

        impl.connected = true;
        return true;
    }

    void NPClientProvider::Shutdown()
    {
        auto& impl = *impl_;

        if (impl.module != nullptr)
        {
            if (impl.transmissionStarted && impl.stopTransmission != nullptr)
            {
                impl.stopTransmission();
            }
            if (impl.windowRegistered && impl.unregisterWindowHandle != nullptr)
            {
                impl.unregisterWindowHandle();
            }
            FreeLibrary(impl.module);
        }

        impl.module = nullptr;
        impl.connected = false;
        impl.windowRegistered = false;
        impl.transmissionStarted = false;
        impl.lastFrame = 0;

        impl.registerWindowHandle = nullptr;
        impl.unregisterWindowHandle = nullptr;
        impl.registerProfileId = nullptr;
        impl.queryVersion = nullptr;
        impl.requestData = nullptr;
        impl.getSignature = nullptr;
        impl.getData = nullptr;
        impl.recenter = nullptr;
        impl.startTransmission = nullptr;
        impl.stopTransmission = nullptr;
    }

    bool NPClientProvider::IsConnected() const
    {
        return impl_->connected;
    }

    bool NPClientProvider::Poll(RawSample& out)
    {
        auto& impl = *impl_;
        if (!impl.connected || impl.getData == nullptr)
        {
            return false;
        }

        NPData data{};
        const int result = impl.getData(&data);

        if (result != kOk)
        {
            if (result != kErrNoData)
            {
                impl.error = "NP_GetData failed with code " + std::to_string(result);
            }
            return false;
        }

        if (data.frameSignature == impl.lastFrame)
        {
            return false;
        }
        impl.lastFrame = data.frameSignature;

        out.status = data.status;
        out.frameSignature = data.frameSignature;
        out.roll = data.roll;
        out.pitch = data.pitch;
        out.yaw = data.yaw;
        out.x = data.x;
        out.y = data.y;
        out.z = data.z;
        out.paused = data.status == kStatusRemoteDisabled;
        out.timestamp = std::chrono::steady_clock::now();
        return true;
    }

    bool NPClientProvider::Recenter()
    {
        auto& impl = *impl_;
        if (!impl.connected || impl.recenter == nullptr)
        {
            return false;
        }
        return impl.recenter() == kOk;
    }

    std::string NPClientProvider::Version() const
    {
        return impl_->version;
    }

    std::string NPClientProvider::LastError() const
    {
        return impl_->error;
    }
}
