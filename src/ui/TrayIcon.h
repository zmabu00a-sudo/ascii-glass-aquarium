#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include "../core/AppConfig.h"
#include <functional>

namespace aq {

struct TrayCallbacks {
    std::function<void()> onOpenControlPanel;
    std::function<void()> onTogglePause;
    std::function<void()> onToggleSound;
    std::function<void()> onExit;
};

class TrayIcon {
public:
    static constexpr UINT kTrayCallbackMsg = WM_APP + 101;
    static constexpr UINT kTrayIconId = 1;

    static constexpr UINT kCmdOpen = 40001;
    static constexpr UINT kCmdTogglePause = 40002;
    static constexpr UINT kCmdToggleSound = 40003;
    static constexpr UINT kCmdExit = 40004;

    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Initialize(HINSTANCE hInstance, HWND ownerHwnd, const TrayCallbacks& callbacks);
    void Shutdown();

    void UpdateState(Language lang, bool isPaused, bool soundEnabled);

    // Call from the owner window's WndProc. Returns true if message was handled.
    bool HandleWindowMessage(UINT msg, WPARAM wParam, LPARAM lParam);

private:
    bool AddIcon();
    void ShowContextMenu();

    HINSTANCE hInstance_ = nullptr;
    HWND ownerHwnd_ = nullptr;
    HICON icon_ = nullptr;
    bool ownedIcon_ = false;
    bool added_ = false;
    UINT taskbarCreatedMsg_ = 0;

    Language language_ = Language::Vietnamese;
    bool isPaused_ = false;
    bool soundEnabled_ = true;
    TrayCallbacks callbacks_{};
};

} // namespace aq
