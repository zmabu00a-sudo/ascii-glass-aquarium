#include "WorkerWHost.h"

#include <cwchar>

#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace aq {

namespace {

constexpr wchar_t kAquariumWndClass[] = L"AsciiAquarium_WallpaperWnd";
constexpr UINT kMsgSpawnWorkerW = 0x052C;

struct EnumWorkerWContext {
    HWND defViewParent = nullptr;
    HWND defView = nullptr;
    HWND siblingWorkerW = nullptr;
};

BOOL CALLBACK EnumWindowsFindDefView(HWND topHwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumWorkerWContext*>(lParam);
    HWND defView = FindWindowExW(topHwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (defView != nullptr) {
        ctx->defViewParent = topHwnd;
        ctx->defView = defView;
        ctx->siblingWorkerW = FindWindowExW(nullptr, topHwnd, L"WorkerW", nullptr);
        return FALSE; // Found
    }
    return TRUE;
}

UINT g_taskbarCreatedMsg = 0;

} // namespace

WorkerWHost::~WorkerWHost() {
    Shutdown();
}

bool WorkerWHost::Initialize(HINSTANCE hInstance) {
    if (m_aquariumHwnd != nullptr) {
        return true;
    }
    m_hInstance = hInstance;

    // Save current desktop wallpaper path so we can cleanly restore it on exit.
    wchar_t wallpaperBuf[MAX_PATH] = {};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wallpaperBuf, 0)) {
        m_savedWallpaperPath = wallpaperBuf;
    }

    if (g_taskbarCreatedMsg == 0) {
        g_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &WorkerWHost::StaticWndProc;
    wc.hInstance = m_hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr; // Direct2D paints entire client area
    wc.lpszClassName = kAquariumWndClass;

    if (!RegisterClassExW(&wc)) {
        if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
    }
    m_classRegistered = true;

    FindOrSpawnWorkerW();

    // Compute initial primary monitor geometry before creating the window.
    HMONITOR hMon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        m_monitorRect = mi.rcMonitor;
        m_workAreaRect = mi.rcWork;
    } else {
        m_monitorRect = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &m_workAreaRect, 0);
    }
    m_width = m_monitorRect.right - m_monitorRect.left;
    m_height = m_monitorRect.bottom - m_monitorRect.top;

    // Create with WS_EX_LAYERED (required for Windows 11 24H2+ RaisedDesktop Progman composition)
    // plus WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW so it never steals focus or appears in Alt-Tab.
    DWORD exStyle = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    m_aquariumHwnd = CreateWindowExW(
        exStyle,
        kAquariumWndClass,
        L"ASCII Glass Aquarium",
        WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        m_monitorRect.left,
        m_monitorRect.top,
        m_width,
        m_height,
        nullptr,
        nullptr,
        m_hInstance,
        this
    );

    if (m_aquariumHwnd == nullptr) {
        return false;
    }

    if (m_parentHwnd != nullptr) {
        LONG_PTR style = GetWindowLongPtrW(m_aquariumHwnd, GWL_STYLE);
        style &= ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
        style |= WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
        SetWindowLongPtrW(m_aquariumHwnd, GWL_STYLE, style);
        SetParent(m_aquariumHwnd, m_parentHwnd);
    }

    // CRITICAL for Windows 11 24H2/25H2 RaisedDesktop:
    // SetLayeredWindowAttributes MUST be called AFTER SetParent + WS_CHILD so DWM
    // composites the child window inside WS_EX_NOREDIRECTIONBITMAP Progman.
    SetLayeredWindowAttributes(m_aquariumHwnd, 0, 255, LWA_ALPHA);

    UpdateGeometryAndResize(false);
    ShowWindow(m_aquariumHwnd, SW_SHOWNOACTIVATE);
    RedrawWindow(m_aquariumHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    UpdateWindow(m_aquariumHwnd);
    return true;
}

void WorkerWHost::Shutdown() {
    if (m_aquariumHwnd != nullptr) {
        HWND hwnd = m_aquariumHwnd;
        m_aquariumHwnd = nullptr;
        ShowWindow(hwnd, SW_HIDE);
        SetParent(hwnd, nullptr);
        DestroyWindow(hwnd);
    }

    if (m_classRegistered && m_hInstance != nullptr) {
        UnregisterClassW(kAquariumWndClass, m_hInstance);
        m_classRegistered = false;
    }

    if (m_parentHwnd != nullptr || m_progmanHwnd != nullptr) {
        RestoreWindowsWallpaper();
    }

    m_workerWHwnd = nullptr;
    m_progmanHwnd = nullptr;
    m_parentHwnd = nullptr;
    m_defViewHwnd = nullptr;
    m_parentIsProgman = false;
}

bool WorkerWHost::FindOrSpawnWorkerW() {
    m_progmanHwnd = FindWindowW(L"Progman", nullptr);
    m_workerWHwnd = nullptr;
    m_parentHwnd = nullptr;
    m_defViewHwnd = nullptr;
    m_parentIsProgman = false;

    if (m_progmanHwnd == nullptr) {
        return false;
    }

    // Step 1: Send 0x052C to Progman to split wallpaper layers (try both 0xD/0x1 and 0/0).
    DWORD_PTR result = 0;
    SendMessageTimeoutW(m_progmanHwnd, kMsgSpawnWorkerW, 0xD, 0x1, SMTO_NORMAL, 1000, &result);
    SendMessageTimeoutW(m_progmanHwnd, kMsgSpawnWorkerW, 0, 0, SMTO_NORMAL, 1000, &result);

    // Step 2: Check if SHELLDLL_DefView is a direct child of Progman (Windows 11 24H2+ raised desktop).
    // On Win11 24H2+, both SHELLDLL_DefView and WorkerW are children of Progman.
    // Attaching as a child of Progman placed directly behind SHELLDLL_DefView puts our aquarium
    // behind the desktop icons and in front of the static WorkerW wallpaper.
    HWND progmanDefView = FindWindowExW(m_progmanHwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (progmanDefView != nullptr) {
        m_defViewHwnd = progmanDefView;
        m_parentHwnd = m_progmanHwnd;
        m_parentIsProgman = true;

        // Also record the child WorkerW (if present) for wallpaper invalidation on shutdown.
        HWND child = nullptr;
        while ((child = FindWindowExW(m_progmanHwnd, child, L"WorkerW", nullptr)) != nullptr) {
            if (FindWindowExW(child, nullptr, L"SHELLDLL_DefView", nullptr) == nullptr) {
                m_workerWHwnd = child;
                break;
            }
        }
        return true;
    }

    // Step 3: Classic Windows 10 / older Windows 11 layout where SHELLDLL_DefView lives inside
    // a top-level WorkerW and the wallpaper target is the next sibling WorkerW.
    EnumWorkerWContext ctx{};
    EnumWindows(&EnumWindowsFindDefView, reinterpret_cast<LPARAM>(&ctx));
    m_defViewHwnd = ctx.defView;

    if (ctx.siblingWorkerW != nullptr) {
        m_workerWHwnd = ctx.siblingWorkerW;
        m_parentHwnd = m_workerWHwnd;
        m_parentIsProgman = false;
        return true;
    }

    // Final fallback: attach directly to Progman.
    m_parentHwnd = m_progmanHwnd;
    m_parentIsProgman = true;
    return true;
}

bool WorkerWHost::ReattachToDesktop() {
    if (m_aquariumHwnd == nullptr) {
        return false;
    }
    if (!FindOrSpawnWorkerW() || m_parentHwnd == nullptr) {
        return false;
    }
    LONG_PTR exStyle = GetWindowLongPtrW(m_aquariumHwnd, GWL_EXSTYLE);
    exStyle |= WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    SetWindowLongPtrW(m_aquariumHwnd, GWL_EXSTYLE, exStyle);

    LONG_PTR style = GetWindowLongPtrW(m_aquariumHwnd, GWL_STYLE);
    style &= ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
    style |= WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    SetWindowLongPtrW(m_aquariumHwnd, GWL_STYLE, style);
    SetParent(m_aquariumHwnd, m_parentHwnd);
    SetLayeredWindowAttributes(m_aquariumHwnd, 0, 255, LWA_ALPHA);
    UpdateGeometryAndResize(true);
    RedrawWindow(m_aquariumHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    UpdateWindow(m_aquariumHwnd);
    return true;
}

void WorkerWHost::RefreshGeometry() {
    UpdateGeometryAndResize(true);
}

void WorkerWHost::UpdateGeometryAndResize(bool notifyCallback) {
    HMONITOR hMon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        m_monitorRect = mi.rcMonitor;
        m_workAreaRect = mi.rcWork;
    } else {
        m_monitorRect = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        m_workAreaRect = m_monitorRect;
    }

    // Also query SPI_GETWORKAREA for the primary monitor's exact taskbar-safe work area.
    RECT spiWork{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &spiWork, 0)) {
        m_workAreaRect = spiWork;
    }

    m_width = m_monitorRect.right - m_monitorRect.left;
    m_height = m_monitorRect.bottom - m_monitorRect.top;
    if (m_width < 320) m_width = 320;
    if (m_height < 240) m_height = 240;

    // Client-space work area relative to the aquarium window origin.
    m_clientWorkArea.left = m_workAreaRect.left - m_monitorRect.left;
    m_clientWorkArea.top = m_workAreaRect.top - m_monitorRect.top;
    m_clientWorkArea.right = m_workAreaRect.right - m_monitorRect.left;
    m_clientWorkArea.bottom = m_workAreaRect.bottom - m_monitorRect.top;

    if (m_aquariumHwnd != nullptr) {
        POINT topLeft{0, 0};
        if (m_parentHwnd != nullptr) {
            POINT screenOrigin{m_monitorRect.left, m_monitorRect.top};
            if (ScreenToClient(m_parentHwnd, &screenOrigin)) {
                topLeft = screenOrigin;
            }
        } else {
            topLeft = {m_monitorRect.left, m_monitorRect.top};
        }

        HWND zOrder = HWND_TOP;
        UINT flags = SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED;
        if (m_parentIsProgman && m_defViewHwnd != nullptr) {
            // Place immediately behind SHELLDLL_DefView (desktop icons) and in front of WorkerW.
            zOrder = m_defViewHwnd;
        } else if (m_parentHwnd != nullptr) {
            zOrder = HWND_TOP;
        } else {
            flags |= SWP_NOZORDER;
        }

        SetWindowPos(m_aquariumHwnd, zOrder, topLeft.x, topLeft.y, m_width, m_height, flags);
        RedrawWindow(m_aquariumHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        UpdateWindow(m_aquariumHwnd);
        m_dpiScale = QueryDpiScale(m_aquariumHwnd);
    }

    if (notifyCallback && m_onDisplayChange) {
        m_onDisplayChange(m_width, m_height, m_clientWorkArea, m_dpiScale);
    }
}

void WorkerWHost::RestoreWindowsWallpaper() {
    wchar_t currentWallpaper[MAX_PATH] = {};
    std::wstring pathToRestore;

    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, currentWallpaper, 0) &&
        currentWallpaper[0] != L'\0') {
        pathToRestore = currentWallpaper;
    } else if (!m_savedWallpaperPath.empty()) {
        pathToRestore = m_savedWallpaperPath;
    }

    if (!pathToRestore.empty()) {
        SystemParametersInfoW(
            SPI_SETDESKWALLPAPER,
            0,
            const_cast<wchar_t*>(pathToRestore.c_str()),
            SPIF_SENDCHANGE
        );
    }

    if (m_workerWHwnd != nullptr && IsWindow(m_workerWHwnd)) {
        InvalidateRect(m_workerWHwnd, nullptr, TRUE);
        UpdateWindow(m_workerWHwnd);
    }
    if (m_progmanHwnd != nullptr && IsWindow(m_progmanHwnd)) {
        InvalidateRect(m_progmanHwnd, nullptr, TRUE);
        UpdateWindow(m_progmanHwnd);
    }
}

float WorkerWHost::QueryDpiScale(HWND hwnd) const {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow"));
        if (fn != nullptr && hwnd != nullptr) {
            UINT dpi = fn(hwnd);
            if (dpi >= 72) {
                return static_cast<float>(dpi) / 96.0f;
            }
        }
    }

    HDC hdc = GetDC(hwnd);
    int dpiX = 96;
    if (hdc != nullptr) {
        dpiX = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(hwnd, hdc);
    }
    return (dpiX >= 72) ? (static_cast<float>(dpiX) / 96.0f) : 1.0f;
}

LRESULT CALLBACK WorkerWHost::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WorkerWHost* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<WorkerWHost*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<WorkerWHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->HandleMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT WorkerWHost::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_taskbarCreatedMsg != 0 && msg == g_taskbarCreatedMsg) {
        ReattachToDesktop();
        return 0;
    }

    switch (msg) {
        case WM_ERASEBKGND:
            return 1; // Direct2D DIB backbuffer handles full background fill without flicker.

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc && m_onPaint) {
                m_onPaint(hdc);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DISPLAYCHANGE:
            UpdateGeometryAndResize(true);
            return 0;

        case WM_SETTINGCHANGE:
            if (wParam == SPI_SETWORKAREA || wParam == 0) {
                UpdateGeometryAndResize(true);
            }
            return 0;

        case WM_DPICHANGED:
            UpdateGeometryAndResize(true);
            return 0;

        case WM_WTSSESSION_CHANGE:
            if (m_onSessionChange) {
                m_onSessionChange(wParam);
            }
            return 0;

        case WM_POWERBROADCAST:
            if (m_onPowerBroadcast) {
                m_onPowerBroadcast(wParam, lParam);
            }
            return TRUE;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace aq
