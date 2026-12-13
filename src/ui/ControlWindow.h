#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "../core/AppConfig.h"
#include <array>
#include <functional>

namespace aq {

struct ControlWindowCallbacks {
    std::function<void(const AppConfig&)> onConfigChanged;
    std::function<void()> onTogglePause;
    std::function<void()> onResetSettings;
    std::function<void()> onExitRequested;
    std::function<void()> onTriggerRareEvent;
    // Optional hook to let TrayIcon / single-instance wakeup handle messages on this HWND
    std::function<bool(UINT, WPARAM, LPARAM)> onExtraMessage;
};

class ControlWindow {
public:
    static constexpr const wchar_t* kWindowClassName = L"AsciiAquarium_ControlWindow";
    static constexpr const wchar_t* kContentClassName = L"AsciiAquarium_ControlContent";

    ControlWindow() = default;
    ~ControlWindow();

    ControlWindow(const ControlWindow&) = delete;
    ControlWindow& operator=(const ControlWindow&) = delete;

    bool Initialize(HINSTANCE hInstance,
                    const AppConfig& initialConfig,
                    bool initialUserPaused,
                    const ControlWindowCallbacks& callbacks);
    void Shutdown();

    void ShowAndRaise();
    void HideToTray();
    bool IsVisible() const;
    HWND GetHwnd() const { return hwnd_; }

    // Sync UI controls when state changes externally (e.g., from TrayIcon menu or Care XP unlock)
    void SyncFromConfig(const AppConfig& config, bool userPaused);

    // Update live resource monitor (called every ~1s)
    void UpdateStats(const RuntimeStats& stats, int careXp);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK StaticContentProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    LRESULT HandleMainMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleContentMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateResources();
    void DestroyResources();
    void CreateControls();
    void LayoutControls();
    void UpdateScrollBar();
    void ApplyLanguageAndState();
    void RefreshMonitorLabels();

    void OnCommand(WORD id, WORD notifyCode, HWND ctrlHwnd);
    void OnDrawItem(const DRAWITEMSTRUCT* dis);
    void PaintContentBackground(HDC hdc);
    void ScrollTo(int newScrollY);

    int S(int logicalPx) const;

    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND contentHwnd_ = nullptr;
    UINT dpi_ = 96;
    bool firstShow_ = true;

    AppConfig config_{};
    RuntimeStats stats_{};
    bool userPaused_ = false;
    bool creaturesExpanded_ = false;
    bool updatingControls_ = false;

    int scrollY_ = 0;
    int contentHeight_ = 620;
    int clientWidth_ = 460;
    int clientHeight_ = 620;

    // Card rects (in contentHwnd_ client coords) for clean painting
    RECT cardMonitor_{};
    RECT cardCreatures_{};
    RECT cardAppearance_{};
    RECT cardSystem_{};
    RECT ramBarRect_{};

    // GDI resources
    HBRUSH brushBg_ = nullptr;
    HBRUSH brushCard_ = nullptr;
    HBRUSH brushComboBg_ = nullptr;
    HFONT fontTitle_ = nullptr;
    HFONT fontSection_ = nullptr;
    HFONT fontBody_ = nullptr;
    HFONT fontSmall_ = nullptr;
    HFONT fontMono_ = nullptr;
    HICON iconBig_ = nullptr;
    HICON iconSmall_ = nullptr;

    // Section 1 controls
    HWND lblSecMonitor_ = nullptr;
    HWND lblRam_ = nullptr;
    HWND lblRamVal_ = nullptr;
    HWND lblCpu_ = nullptr;
    HWND lblCpuVal_ = nullptr;
    HWND lblFps_ = nullptr;
    HWND lblFpsVal_ = nullptr;
    HWND lblStatus_ = nullptr;
    HWND lblStatusVal_ = nullptr;
    HWND lblCareXp_ = nullptr;

    // Section 2 controls (Creatures)
    HWND btnCreaturesHeader_ = nullptr;
    struct SpeciesRowControls {
        HWND btnCheck = nullptr;
        HWND lblName = nullptr;
        HWND lblPreview = nullptr;
        HWND btnMinus = nullptr;
        HWND lblCount = nullptr;
        HWND btnPlus = nullptr;
    };
    std::array<SpeciesRowControls, kSpeciesCount> speciesRows_{};
    HWND lblOpacity_ = nullptr;
    HWND lblOpacityVal_ = nullptr;
    HWND sliderOpacity_ = nullptr;
    HWND lblFontSize_ = nullptr;
    std::array<HWND, 3> btnFontSize_{};
    HWND lblColorMotion_ = nullptr;
    HWND comboColorMotion_ = nullptr;

    // Section 3 controls (Background & Appearance)
    HWND lblSecAppearance_ = nullptr;
    HWND lblBackground_ = nullptr;
    std::array<HWND, 4> btnBgMode_{};
    HWND lblWallpaperNote_ = nullptr;
    HWND lblTheme_ = nullptr;
    std::array<HWND, 6> btnTheme_{};
    HWND lblSunbeams_ = nullptr;
    HWND btnSunbeams_ = nullptr;
    HWND lblClockThermo_ = nullptr;
    HWND btnClockThermo_ = nullptr;
    HWND lblRealTimeLighting_ = nullptr;
    HWND btnRealTimeLighting_ = nullptr;
    HWND lblMoonlight_ = nullptr;
    HWND btnMoonlight_ = nullptr;
    HWND lblPetals_ = nullptr;
    HWND btnPetals_ = nullptr;
    HWND lblRareEvents_ = nullptr;
    HWND btnRareEvents_ = nullptr;
    HWND lblContinuousRain_ = nullptr;
    HWND btnContinuousRain_ = nullptr;
    HWND btnTriggerEvent_ = nullptr;

    // Section 4 controls (System Settings)
    HWND lblSecSystem_ = nullptr;
    HWND lblAquariumPace_ = nullptr;
    std::array<HWND, 2> btnPace_{};
    HWND lblTargetFps_ = nullptr;
    std::array<HWND, 3> btnFps_{};
    HWND lblLanguage_ = nullptr;
    std::array<HWND, 2> btnLang_{};
    HWND lblSound_ = nullptr;
    HWND btnSound_ = nullptr;
    HWND lblAmbientSound_ = nullptr;
    HWND btnAmbientSound_ = nullptr;
    HWND lblAmbientVol_ = nullptr;
    HWND lblAmbientVolVal_ = nullptr;
    HWND sliderAmbientVol_ = nullptr;
    HWND lblFoodBox_ = nullptr;
    HWND btnFoodBox_ = nullptr;
    HWND lblAutostart_ = nullptr;
    HWND btnAutostart_ = nullptr;
    HWND lblBatterySaver_ = nullptr;
    HWND btnBatterySaver_ = nullptr;
    HWND lblPauseResume_ = nullptr;
    HWND btnPauseResume_ = nullptr;
    HWND btnReset_ = nullptr;
    HWND btnExit_ = nullptr;

    ControlWindowCallbacks callbacks_{};
};

} // namespace aq
