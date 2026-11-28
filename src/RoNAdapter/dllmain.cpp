#include "ue4ss_min.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "trackir/ConfigFile.h"
#include "trackir/NPClientProvider.h"
#include "trackir/TrackingEngine.h"

namespace
{
    using RC::Unreal::FProperty;
    using RC::Unreal::UClass;
    using RC::Unreal::UFunction;
    using RC::Unreal::UObject;
    using RC::Unreal::UObjectBase;

    using Clock = std::chrono::steady_clock;

    struct Rotator
    {
        double Pitch;
        double Yaw;
        double Roll;
    };

    struct Vector
    {
        double X;
        double Y;
        double Z;
    };

    // FCameraFreelookSetting, verified against the v1.5.3 SDK dump:
    // PitchMin, PitchMax, YawMin, YawMax (float, 0x10 total).
    struct CameraFreelookSetting
    {
        float PitchMin;
        float PitchMax;
        float YawMin;
        float YawMax;
    };

    // EPlayerHealthStatus from the v1.5.3 SDK dump.
    enum : std::uint8_t
    {
        HealthHealthy = 0,
        HealthInjured = 1,
        HealthDowned = 2,
        HealthIncapacitated = 3,
        HealthDead = 4,
        HealthArrested = 5,
        HealthNotAvailable = 6,
    };

    constexpr double kMaxCombinedPitch = 85.0;

    std::ofstream g_log;
    std::mutex g_logMutex;

    std::filesystem::path GetModDirectory()
    {
        HMODULE module = nullptr;
        GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&GetModDirectory),
            &module);

        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(module, path, MAX_PATH);
        const std::filesystem::path dllPath(path);
        return dllPath.parent_path().parent_path();
    }

    void Log(const std::string& message)
    {
        // The game thread (camera apply) and the UE4SS thread (poll/refresh)
        // both log, so the stream must be serialised.
        std::lock_guard<std::mutex> lock(g_logMutex);
        if (g_log)
        {
            g_log << message << '\n';
            g_log.flush();
        }
    }

    std::string Narrow(const std::wstring& value)
    {
        std::string result;
        result.reserve(value.size());
        for (const wchar_t c : value)
        {
            result.push_back(c >= 32 && c < 127 ? static_cast<char>(c) : '?');
        }
        return result;
    }

    std::string Lower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value;
    }

    double NormalizeAngle(double value)
    {
        while (value > 180.0)
        {
            value -= 360.0;
        }
        while (value < -180.0)
        {
            value += 360.0;
        }
        return value;
    }

    std::int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now().time_since_epoch()).count();
    }

    bool ReadBoolProperty(UObject* object, FProperty* property)
    {
        if (!object || !property)
        {
            return false;
        }
        if (property->GetElementSize() != 1 || property->GetArrayDim() != 1)
        {
            return false;
        }

        // FBoolProperty layout from UE4SS.log: ByteOffset 0x71, ByteMask 0x72.
        auto* propertyBytes = reinterpret_cast<const std::uint8_t*>(property);
        const std::uint8_t byteOffset = propertyBytes[0x71];
        const std::uint8_t byteMask = propertyBytes[0x72];
        if (byteMask == 0)
        {
            return false;
        }

        auto* valueBytes = reinterpret_cast<std::uint8_t*>(object) + property->GetOffset_Internal();
        return (valueBytes[byteOffset] & byteMask) != 0;
    }

    // Hot-path variants: the reflected property pointer is stable for the
    // object's class, so resolve it once and reuse the offset every frame.
    template <typename T>
    T* PropPtrCached(UObject* object, FProperty*& cache, const wchar_t* name)
    {
        if (!object)
        {
            return nullptr;
        }
        if (!cache)
        {
            cache = object->GetPropertyByNameInChain(name);
        }
        return cache ? cache->ValuePtr<T>(object) : nullptr;
    }

    bool ReadBoolCached(UObject* object, FProperty*& cache, const wchar_t* name)
    {
        if (!object)
        {
            return false;
        }
        if (!cache)
        {
            FProperty* property = object->GetPropertyByNameInChain(name);
            if (property && property->GetElementSize() == 1 && property->GetArrayDim() == 1)
            {
                cache = property;
            }
        }
        return ReadBoolProperty(object, cache);
    }

    bool SameValue(float a, float b)
    {
        return std::abs(a - b) < 0.01f;
    }

    // EPropertyFlags / EFunctionFlags bits used by the netinfo report.
    constexpr std::uint64_t kCpfNet = 0x00000020;
    constexpr std::uint64_t kCpfRepNotify = 0x0000000100000000ULL;
    constexpr std::uint32_t kFuncNet = 0x00000040;
    constexpr std::uint32_t kFuncNetReliable = 0x00000080;
    constexpr std::uint32_t kFuncNetMulticast = 0x00004000;
    constexpr std::uint32_t kFuncNetServer = 0x00200000;
    constexpr std::uint32_t kFuncNetClient = 0x01000000;
    constexpr std::uint32_t kFuncNetValidate = 0x80000000;

    std::string Hex(std::uint64_t value)
    {
        char buffer[32]{};
        std::snprintf(buffer, sizeof(buffer), "0x%llX",
            static_cast<unsigned long long>(value));
        return buffer;
    }

    std::string DescribePropertyNet(FProperty* property)
    {
        if (!property)
        {
            return "missing";
        }
        const std::uint64_t flags = property->GetPropertyFlags();
        std::string result = "flags=" + Hex(flags);
        result += " net=";
        result += (flags & kCpfNet) ? "1" : "0";
        result += " repNotify=";
        result += (flags & kCpfRepNotify) ? "1" : "0";
        result += " repIndex=" + std::to_string(property->GetRepIndex());
        return result;
    }

    std::string DescribeFunctionNet(UFunction* function)
    {
        if (!function)
        {
            return "missing";
        }
        const std::uint32_t flags = function->GetFunctionFlags();
        const char* kind = "local";
        if ((flags & kFuncNetServer) != 0)
        {
            kind = "server";
        }
        else if ((flags & kFuncNetClient) != 0)
        {
            kind = "client";
        }
        else if ((flags & kFuncNetMulticast) != 0)
        {
            kind = "multicast";
        }
        else if ((flags & kFuncNet) != 0)
        {
            kind = "net";
        }

        std::string result = "flags=" + Hex(flags);
        result += " kind=";
        result += kind;
        result += " reliable=";
        result += (flags & kFuncNetReliable) ? "1" : "0";
        result += " validate=";
        result += (flags & kFuncNetValidate) ? "1" : "0";
        return result;
    }

    bool SameLimits(const CameraFreelookSetting& a, const CameraFreelookSetting& b)
    {
        return SameValue(a.PitchMin, b.PitchMin) &&
               SameValue(a.PitchMax, b.PitchMax) &&
               SameValue(a.YawMin, b.YawMin) &&
               SameValue(a.YawMax, b.YawMax);
    }

    bool ValidLimits(const CameraFreelookSetting& limits)
    {
        const auto finite = [](float value) { return std::isfinite(value) && std::abs(value) < 360.0f; };
        return finite(limits.PitchMin) && finite(limits.PitchMax) &&
               finite(limits.YawMin) && finite(limits.YawMax) &&
               limits.PitchMax > limits.PitchMin + 1.0f &&
               limits.YawMax > limits.YawMin + 1.0f;
    }

    UINT VkFromName(const std::string& name)
    {
        const std::string key = Lower(name);
        if (key.empty() || key == "none" || key == "disabled")
        {
            return 0;
        }

        if (key.size() >= 2 && key[0] == 'f')
        {
            int number = 0;
            for (std::size_t i = 1; i < key.size(); ++i)
            {
                if (!std::isdigit(static_cast<unsigned char>(key[i])))
                {
                    number = 0;
                    break;
                }
                number = number * 10 + (key[i] - '0');
            }
            if (number >= 1 && number <= 24)
            {
                return VK_F1 + static_cast<UINT>(number - 1);
            }
        }

        if (key == "middlemouse" || key == "mouse3" || key == "middle") return VK_MBUTTON;
        if (key == "mouse4" || key == "xbutton1") return VK_XBUTTON1;
        if (key == "mouse5" || key == "xbutton2") return VK_XBUTTON2;
        if (key == "home") return VK_HOME;
        if (key == "end") return VK_END;
        if (key == "insert") return VK_INSERT;
        if (key == "delete" || key == "del") return VK_DELETE;
        if (key == "pageup" || key == "pgup") return VK_PRIOR;
        if (key == "pagedown" || key == "pgdn") return VK_NEXT;
        if (key == "pause") return VK_PAUSE;
        if (key == "scrolllock") return VK_SCROLL;
        if (key == "numlock") return VK_NUMLOCK;
        if (key == "capslock") return VK_CAPITAL;
        if (key == "tab") return VK_TAB;
        if (key == "space") return VK_SPACE;
        if (key == "backspace") return VK_BACK;
        return 0;
    }

    struct WindowSearch
    {
        DWORD processId = 0;
        HWND best = nullptr;
        long long bestScore = -1;
        wchar_t bestTitle[256]{};
        wchar_t bestClass[256]{};
    };

    BOOL CALLBACK EnumWindowsProc(HWND window, LPARAM parameter)
    {
        auto* search = reinterpret_cast<WindowSearch*>(parameter);

        DWORD processId = 0;
        GetWindowThreadProcessId(window, &processId);
        if (processId != search->processId || !IsWindowVisible(window))
        {
            return TRUE;
        }

        wchar_t className[256]{};
        GetClassNameW(window, className, 256);

        wchar_t title[256]{};
        GetWindowTextW(window, title, 256);

        const bool unrealWindow = _wcsicmp(className, L"UnrealWindow") == 0;
        if (!unrealWindow && title[0] == L'\0')
        {
            return TRUE;
        }

        RECT rect{};
        GetClientRect(window, &rect);
        long long area = static_cast<long long>(rect.right - rect.left) * (rect.bottom - rect.top);
        if (area <= 0)
        {
            return TRUE;
        }

        // Always prefer the Unreal window over UE4SS's console window.
        const long long score = area + (unrealWindow ? (1LL << 50) : 0);
        if (score > search->bestScore)
        {
            search->bestScore = score;
            search->best = window;
            wcscpy_s(search->bestTitle, title);
            wcscpy_s(search->bestClass, className);
        }

        return TRUE;
    }

    HWND FindGameWindow()
    {
        WindowSearch search{};
        search.processId = GetCurrentProcessId();
        EnumWindows(&EnumWindowsProc, reinterpret_cast<LPARAM>(&search));
        if (search.best)
        {
            Log("game window: '" + Narrow(search.bestTitle) + "' class=" + Narrow(search.bestClass));
        }
        return search.best;
    }

    // Forward declaration for the ProcessEvent thunk registered with UE4SS.
    class RoNTrackIRMod;
    std::atomic<RoNTrackIRMod*> g_modInstance{nullptr};
    void ProcessEventThunk(UObject* context, UFunction* function, void* parms);

    class RoNTrackIRMod final : public RC::CppUserModBase
    {
    public:
        RoNTrackIRMod()
        {
            ModName = STR("RoNTrackIR");
            ModVersion = STR("1.0.0");
            ModDescription = STR("TrackIR 6DOF head tracking for Ready or Not");
            ModAuthors = STR("JonBons");

            g_log.open(GetModDirectory() / "RONTrackIR.log", std::ios::out | std::ios::trunc);
            Log("RoNTrackIR adapter starting");

            const std::filesystem::path configPath = GetModDirectory() / "RONTrackIR.ini";
            const trackir::ConfigLoadResult loaded = trackir::LoadConfig(configPath.string());
            for (const std::string& warning : loaded.warnings)
            {
                Log("config: " + warning);
            }
            config_ = loaded.config;

            recenterKey_ = VkFromName(config_.recenterKey);
            if (!config_.recenterKey.empty() && Lower(config_.recenterKey) != "none" && recenterKey_ == 0)
            {
                Log("config: unknown RecenterKey '" + config_.recenterKey + "' (recenter key disabled)");
            }

            Log("config: " + configPath.string());
            Log("rotation: yaw=" + std::to_string(config_.rotation.maxYaw) +
                " pitch=" + std::to_string(config_.rotation.maxPitch) +
                " roll=" + std::to_string(config_.rotation.maxRoll));
            Log("translation=" + std::string(config_.translation.enabled ? "on" : "off") +
                " smoothing=" + std::to_string(config_.filtering.smoothing) +
                " poll=" + std::to_string(config_.pollRateHz) + "Hz");
        }

        ~RoNTrackIRMod() override
        {
            g_modInstance.store(nullptr, std::memory_order_release);
            Shutdown();
            Log("RoNTrackIR adapter stopped");
        }

        auto on_unreal_init() -> void override
        {
            unrealReady_.store(true, std::memory_order_release);
            g_modInstance.store(this, std::memory_order_release);
            if (!callbackRegistered_)
            {
                callbackRegistered_ = true;
                RC::Unreal::Hook::RegisterProcessEventPostCallback(&ProcessEventThunk);
            }
            Log("unreal initialized");
            EnsureEngine();
        }

        auto on_update() -> void override
        {
            if (!unrealReady_.load(std::memory_order_acquire))
            {
                return;
            }

            const auto now = Clock::now();

            if (now >= nextWindowCheck_)
            {
                nextWindowCheck_ = now + std::chrono::seconds(5);
                if (!gameWindow_.load(std::memory_order_acquire) ||
                    !IsWindow(gameWindow_.load(std::memory_order_acquire)))
                {
                    gameWindow_.store(FindGameWindow(), std::memory_order_release);
                }
            }

            focused_.store(IsGameFocused(), std::memory_order_release);

            if (!engine_ && now >= nextEngineRetry_)
            {
                EnsureEngine();
            }

            HandleRecenterKey();

            trackir::TrackingEngine* engine = engineRaw_.load(std::memory_order_acquire);
            if (!engine)
            {
                return;
            }

            // NPClient was initialised on this thread, so poll it and keep its
            // message queue serviced here. The game thread only reads the
            // processed snapshot; no Unreal objects are touched on this thread.
            if (now >= nextPoll_)
            {
                const int rate = std::clamp(config_.pollRateHz, 30, 1000);
                nextPoll_ = now + std::chrono::microseconds(1000000 / rate);
                PumpMessages();
                engine->UpdateOnce();
            }

            // Keep diagnostics on this thread. Logging a flush from the game
            // thread inside ApplyLocked is a frame-pacing hazard.
            if (config_.diagnostics.enabled && now >= nextDiagnostic_)
            {
                nextDiagnostic_ = now + std::chrono::seconds(2);
                const trackir::Snapshot snapshot = engine->GetSnapshot();
                const auto maxApplyUs = maxApplyMicros_.exchange(0, std::memory_order_relaxed);
                const auto events = processEventCount_.exchange(0, std::memory_order_relaxed);
                const auto cacheOverwrites =
                    cacheOverwriteCount_.exchange(0, std::memory_order_relaxed);
                const auto serverRpc = serverRpcCount_.exchange(0, std::memory_order_relaxed);
                const auto frameDelta =
                    static_cast<std::uint16_t>(snapshot.frame - lastDiagFrame_);
                lastDiagFrame_ = snapshot.frame;
                Log("diag: state=" + std::string(trackir::ToString(snapshot.state)) +
                    " connected=" + (snapshot.connected ? "1" : "0") +
                    " pose[yaw=" + std::to_string(snapshot.pose.yawDeg) +
                    " pitch=" + std::to_string(snapshot.pose.pitchDeg) +
                    " roll=" + std::to_string(snapshot.pose.rollDeg) +
                    "] frames=" + std::to_string(frameDelta) + "/2s" +
                    " maxApplyUs=" + std::to_string(maxApplyUs) +
                    " events=" + std::to_string(events) +
                    " cacheOverwrites=" + std::to_string(cacheOverwrites) +
                    " serverRpc=" + std::to_string(serverRpc));
            }

        }

        // Runs on the game thread. All Unreal object access happens here or
        // in RefreshPawnOnGameThread; the UE4SS event thread never touches
        // UObjects.
        auto OnProcessEvent(UObject* context, UFunction* function, void* parms) -> void
        {
            if (config_.diagnostics.enabled)
            {
                processEventCount_.fetch_add(1, std::memory_order_relaxed);
            }
            if (!unrealReady_.load(std::memory_order_acquire) || context == nullptr)
            {
                return;
            }

            // Unreal object access must only happen on the game thread.
            // ProcessEvent is overwhelmingly a game-thread call, but async
            // loading/render callbacks can reach the detour too. Pin to the
            // first thread that delivers an event and ignore the rest.
            const DWORD currentThread = GetCurrentThreadId();
            DWORD gameThread = gameThreadId_.load(std::memory_order_acquire);
            if (gameThread == 0)
            {
                gameThreadId_.compare_exchange_strong(gameThread, currentThread,
                    std::memory_order_release, std::memory_order_acquire);
                gameThread = gameThreadId_.load(std::memory_order_acquire);
            }
            if (currentThread != gameThread)
            {
                return;
            }

            const auto nowMs = NowMs();
            UObject* pawn = pawn_.load(std::memory_order_acquire);

            // On a listen server, the client's Server_UpdateFreeLookCache
            // arrives here with the remote pawn as the context. Log what the
            // client sent and what the server stored; this is the co-op
            // replication check and is observation-only.
            if (config_.diagnostics.enabled && serverUpdateFreeLookCache_ &&
                function == serverUpdateFreeLookCache_ && context != pawn &&
                ContextHasFreeLookCache(context))
            {
                const auto now = Clock::now();
                if (now >= nextRemoteRpcLog_)
                {
                    nextRemoteRpcLog_ = now + std::chrono::seconds(2);
                    Rotator sent{};
                    if (parms)
                    {
                        std::memcpy(&sent, parms, sizeof(sent));
                    }
                    Rotator stored{};
                    bool haveStored = false;
                    if (FProperty* cache = context->GetPropertyByNameInChain(STR("FreeLookCache")))
                    {
                        if (Rotator* value = cache->ValuePtr<Rotator>(context))
                        {
                            stored = *value;
                            haveStored = true;
                        }
                    }
                    Log("remote server RPC from " + Narrow(context->GetFullName()) +
                        " sent pitch=" + std::to_string(sent.Pitch) +
                        " yaw=" + std::to_string(sent.Yaw) +
                        " roll=" + std::to_string(sent.Roll) +
                        (haveStored
                            ? " -> cache pitch=" + std::to_string(stored.Pitch) +
                              " yaw=" + std::to_string(stored.Yaw) +
                              " roll=" + std::to_string(stored.Roll)
                            : " -> no FreeLookCache"));
                }
            }

            // Drop a pawn that has stopped sending events (destroyed during a
            // level switch, or replaced without ReceiveEndPlay).
            if (pawn && nowMs - lastPawnEventMs_ > 2000)
            {
                ClearPawn();
                pawn = nullptr;
            }

            if (pawn && context == pawn && receiveEndPlay_ && function == receiveEndPlay_)
            {
                ClearPawn();
                return;
            }

            // A player pawn is identifiable by its class exposing
            // FreeLookCache. Adopt it on its first event (BeginPlay or
            // ReceiveTick) so tracking starts as soon as the pawn exists.
            if (context != pawn && ContextHasFreeLookCache(context))
            {
                const bool knownPlayerTick =
                    (function == receiveTick_.load(std::memory_order_acquire));
                if (pawn == nullptr || knownPlayerTick)
                {
                    if (pawn == nullptr || context != lastSkippedPawn_)
                    {
                        const auto adoptStart = Clock::now();
                        MaybeAdoptPawn(context);
                        RecordApplyTime(adoptStart);
                        pawn = pawn_.load(std::memory_order_acquire);
                    }
                }
            }

            if (!pawn || context != pawn)
            {
                return;
            }
            lastPawnEventMs_ = nowMs;

            if (serverUpdateFreeLookCache_ && function == serverUpdateFreeLookCache_)
            {
                serverRpcCount_.fetch_add(1, std::memory_order_relaxed);
                const auto now = Clock::now();
                if (config_.diagnostics.enabled && parms && now >= nextServerRpcLog_)
                {
                    nextServerRpcLog_ = now + std::chrono::seconds(2);
                    Rotator value{};
                    std::memcpy(&value, parms, sizeof(value));
                    Log("server RPC Server_UpdateFreeLookCache pitch=" + std::to_string(value.Pitch) +
                        " yaw=" + std::to_string(value.Yaw) + " roll=" + std::to_string(value.Roll));
                }
            }

            const bool isTick = (function == receiveTick_.load(std::memory_order_acquire));
            if (!isTick)
            {
                if (receiveTick_.load(std::memory_order_acquire) != nullptr)
                {
                    return;
                }
                // ReceiveTick could not be resolved; apply on the pawn's other
                // events, throttled so we do not apply several times per frame.
                if (nowMs - lastGameThreadApplyMs_.load(std::memory_order_relaxed) < 4)
                {
                    return;
                }
            }

            lastGameThreadApplyMs_.store(nowMs, std::memory_order_release);
            const auto applyStart = Clock::now();
            ApplyLocked(context, true);
            RecordApplyTime(applyStart);
        }

    private:
        void RecordApplyTime(Clock::time_point start)
        {
            const auto micros =
                std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
            auto previous = maxApplyMicros_.load(std::memory_order_relaxed);
            while (micros > previous &&
                   !maxApplyMicros_.compare_exchange_weak(previous, micros, std::memory_order_relaxed))
            {
            }
        }

        void PumpMessages()
        {
            // NPClient needs its host thread to dispatch messages. This is the
            // same loop tir_diag uses; it only handles this thread's queue, so
            // it cannot steal the game's input messages.
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0)
            {
                if (message.message == WM_QUIT)
                {
                    PostQuitMessage(static_cast<int>(message.wParam));
                    break;
                }
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }

        void Shutdown()
        {
            std::lock_guard<std::mutex> lock(engineMutex_);
            engineRaw_.store(nullptr, std::memory_order_release);
            if (engine_)
            {
                engine_->Shutdown();
                engine_.reset();
            }
        }

        void EnsureEngine()
        {
            if (engine_ || !config_.enabled)
            {
                return;
            }

            nextEngineRetry_ = Clock::now() + std::chrono::seconds(5);

            HWND window = gameWindow_.load(std::memory_order_acquire);
            if (!window || !IsWindow(window))
            {
                window = FindGameWindow();
                gameWindow_.store(window, std::memory_order_release);
            }
            if (!window)
            {
                Log("tracking init deferred: game window not found");
                return;
            }

            auto provider = std::make_unique<trackir::NPClientProvider>();
            provider->SetWindowHandle(window);

            auto engine = std::make_unique<trackir::TrackingEngine>(config_, std::move(provider));
            if (!engine->Initialize())
            {
                const std::string error = engine->LastError();
                if (error != lastEngineError_)
                {
                    lastEngineError_ = error;
                    Log("tracking init failed: " + error);
                }
                return;
            }

            // Keep NPClient on the thread that initialised it (the UE4SS
            // event loop). All Unreal object access is on the game thread.
            {
                std::lock_guard<std::mutex> lock(engineMutex_);
                engineRaw_.store(engine.get(), std::memory_order_release);
                engine_ = std::move(engine);
            }
            lastEngineError_.clear();
            Log("tracking initialized");
        }

        void ClearPawnPropertyCacheLocked()
        {
            freeLookProp_ = nullptr;
            pawnControllerProp_ = nullptr;
            characterHealthProp_ = nullptr;
            healthStatusProp_ = nullptr;
            resourceProp_ = nullptr;
            maxResourceProp_ = nullptr;
            firstPersonCameraProp_ = nullptr;
            relativeLocationProp_ = nullptr;
            freelookSettingProp_ = nullptr;
            getLimitsFn_ = nullptr;
        }

        void ClearPawnState()
        {
            pawn_.store(nullptr, std::memory_order_release);
            // Keep receiveTick_/receiveEndPlay_ cached: they belong to the
            // player class and let the next spawn be adopted on its first tick
            // without a name lookup.
            ClearPawnPropertyCacheLocked();

            limitsValid_ = false;
            suppressed_ = false;
            applied_ = false;
            hasLastWritten_ = false;
            loggedFirstApply_ = false;
            hasBase_ = false;
            translationApplied_ = false;
        }

        void ClearPawn()
        {
            if (pawn_.load(std::memory_order_acquire) != nullptr)
            {
                Log("no pawn");
            }
            ClearPawnState();
        }

        bool ContextHasFreeLookCache(UObject* context)
        {
            if (!context)
            {
                return false;
            }
            UClass* objectClass = reinterpret_cast<UObjectBase*>(context)->GetClassPrivate();
            if (!objectClass)
            {
                return false;
            }
            const auto found = freeLookClassCache_.find(objectClass);
            if (found != freeLookClassCache_.end())
            {
                return found->second;
            }
            const bool hasFreeLook =
                context->GetPropertyByNameInChain(STR("FreeLookCache")) != nullptr;
            freeLookClassCache_.emplace(objectClass, hasFreeLook);
            return hasFreeLook;
        }

        // Game thread only. 'context' is the object whose ProcessEvent is
        // currently executing, so it is guaranteed valid for this call. This
        // avoids reading PlayerController.Pawn, which can point at a pawn that
        // has already been destroyed during a level transition.
        void MaybeAdoptPawn(UObject* context)
        {
            if (!context || context == pawn_.load(std::memory_order_acquire))
            {
                return;
            }

            // Only player characters expose FreeLookCache. Spectator pawns and
            // AI characters do not.
            FProperty* freeLook = context->GetPropertyByNameInChain(STR("FreeLookCache"));
            if (!freeLook)
            {
                return;
            }

            // Skip class defaults and preview objects: a live pawn has a
            // controller.
            FProperty* controllerProp = context->GetPropertyByNameInChain(STR("Controller"));
            if (!controllerProp)
            {
                return;
            }
            UObject** controllerPtr = controllerProp->ValuePtr<UObject*>(context);
            if (!controllerPtr || !*controllerPtr)
            {
                if (context != lastSkippedPawn_)
                {
                    lastSkippedPawn_ = context;
                    Log("skipping pawn without controller: " + Narrow(context->GetFullName()));
                }
                return;
            }

            // On a listen server, remote players' pawns also have a controller.
            // Only adopt the pawn controlled by the local player.
            UObject* controller = *controllerPtr;

            // bIsLocalPlayerController is documented as server-only, so it is
            // not reliable on a co-op client. IsLocalController() is a
            // BlueprintCallable UFunction and works on both host and client.
            bool isLocalController = true;
            if (UFunction* isLocalFn = controller->GetFunctionByNameInChain(STR("IsLocalController")))
            {
                alignas(16) std::array<std::uint8_t, 0x200> params{};
                controller->ProcessEvent(isLocalFn, params.data());
                isLocalController = params[0] != 0;
            }
            else if (FProperty* localProp =
                         controller->GetPropertyByNameInChain(STR("bIsLocalPlayerController")))
            {
                isLocalController = ReadBoolProperty(controller, localProp);
            }
            if (!isLocalController)
            {
                if (context != lastSkippedPawn_)
                {
                    lastSkippedPawn_ = context;
                    Log("skipping non-local pawn: " + Narrow(context->GetFullName()));
                }
                return;
            }

            UFunction* receiveTick = context->GetFunctionByNameInChain(STR("ReceiveTick"));
            UFunction* receiveEndPlay = context->GetFunctionByNameInChain(STR("ReceiveEndPlay"));
            UFunction* serverUpdateFreeLook =
                context->GetFunctionByNameInChain(STR("Server_UpdateFreeLookCache"));
            const std::wstring name = context->GetFullName();

            if (config_.diagnostics.enabled)
            {
                // Reflection says whether the game replicates these; no
                // guessing from names. CPF_Net on FreeLookCache would mean a
                // server update can overwrite the local write.
                FProperty* controlRotation =
                    controller->GetPropertyByNameInChain(STR("ControlRotation"));
                FProperty* replicatedControl =
                    context->GetPropertyByNameInChain(STR("ReplicatedControlRotation"));
                Log("netinfo: FreeLookCache " + DescribePropertyNet(freeLook) +
                    " | Server_UpdateFreeLookCache " + DescribeFunctionNet(serverUpdateFreeLook) +
                    " | ControlRotation " + DescribePropertyNet(controlRotation) +
                    " | ReplicatedControlRotation " + DescribePropertyNet(replicatedControl));
            }

            ClearPawnState();

            freeLookProp_ = freeLook;
            pawnControllerProp_ = controllerProp;
            receiveTick_.store(receiveTick, std::memory_order_release);
            receiveEndPlay_ = receiveEndPlay;
            serverUpdateFreeLookCache_ = serverUpdateFreeLook;
            pawn_.store(context, std::memory_order_release);
            lastPawnEventMs_ = NowMs();

            // The controller may have changed; re-resolve its properties.
            playerStateProp_ = nullptr;
            controlRotationProp_ = nullptr;
            bIsSpectatorProp_ = nullptr;
            bIsReplaySpectatorProp_ = nullptr;

            // Do not recapture neutral when a pawn spawns: that moment is
            // usually the loading screen, not the player's normal seating
            // position. Use the TrackIR application's own center (the same
            // behaviour as other TrackIR integrations) and let F12 recapture.
            nextLimitsApply_ = Clock::time_point{};

            Log("new pawn: " + Narrow(name) + " local=1");
            if (!receiveTick)
            {
                Log("ReceiveTick not found; using pawn-event apply");
            }
        }

        bool IsGameFocused() const
        {
            HWND gameWindow = gameWindow_.load(std::memory_order_acquire);
            if (!gameWindow || !IsWindow(gameWindow))
            {
                // If window discovery failed, do not disable tracking.
                return true;
            }

            HWND foreground = GetForegroundWindow();
            if (!foreground)
            {
                return true;
            }

            return GetAncestor(foreground, GA_ROOT) == gameWindow ||
                   GetAncestor(foreground, GA_ROOTOWNER) == gameWindow;
        }

        void HandleRecenterKey()
        {
            if (recenterKey_ == 0)
            {
                wasRecenterKeyDown_ = false;
                return;
            }

            const bool down = focused_.load(std::memory_order_acquire) &&
                              (GetAsyncKeyState(static_cast<int>(recenterKey_)) & 0x8000) != 0;
            if (down && !wasRecenterKeyDown_)
            {
                if (trackir::TrackingEngine* engine = engineRaw_.load(std::memory_order_acquire))
                {
                    engine->Recenter();
                    Log("recenter requested (" + config_.recenterKey + ")");
                }
            }
            wasRecenterKeyDown_ = down;
        }

        bool ReadLimitsLocked(UObject* pawn, CameraFreelookSetting& out, bool allowFunction)
        {
            if (!pawn)
            {
                return false;
            }

            if (allowFunction)
            {
                if (!getLimitsFn_)
                {
                    getLimitsFn_ = pawn->GetFunctionByNameInChain(STR("GetCurrentFreelookSettings"));
                }

                if (getLimitsFn_)
                {
                    // FCameraFreelookSetting is returned by value and sits at
                    // the start of the parameter frame. Use the same generous
                    // zeroed buffer UE4SS itself uses for UFunction calls.
                    alignas(16) std::array<std::uint8_t, 0x200> params{};
                    pawn->ProcessEvent(getLimitsFn_, params.data());
                    CameraFreelookSetting result{};
                    std::memcpy(&result, params.data(), sizeof(result));
                    if (ValidLimits(result))
                    {
                        out = result;
                        return true;
                    }
                }
            }

            if (CameraFreelookSetting* direct =
                    PropPtrCached<CameraFreelookSetting>(pawn, freelookSettingProp_, STR("FreelookSetting")))
            {
                if (ValidLimits(*direct))
                {
                    out = *direct;
                    return true;
                }
            }

            return false;
        }

        void ApplyGameLimitsLocked(UObject* pawn, bool force, bool allowFunction)
        {
            if (!pawn || !config_.rotation.enabled)
            {
                return;
            }

            const auto now = Clock::now();
            if (!force && now < nextLimitsApply_)
            {
                return;
            }
            nextLimitsApply_ = now + std::chrono::seconds(5);

            CameraFreelookSetting current{};
            const bool haveCurrent = ReadLimitsLocked(pawn, current, allowFunction);
            if (!haveCurrent)
            {
                if (!loggedLimitsFailure_)
                {
                    loggedLimitsFailure_ = true;
                    Log("could not read the game freelook limits; using configured limits");
                }
                return;
            }

            const float wantPitch = static_cast<float>(std::clamp(config_.rotation.maxPitch, 0.0, 179.0));
            const float wantYaw = static_cast<float>(std::clamp(config_.rotation.maxYaw, 0.0, 179.0));

            // Only widen the game's own struct. Never narrow it: the player may
            // have configured a smaller range for comfort.
            CameraFreelookSetting target = current;
            if (wantPitch > 0.0f)
            {
                target.PitchMin = std::min(target.PitchMin, -wantPitch);
                target.PitchMax = std::max(target.PitchMax, wantPitch);
            }
            if (wantYaw > 0.0f)
            {
                target.YawMin = std::min(target.YawMin, -wantYaw);
                target.YawMax = std::max(target.YawMax, wantYaw);
            }

            if (!SameLimits(target, current))
            {
                if (CameraFreelookSetting* settings =
                        PropPtrCached<CameraFreelookSetting>(pawn, freelookSettingProp_, STR("FreelookSetting")))
                {
                    *settings = target;
                }
            }

            CameraFreelookSetting readback{};
            if (!ReadLimitsLocked(pawn, readback, allowFunction))
            {
                readback = current;
            }

            const bool changed = !limitsValid_ || !SameLimits(readback, limits_);
            limits_ = readback;
            limitsValid_ = true;
            if (changed || force)
            {
                Log("freelook limits: pitch[" + std::to_string(limits_.PitchMin) + ", " +
                    std::to_string(limits_.PitchMax) + "] yaw[" + std::to_string(limits_.YawMin) + ", " +
                    std::to_string(limits_.YawMax) + "]");
            }
        }

        const char* SuppressionReasonLocked(UObject* pawn, UObject* controller)
        {
            if (!focused_.load(std::memory_order_acquire))
            {
                return "game not focused";
            }

            if (controller)
            {
                if (UObject** playerStatePtr =
                        PropPtrCached<UObject*>(controller, playerStateProp_, STR("PlayerState")))
                {
                    if (UObject* playerState = *playerStatePtr)
                    {
                        if (ReadBoolCached(playerState, bIsSpectatorProp_, STR("bIsSpectator")))
                        {
                            return "spectator";
                        }
                        if (ReadBoolCached(playerState, bIsReplaySpectatorProp_, STR("bIsReplaySpectator")))
                        {
                            return "spectator";
                        }
                    }
                }
            }

            if (UObject** healthPtr = PropPtrCached<UObject*>(pawn, characterHealthProp_, STR("CharacterHealth")))
            {
                if (UObject* health = *healthPtr)
                {
                    if (auto* status = PropPtrCached<std::uint8_t>(health, healthStatusProp_, STR("HealthStatus")))
                    {
                        if (*status == HealthDead)
                        {
                            return "dead";
                        }
                        if (*status == HealthIncapacitated)
                        {
                            return "unconscious";
                        }
                    }

                    if (auto* resource = PropPtrCached<float>(health, resourceProp_, STR("Resource")))
                    {
                        if (auto* maxResource = PropPtrCached<float>(health, maxResourceProp_, STR("MaxResource")))
                        {
                            if (*maxResource > 1.0f && *resource <= 0.0f)
                            {
                                return "no health";
                            }
                        }
                    }
                }
            }

            return nullptr;
        }

        void RestoreTranslationLocked(UObject* pawn)
        {
            if (translationApplied_ && hasBase_)
            {
                if (UObject** cameraPtr =
                        PropPtrCached<UObject*>(pawn, firstPersonCameraProp_, STR("FirstPersonCameraComponent")))
                {
                    if (UObject* camera = *cameraPtr)
                    {
                        if (Vector* location =
                                PropPtrCached<Vector>(camera, relativeLocationProp_, STR("RelativeLocation")))
                        {
                            *location = baseLocation_;
                        }
                    }
                }
            }

            translationApplied_ = false;
            hasBase_ = false;
        }

        void SuppressLocked(UObject* pawn, Rotator* freeLook, const char* reason)
        {
            if (freeLook && applied_)
            {
                freeLook->Pitch = 0.0;
                freeLook->Yaw = 0.0;
                freeLook->Roll = 0.0;
            }

            RestoreTranslationLocked(pawn);
            applied_ = false;
            hasLastWritten_ = false;

            if (!suppressed_)
            {
                suppressed_ = true;
                Log(std::string("tracking suppressed (") + reason + ")");
            }
        }

        void ApplyLocked(UObject* pawn, bool allowFunction)
        {
            if (!pawn || !config_.enabled)
            {
                return;
            }

            trackir::Snapshot snapshot{};
            bool haveEngine = false;
            {
                std::lock_guard<std::mutex> lock(engineMutex_);
                if (trackir::TrackingEngine* engine = engineRaw_.load(std::memory_order_acquire))
                {
                    snapshot = engine->GetSnapshot();
                    haveEngine = true;
                }
            }
            if (!haveEngine)
            {
                return;
            }

            Rotator* freeLook = PropPtrCached<Rotator>(pawn, freeLookProp_, STR("FreeLookCache"));
            if (!freeLook)
            {
                SuppressLocked(pawn, nullptr, "no FreeLookCache");
                return;
            }

            // Read the controller from the live pawn instead of caching a
            // controller pointer across level transitions.
            UObject* controller = nullptr;
            if (UObject** controllerPtr =
                    PropPtrCached<UObject*>(pawn, pawnControllerProp_, STR("Controller")))
            {
                controller = *controllerPtr;
            }

            if (const char* reason = SuppressionReasonLocked(pawn, controller))
            {
                SuppressLocked(pawn, freeLook, reason);
                return;
            }

            if (suppressed_)
            {
                suppressed_ = false;
                hasBase_ = false;
                translationApplied_ = false;
                applied_ = false;
                hasLastWritten_ = false;
                Log("tracking resumed");
            }

            ApplyGameLimitsLocked(pawn, false, allowFunction);

            double yaw = -snapshot.pose.yawDeg;
            double pitch = -snapshot.pose.pitchDeg;
            double roll = config_.rotation.maxRoll > 0.0 ? -snapshot.pose.rollDeg : 0.0;

            double yawMin = -config_.rotation.maxYaw;
            double yawMax = config_.rotation.maxYaw;
            double pitchMin = -config_.rotation.maxPitch;
            double pitchMax = config_.rotation.maxPitch;

            if (limitsValid_)
            {
                yawMin = limits_.YawMin;
                yawMax = limits_.YawMax;
                pitchMin = limits_.PitchMin;
                pitchMax = limits_.PitchMax;
            }

            if (yawMax > yawMin)
            {
                yaw = std::clamp(yaw, yawMin, yawMax);
            }
            if (pitchMax > pitchMin)
            {
                pitch = std::clamp(pitch, pitchMin, pitchMax);
            }

            // Keep the combined view pitch away from vertical, even when the
            // player's own control rotation already points up or down.
            if (controller)
            {
                if (Rotator* control =
                        PropPtrCached<Rotator>(controller, controlRotationProp_, STR("ControlRotation")))
                {
                    const double controlPitch = NormalizeAngle(control->Pitch);
                    const double low = -kMaxCombinedPitch - controlPitch;
                    const double high = kMaxCombinedPitch - controlPitch;
                    if (high > low)
                    {
                        pitch = std::clamp(pitch, low, high);
                    }
                }
            }

            // If the game (or a server) changed the cache between our writes,
            // report it. This is the main multiplayer replication signal.
            if (hasLastWritten_)
            {
                const double delta = std::max({
                    std::abs(freeLook->Pitch - lastWritten_.Pitch),
                    std::abs(freeLook->Yaw - lastWritten_.Yaw),
                    std::abs(freeLook->Roll - lastWritten_.Roll)});
                if (delta > 0.1)
                {
                    cacheOverwriteCount_.fetch_add(1, std::memory_order_relaxed);
                    if (config_.diagnostics.enabled && Clock::now() >= nextCacheOverwriteLog_)
                    {
                        nextCacheOverwriteLog_ = Clock::now() + std::chrono::seconds(2);
                        Log("cache changed outside adapter: actual pitch=" +
                            std::to_string(freeLook->Pitch) + " yaw=" + std::to_string(freeLook->Yaw) +
                            " roll=" + std::to_string(freeLook->Roll) + " expected pitch=" +
                            std::to_string(lastWritten_.Pitch) + " yaw=" +
                            std::to_string(lastWritten_.Yaw) + " roll=" +
                            std::to_string(lastWritten_.Roll));
                    }
                }
            }

            freeLook->Pitch = pitch;
            freeLook->Yaw = yaw;
            freeLook->Roll = roll;
            lastWritten_ = {pitch, yaw, roll};
            hasLastWritten_ = true;
            applied_ = true;

            if (!loggedFirstApply_)
            {
                loggedFirstApply_ = true;
                Log("applying: pitch=" + std::to_string(pitch) + " yaw=" + std::to_string(yaw) +
                    " roll=" + std::to_string(roll));
            }

            if (config_.translation.enabled)
            {
                if (UObject** cameraPtr =
                        PropPtrCached<UObject*>(pawn, firstPersonCameraProp_, STR("FirstPersonCameraComponent")))
                {
                    if (UObject* camera = *cameraPtr)
                    {
                        if (Vector* location =
                                PropPtrCached<Vector>(camera, relativeLocationProp_, STR("RelativeLocation")))
                        {
                            if (!hasBase_)
                            {
                                baseLocation_ = *location;
                                hasBase_ = true;
                            }

                            const double forward = std::clamp(-snapshot.pose.zCm,
                                -config_.translation.maxZ, config_.translation.maxZ);
                            const double right = std::clamp(-snapshot.pose.xCm,
                                -config_.translation.maxX, config_.translation.maxX);
                            const double up = std::clamp(snapshot.pose.yCm,
                                -config_.translation.maxY, config_.translation.maxY);

                            location->X = baseLocation_.X + forward;
                            location->Y = baseLocation_.Y + right;
                            location->Z = baseLocation_.Z + up;
                            translationApplied_ = true;
                        }
                    }
                }
            }
            else if (translationApplied_)
            {
                RestoreTranslationLocked(pawn);
            }
        }

        trackir::TrackingConfig config_{};
        std::mutex engineMutex_{};
        std::unique_ptr<trackir::TrackingEngine> engine_{};
        std::atomic<trackir::TrackingEngine*> engineRaw_{nullptr};
        std::atomic<UObject*> pawn_{nullptr};
        std::atomic<UFunction*> receiveTick_{nullptr};
        UFunction* receiveEndPlay_ = nullptr;
        UFunction* serverUpdateFreeLookCache_ = nullptr;
        std::int64_t lastPawnEventMs_ = 0;
        std::unordered_map<UClass*, bool> freeLookClassCache_{};
        std::atomic<HWND> gameWindow_{nullptr};
        std::atomic<bool> focused_{true};
        std::atomic<std::int64_t> lastGameThreadApplyMs_{0};
        std::atomic<std::int64_t> maxApplyMicros_{0};
        std::atomic<std::uint32_t> processEventCount_{0};
        std::atomic<std::uint32_t> serverRpcCount_{0};
        Clock::time_point nextServerRpcLog_{};
        Clock::time_point nextRemoteRpcLog_{};
        std::atomic<DWORD> gameThreadId_{0};

        // Reflected property pointers are class-stable. Resolving them once
        // avoids a property-chain walk for every axis on every frame.
        FProperty* pawnControllerProp_ = nullptr;
        FProperty* playerStateProp_ = nullptr;
        FProperty* controlRotationProp_ = nullptr;
        FProperty* freeLookProp_ = nullptr;
        FProperty* characterHealthProp_ = nullptr;
        FProperty* healthStatusProp_ = nullptr;
        FProperty* resourceProp_ = nullptr;
        FProperty* maxResourceProp_ = nullptr;
        FProperty* firstPersonCameraProp_ = nullptr;
        FProperty* relativeLocationProp_ = nullptr;
        FProperty* freelookSettingProp_ = nullptr;
        FProperty* bIsSpectatorProp_ = nullptr;
        FProperty* bIsReplaySpectatorProp_ = nullptr;

        UFunction* getLimitsFn_ = nullptr;
        CameraFreelookSetting limits_{};
        bool limitsValid_ = false;
        bool loggedLimitsFailure_ = false;
        bool loggedFirstApply_ = false;

        bool suppressed_ = false;
        bool applied_ = false;
        bool hasLastWritten_ = false;
        Rotator lastWritten_{};
        std::atomic<std::uint32_t> cacheOverwriteCount_{0};
        Clock::time_point nextCacheOverwriteLog_{};
        bool hasBase_ = false;
        bool translationApplied_ = false;
        Vector baseLocation_{};

        UINT recenterKey_ = 0;
        bool wasRecenterKeyDown_ = false;

        std::atomic<bool> unrealReady_{false};
        bool callbackRegistered_ = false;
        std::uint32_t lastDiagFrame_ = 0;
        UObject* lastSkippedPawn_ = nullptr;
        std::string lastEngineError_{};
        Clock::time_point nextEngineRetry_{};
        Clock::time_point nextWindowCheck_{};
        Clock::time_point nextLimitsApply_{};
        Clock::time_point nextPoll_{};
        Clock::time_point nextDiagnostic_{};
    };

    void ProcessEventThunk(UObject* context, UFunction* function, void* parms)
    {
        RoNTrackIRMod* mod = g_modInstance.load(std::memory_order_acquire);
        if (mod)
        {
            mod->OnProcessEvent(context, function, parms);
        }
    }
}

extern "C"
{
    __declspec(dllexport) RC::CppUserModBase* start_mod()
    {
        return new RoNTrackIRMod();
    }

    __declspec(dllexport) void uninstall_mod(RC::CppUserModBase* mod)
    {
        delete mod;
    }
}
