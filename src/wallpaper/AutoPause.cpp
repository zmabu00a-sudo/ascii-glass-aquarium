#include "AutoPause.h"

#include <cstring>
#include <cwchar>
#include <iterator>

#ifndef PBT_POWERSETTINGCHANGE
#define PBT_POWERSETTINGCHANGE 0x8013
#endif

namespace aq {

namespace {

// Fallback constants so this file compiles cleanly on all MSVC/MinGW SDK versions.
#ifndef WTS_SESSION_LOCK
constexpr WPARAM kWtsSessionLock = 0x7;
#else
constexpr WPARAM kWtsSessionLock = WTS_SESSION_LOCK;
#endif

#ifndef WTS_SESSION_UNLOCK
constexpr WPARAM kWtsSessionUnlock = 0x8;
#else
constexpr WPARAM kWtsSessionUnlock = WTS_SESSION_UNLOCK;
#endif

#ifndef NOTIFY_FOR_THIS_SESSION
constexpr DWORD kNotifyForThisSession = 0;
#else
constexpr DWORD kNotifyForThisSession = NOTIFY_FOR_THIS_SESSION;
#endif

// GUID_CONSOLE_DISPLAY_STATE {6FE69556-704A-47A0-8F24-C28D936FDA47}
constexpr GUID kGuidConsoleDisplayState = {
    0x6FE69556, 0x704A, 0x47A0, {0x8F, 0x24, 0xC2, 0x8D, 0x93, 0x6F, 0xDA, 0x47}
};

constexpr DWORD kDwmwaCloaked = 14;

using WtsRegisterFn = BOOL(WINAPI*)(HWND, DWORD);
using WtsUnregisterFn = BOOL(WINAPI*)(HWND);
using DwmGetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);

bool IsExcludedDesktopShellClass(const wchar_t* cls) {
    return _wcsicmp(cls, L"Progman") == 0 ||
           _wcsicmp(cls, L"WorkerW") == 0 ||
           _wcsicmp(cls, L"Shell_TrayWnd") == 0 ||
           _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
           _wcsicmp(cls, L"AsciiAquarium_WallpaperWnd") == 0;
}

} // namespace

AutoPause::~AutoPause() {
    Shutdown();
}

void AutoPause::Initialize(HWND notifyHwnd) {
    Shutdown();
    m_notifyHwnd = notifyHwnd;
    if (m_notifyHwnd == nullptr) {
        return;
    }

    // Register WTS session lock/unlock notification dynamically (no extra link lib required).
    HMODULE wtsLib = LoadLibraryW(L"wtsapi32.dll");
    if (wtsLib != nullptr) {
        auto regFn = reinterpret_cast<WtsRegisterFn>(
            GetProcAddress(wtsLib, "WTSRegisterSessionNotification")
        );
        if (regFn != nullptr && regFn(m_notifyHwnd, kNotifyForThisSession)) {
            m_wtsRegistered = true;
        }
        FreeLibrary(wtsLib);
    }

    // Register monitor power state notifications (display on / off / dimmed).
    m_powerNotify = RegisterPowerSettingNotification(
        m_notifyHwnd,
        &kGuidConsoleDisplayState,
        DEVICE_NOTIFY_WINDOW_HANDLE
    );
}

void AutoPause::Shutdown() {
    if (m_powerNotify != nullptr) {
        UnregisterPowerSettingNotification(m_powerNotify);
        m_powerNotify = nullptr;
    }

    if (m_wtsRegistered && m_notifyHwnd != nullptr) {
        HMODULE wtsLib = LoadLibraryW(L"wtsapi32.dll");
        if (wtsLib != nullptr) {
            auto unregFn = reinterpret_cast<WtsUnregisterFn>(
                GetProcAddress(wtsLib, "WTSUnRegisterSessionNotification")
            );
            if (unregFn != nullptr) {
                unregFn(m_notifyHwnd);
            }
            FreeLibrary(wtsLib);
        }
        m_wtsRegistered = false;
    }

    m_notifyHwnd = nullptr;
}

void AutoPause::OnSessionChange(WPARAM wParam) {
    if (wParam == kWtsSessionLock) {
        m_sessionLocked = true;
        m_isPaused = true;
        m_reason = AutoPauseReason::SessionLocked;
    } else if (wParam == kWtsSessionUnlock) {
        m_sessionLocked = false;
        m_lastCheckTick = 0; // Force re-evaluation on next Update()
    }
}

void AutoPause::OnPowerBroadcast(WPARAM wParam, LPARAM lParam) {
    if (wParam == PBT_POWERSETTINGCHANGE && lParam != 0) {
        auto* setting = reinterpret_cast<const POWERBROADCAST_SETTING*>(lParam);
        if (std::memcmp(&setting->PowerSetting, &kGuidConsoleDisplayState, sizeof(GUID)) == 0 &&
            setting->DataLength >= sizeof(DWORD)) {
            DWORD state = *reinterpret_cast<const DWORD*>(setting->Data);
            // 0 = Display Off, 1 = Display On, 2 = Display Dimmed
            m_monitorOff = (state == 0);
            if (m_monitorOff) {
                m_isPaused = true;
                m_reason = AutoPauseReason::MonitorOff;
            } else {
                m_lastCheckTick = 0;
            }
        }
    } else if (wParam == PBT_APMSUSPEND) {
        m_monitorOff = true;
        m_isPaused = true;
        m_reason = AutoPauseReason::MonitorOff;
    } else if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
        m_monitorOff = false;
        m_lastCheckTick = 0;
    }
}

bool AutoPause::Update(HWND aquariumHwnd, const RECT& monitorRect, bool forceCheck) {
    const uint64_t now = GetTickCount64();
    if (!forceCheck && m_lastCheckTick != 0 && (now - m_lastCheckTick) < m_checkIntervalMs) {
        return m_isPaused;
    }
    m_lastCheckTick = now;

    if (m_monitorOff) {
        m_isPaused = true;
        m_reason = AutoPauseReason::MonitorOff;
        return true;
    }

    if (m_sessionLocked || IsInputDesktopLocked()) {
        m_isPaused = true;
        m_reason = AutoPauseReason::SessionLocked;
        return true;
    }

    if (IsMonitorCoveredByForegroundApp(aquariumHwnd, monitorRect)) {
        m_isPaused = true;
        m_reason = AutoPauseReason::FullscreenOrMaximizedApp;
        return true;
    }

    m_isPaused = false;
    m_reason = AutoPauseReason::None;
    return false;
}

bool AutoPause::IsInputDesktopLocked() const {
    HDESK hDesk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (hDesk == nullptr) {
        // Secure desktop (Winlogon / Lock Screen / UAC) denies OpenInputDesktop.
        return true;
    }
    CloseDesktop(hDesk);
    return false;
}

bool AutoPause::IsWindowCloaked(HWND hwnd) const {
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    bool loaded = false;
    if (dwm == nullptr) {
        dwm = LoadLibraryW(L"dwmapi.dll");
        loaded = (dwm != nullptr);
    }
    if (dwm == nullptr) {
        return false;
    }

    auto fn = reinterpret_cast<DwmGetWindowAttributeFn>(
        GetProcAddress(dwm, "DwmGetWindowAttribute")
    );
    bool isCloaked = false;
    if (fn != nullptr) {
        DWORD cloaked = 0;
        if (SUCCEEDED(fn(hwnd, kDwmwaCloaked, &cloaked, sizeof(cloaked)))) {
            isCloaked = (cloaked != 0);
        }
    }
    if (loaded) {
        FreeLibrary(dwm);
    }
    return isCloaked;
}

bool AutoPause::IsMonitorCoveredByForegroundApp(HWND aquariumHwnd, const RECT& monitorRect) const {
    HWND fg = GetForegroundWindow();
    if (fg == nullptr || fg == aquariumHwnd) {
        return false;
    }
    if (!IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }

    // Never pause because of our own windows (e.g., Control Panel).
    DWORD fgPid = 0;
    GetWindowThreadProcessId(fg, &fgPid);
    if (fgPid == GetCurrentProcessId()) {
        return false;
    }

    // Exclude Desktop / Shell / Taskbar windows.
    wchar_t cls[128] = {};
    if (GetClassNameW(fg, cls, static_cast<int>(std::size(cls))) > 0) {
        if (IsExcludedDesktopShellClass(cls)) {
            return false;
        }
    }

    if (IsWindowCloaked(fg)) {
        return false;
    }

    // Check which monitor the foreground window occupies vs. our aquarium monitor.
    HMONITOR aquariumMon = MonitorFromRect(&monitorRect, MONITOR_DEFAULTTOPRIMARY);
    HMONITOR fgMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    if (fgMon != aquariumMon) {
        return false;
    }

    // Maximized window on the aquarium monitor covers the visible desktop area.
    if (IsZoomed(fg)) {
        return true;
    }

    // Fullscreen / borderless fullscreen window covering the monitor rect.
    RECT fgRect{};
    if (!GetWindowRect(fg, &fgRect)) {
        return false;
    }

    constexpr LONG kTolerance = 8;
    const bool coversWidth =
        fgRect.left <= (monitorRect.left + kTolerance) &&
        fgRect.right >= (monitorRect.right - kTolerance);
    const bool coversHeight =
        fgRect.top <= (monitorRect.top + kTolerance) &&
        fgRect.bottom >= (monitorRect.bottom - kTolerance);

    return coversWidth && coversHeight;
}

} // namespace aq
