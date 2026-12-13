#include "DesktopHooks.h"

#include <cstdlib>
#include <cwchar>
#include <iterator>

namespace aq {

DesktopHooks* DesktopHooks::s_hookInstance = nullptr;

namespace {

bool IsDesktopRootClass(const wchar_t* cls) {
    return _wcsicmp(cls, L"Progman") == 0 ||
           _wcsicmp(cls, L"WorkerW") == 0 ||
           _wcsicmp(cls, L"AsciiAquarium_WallpaperWnd") == 0;
}

bool IsDesktopChildClass(const wchar_t* cls) {
    return _wcsicmp(cls, L"SysListView32") == 0 ||
           _wcsicmp(cls, L"SHELLDLL_DefView") == 0 ||
           _wcsicmp(cls, L"Progman") == 0 ||
           _wcsicmp(cls, L"WorkerW") == 0 ||
           _wcsicmp(cls, L"AsciiAquarium_WallpaperWnd") == 0;
}

} // namespace

DesktopHooks::~DesktopHooks() {
    Uninstall();
}

bool DesktopHooks::Install(HWND targetHwnd, HWND aquariumHwnd) {
    Uninstall();

    if (targetHwnd == nullptr) {
        return false;
    }

    m_targetHwnd = targetHwnd;
    m_aquariumHwnd = aquariumHwnd;
    m_writeIndex.store(0, std::memory_order_relaxed);
    m_readIndex.store(0, std::memory_order_relaxed);
    m_keyboardBubbleCount.store(0, std::memory_order_relaxed);
    m_lastKeyboardBubbleMs.store(0, std::memory_order_relaxed);
    m_lastLeftDownMs = 0;
    m_lastMouseMoveMs = 0;
    m_holdingActive = false;
    m_swallowNextLButtonUp = false;
    m_swallowNextRButtonUp = false;

    // 1. Asynchronous Raw Input for Mouse movement + privacy-strict Keyboard bubbles
    RAWINPUTDEVICE rids[2]{};
    rids[0].usUsagePage = 0x01;
    rids[0].usUsage = 0x02;
    rids[0].dwFlags = RIDEV_INPUTSINK;
    rids[0].hwndTarget = targetHwnd;

    rids[1].usUsagePage = 0x01;
    rids[1].usUsage = 0x06;
    rids[1].dwFlags = RIDEV_INPUTSINK;
    rids[1].hwndTarget = targetHwnd;

    if (!RegisterRawInputDevices(rids, 2, sizeof(RAWINPUTDEVICE))) {
        m_targetHwnd = nullptr;
        m_aquariumHwnd = nullptr;
        return false;
    }

    // 2. Click-only WH_MOUSE_LL (bypasses WM_MOUSEMOVE on line 1 for zero cursor lag)
    s_hookInstance = this;
    m_mouseHook = SetWindowsHookExW(
        WH_MOUSE_LL,
        &DesktopHooks::MouseClickHookProc,
        GetModuleHandleW(nullptr),
        0);

    m_installed = true;
    return true;
}

void DesktopHooks::Uninstall() {
    if (m_mouseHook != nullptr) {
        UnhookWindowsHookEx(m_mouseHook);
        m_mouseHook = nullptr;
    }
    if (s_hookInstance == this) {
        s_hookInstance = nullptr;
    }
    m_holdingActive = false;
    m_swallowNextLButtonUp = false;
    m_swallowNextRButtonUp = false;

    if (m_installed) {
        RAWINPUTDEVICE rids[2]{};
        rids[0].usUsagePage = 0x01;
        rids[0].usUsage = 0x02;
        rids[0].dwFlags = RIDEV_REMOVE;
        rids[0].hwndTarget = nullptr;

        rids[1].usUsagePage = 0x01;
        rids[1].usUsage = 0x06;
        rids[1].dwFlags = RIDEV_REMOVE;
        rids[1].hwndTarget = nullptr;

        RegisterRawInputDevices(rids, 2, sizeof(RAWINPUTDEVICE));
        m_installed = false;
    }
    m_targetHwnd = nullptr;
    m_aquariumHwnd = nullptr;
}

void DesktopHooks::UpdateFoodBoxHitboxes(const RECT& dockScreenRect,
                                         const RECT& dropZoneScreenRect,
                                         bool foodBoxVisible) {
    m_dockScreenRect = dockScreenRect;
    m_dropZoneScreenRect = dropZoneScreenRect;
    m_foodBoxVisible = foodBoxVisible;
}

void DesktopHooks::SetHoldingState(bool holding) {
    m_holdingActive = holding;
}

void DesktopHooks::ResetHoldingState() {
    m_holdingActive = false;
    m_swallowNextLButtonUp = false;
    m_swallowNextRButtonUp = false;
}

LRESULT CALLBACK DesktopHooks::MouseClickHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    // CRITICAL: Never process WM_MOUSEMOVE inside WH_MOUSE_LL so system cursor stays 100% smooth.
    if (wParam == WM_MOUSEMOVE) {
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    if (nCode == HC_ACTION && s_hookInstance != nullptr && lParam != 0) {
        auto* self = s_hookInstance;

        // 1. Paired button-UP consumption (always swallow paired UP regardless of cursor position)
        if (wParam == WM_LBUTTONUP && self->m_swallowNextLButtonUp) {
            self->m_swallowNextLButtonUp = false;
            return 1;
        }
        if (wParam == WM_RBUTTONUP && self->m_swallowNextRButtonUp) {
            self->m_swallowNextRButtonUp = false;
            return 1;
        }

        // 2. Only inspect Left/Right button DOWN on Desktop
        if (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN) {
            const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
            if (self->IsPointOnDesktop(info->pt)) {
                const uint64_t nowMs = GetTickCount64();

                if (wParam == WM_LBUTTONDOWN) {
                    if (!self->m_holdingActive) {
                        // DOCKED: Check if user clicked inside the FISH FOOD box hitbox
                        if (self->m_foodBoxVisible && PtInRect(&self->m_dockScreenRect, info->pt)) {
                            self->m_holdingActive = true;
                            self->m_swallowNextLButtonUp = true;
                            self->m_lastLeftDownMs = 0;
                            self->PushMouseEvent(DesktopMouseEventType::LeftDown, info->pt.x, info->pt.y, nowMs);
                            return 1; // Consume DOWN+UP pair so Desktop never starts a blue selection box
                        }

                        // Normal Desktop click: detect double-click for glass tap, but NEVER consume click
                        const UINT dblClickTime = GetDoubleClickTime();
                        const int maxDx = GetSystemMetrics(SM_CXDOUBLECLK);
                        const int maxDy = GetSystemMetrics(SM_CYDOUBLECLK);
                        const bool isDoubleClick =
                            (self->m_lastLeftDownMs != 0) &&
                            ((nowMs - self->m_lastLeftDownMs) <= dblClickTime) &&
                            (std::abs(info->pt.x - self->m_lastLeftDownX) <= maxDx) &&
                            (std::abs(info->pt.y - self->m_lastLeftDownY) <= maxDy);

                        if (isDoubleClick) {
                            self->m_lastLeftDownMs = 0;
                            self->PushMouseEvent(DesktopMouseEventType::LeftDoubleClick, info->pt.x, info->pt.y, nowMs);
                        } else {
                            self->m_lastLeftDownMs = nowMs;
                            self->m_lastLeftDownX = info->pt.x;
                            self->m_lastLeftDownY = info->pt.y;
                        }
                        return CallNextHookEx(nullptr, nCode, wParam, lParam);
                    } else {
                        // HOLDING: Drop box if clicked in bottom-left drop zone, else sprinkle food
                        if (PtInRect(&self->m_dropZoneScreenRect, info->pt)) {
                            self->m_holdingActive = false;
                        }
                        self->m_swallowNextLButtonUp = true;
                        self->PushMouseEvent(DesktopMouseEventType::LeftDown, info->pt.x, info->pt.y, nowMs);
                        return 1; // Consume DOWN+UP pair so Desktop never draws selection box
                    }
                }

                if (wParam == WM_RBUTTONDOWN) {
                    if (self->m_holdingActive) {
                        // HOLDING: Put box back on desk & consume both DOWN and paired UP
                        self->m_holdingActive = false;
                        self->m_swallowNextRButtonUp = true;
                        self->PushMouseEvent(DesktopMouseEventType::RightDown, info->pt.x, info->pt.y, nowMs);
                        return 1;
                    }
                    // DOCKED: Let normal Windows Desktop right-click menu open untouched
                    return CallNextHookEx(nullptr, nCode, wParam, lParam);
                }
            }
        }
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

bool DesktopHooks::HandleRawInput(LPARAM lParam) {
    if (!m_installed || lParam == 0) {
        return false;
    }

    alignas(8) BYTE buf[128]{};
    UINT size = sizeof(buf);
    const UINT copied = GetRawInputData(
        reinterpret_cast<HRAWINPUT>(lParam),
        RID_INPUT,
        buf,
        &size,
        sizeof(RAWINPUTHEADER));

    if (copied == static_cast<UINT>(-1) || copied < sizeof(RAWINPUTHEADER)) {
        return false;
    }

    const auto* raw = reinterpret_cast<const RAWINPUT*>(buf);
    if (raw->header.dwType == RIM_TYPEMOUSE) {
        ProcessMouseMoveRaw(raw->data.mouse);
        return true;
    }
    if (raw->header.dwType == RIM_TYPEKEYBOARD) {
        ProcessKeyboardInput(raw->data.keyboard);
        return true;
    }
    return false;
}

void DesktopHooks::ProcessMouseMoveRaw(const RAWMOUSE& mouse) {
    // Only track cursor movement here (throttled to ~60Hz); clicks are handled cleanly by MouseClickHookProc.
    if (mouse.lLastX == 0 && mouse.lLastY == 0) {
        return;
    }

    const uint64_t nowMs = GetTickCount64();
    if ((nowMs - m_lastMouseMoveMs) < 16) {
        return;
    }
    m_lastMouseMoveMs = nowMs;

    POINT pt{};
    if (!GetCursorPos(&pt)) {
        return;
    }

    if (!IsPointOnDesktop(pt)) {
        return;
    }

    PushMouseEvent(DesktopMouseEventType::Move, pt.x, pt.y, nowMs);
}

void DesktopHooks::ProcessKeyboardInput(const RAWKEYBOARD& kb) {
    // PRIVACY GUARANTEE:
    // kb.VKey, kb.MakeCode, and character content are intentionally NEVER read, logged, or stored.
    if ((kb.Flags & RI_KEY_BREAK) != 0) {
        return;
    }

    const uint64_t nowMs = GetTickCount64();
    const uint64_t cooldown = m_keyboardCooldownMs.load(std::memory_order_relaxed);
    const uint64_t lastMs = m_lastKeyboardBubbleMs.load(std::memory_order_relaxed);

    if (lastMs == 0 || (nowMs - lastMs) >= cooldown) {
        m_lastKeyboardBubbleMs.store(nowMs, std::memory_order_relaxed);
        m_keyboardBubbleCount.fetch_add(1, std::memory_order_acq_rel);
    }
}

bool DesktopHooks::PollMouseEvent(DesktopMouseEvent& outEvent) {
    const uint32_t readIdx = m_readIndex.load(std::memory_order_relaxed);
    const uint32_t writeIdx = m_writeIndex.load(std::memory_order_acquire);
    if (readIdx == writeIdx) {
        return false;
    }

    outEvent = m_mouseQueue[readIdx & kQueueMask];
    m_readIndex.store(readIdx + 1, std::memory_order_release);
    return true;
}

uint32_t DesktopHooks::ConsumeKeyboardBubbleEvents() {
    return m_keyboardBubbleCount.exchange(0, std::memory_order_acq_rel);
}

void DesktopHooks::SetKeyboardBubbleCooldownMs(uint64_t cooldownMs) {
    m_keyboardCooldownMs.store(cooldownMs, std::memory_order_relaxed);
}

bool DesktopHooks::IsPointOnDesktop(POINT pt) const {
    HWND hit = WindowFromPoint(pt);
    if (hit == nullptr) {
        return false;
    }

    if (m_aquariumHwnd != nullptr && (hit == m_aquariumHwnd || IsChild(m_aquariumHwnd, hit))) {
        return true;
    }

    wchar_t rootCls[64] = {};
    HWND root = GetAncestor(hit, GA_ROOT);
    if (root != nullptr && GetClassNameW(root, rootCls, static_cast<int>(std::size(rootCls))) > 0) {
        if (IsDesktopRootClass(rootCls)) {
            return true;
        }
    }

    wchar_t hitCls[64] = {};
    if (GetClassNameW(hit, hitCls, static_cast<int>(std::size(hitCls))) > 0) {
        if (IsDesktopRootClass(hitCls)) {
            return true;
        }
        if (IsDesktopChildClass(hitCls) && root == nullptr) {
            return true;
        }
    }

    return false;
}

void DesktopHooks::PushMouseEvent(DesktopMouseEventType type, int x, int y, uint64_t nowMs) {
    const uint32_t writeIdx = m_writeIndex.load(std::memory_order_relaxed);
    const uint32_t readIdx = m_readIndex.load(std::memory_order_acquire);

    if ((writeIdx - readIdx) >= kQueueCapacity) {
        return;
    }

    DesktopMouseEvent& slot = m_mouseQueue[writeIdx & kQueueMask];
    slot.type = type;
    slot.screenX = x;
    slot.screenY = y;
    slot.timestampMs = nowMs;

    m_writeIndex.store(writeIdx + 1, std::memory_order_release);
}

} // namespace aq
