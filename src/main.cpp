#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <string>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#include "core/AppConfig.h"
#include "core/Localization.h"
#include "core/ResourceMonitor.h"
#include "storage/JsonStorage.h"
#include "wallpaper/WorkerWHost.h"
#include "wallpaper/AutoPause.h"
#include "input/DesktopHooks.h"
#include "audio/ProceduralAudio.h"
#include "sim/AquariumSim.h"
#include "render/AquariumRenderer.h"
#include "ui/TrayIcon.h"
#include "ui/ControlWindow.h"

namespace {

struct CliDiagOptions {
    std::wstring diagLogPath;
    int fpsOverride = 0;       // 0 = use config_save.json
    double exitAfterSec = 0.0; // 0 = run indefinitely
};

CliDiagOptions ParseCliDiagOptions() {
    CliDiagOptions opts{};
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return opts;

    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--diag") == 0 && (i + 1) < argc) {
            opts.diagLogPath = argv[++i];
        } else if (_wcsicmp(argv[i], L"--fps") == 0 && (i + 1) < argc) {
            opts.fpsOverride = _wtoi(argv[++i]);
        } else if (_wcsicmp(argv[i], L"--exit-after") == 0 && (i + 1) < argc) {
            opts.exitAfterSec = _wtof(argv[++i]);
        }
    }
    LocalFree(argv);
    return opts;
}

void ApplyAutostartRegistry(bool enabled) {
    HKEY hKey = nullptr;
    const LONG openRes = RegOpenKeyExW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        0,
        KEY_SET_VALUE,
        &hKey);
    if (openRes != ERROR_SUCCESS || !hKey) {
        return;
    }

    if (enabled) {
        wchar_t exePath[MAX_PATH] = {};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            std::wstring quoted = L"\"";
            quoted.append(exePath, len);
            quoted.push_back(L'"');
            const DWORD byteSize = static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t));
            RegSetValueExW(
                hKey,
                aq::kAutostartRegValue,
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(quoted.c_str()),
                byteSize);
        }
    } else {
        RegDeleteValueW(hKey, aq::kAutostartRegValue);
    }

    RegCloseKey(hKey);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, PWSTR /*pCmdLine*/, int /*nCmdShow*/) {
    // 1. Per-Monitor V2 DPI awareness before any window/GDI/D2D call
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // 2. Single-instance Named Mutex
    const UINT wakeupMsg = RegisterWindowMessageW(aq::kWakeupMessageName);
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, aq::kSingleInstanceMutex);
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existingCtrl = FindWindowW(aq::ControlWindow::kWindowClassName, nullptr);
        if (existingCtrl) {
            PostMessageW(existingCtrl, wakeupMsg, 0, 0);
        } else if (wakeupMsg != 0) {
            PostMessageW(HWND_BROADCAST, wakeupMsg, 0, 0);
        }
        CloseHandle(hMutex);
        return 0;
    }

    // 3. Initialize COM for WIC & Shell APIs
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // 4. Load configuration (or create default config on first run)
    const CliDiagOptions cliOpts = ParseCliDiagOptions();
    aq::AppConfig config = aq::AppConfig::MakeDefault();
    const bool loadedConfig = aq::JsonStorage::Load(config);
    config.Clamp();
    if (!loadedConfig && cliOpts.fpsOverride == 0) {
        aq::JsonStorage::Save(config);
    }
    if (cliOpts.fpsOverride == 30 || cliOpts.fpsOverride == 45 || cliOpts.fpsOverride == 60) {
        config.targetFps = cliOpts.fpsOverride;
    }

    // Apply autostart registry setting (defaults to ON on first run)
    ApplyAutostartRegistry(config.autostartWindows);
    bool lastAutostartSetting = config.autostartWindows;

    // 5. Initialize core subsystems
    aq::WorkerWHost workerHost;
    if (!workerHost.Initialize(hInstance)) {
        if (SUCCEEDED(comHr)) CoUninitialize();
        if (hMutex) {
            ReleaseMutex(hMutex);
            CloseHandle(hMutex);
        }
        return 1;
    }

    HWND aquariumHwnd = workerHost.GetAquariumHwnd();

    aq::AutoPause autoPause;
    autoPause.Initialize(aquariumHwnd);

    workerHost.SetSessionChangeCallback([&](WPARAM wParam) {
        autoPause.OnSessionChange(wParam);
    });
    workerHost.SetPowerBroadcastCallback([&](WPARAM wParam, LPARAM lParam) {
        autoPause.OnPowerBroadcast(wParam, lParam);
    });

    aq::AquariumRenderer renderer;
    const bool rendererOk = renderer.Initialize(
        aquariumHwnd,
        static_cast<uint32_t>(std::max(1, workerHost.GetWidth())),
        static_cast<uint32_t>(std::max(1, workerHost.GetHeight())),
        workerHost.GetDpiScale());

    if (!rendererOk) {
        autoPause.Shutdown();
        workerHost.Shutdown();
        if (SUCCEEDED(comHr)) CoUninitialize();
        if (hMutex) {
            ReleaseMutex(hMutex);
            CloseHandle(hMutex);
        }
        return 2;
    }

    // Wire WM_PAINT on aquarium window to blit our DIBSection backbuffer
    workerHost.SetPaintCallback([&](HDC hdc) {
        renderer.PresentToDC(hdc);
    });

    aq::AquariumSim sim;
    float charW = 10.5f;
    float charH = 22.0f;
    renderer.GetCharMetrics(charW, charH);

    auto syncSimGeometry = [&]() {
        const RECT work = workerHost.GetClientWorkArea();
        renderer.GetCharMetrics(charW, charH);
        sim.Resize(
            static_cast<float>(std::max(1, workerHost.GetWidth())),
            static_cast<float>(std::max(1, workerHost.GetHeight())),
            static_cast<float>(work.left),
            static_cast<float>(work.top),
            static_cast<float>(work.right),
            static_cast<float>(work.bottom),
            workerHost.GetDpiScale(),
            charW,
            charH);
    };
    syncSimGeometry();
    sim.SyncWithConfig(config);

    workerHost.SetDisplayChangeCallback([&](int width, int height, const RECT& /*clientWorkArea*/, float dpiScale) {
        renderer.Resize(
            static_cast<uint32_t>(std::max(1, width)),
            static_cast<uint32_t>(std::max(1, height)),
            dpiScale);
        renderer.InvalidateWallpaperCache();
        syncSimGeometry();
    });

    aq::ProceduralAudio audio;
    audio.Initialize();
    audio.SetEnabled(config.soundEnabled);
    audio.SetAmbientVolume(config.ambientVolume);
    audio.SetAmbientEnabled(config.ambientSoundEnabled);

    aq::DesktopHooks desktopHooks;
    aq::ResourceMonitor resourceMonitor;
    aq::RuntimeStats stats{};

    auto syncHookHitboxes = [&]() {
        const aq::FoodBoxRenderState rs = sim.GetFoodBox().GetRenderState();
        POINT dTL{ static_cast<LONG>(std::floor(rs.dockRect.left)),
                   static_cast<LONG>(std::floor(rs.dockRect.top - rs.lidHeight)) };
        POINT dBR{ static_cast<LONG>(std::ceil(rs.dockRect.right)),
                   static_cast<LONG>(std::ceil(rs.dockRect.bottom)) };
        ClientToScreen(aquariumHwnd, &dTL);
        ClientToScreen(aquariumHwnd, &dBR);
        RECT dockScreen{ dTL.x, dTL.y, dBR.x, dBR.y };

        POINT zTL{ static_cast<LONG>(std::floor(rs.dropZoneRect.left)),
                   static_cast<LONG>(std::floor(rs.dropZoneRect.top)) };
        POINT zBR{ static_cast<LONG>(std::ceil(rs.dropZoneRect.right)),
                   static_cast<LONG>(std::ceil(rs.dropZoneRect.bottom)) };
        ClientToScreen(aquariumHwnd, &zTL);
        ClientToScreen(aquariumHwnd, &zBR);
        RECT dropScreen{ zTL.x, zTL.y, zBR.x, zBR.y };

        desktopHooks.UpdateFoodBoxHitboxes(dockScreen, dropScreen, config.foodBoxVisible);
    };

    bool userPaused = false;
    bool configDirty = false;
    double avgRenderMs = 0.0;

    aq::ControlWindow controlWindow;
    aq::TrayIcon trayIcon;

    LARGE_INTEGER qpcFreq{};
    QueryPerformanceFrequency(&qpcFreq);
    const double invFreq = 1.0 / static_cast<double>(std::max<LONGLONG>(1, qpcFreq.QuadPart));

    LARGE_INTEGER startQpc{};
    QueryPerformanceCounter(&startQpc);
    LARGE_INTEGER lastFrameQpc = startQpc;
    LARGE_INTEGER lastStatsQpc = startQpc;
    LARGE_INTEGER lastSaveQpc = startQpc;
    LARGE_INTEGER nextFrameQpc = startQpc;

    HANDLE hFrameTimer = CreateWaitableTimerExW(
        nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!hFrameTimer) {
        hFrameTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }

    auto armFrameTimer = [&](LONGLONG targetQpc) {
        if (!hFrameTimer) return;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const double remSec = static_cast<double>(targetQpc - now.QuadPart) * invFreq;
        const LONGLONG due100ns = (remSec <= 0.0001)
            ? -1000LL
            : -static_cast<LONGLONG>(remSec * 10000000.0);
        LARGE_INTEGER liDue{};
        liDue.QuadPart = due100ns;
        SetWaitableTimer(hFrameTimer, &liDue, 0, nullptr, nullptr, FALSE);
    };

    auto getDesiredFramePeriodQpc = [&]() -> LONGLONG {
        if (userPaused || autoPause.IsPaused()) {
            return static_cast<LONGLONG>(static_cast<double>(qpcFreq.QuadPart) * 0.250);
        }
        int effFps = config.targetFps;
        if (config.laptopBatterySaver && stats.onBattery) {
            effFps = std::min(effFps, aq::kBatterySaverFps);
        }
        effFps = std::clamp(effFps, 15, 120);
        return static_cast<LONGLONG>(static_cast<double>(qpcFreq.QuadPart) / static_cast<double>(effFps));
    };

    auto rescheduleNow = [&]() {
        QueryPerformanceCounter(&nextFrameQpc);
        armFrameTimer(nextFrameQpc.QuadPart);
    };

    // Immediately refresh AC/battery status on power broadcast (plug/unplug charger)
    workerHost.SetPowerBroadcastCallback([&](WPARAM wParam, LPARAM lParam) {
        autoPause.OnPowerBroadcast(wParam, lParam);
        stats.onBattery = resourceMonitor.QueryOnBattery(&stats.batteryPercent);
        rescheduleNow();
    });

    float lastCharW = charW;
    float lastCharH = charH;

    auto onTickFrame = [&]() {
        LARGE_INTEGER nowQpc{};
        QueryPerformanceCounter(&nowQpc);
        const double rawDt = static_cast<double>(nowQpc.QuadPart - lastFrameQpc.QuadPart) * invFreq;

        if (cliOpts.exitAfterSec > 0.0) {
            const double elapsedAll = static_cast<double>(nowQpc.QuadPart - startQpc.QuadPart) * invFreq;
            if (elapsedAll >= cliOpts.exitAfterSec) {
                PostQuitMessage(0);
                return;
            }
        }

        // Smart Auto-Pause (~500ms throttled internally)
        const bool hibernating = autoPause.Update(aquariumHwnd, workerHost.GetMonitorRect());

        // Determine runtime status & effective FPS cap
        if (userPaused) {
            stats.status = aq::AppStatus::Paused;
        } else if (hibernating) {
            stats.status = aq::AppStatus::Hibernating;
        } else if (config.laptopBatterySaver && stats.onBattery) {
            stats.status = aq::AppStatus::BatterySaver;
        } else {
            stats.status = aq::AppStatus::Running;
        }

        // Refresh resource stats every ~1.0 second
        const double sinceStats = static_cast<double>(nowQpc.QuadPart - lastStatsQpc.QuadPart) * invFreq;
        if (sinceStats >= 1.0) {
            lastStatsQpc = nowQpc;
            resourceMonitor.Update(stats);
            if (userPaused || hibernating) {
                stats.currentFps = 0.0f;
            }
            sim.FillRuntimeCounts(stats.activeCreatures, stats.activeFoodParticles, stats.activeBubbles);
            controlWindow.UpdateStats(stats, config.careXp);

            if (!cliOpts.diagLogPath.empty()) {
                const auto& tm = renderer.GetLastTimings();
                FILE* fp = _wfopen(cliOpts.diagLogPath.c_str(), L"a");
                if (fp) {
                    std::fprintf(fp,
                        "targetFps=%d actualFps=%.2f avgRenderMs=%.2f ramMB=%.2f cpuPct=%.2f onBattery=%d status=%d copy=%.2f beam=%.2f dyn=%.2f end=%.2f blt=%.2f\n",
                        config.targetFps,
                        static_cast<double>(stats.currentFps),
                        avgRenderMs,
                        stats.ramMB,
                        stats.cpuPercent,
                        stats.onBattery ? 1 : 0,
                        static_cast<int>(stats.status),
                        tm.copyMs,
                        tm.sunbeamMs,
                        tm.dynamicMs,
                        tm.endDrawMs,
                        tm.bitBltMs);
                    std::fclose(fp);
                }
            }
        }

        // Periodic auto-save every 60 seconds if dirty (skip if CLI --fps override active)
        const double sinceSave = static_cast<double>(nowQpc.QuadPart - lastSaveQpc.QuadPart) * invFreq;
        if (sinceSave >= aq::kAutoSaveIntervalSec) {
            lastSaveQpc = nowQpc;
            if (configDirty && cliOpts.fpsOverride == 0) {
                aq::JsonStorage::Save(config);
                configDirty = false;
            }
        }

        // Automatically suspend/resume ambient tank audio when paused or hibernating
        audio.SetAmbientSuspended(userPaused || hibernating);

        // If paused or hibernating, reset holding state & flags and skip rendering
        if (userPaused || hibernating) {
            if (sim.GetFoodBox().IsHoldingOrFeeding()) {
                sim.OnMouseRightClick(config);
            }
            desktopHooks.ResetHoldingState();
            aq::DesktopMouseEvent discardEv{};
            while (desktopHooks.PollMouseEvent(discardEv)) {}
            desktopHooks.ConsumeKeyboardBubbleEvents();
            lastFrameQpc = nowQpc;
            return;
        }

        // Keep click-only hook hitboxes synced with current layout & visibility
        syncHookHitboxes();

        // If holding the food box, ESC key or switching focus to a normal app window cleanly docks it
        if (sim.GetFoodBox().IsHoldingOrFeeding()) {
            bool shouldCancelHold = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
            if (!shouldCancelHold) {
                HWND fg = GetForegroundWindow();
                if (fg != nullptr && fg != aquariumHwnd) {
                    wchar_t fgCls[64] = {};
                    if (GetClassNameW(fg, fgCls, 64) > 0) {
                        const bool isDesktopFg =
                            _wcsicmp(fgCls, L"Progman") == 0 ||
                            _wcsicmp(fgCls, L"WorkerW") == 0 ||
                            _wcsicmp(fgCls, L"Shell_TrayWnd") == 0 ||
                            _wcsicmp(fgCls, L"Shell_SecondaryTrayWnd") == 0 ||
                            _wcsicmp(fgCls, L"AsciiAquarium_WallpaperWnd") == 0;
                        if (!isDesktopFg) {
                            shouldCancelHold = true;
                        }
                    }
                }
            }
            if (shouldCancelHold) {
                sim.OnMouseRightClick(config);
                desktopHooks.ResetHoldingState();
            }
        }

        // Drain asynchronous Raw Input mouse & keyboard events
        aq::DesktopMouseEvent mouseEv{};
        while (desktopHooks.PollMouseEvent(mouseEv)) {
            POINT pt{ mouseEv.screenX, mouseEv.screenY };
            ScreenToClient(aquariumHwnd, &pt);
            const float cx = static_cast<float>(pt.x);
            const float cy = static_cast<float>(pt.y);

            switch (mouseEv.type) {
                case aq::DesktopMouseEventType::Move:
                    sim.OnMouseMove(cx, cy);
                    break;
                case aq::DesktopMouseEventType::LeftDown:
                    sim.OnMouseLeftClick(cx, cy, config);
                    break;
                case aq::DesktopMouseEventType::LeftDoubleClick:
                    sim.OnMouseDoubleClick(cx, cy, config);
                    break;
                case aq::DesktopMouseEventType::RightDown:
                    sim.OnMouseRightClick(config);
                    break;
                case aq::DesktopMouseEventType::LeftUp:
                default:
                    break;
            }
        }

        const uint32_t kbBubbles = desktopHooks.ConsumeKeyboardBubbleEvents();
        for (uint32_t i = 0; i < kbBubbles; ++i) {
            sim.OnKeyboardActivity();
        }

        // Update simulation with clamped deltaTime (<= 0.05s)
        const float dt = static_cast<float>(std::clamp(rawDt, 0.0, static_cast<double>(aq::kMaxDeltaTime)));
        lastFrameQpc = nowQpc;

        const aq::SimFrameEvents simEvents = sim.Update(dt, config);
        audio.SetAmbientRainIntensity(sim.GetRainIntensity());

        // Keep click-only hook holding state aligned with FoodBox
        desktopHooks.SetHoldingState(sim.GetFoodBox().IsHoldingOrFeeding());

        if (simEvents.playPuff) {
            audio.PlayPuff();
        } else if (simEvents.playChomp) {
            audio.PlayChomp();
        } else if (simEvents.playTap) {
            audio.PlayTap();
        } else if (simEvents.playBubble) {
            audio.PlayBubble();
        }

        if (simEvents.careXpGained > 0) {
            configDirty = true;
        }
        if (simEvents.unlockedNewSpecies) {
            sim.SyncWithConfig(config);
            controlWindow.SyncFromConfig(config, userPaused);
            aq::JsonStorage::Save(config);
            configDirty = false;
        }

        // Render Direct2D DIBSection & BitBlt to aquarium window (measure renderMs)
        LARGE_INTEGER rStart{}, rEnd{};
        QueryPerformanceCounter(&rStart);
        renderer.Render(sim, config);
        QueryPerformanceCounter(&rEnd);
        const double renderMs = static_cast<double>(rEnd.QuadPart - rStart.QuadPart) * invFreq * 1000.0;
        avgRenderMs = (avgRenderMs <= 0.001) ? renderMs : (avgRenderMs * 0.90 + renderMs * 0.10);
        resourceMonitor.RecordFrame();

        // Keep FoodBox/layout synced if font metrics changed
        float curCharW = lastCharW;
        float curCharH = lastCharH;
        renderer.GetCharMetrics(curCharW, curCharH);
        if (std::fabs(curCharW - lastCharW) > 0.25f || std::fabs(curCharH - lastCharH) > 0.25f) {
            lastCharW = curCharW;
            lastCharH = curCharH;
            syncSimGeometry();
        }
    };

    aq::ControlWindowCallbacks ctrlCb{};
    ctrlCb.onConfigChanged = [&](const aq::AppConfig& updated) {
        const bool fontChanged = (updated.fontSizePreset != config.fontSizePreset);
        const bool bgChanged = (updated.backgroundMode != config.backgroundMode);
        config = updated;
        config.Clamp();

        audio.SetEnabled(config.soundEnabled);
        audio.SetAmbientVolume(config.ambientVolume);
        audio.SetAmbientEnabled(config.ambientSoundEnabled);
        if (config.autostartWindows != lastAutostartSetting) {
            ApplyAutostartRegistry(config.autostartWindows);
            lastAutostartSetting = config.autostartWindows;
        }
        if (bgChanged && config.backgroundMode == aq::BackgroundMode::WindowsWallpaper) {
            renderer.InvalidateWallpaperCache();
        }
        sim.SyncWithConfig(config);
        trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);
        aq::JsonStorage::Save(config);
        configDirty = false;

        if (fontChanged) {
            renderer.Render(sim, config);
            syncSimGeometry();
        }
        if (!userPaused && !autoPause.IsPaused()) {
            rescheduleNow();
        }
    };

    ctrlCb.onTogglePause = [&]() {
        userPaused = !userPaused;
        controlWindow.SyncFromConfig(config, userPaused);
        trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);
        if (!userPaused) {
            QueryPerformanceCounter(&lastFrameQpc);
            rescheduleNow();
        }
    };

    ctrlCb.onResetSettings = [&]() {
        config.ResetSettingsPreserveProgress();
        config.Clamp();
        audio.SetEnabled(config.soundEnabled);
        audio.SetAmbientVolume(config.ambientVolume);
        audio.SetAmbientEnabled(config.ambientSoundEnabled);
        if (config.autostartWindows != lastAutostartSetting) {
            ApplyAutostartRegistry(config.autostartWindows);
            lastAutostartSetting = config.autostartWindows;
        }
        sim.SyncWithConfig(config);
        controlWindow.SyncFromConfig(config, userPaused);
        trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);
        aq::JsonStorage::Save(config);
        configDirty = false;
    };

    ctrlCb.onExitRequested = [&]() {
        PostQuitMessage(0);
    };

    ctrlCb.onTriggerRareEvent = [&]() {
        sim.TriggerNextRareEvent();
    };

    ctrlCb.onExtraMessage = [&](UINT msg, WPARAM wParam, LPARAM lParam) -> bool {
        if (msg == WM_INPUT) {
            return desktopHooks.HandleRawInput(lParam);
        }
        if (wakeupMsg != 0 && msg == wakeupMsg) {
            controlWindow.ShowAndRaise();
            return true;
        }
        if (msg == WM_QUERYENDSESSION) {
            return true;
        }
        if (msg == WM_ENDSESSION && wParam) {
            PostQuitMessage(0);
            return true;
        }
        return trayIcon.HandleWindowMessage(msg, wParam, lParam);
    };

    controlWindow.Initialize(hInstance, config, userPaused, ctrlCb);

    // Register asynchronous Raw Input + click-only WH_MOUSE_LL on ControlWindow HWND
    syncHookHitboxes();
    desktopHooks.Install(controlWindow.GetHwnd(), aquariumHwnd);

    aq::TrayCallbacks trayCb{};
    trayCb.onOpenControlPanel = [&]() {
        controlWindow.ShowAndRaise();
    };
    trayCb.onTogglePause = [&]() {
        userPaused = !userPaused;
        controlWindow.SyncFromConfig(config, userPaused);
        trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);
        if (!userPaused) {
            QueryPerformanceCounter(&lastFrameQpc);
            rescheduleNow();
        }
    };
    trayCb.onToggleSound = [&]() {
        config.soundEnabled = !config.soundEnabled;
        audio.SetEnabled(config.soundEnabled);
        controlWindow.SyncFromConfig(config, userPaused);
        trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);
        aq::JsonStorage::Save(config);
        configDirty = false;
    };
    trayCb.onExit = [&]() {
        PostQuitMessage(0);
    };

    trayIcon.Initialize(hInstance, controlWindow.GetHwnd(), trayCb);
    trayIcon.UpdateState(config.language, userPaused, config.soundEnabled);

    // Initial render + trim startup working set so steady-state RAM stays < 35 MB
    renderer.Render(sim, config);
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));

    resourceMonitor.Update(stats);
    sim.FillRuntimeCounts(stats.activeCreatures, stats.activeFoodParticles, stats.activeBubbles);
    controlWindow.UpdateStats(stats, config.careXp);

    // 6. Zero-latency MsgWaitForMultipleObjects loop driven by High-Resolution Waitable Timer (NO Sleep(), NO SetTimer quantization!)
    timeBeginPeriod(1);
    QueryPerformanceCounter(&nextFrameQpc);
    armFrameTimer(nextFrameQpc.QuadPart);

    const LONGLONG earlyTolQpc = static_cast<LONGLONG>(static_cast<double>(qpcFreq.QuadPart) * 0.00035);
    bool running = true;
    MSG msg{};
    while (running) {
        // Always drain all pending mouse/keyboard/UI messages immediately (0 ms latency)
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        LARGE_INTEGER nowQpc{};
        QueryPerformanceCounter(&nowQpc);
        if (nowQpc.QuadPart + earlyTolQpc >= nextFrameQpc.QuadPart) {
            onTickFrame();

            const LONGLONG periodQpc = getDesiredFramePeriodQpc();
            LARGE_INTEGER afterQpc{};
            QueryPerformanceCounter(&afterQpc);
            nextFrameQpc.QuadPart += periodQpc;
            if (nextFrameQpc.QuadPart < afterQpc.QuadPart - periodQpc / 2) {
                nextFrameQpc.QuadPart = afterQpc.QuadPart + periodQpc;
            }
            armFrameTimer(nextFrameQpc.QuadPart);
            continue;
        }

        armFrameTimer(nextFrameQpc.QuadPart);
        const DWORD waitRes = hFrameTimer
            ? MsgWaitForMultipleObjects(1, &hFrameTimer, FALSE, INFINITE, QS_ALLINPUT)
            : MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
        if (waitRes == WAIT_FAILED) {
            break;
        }
    }

    // 7. Clean shutdown
    if (hFrameTimer) {
        CancelWaitableTimer(hFrameTimer);
        CloseHandle(hFrameTimer);
        hFrameTimer = nullptr;
    }
    timeEndPeriod(1);

    if (cliOpts.fpsOverride == 0) {
        aq::JsonStorage::Save(config);
    }

    desktopHooks.Uninstall();
    trayIcon.Shutdown();
    controlWindow.Shutdown();
    audio.Shutdown();
    renderer.Shutdown();
    autoPause.Shutdown();
    workerHost.Shutdown();

    if (SUCCEEDED(comHr)) {
        CoUninitialize();
    }
    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }

    return 0;
}
