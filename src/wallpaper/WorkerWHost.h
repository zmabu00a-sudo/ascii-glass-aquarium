#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <string>

namespace aq {

// Callback invoked when display resolution, taskbar work area, or DPI changes.
// width/height: aquarium window client dimensions in physical pixels.
// clientWorkArea: taskbar-safe work area in aquarium client coordinates.
// dpiScale: DPI scale factor (1.0 = 96 DPI, 1.25 = 125%, etc.).
using DisplayChangeCallback = std::function<void(int width, int height, const RECT& clientWorkArea, float dpiScale)>;

// Callback for WM_WTSSESSION_CHANGE (wParam = WTS_SESSION_LOCK / WTS_SESSION_UNLOCK / ...).
using SessionChangeCallback = std::function<void(WPARAM wParam)>;

// Callback for WM_POWERBROADCAST (wParam, lParam).
using PowerBroadcastCallback = std::function<void(WPARAM wParam, LPARAM lParam)>;

// Callback for WM_PAINT on the aquarium window (blits cached backbuffer to HDC).
using PaintCallback = std::function<void(HDC hdc)>;

class WorkerWHost {
public:
    WorkerWHost() = default;
    ~WorkerWHost();

    WorkerWHost(const WorkerWHost&) = delete;
    WorkerWHost& operator=(const WorkerWHost&) = delete;

    // Creates the aquarium host window and attaches it behind Desktop icons via Progman/WorkerW.
    // Returns true on success.
    bool Initialize(HINSTANCE hInstance);

    // Destroys the aquarium window and restores the original Windows desktop wallpaper cleanly.
    void Shutdown();

    // Forces recalculation of monitor rect, taskbar work area, DPI, and window bounds.
    void RefreshGeometry();

    // Re-attaches behind WorkerW if Explorer restarted or Z-order changed.
    bool ReattachToDesktop();

    // Callbacks (optional, set before or after Initialize).
    void SetDisplayChangeCallback(DisplayChangeCallback cb) { m_onDisplayChange = std::move(cb); }
    void SetSessionChangeCallback(SessionChangeCallback cb) { m_onSessionChange = std::move(cb); }
    void SetPowerBroadcastCallback(PowerBroadcastCallback cb) { m_onPowerBroadcast = std::move(cb); }
    void SetPaintCallback(PaintCallback cb) { m_onPaint = std::move(cb); }

    HWND GetAquariumHwnd() const { return m_aquariumHwnd; }
    HWND GetWorkerWHwnd() const { return m_workerWHwnd; }
    HWND GetProgmanHwnd() const { return m_progmanHwnd; }

    // Screen-space rectangle of the target monitor (primary monitor).
    RECT GetMonitorRect() const { return m_monitorRect; }

    // Screen-space taskbar-safe work area (from SPI_GETWORKAREA).
    RECT GetWorkAreaRect() const { return m_workAreaRect; }

    // Taskbar-safe work area expressed in aquarium window client coordinates.
    RECT GetClientWorkArea() const { return m_clientWorkArea; }

    int GetWidth() const { return m_width; }
    int GetHeight() const { return m_height; }
    float GetDpiScale() const { return m_dpiScale; }
    bool IsAttached() const { return m_aquariumHwnd != nullptr && m_parentHwnd != nullptr; }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool FindOrSpawnWorkerW();
    void UpdateGeometryAndResize(bool notifyCallback);
    void RestoreWindowsWallpaper();
    float QueryDpiScale(HWND hwnd) const;

    HINSTANCE m_hInstance = nullptr;
    HWND m_aquariumHwnd = nullptr;
    HWND m_progmanHwnd = nullptr;
    HWND m_workerWHwnd = nullptr;
    HWND m_parentHwnd = nullptr;
    HWND m_defViewHwnd = nullptr;
    bool m_parentIsProgman = false;
    bool m_classRegistered = false;

    RECT m_monitorRect{0, 0, 1920, 1080};
    RECT m_workAreaRect{0, 0, 1920, 1040};
    RECT m_clientWorkArea{0, 0, 1920, 1040};
    int m_width = 1920;
    int m_height = 1080;
    float m_dpiScale = 1.0f;

    std::wstring m_savedWallpaperPath;

    DisplayChangeCallback m_onDisplayChange;
    SessionChangeCallback m_onSessionChange;
    PowerBroadcastCallback m_onPowerBroadcast;
    PaintCallback m_onPaint;
};

} // namespace aq
