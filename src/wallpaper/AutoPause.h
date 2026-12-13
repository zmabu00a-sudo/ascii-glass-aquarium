#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>

namespace aq {

enum class AutoPauseReason {
    None = 0,
    SessionLocked,
    MonitorOff,
    FullscreenOrMaximizedApp
};

class AutoPause {
public:
    AutoPause() = default;
    ~AutoPause();

    AutoPause(const AutoPause&) = delete;
    AutoPause& operator=(const AutoPause&) = delete;

    // Registers WTS session lock notifications and display power notifications on the given window.
    void Initialize(HWND notifyHwnd);
    void Shutdown();

    // Forward WM_WTSSESSION_CHANGE from the registered window.
    void OnSessionChange(WPARAM wParam);

    // Forward WM_POWERBROADCAST from the registered window.
    void OnPowerBroadcast(WPARAM wParam, LPARAM lParam);

    // Throttled check (~500ms interval unless forceCheck is true).
    // Returns true if the aquarium should hibernate/pause rendering & simulation.
    bool Update(HWND aquariumHwnd, const RECT& monitorRect, bool forceCheck = false);

    bool IsPaused() const { return m_isPaused; }
    AutoPauseReason GetReason() const { return m_reason; }

    void SetCheckIntervalMs(uint64_t intervalMs) { m_checkIntervalMs = intervalMs; }

private:
    bool IsInputDesktopLocked() const;
    bool IsMonitorCoveredByForegroundApp(HWND aquariumHwnd, const RECT& monitorRect) const;
    bool IsWindowCloaked(HWND hwnd) const;

    HWND m_notifyHwnd = nullptr;
    HPOWERNOTIFY m_powerNotify = nullptr;
    bool m_wtsRegistered = false;

    bool m_sessionLocked = false;
    bool m_monitorOff = false;
    bool m_isPaused = false;
    AutoPauseReason m_reason = AutoPauseReason::None;

    uint64_t m_lastCheckTick = 0;
    uint64_t m_checkIntervalMs = 500;
};

} // namespace aq
