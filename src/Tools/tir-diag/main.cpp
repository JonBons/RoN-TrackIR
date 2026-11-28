#include <chrono>
#include <conio.h>
#include <csignal>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include "trackir/ConfigFile.h"
#include "trackir/NPClientProvider.h"
#include "trackir/TrackingEngine.h"

namespace
{
    struct TimerResolution
    {
        TimerResolution() { timeBeginPeriod(1); }
        ~TimerResolution() { timeEndPeriod(1); }
    };

    volatile std::sig_atomic_t g_stopRequested = 0;
    volatile std::sig_atomic_t g_recenterRequested = 0;

    // The NPClient DLL receives frames through a hidden window on the calling
    // thread. Standalone hosts must dispatch thread messages or no data arrives.
    void PumpThreadMessages()
    {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0)
        {
            if (message.message == WM_HOTKEY && message.wParam == 1)
            {
                g_recenterRequested = 1;
                continue;
            }

            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    BOOL WINAPI ConsoleHandler(DWORD event)
    {
        if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT)
        {
            g_stopRequested = 1;
            return TRUE;
        }
        return FALSE;
    }

    struct Options
    {
        std::string configPath = "config/tir_diag.ini";
        int onceSeconds = 0;
        int durationSeconds = 0;
        bool writeDefault = false;
        bool quiet = false;
        bool help = false;
    };

    void PrintUsage()
    {
        std::cout
            << "tir_diag - TrackIR TrackingCore diagnostic\n\n"
            << "Usage:\n"
            << "  tir_diag [--config <path>] [--once <seconds>]\n"
            << "           [--write-default] [--help]\n\n"
            << "  --config <path>    Configuration file (default: config/tir_diag.ini)\n"
            << "  --once <seconds>   Wait for fresh data, print one sample and exit\n"
            << "  --quiet            Do not print the live line\n"
            << "  --duration <secs>  Run for <secs> then shut down gracefully\n"
            << "  --write-default    Write a default configuration file and exit\n"
            << "  --help             Show this help\n\n"
            << "Live keys: R = recenter, Q or Esc = quit\n"
            << "Global hotkey while another app has focus: Ctrl+Alt+F12 = recenter\n";
    }

    Options ParseOptions(int argc, char** argv)
    {
        Options options{};

        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h")
            {
                options.help = true;
            }
            else if (arg == "--write-default")
            {
                options.writeDefault = true;
            }
            else if (arg == "--quiet")
            {
                options.quiet = true;
            }
            else if (arg == "--duration" && i + 1 < argc)
            {
                options.durationSeconds = std::stoi(argv[++i]);
            }
            else if (arg.rfind("--duration=", 0) == 0)
            {
                options.durationSeconds = std::stoi(arg.substr(11));
            }
            else if (arg == "--config" && i + 1 < argc)
            {
                options.configPath = argv[++i];
            }
            else if (arg.rfind("--config=", 0) == 0)
            {
                options.configPath = arg.substr(9);
            }
            else if (arg == "--once" && i + 1 < argc)
            {
                options.onceSeconds = std::stoi(argv[++i]);
            }
            else if (arg.rfind("--once=", 0) == 0)
            {
                options.onceSeconds = std::stoi(arg.substr(7));
            }
            else
            {
                std::cerr << "Unknown argument: " << arg << "\n";
                options.help = true;
            }
        }

        return options;
    }

    void PrintSnapshot(const trackir::Snapshot& snapshot)
    {
        using namespace std::chrono;

        std::cout << "\r[" << std::setw(8) << std::left << trackir::ToString(snapshot.state) << std::right << "]"
                  << " conn=" << (snapshot.connected ? '1' : '0')
                  << " frame=" << std::setw(5) << std::setfill('0') << snapshot.frame << std::setfill(' ')
                  << " | yaw=" << std::showpos << std::fixed << std::setprecision(1) << std::setw(6) << snapshot.pose.yawDeg
                  << " pitch=" << std::setw(6) << snapshot.pose.pitchDeg
                  << " roll=" << std::setw(6) << snapshot.pose.rollDeg
                  << std::noshowpos
                  << " | x=" << std::showpos << std::setprecision(2) << std::setw(6) << snapshot.pose.xCm
                  << " y=" << std::setw(6) << snapshot.pose.yCm
                  << " z=" << std::setw(6) << snapshot.pose.zCm
                  << " cm" << std::noshowpos
                  << "   " << std::flush;
    }

}

int main(int argc, char** argv)
{
    const Options options = ParseOptions(argc, argv);
    if (options.help)
    {
        PrintUsage();
        return 0;
    }

    const TimerResolution timerResolution;

    // Keep the diagnostic responsive while the game is foreground.
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    SetConsoleCtrlHandler(ConsoleHandler, TRUE);

    const BOOL hotkeyRegistered = RegisterHotKey(
        nullptr, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F12);
    if (!hotkeyRegistered)
    {
        std::cerr << "warning: could not register the Ctrl+Alt+F12 recenter hotkey\n";
    }
    else
    {
        std::cout << "Recenter hotkey: Ctrl+Alt+F12\n";
    }

    if (options.writeDefault)
    {
        const std::filesystem::path path(options.configPath);
        if (path.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
        }

        std::string error;
        if (!trackir::WriteDefaultConfig(options.configPath, error))
        {
            std::cerr << error << "\n";
            return 1;
        }

        std::cout << "Wrote default configuration to " << options.configPath << "\n";
        return 0;
    }

    const trackir::ConfigLoadResult loaded = trackir::LoadConfig(options.configPath);
    for (const std::string& warning : loaded.warnings)
    {
        std::cerr << "config: " << warning << "\n";
    }

    auto provider = std::make_unique<trackir::NPClientProvider>();
    trackir::NPClientProvider* providerView = provider.get();

    trackir::TrackingEngine engine(loaded.config, std::move(provider));
    if (!engine.Initialize())
    {
        std::cerr << "Tracking initialisation failed: " << engine.LastError() << "\n";
        return 2;
    }

    const std::string version = providerView->Version();
    if (!version.empty())
    {
        std::cout << version << "\n";
    }

    engine.Start();

    if (options.onceSeconds > 0)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(options.onceSeconds);
        while (std::chrono::steady_clock::now() < deadline)
        {
            const trackir::Snapshot snapshot = engine.GetSnapshot();
            if (snapshot.state == trackir::TrackingState::Tracking && snapshot.frame != 0)
            {
                PrintSnapshot(snapshot);
                std::cout << "\n";
                engine.Stop();
                return 0;
            }
            PumpThreadMessages();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        const trackir::Snapshot snapshot = engine.GetSnapshot();
        PrintSnapshot(snapshot);
        std::cout << "\nNo fresh tracking data within " << options.onceSeconds << "s\n";
        engine.Stop();
        return 3;
    }

    std::cout << "TrackIR diagnostic running. R = recenter, Q = quit. Ctrl+Alt+F12 = recenter in game.\n";

    const auto stopDeadline = options.durationSeconds > 0
        ? std::chrono::steady_clock::now() + std::chrono::seconds(options.durationSeconds)
        : std::chrono::steady_clock::time_point::max();

    bool quit = false;
    while (!quit && g_stopRequested == 0)
    {
        if (g_recenterRequested != 0)
        {
            g_recenterRequested = 0;
            engine.Recenter();
        }

        if (!options.quiet)
        {
            PrintSnapshot(engine.GetSnapshot());
        }

        for (int i = 0; i < 10 && !quit; ++i)
        {
            if (g_stopRequested != 0 || std::chrono::steady_clock::now() >= stopDeadline)
            {
                quit = true;
                break;
            }

            if (_kbhit())
            {
                const int key = _getch();
                if (key == 'q' || key == 'Q' || key == 27)
                {
                    quit = true;
                }
                else if (key == 'r' || key == 'R')
                {
                    engine.Recenter();
                }
            }

            PumpThreadMessages();

            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    engine.Stop();
    if (hotkeyRegistered)
    {
        UnregisterHotKey(nullptr, 1);
    }
    std::cout << "\n";
    return 0;
}
