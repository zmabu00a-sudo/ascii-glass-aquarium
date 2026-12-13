#include "TrayIcon.h"
#include "../core/Localization.h"
#include "../../assets/resource.h"

#include <cwchar>

namespace aq {

TrayIcon::~TrayIcon() {
    Shutdown();
}

bool TrayIcon::Initialize(HINSTANCE hInstance, HWND ownerHwnd, const TrayCallbacks& callbacks) {
    hInstance_ = hInstance;
    ownerHwnd_ = ownerHwnd;
    callbacks_ = callbacks;
    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    int smCx = GetSystemMetrics(SM_CXSMICON);
    int smCy = GetSystemMetrics(SM_CYSMICON);
    icon_ = static_cast<HICON>(LoadImageW(
        hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, smCx, smCy, LR_DEFAULTCOLOR));
    if (icon_) {
        ownedIcon_ = true;
    } else {
        icon_ = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
        ownedIcon_ = false;
    }
    if (!icon_) {
        icon_ = LoadIconW(nullptr, IDI_APPLICATION);
        ownedIcon_ = false;
    }

    return AddIcon();
}

void TrayIcon::Shutdown() {
    if (added_ && ownerHwnd_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = ownerHwnd_;
        nid.uID = kTrayIconId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        added_ = false;
    }
    if (icon_ && ownedIcon_) {
        DestroyIcon(icon_);
    }
    icon_ = nullptr;
    ownedIcon_ = false;
    ownerHwnd_ = nullptr;
}

bool TrayIcon::AddIcon() {
    if (!ownerHwnd_) return false;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = ownerHwnd_;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = kTrayCallbackMsg;
    nid.hIcon = icon_;
    wcsncpy(nid.szTip, Tr(language_, StrId::TrayTooltip), 127);
    nid.szTip[127] = L'\0';

    if (Shell_NotifyIconW(NIM_ADD, &nid)) {
        added_ = true;
        return true;
    }
    return false;
}

void TrayIcon::UpdateState(Language lang, bool isPaused, bool soundEnabled) {
    const bool langChanged = (language_ != lang);
    language_ = lang;
    isPaused_ = isPaused;
    soundEnabled_ = soundEnabled;

    if (added_ && ownerHwnd_ && langChanged) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = ownerHwnd_;
        nid.uID = kTrayIconId;
        nid.uFlags = NIF_TIP;
        wcsncpy(nid.szTip, Tr(language_, StrId::TrayTooltip), 127);
        nid.szTip[127] = L'\0';
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }
}

void TrayIcon::ShowContextMenu() {
    if (!ownerHwnd_) return;

    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, kCmdOpen, Tr(language_, StrId::TrayOpenControlPanel));
    SetMenuDefaultItem(menu, kCmdOpen, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdTogglePause,
                Tr(language_, isPaused_ ? StrId::TrayResume : StrId::TrayPause));
    AppendMenuW(menu, MF_STRING, kCmdToggleSound,
                Tr(language_, soundEnabled_ ? StrId::TraySoundOn : StrId::TraySoundOff));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, Tr(language_, StrId::TrayExit));

    POINT pt{};
    GetCursorPos(&pt);

    SetForegroundWindow(ownerHwnd_);
    UINT cmd = static_cast<UINT>(TrackPopupMenu(
        menu,
        TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
        pt.x, pt.y, 0, ownerHwnd_, nullptr));
    PostMessageW(ownerHwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);

    switch (cmd) {
        case kCmdOpen:
            if (callbacks_.onOpenControlPanel) callbacks_.onOpenControlPanel();
            break;
        case kCmdTogglePause:
            if (callbacks_.onTogglePause) callbacks_.onTogglePause();
            break;
        case kCmdToggleSound:
            if (callbacks_.onToggleSound) callbacks_.onToggleSound();
            break;
        case kCmdExit:
            if (callbacks_.onExit) callbacks_.onExit();
            break;
        default:
            break;
    }
}

bool TrayIcon::HandleWindowMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMsg_ != 0 && msg == taskbarCreatedMsg_) {
        added_ = false;
        AddIcon();
        return true;
    }

    if (msg == kTrayCallbackMsg) {
        const UINT event = LOWORD(lParam);
        switch (event) {
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
                if (callbacks_.onOpenControlPanel) {
                    callbacks_.onOpenControlPanel();
                }
                return true;
            case WM_RBUTTONUP:
            case WM_CONTEXTMENU:
                ShowContextMenu();
                return true;
            default:
                return false;
        }
    }

    (void)wParam;
    return false;
}

} // namespace aq
