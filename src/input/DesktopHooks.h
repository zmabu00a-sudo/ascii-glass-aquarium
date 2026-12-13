#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>

namespace aq {

enum class DesktopMouseEventType : uint8_t {
    Move = 0,
    LeftDown,
    LeftUp,
    LeftDoubleClick,
    RightDown
};

struct DesktopMouseEvent {
    DesktopMouseEventType type = DesktopMouseEventType::Move;
    int screenX = 0;
    int screenY = 0;
    uint64_t timestampMs = 0;
};

// Hybrid zero-stutter Desktop input listener:
// - Asynchronous Win32 Raw Input (RIDEV_INPUTSINK) tracks cursor movement and
//   privacy-strict keyboard bubble activity (never reads keycodes).
// - Lightweight WH_MOUSE_LL ignores WM_MOUSEMOVE on line 1 (zero cursor lag)
//   and intercepts ONLY Desktop Left/Right button DOWN+UP pairs for the FISH FOOD
//   box so neither a blue Desktop marquee nor the Windows context menu can leak.
class DesktopHooks {
public:
    DesktopHooks() = default;
    ~DesktopHooks();

    DesktopHooks(const DesktopHooks&) = delete;
    DesktopHooks& operator=(const DesktopHooks&) = delete;

    // Registers Raw Input on targetHwnd + lightweight click-only WH_MOUSE_LL.
    bool Install(HWND targetHwnd, HWND aquariumHwnd = nullptr);
    void Uninstall();

    bool IsInstalled() const { return m_installed; }

    // Call from targetHwnd's WndProc on WM_INPUT. Returns true if handled.
    bool HandleRawInput(LPARAM lParam);

    // Updates screen-space hitboxes of the docked FISH FOOD box (incl. lid) and bottom-left drop zone.
    void UpdateFoodBoxHitboxes(const RECT& dockScreenRect, const RECT& dropZoneScreenRect, bool foodBoxVisible);

    // Syncs holding state from FoodBox; call ResetHoldingState() on ESC / app focus loss / pause.
    void SetHoldingState(bool holding);
    void ResetHoldingState();

    // Lock-free poll for queued desktop mouse events.
    bool PollMouseEvent(DesktopMouseEvent& outEvent);

    // Atomically consumes and returns ambient keyboard bubble triggers.
    uint32_t ConsumeKeyboardBubbleEvents();

    void SetKeyboardBubbleCooldownMs(uint64_t cooldownMs);

private:
    static LRESULT CALLBACK MouseClickHookProc(int nCode, WPARAM wParam, LPARAM lParam);

    void ProcessMouseMoveRaw(const RAWMOUSE& mouse);
    void ProcessKeyboardInput(const RAWKEYBOARD& kb);
    bool IsPointOnDesktop(POINT pt) const;
    void PushMouseEvent(DesktopMouseEventType type, int x, int y, uint64_t nowMs);

    static constexpr uint32_t kQueueCapacity = 256; // Power of 2
    static constexpr uint32_t kQueueMask = kQueueCapacity - 1;

    bool m_installed = false;
    HWND m_targetHwnd = nullptr;
    HWND m_aquariumHwnd = nullptr;

    // Click-only WH_MOUSE_LL (WM_MOUSEMOVE is bypassed on line 1)
    HHOOK m_mouseHook = nullptr;
    bool m_holdingActive = false;
    bool m_swallowNextLButtonUp = false;
    bool m_swallowNextRButtonUp = false;
    bool m_foodBoxVisible = true;
    RECT m_dockScreenRect{0, 0, 0, 0};
    RECT m_dropZoneScreenRect{0, 0, 0, 0};
    static DesktopHooks* s_hookInstance;

    DesktopMouseEvent m_mouseQueue[kQueueCapacity]{};
    std::atomic<uint32_t> m_writeIndex{0};
    std::atomic<uint32_t> m_readIndex{0};

    // Double-click detection state (for glass tap when docked)
    uint64_t m_lastLeftDownMs = 0;
    int m_lastLeftDownX = 0;
    int m_lastLeftDownY = 0;

    // Throttle mouse-move flood (~60Hz max)
    uint64_t m_lastMouseMoveMs = 0;

    // Privacy-strict keyboard activity counter (no keycodes ever read or stored)
    std::atomic<uint32_t> m_keyboardBubbleCount{0};
    std::atomic<uint64_t> m_lastKeyboardBubbleMs{0};
    std::atomic<uint64_t> m_keyboardCooldownMs{1200};
};

} // namespace aq
