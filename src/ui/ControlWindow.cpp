#include "ControlWindow.h"
#include "../core/Localization.h"
#include "../../assets/resource.h"

#include <commctrl.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>

namespace aq {

namespace {

// Dark OLED palette
constexpr COLORREF kColWindowBg      = RGB(14, 20, 27);
constexpr COLORREF kColCardBg        = RGB(21, 30, 40);
constexpr COLORREF kColCardBorder    = RGB(36, 52, 70);
constexpr COLORREF kColTextPrimary   = RGB(230, 237, 243);
constexpr COLORREF kColTextSecondary = RGB(142, 160, 180);
constexpr COLORREF kColTextMuted     = RGB(104, 122, 142);
constexpr COLORREF kColAccentCyan    = RGB(56, 232, 255);
constexpr COLORREF kColAccentGreen   = RGB(59, 209, 136);
constexpr COLORREF kColAccentAmber   = RGB(255, 184, 77);
constexpr COLORREF kColDangerRed     = RGB(224, 82, 96);
constexpr COLORREF kColDangerBg      = RGB(66, 24, 30);
constexpr COLORREF kColBtnNormal     = RGB(28, 40, 54);
constexpr COLORREF kColBtnPressed    = RGB(36, 52, 70);
constexpr COLORREF kColBtnActiveBg   = RGB(18, 56, 72);
constexpr COLORREF kColBtnBorder     = RGB(48, 68, 90);
constexpr COLORREF kColBtnDisabledBg = RGB(22, 30, 39);
constexpr COLORREF kColBarTrack      = RGB(14, 22, 30);

constexpr COLORREF kThemeSwatches[6] = {
    RGB(56, 232, 255),  // OLED Cyan
    RGB(255, 184, 77),  // Amber Retro
    RGB(69, 240, 168),  // Deep Emerald
    RGB(255, 130, 178), // Midnight Sakura
    RGB(216, 226, 236), // Mono Glass
    RGB(165, 180, 252)  // Moonlit Tide / Đêm Thơ Mộng
};

// Control IDs
enum CtrlId : WORD {
    kIdCreaturesHeader = 1001,
    kIdSpeciesCheckBase = 1100,   // + 0..6
    kIdSpeciesMinusBase = 1120,   // + 0..6
    kIdSpeciesPlusBase  = 1140,   // + 0..6
    kIdOpacitySlider    = 1200,
    kIdFontSizeBase     = 1210,   // + 0..2
    kIdColorMotionCombo = 1220,
    kIdBgModeBase       = 1300,   // + 0..3
    kIdThemeBase        = 1320,   // + 0..5
    kIdSunbeamsToggle   = 1340,
    kIdClockThermoToggle = 1341,
    kIdRealTimeLightingToggle = 1342,
    kIdRareEventsToggle = 1343,
    kIdBtnTriggerEvent  = 1344,
    kIdContinuousRainToggle = 1345,
    kIdMoonlightToggle  = 1346,
    kIdPetalsToggle     = 1347,
    kIdPaceBase         = 1390,   // + 0..1
    kIdFpsBase          = 1400,   // + 0..2
    kIdLangBase         = 1410,   // + 0..1
    kIdSoundToggle      = 1420,
    kIdFoodBoxToggle    = 1421,
    kIdAutostartToggle  = 1422,
    kIdBatteryToggle    = 1423,
    kIdPauseToggle      = 1424,
    kIdAmbientToggle    = 1425,
    kIdAmbientVolSlider = 1426,
    kIdBtnReset         = 1500,
    kIdBtnExit          = 1501
};

void EnableProcessDarkMode() {
    HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (!uxtheme) return;

    // Ordinal 135: SetPreferredAppMode(PreferredAppMode::ForceDark = 2) on Win10 1903+ / Win11
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    auto setPreferred = reinterpret_cast<SetPreferredAppModeFn>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135))));
    if (setPreferred) {
        setPreferred(2); // ForceDark
    }

    using FlushMenuThemesFn = void(WINAPI*)();
    auto flushThemes = reinterpret_cast<FlushMenuThemesFn>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136))));
    if (flushThemes) {
        flushThemes();
    }
}

void ApplyDarkControlTheme(HWND hwnd, const wchar_t* themeName) {
    if (!hwnd) return;
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme) {
        uxtheme = LoadLibraryW(L"uxtheme.dll");
    }
    if (!uxtheme) return;

    // Ordinal 133: AllowDarkModeForWindow(HWND, BOOL)
    using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
    auto allowDark = reinterpret_cast<AllowDarkModeForWindowFn>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(133))));
    if (allowDark) {
        allowDark(hwnd, TRUE);
    }

    using SetWindowThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    auto setTheme = reinterpret_cast<SetWindowThemeFn>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, "SetWindowTheme")));
    if (setTheme) {
        setTheme(hwnd, themeName, nullptr);
    }
}

void ApplyDarkTitleBar(HWND hwnd) {
    BOOL useDark = TRUE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win10 20H1+ / Win11), fallback 19
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark)))) {
        DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));
    }
}

void FillRoundRect(HDC hdc, const RECT& r, int radius, COLORREF fillCol, COLORREF borderCol) {
    HBRUSH brush = CreateSolidBrush(fillCol);
    HPEN pen = CreatePen(PS_SOLID, 1, borderCol);
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

UINT QueryWindowDpi(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
        if (fn && hwnd) {
            UINT d = fn(hwnd);
            if (d >= 96) return d;
        }
    }
    HDC hdc = GetDC(hwnd);
    UINT d = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX)) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return d >= 96 ? d : 96;
}

} // namespace

ControlWindow::~ControlWindow() {
    Shutdown();
}

int ControlWindow::S(int logicalPx) const {
    return MulDiv(logicalPx, static_cast<int>(dpi_), 96);
}

bool ControlWindow::Initialize(HINSTANCE hInstance,
                               const AppConfig& initialConfig,
                               bool initialUserPaused,
                               const ControlWindowCallbacks& callbacks) {
    hInstance_ = hInstance;
    config_ = initialConfig;
    userPaused_ = initialUserPaused;
    callbacks_ = callbacks;

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    iconBig_ = static_cast<HICON>(LoadImageW(
        hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    iconSmall_ = static_cast<HICON>(LoadImageW(
        hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = StaticWndProc;
    wc.hInstance = hInstance_;
    wc.hIcon = iconBig_;
    wc.hIconSm = iconSmall_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);

    WNDCLASSEXW cwc{};
    cwc.cbSize = sizeof(cwc);
    cwc.style = CS_HREDRAW | CS_VREDRAW;
    cwc.lpfnWndProc = StaticContentProc;
    cwc.hInstance = hInstance_;
    cwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cwc.hbrBackground = nullptr;
    cwc.lpszClassName = kContentClassName;
    RegisterClassExW(&cwc);

    EnableProcessDarkMode();

    dpi_ = QueryWindowDpi(nullptr);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VSCROLL;
    RECT wr{0, 0, S(460), S(620)};
    AdjustWindowRectEx(&wr, style, FALSE, WS_EX_APPWINDOW);

    hwnd_ = CreateWindowExW(
        WS_EX_APPWINDOW,
        kWindowClassName,
        Tr(config_.language, StrId::AppTitle),
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top,
        nullptr, nullptr, hInstance_, this);

    if (!hwnd_) return false;

    dpi_ = QueryWindowDpi(hwnd_);
    ApplyDarkTitleBar(hwnd_);
    ApplyDarkControlTheme(hwnd_, L"DarkMode_Explorer");
    CreateResources();

    RECT cr{};
    GetClientRect(hwnd_, &cr);
    clientWidth_ = cr.right - cr.left;
    clientHeight_ = cr.bottom - cr.top;

    contentHwnd_ = CreateWindowExW(
        0,
        kContentClassName,
        L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0, 0, clientWidth_, clientHeight_,
        hwnd_, nullptr, hInstance_, this);

    if (!contentHwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }

    CreateControls();
    ApplyLanguageAndState();
    LayoutControls();
    return true;
}

void ControlWindow::Shutdown() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        contentHwnd_ = nullptr;
    }
    DestroyResources();
    if (iconBig_) {
        DestroyIcon(iconBig_);
        iconBig_ = nullptr;
    }
    if (iconSmall_) {
        DestroyIcon(iconSmall_);
        iconSmall_ = nullptr;
    }
}

void ControlWindow::ShowAndRaise() {
    if (!hwnd_) return;

    if (firstShow_) {
        firstShow_ = false;
        RECT workArea{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
        RECT wr{};
        GetWindowRect(hwnd_, &wr);
        const int w = wr.right - wr.left;
        const int h = wr.bottom - wr.top;
        const int x = workArea.right - w - S(24);
        const int y = workArea.bottom - h - S(24);
        SetWindowPos(hwnd_, HWND_TOP,
                     std::max<int>(workArea.left, x),
                     std::max<int>(workArea.top, y),
                     0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }

    if (IsIconic(hwnd_)) {
        ShowWindow(hwnd_, SW_RESTORE);
    } else {
        ShowWindow(hwnd_, SW_SHOW);
    }
    SetForegroundWindow(hwnd_);
    BringWindowToTop(hwnd_);
    InvalidateRect(contentHwnd_, nullptr, TRUE);
}

void ControlWindow::HideToTray() {
    if (hwnd_) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

bool ControlWindow::IsVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

void ControlWindow::SyncFromConfig(const AppConfig& config, bool userPaused) {
    config_ = config;
    userPaused_ = userPaused;
    if (hwnd_) {
        ApplyLanguageAndState();
        LayoutControls();
        InvalidateRect(contentHwnd_, nullptr, TRUE);
    }
}

void ControlWindow::UpdateStats(const RuntimeStats& stats, int careXp) {
    stats_ = stats;
    config_.careXp = careXp;
    if (!hwnd_ || !IsWindowVisible(hwnd_)) return;
    RefreshMonitorLabels();
    InvalidateRect(contentHwnd_, &ramBarRect_, FALSE);
}

void ControlWindow::CreateResources() {
    DestroyResources();

    brushBg_ = CreateSolidBrush(kColWindowBg);
    brushCard_ = CreateSolidBrush(kColCardBg);
    brushComboBg_ = CreateSolidBrush(kColBtnNormal);

    auto makeFont = [&](int pt, int weight, const wchar_t* face, bool italic = false) -> HFONT {
        const int height = -MulDiv(pt, static_cast<int>(dpi_), 72);
        return CreateFontW(height, 0, 0, 0, weight, italic ? TRUE : FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    };

    fontTitle_   = makeFont(11, FW_SEMIBOLD, L"Segoe UI");
    fontSection_ = makeFont(10, FW_SEMIBOLD, L"Segoe UI");
    fontBody_    = makeFont(9,  FW_NORMAL,   L"Segoe UI");
    fontSmall_   = makeFont(8,  FW_NORMAL,   L"Segoe UI", true);
    fontMono_    = makeFont(9,  FW_NORMAL,   L"Consolas");
}

void ControlWindow::DestroyResources() {
    auto del = [](HGDIOBJ& obj) {
        if (obj) {
            DeleteObject(obj);
            obj = nullptr;
        }
    };
    HGDIOBJ o;
    o = brushBg_; del(o); brushBg_ = nullptr;
    o = brushCard_; del(o); brushCard_ = nullptr;
    o = brushComboBg_; del(o); brushComboBg_ = nullptr;
    o = fontTitle_; del(o); fontTitle_ = nullptr;
    o = fontSection_; del(o); fontSection_ = nullptr;
    o = fontBody_; del(o); fontBody_ = nullptr;
    o = fontSmall_; del(o); fontSmall_ = nullptr;
    o = fontMono_; del(o); fontMono_ = nullptr;
}

void ControlWindow::CreateControls() {
    auto mkLabel = [&](const wchar_t* text, HFONT font, DWORD extraStyle = 0) -> HWND {
        HWND h = CreateWindowExW(0, L"STATIC", text,
                                 WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | extraStyle,
                                 0, 0, 10, 10, contentHwnd_, nullptr, hInstance_, nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        return h;
    };
    auto mkBtn = [&](WORD id, const wchar_t* text, HFONT font) -> HWND {
        HWND h = CreateWindowExW(0, L"BUTTON", text,
                                 WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
                                 0, 0, 10, 10, contentHwnd_,
                                 reinterpret_cast<HMENU>(static_cast<uintptr_t>(id)),
                                 hInstance_, nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        return h;
    };

    // Section 1: Resource Monitor
    lblSecMonitor_ = mkLabel(L"", fontSection_);
    lblRam_        = mkLabel(L"", fontBody_);
    lblRamVal_     = mkLabel(L"0.0 MB / 100 MB", fontMono_, SS_RIGHT);
    lblCpu_        = mkLabel(L"", fontBody_);
    lblCpuVal_     = mkLabel(L"0.0%", fontMono_);
    lblFps_        = mkLabel(L"", fontBody_);
    lblFpsVal_     = mkLabel(L"0 FPS", fontMono_);
    lblStatus_     = mkLabel(L"", fontBody_);
    lblStatusVal_  = mkLabel(L"", fontBody_);
    lblCareXp_     = mkLabel(L"", fontBody_, SS_RIGHT);

    // Section 2: Collapsible Sea Creatures
    btnCreaturesHeader_ = mkBtn(kIdCreaturesHeader, L"", fontSection_);
    for (size_t i = 0; i < kSpeciesCount; ++i) {
        auto& row = speciesRows_[i];
        row.btnCheck   = mkBtn(static_cast<WORD>(kIdSpeciesCheckBase + i), L"", fontBody_);
        row.lblName    = mkLabel(L"", fontBody_);
        row.lblPreview = mkLabel(kSpeciesTable[i].previewAscii, fontMono_);
        row.btnMinus   = mkBtn(static_cast<WORD>(kIdSpeciesMinusBase + i), L"-", fontBody_);
        row.lblCount   = mkLabel(L"1", fontMono_, SS_CENTER);
        row.btnPlus    = mkBtn(static_cast<WORD>(kIdSpeciesPlusBase + i), L"+", fontBody_);
    }

    lblOpacity_    = mkLabel(L"", fontBody_);
    lblOpacityVal_ = mkLabel(L"85%", fontMono_, SS_RIGHT);
    sliderOpacity_ = CreateWindowExW(
        0, TRACKBAR_CLASSW, L"",
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        0, 0, 10, 10, contentHwnd_,
        reinterpret_cast<HMENU>(static_cast<uintptr_t>(kIdOpacitySlider)),
        hInstance_, nullptr);
    SendMessageW(sliderOpacity_, TBM_SETRANGE, TRUE, MAKELONG(25, 100));
    SendMessageW(sliderOpacity_, TBM_SETPAGESIZE, 0, 5);

    lblFontSize_ = mkLabel(L"", fontBody_);
    for (size_t i = 0; i < 3; ++i) {
        btnFontSize_[i] = mkBtn(static_cast<WORD>(kIdFontSizeBase + i), L"", fontBody_);
    }

    lblColorMotion_ = mkLabel(L"", fontBody_);
    comboColorMotion_ = CreateWindowExW(
        0, WC_COMBOBOXW, L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 10, 120, contentHwnd_,
        reinterpret_cast<HMENU>(static_cast<uintptr_t>(kIdColorMotionCombo)),
        hInstance_, nullptr);
    SendMessageW(comboColorMotion_, WM_SETFONT, reinterpret_cast<WPARAM>(fontBody_), FALSE);
    ApplyDarkControlTheme(comboColorMotion_, L"DarkMode_CFD");

    // Section 3: Background & Appearance
    lblSecAppearance_ = mkLabel(L"", fontSection_);
    lblBackground_    = mkLabel(L"", fontBody_);
    for (size_t i = 0; i < 4; ++i) {
        btnBgMode_[i] = mkBtn(static_cast<WORD>(kIdBgModeBase + i), L"", fontBody_);
    }
    lblWallpaperNote_ = mkLabel(L"", fontSmall_);

    lblTheme_ = mkLabel(L"", fontBody_);
    for (size_t i = 0; i < 6; ++i) {
        btnTheme_[i] = mkBtn(static_cast<WORD>(kIdThemeBase + i), L"", fontBody_);
    }

    lblSunbeams_ = mkLabel(L"", fontBody_);
    btnSunbeams_ = mkBtn(kIdSunbeamsToggle, L"", fontBody_);
    lblClockThermo_ = mkLabel(L"", fontBody_);
    btnClockThermo_ = mkBtn(kIdClockThermoToggle, L"", fontBody_);
    lblRealTimeLighting_ = mkLabel(L"", fontBody_);
    btnRealTimeLighting_ = mkBtn(kIdRealTimeLightingToggle, L"", fontBody_);
    lblMoonlight_ = mkLabel(L"", fontBody_);
    btnMoonlight_ = mkBtn(kIdMoonlightToggle, L"", fontBody_);
    lblPetals_ = mkLabel(L"", fontBody_);
    btnPetals_ = mkBtn(kIdPetalsToggle, L"", fontBody_);
    lblRareEvents_ = mkLabel(L"", fontBody_);
    btnRareEvents_ = mkBtn(kIdRareEventsToggle, L"", fontBody_);
    lblContinuousRain_ = mkLabel(L"", fontBody_);
    btnContinuousRain_ = mkBtn(kIdContinuousRainToggle, L"", fontBody_);
    btnTriggerEvent_ = mkBtn(kIdBtnTriggerEvent, L"", fontBody_);

    // Section 4: System Settings
    lblSecSystem_    = mkLabel(L"", fontSection_);
    lblAquariumPace_ = mkLabel(L"", fontBody_);
    btnPace_[0]      = mkBtn(static_cast<WORD>(kIdPaceBase + 0), L"", fontBody_);
    btnPace_[1]      = mkBtn(static_cast<WORD>(kIdPaceBase + 1), L"", fontBody_);
    lblTargetFps_    = mkLabel(L"", fontBody_);
    for (size_t i = 0; i < 3; ++i) {
        btnFps_[i] = mkBtn(static_cast<WORD>(kIdFpsBase + i), L"", fontBody_);
    }
    lblLanguage_ = mkLabel(L"", fontBody_);
    btnLang_[0] = mkBtn(static_cast<WORD>(kIdLangBase + 0), L"", fontBody_);
    btnLang_[1] = mkBtn(static_cast<WORD>(kIdLangBase + 1), L"", fontBody_);

    lblSound_        = mkLabel(L"", fontBody_);
    btnSound_        = mkBtn(kIdSoundToggle, L"", fontBody_);
    lblAmbientSound_ = mkLabel(L"", fontBody_);
    btnAmbientSound_ = mkBtn(kIdAmbientToggle, L"", fontBody_);
    lblAmbientVol_    = mkLabel(L"", fontBody_);
    lblAmbientVolVal_ = mkLabel(L"25%", fontMono_, SS_RIGHT);
    sliderAmbientVol_ = CreateWindowExW(
        0, TRACKBAR_CLASSW, L"",
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        0, 0, 10, 10, contentHwnd_,
        reinterpret_cast<HMENU>(static_cast<uintptr_t>(kIdAmbientVolSlider)),
        hInstance_, nullptr);
    SendMessageW(sliderAmbientVol_, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    SendMessageW(sliderAmbientVol_, TBM_SETPAGESIZE, 0, 5);
    lblFoodBox_      = mkLabel(L"", fontBody_);
    btnFoodBox_      = mkBtn(kIdFoodBoxToggle, L"", fontBody_);
    lblAutostart_    = mkLabel(L"", fontBody_);
    btnAutostart_    = mkBtn(kIdAutostartToggle, L"", fontBody_);
    lblBatterySaver_ = mkLabel(L"", fontBody_);
    btnBatterySaver_ = mkBtn(kIdBatteryToggle, L"", fontBody_);
    lblPauseResume_  = mkLabel(L"", fontBody_);
    btnPauseResume_  = mkBtn(kIdPauseToggle, L"", fontBody_);

    btnReset_ = mkBtn(kIdBtnReset, L"", fontBody_);
    btnExit_  = mkBtn(kIdBtnExit, L"", fontSection_);
}

void ControlWindow::ApplyLanguageAndState() {
    updatingControls_ = true;
    const Language lang = config_.language;

    SetWindowTextW(hwnd_, Tr(lang, StrId::AppTitle));

    // Section 1
    SetWindowTextW(lblSecMonitor_, Tr(lang, StrId::SecMonitorTitle));
    SetWindowTextW(lblRam_,        Tr(lang, StrId::LabelRam));
    SetWindowTextW(lblCpu_,        Tr(lang, StrId::LabelCpu));
    SetWindowTextW(lblFps_,        Tr(lang, StrId::LabelFps));
    SetWindowTextW(lblStatus_,     Tr(lang, StrId::LabelStatus));
    RefreshMonitorLabels();

    // Section 2
    const std::wstring headerText = FormatCreaturesHeader(
        lang, creaturesExpanded_, config_.TotalEnabledSpecies(), config_.TotalActiveCreatures());
    SetWindowTextW(btnCreaturesHeader_, headerText.c_str());

    for (size_t i = 0; i < kSpeciesCount; ++i) {
        const SpeciesId sid = static_cast<SpeciesId>(i);
        const auto& cc = config_.creatures[i];
        auto& row = speciesRows_[i];
        SetWindowTextW(row.lblName, GetSpeciesName(lang, sid));
        SetWindowTextW(row.lblCount, std::to_wstring(cc.count).c_str());
        EnableWindow(row.btnMinus, cc.enabled && cc.count > 1);
        EnableWindow(row.btnPlus, cc.enabled && cc.count < kSpeciesTable[i].maxCount);
    }

    SetWindowTextW(lblOpacity_, Tr(lang, StrId::LabelOpacity));
    const int opacityPct = static_cast<int>(std::lround(config_.opacity * 100.0f));
    SetWindowTextW(lblOpacityVal_, FormatOpacityPercent(config_.opacity).c_str());
    SendMessageW(sliderOpacity_, TBM_SETPOS, TRUE, std::clamp(opacityPct, 25, 100));

    SetWindowTextW(lblFontSize_, Tr(lang, StrId::LabelFontSize));
    SetWindowTextW(btnFontSize_[0], GetFontSizeName(lang, FontSizePreset::Small));
    SetWindowTextW(btnFontSize_[1], GetFontSizeName(lang, FontSizePreset::Medium));
    SetWindowTextW(btnFontSize_[2], GetFontSizeName(lang, FontSizePreset::Large));

    SetWindowTextW(lblColorMotion_, Tr(lang, StrId::LabelColorMotion));
    SendMessageW(comboColorMotion_, CB_RESETCONTENT, 0, 0);
    SendMessageW(comboColorMotion_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(GetColorMotionName(lang, ColorMotionMode::Static)));
    SendMessageW(comboColorMotion_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(GetColorMotionName(lang, ColorMotionMode::SoftBreathing)));
    SendMessageW(comboColorMotion_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(GetColorMotionName(lang, ColorMotionMode::SmoothNeonShift)));
    SendMessageW(comboColorMotion_, CB_SETCURSEL, static_cast<WPARAM>(config_.creatureColorMotion), 0);

    // Section 3
    SetWindowTextW(lblSecAppearance_, Tr(lang, StrId::SecAppearanceTitle));
    SetWindowTextW(lblBackground_, Tr(lang, StrId::LabelBackground));
    for (size_t i = 0; i < 4; ++i) {
        SetWindowTextW(btnBgMode_[i], GetBackgroundName(lang, static_cast<BackgroundMode>(i)));
    }
    SetWindowTextW(lblWallpaperNote_, Tr(lang, StrId::WallpaperNote));

    SetWindowTextW(lblTheme_, Tr(lang, StrId::LabelTheme));
    for (size_t i = 0; i < 6; ++i) {
        SetWindowTextW(btnTheme_[i], GetThemeName(lang, static_cast<ThemeId>(i)));
    }
    SetWindowTextW(lblSunbeams_, Tr(lang, StrId::LabelSunbeams));
    SetWindowTextW(btnSunbeams_, Tr(lang, config_.sunbeamsEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblClockThermo_, Tr(lang, StrId::LabelClockThermometer));
    SetWindowTextW(btnClockThermo_, Tr(lang, config_.clockThermometerEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblRealTimeLighting_, Tr(lang, StrId::LabelRealTimeLighting));
    SetWindowTextW(btnRealTimeLighting_, Tr(lang, config_.realTimeLightingEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblMoonlight_, Tr(lang, StrId::LabelMoonlightReflection));
    SetWindowTextW(btnMoonlight_, Tr(lang, config_.moonlightReflectionEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblPetals_, Tr(lang, StrId::LabelDriftingPetals));
    SetWindowTextW(btnPetals_, Tr(lang, config_.driftingPetalsEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblRareEvents_, Tr(lang, StrId::LabelRareEvents));
    SetWindowTextW(btnRareEvents_, Tr(lang, config_.rareEventsEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblContinuousRain_, Tr(lang, StrId::LabelContinuousRain));
    SetWindowTextW(btnContinuousRain_, Tr(lang, config_.continuousSurfaceRain ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(btnTriggerEvent_, Tr(lang, StrId::BtnTriggerEvent));

    // Section 4
    SetWindowTextW(lblSecSystem_, Tr(lang, StrId::SecSystemTitle));
    SetWindowTextW(lblAquariumPace_, Tr(lang, StrId::LabelAquariumPace));
    SetWindowTextW(btnPace_[0], Tr(lang, StrId::PaceSuperChill));
    SetWindowTextW(btnPace_[1], Tr(lang, StrId::PaceNormal));

    SetWindowTextW(lblTargetFps_, Tr(lang, StrId::LabelTargetFps));
    SetWindowTextW(btnFps_[0], L"30 FPS");
    SetWindowTextW(btnFps_[1], L"45 FPS");
    SetWindowTextW(btnFps_[2], L"60 FPS");

    SetWindowTextW(lblLanguage_, Tr(lang, StrId::LabelLanguage));
    SetWindowTextW(btnLang_[0], Tr(lang, StrId::LangVietnamese));
    SetWindowTextW(btnLang_[1], Tr(lang, StrId::LangEnglish));

    SetWindowTextW(lblSound_, Tr(lang, StrId::ToggleSound));
    SetWindowTextW(btnSound_, Tr(lang, config_.soundEnabled ? StrId::StateOn : StrId::StateOff));

    SetWindowTextW(lblAmbientSound_, Tr(lang, StrId::ToggleAmbientSound));
    SetWindowTextW(btnAmbientSound_, Tr(lang, config_.ambientSoundEnabled ? StrId::StateOn : StrId::StateOff));
    SetWindowTextW(lblAmbientVol_, Tr(lang, StrId::LabelAmbientVolume));
    const int ambPct = static_cast<int>(std::lround(config_.ambientVolume * 100.0f));
    SetWindowTextW(lblAmbientVolVal_, FormatOpacityPercent(config_.ambientVolume).c_str());
    SendMessageW(sliderAmbientVol_, TBM_SETPOS, TRUE, std::clamp(ambPct, 0, 100));
    EnableWindow(sliderAmbientVol_, config_.ambientSoundEnabled);

    SetWindowTextW(lblFoodBox_, Tr(lang, StrId::ToggleFoodBox));
    SetWindowTextW(btnFoodBox_, Tr(lang, config_.foodBoxVisible ? StrId::StateOn : StrId::StateOff));

    SetWindowTextW(lblAutostart_, Tr(lang, StrId::ToggleAutostart));
    SetWindowTextW(btnAutostart_, Tr(lang, config_.autostartWindows ? StrId::StateOn : StrId::StateOff));

    SetWindowTextW(lblBatterySaver_, Tr(lang, StrId::ToggleBatterySaver));
    SetWindowTextW(btnBatterySaver_, Tr(lang, config_.laptopBatterySaver ? StrId::StateOn : StrId::StateOff));

    SetWindowTextW(lblPauseResume_, Tr(lang, StrId::TogglePauseResume));
    SetWindowTextW(btnPauseResume_, Tr(lang, userPaused_ ? StrId::BtnResume : StrId::BtnPause));

    SetWindowTextW(btnReset_, Tr(lang, StrId::BtnReset));
    SetWindowTextW(btnExit_, Tr(lang, StrId::BtnExit));

    updatingControls_ = false;
    InvalidateRect(contentHwnd_, nullptr, TRUE);
}

void ControlWindow::RefreshMonitorLabels() {
    const Language lang = config_.language;
    SetWindowTextW(lblRamVal_, FormatRamUsage(stats_.ramMB, stats_.ramLimitMB).c_str());
    SetWindowTextW(lblCpuVal_, FormatCpuUsage(stats_.cpuPercent).c_str());
    SetWindowTextW(lblFpsVal_, FormatFpsValue(stats_.currentFps).c_str());
    SetWindowTextW(lblStatusVal_, GetStatusName(lang, stats_.status));

    std::wstring xpStr = std::wstring(Tr(lang, StrId::LabelCareXp)) + L": " + std::to_wstring(config_.careXp);
    SetWindowTextW(lblCareXp_, xpStr.c_str());
}

void ControlWindow::LayoutControls() {
    if (!contentHwnd_) return;

    const int pad = S(14);
    const int cardPad = S(12);
    const int cardW = std::max(S(300), clientWidth_ - pad * 2);
    const int innerX = pad + cardPad;
    const int innerW = cardW - cardPad * 2;
    int y = pad;

    auto place = [](HWND h, int x, int py, int w, int ht, bool visible = true) {
        ShowWindow(h, visible ? SW_SHOW : SW_HIDE);
        if (visible) {
            MoveWindow(h, x, py, w, ht, TRUE);
        }
    };

    // -----------------------------------------------------------------------
    // Card 1: Live Resource Monitor
    // -----------------------------------------------------------------------
    cardMonitor_.left = pad;
    cardMonitor_.top = y;
    cardMonitor_.right = pad + cardW;
    y += cardPad;

    place(lblSecMonitor_, innerX, y, innerW, S(20));
    y += S(24);

    place(lblRam_, innerX, y, S(60), S(18));
    place(lblRamVal_, innerX + S(64), y, innerW - S(64), S(18));
    y += S(20);

    ramBarRect_ = {innerX, y, innerX + innerW, y + S(8)};
    y += S(15);

    const int halfW = innerW / 2;
    place(lblCpu_, innerX, y, S(42), S(18));
    place(lblCpuVal_, innerX + S(44), y, halfW - S(48), S(18));
    place(lblFps_, innerX + halfW, y, S(42), S(18));
    place(lblFpsVal_, innerX + halfW + S(44), y, halfW - S(44), S(18));
    y += S(22);

    place(lblStatus_, innerX, y, S(72), S(18));
    place(lblStatusVal_, innerX + S(74), y, innerW - S(242), S(18));
    place(lblCareXp_, innerX + innerW - S(166), y, S(166), S(18));
    y += S(22) + cardPad;

    cardMonitor_.bottom = y;
    y += S(10);

    // -----------------------------------------------------------------------
    // Card 2: Collapsible Sea Creatures
    // -----------------------------------------------------------------------
    cardCreatures_.left = pad;
    cardCreatures_.top = y;
    cardCreatures_.right = pad + cardW;
    y += S(6);

    place(btnCreaturesHeader_, pad + S(6), y, cardW - S(12), S(32));
    y += S(38);

    const bool showExp = creaturesExpanded_;
    for (size_t i = 0; i < kSpeciesCount; ++i) {
        auto& row = speciesRows_[i];
        const int rowH = S(26);
        const int chkW = S(24);
        const int stepBtnW = S(24);
        const int cntW = S(28);
        const int stepperTotal = stepBtnW * 2 + cntW + S(4);
        const int previewW = S(106);
        const int nameW = std::max(S(80), innerW - chkW - previewW - stepperTotal - S(12));

        int rx = innerX;
        place(row.btnCheck, rx, y + S(1), chkW, S(22), showExp);
        rx += chkW + S(6);
        place(row.lblName, rx, y + S(4), nameW, S(18), showExp);
        rx += nameW + S(4);
        place(row.lblPreview, rx, y + S(4), previewW, S(18), showExp);
        rx = innerX + innerW - stepperTotal;
        place(row.btnMinus, rx, y + S(1), stepBtnW, S(22), showExp);
        rx += stepBtnW + S(2);
        place(row.lblCount, rx, y + S(4), cntW, S(18), showExp);
        rx += cntW + S(2);
        place(row.btnPlus, rx, y + S(1), stepBtnW, S(22), showExp);

        if (showExp) y += rowH + S(4);
    }

    if (showExp) {
        y += S(6);
        place(lblOpacity_, innerX, y, innerW - S(52), S(18), true);
        place(lblOpacityVal_, innerX + innerW - S(50), y, S(50), S(18), true);
        y += S(20);
        place(sliderOpacity_, innerX, y, innerW, S(24), true);
        y += S(30);

        place(lblFontSize_, innerX, y + S(4), S(115), S(20), true);
        const int segX = innerX + S(120);
        const int segW = (innerW - S(120) - S(12)) / 3;
        for (int i = 0; i < 3; ++i) {
            place(btnFontSize_[i], segX + i * (segW + S(6)), y, segW, S(26), true);
        }
        y += S(34);

        place(lblColorMotion_, innerX, y + S(4), S(130), S(20), true);
        place(comboColorMotion_, innerX + S(134), y, innerW - S(134), S(140), true);
        y += S(32) + cardPad;
    } else {
        place(lblOpacity_, 0, 0, 0, 0, false);
        place(lblOpacityVal_, 0, 0, 0, 0, false);
        place(sliderOpacity_, 0, 0, 0, 0, false);
        place(lblFontSize_, 0, 0, 0, 0, false);
        for (int i = 0; i < 3; ++i) place(btnFontSize_[i], 0, 0, 0, 0, false);
        place(lblColorMotion_, 0, 0, 0, 0, false);
        place(comboColorMotion_, 0, 0, 0, 0, false);
        y += S(2);
    }

    cardCreatures_.bottom = y;
    y += S(10);

    // -----------------------------------------------------------------------
    // Card 3: Background & Appearance
    // -----------------------------------------------------------------------
    cardAppearance_.left = pad;
    cardAppearance_.top = y;
    cardAppearance_.right = pad + cardW;
    y += cardPad;

    place(lblSecAppearance_, innerX, y, innerW, S(20));
    y += S(24);

    place(lblBackground_, innerX, y, innerW, S(18));
    y += S(22);

    for (size_t i = 0; i < 4; ++i) {
        place(btnBgMode_[i], innerX, y, innerW, S(28));
        y += S(32);
    }
    // Mandatory resource note directly under "Current Windows Wallpaper"
    place(lblWallpaperNote_, innerX + S(6), y, innerW - S(12), S(30));
    y += S(34);

    place(lblTheme_, innerX, y, innerW, S(18));
    y += S(22);

    // 6 theme pills: 3 on first row, 3 on second row
    const int tGap = S(6);
    const int tW3 = (innerW - tGap * 2) / 3;
    for (int i = 0; i < 3; ++i) {
        place(btnTheme_[i], innerX + i * (tW3 + tGap), y, tW3, S(28));
    }
    y += S(34);
    for (int i = 0; i < 3; ++i) {
        place(btnTheme_[3 + i], innerX + i * (tW3 + tGap), y, tW3, S(28));
    }
    y += S(36);

    const int toggleW = S(76);
    place(lblSunbeams_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnSunbeams_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblClockThermo_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnClockThermo_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblRealTimeLighting_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnRealTimeLighting_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblMoonlight_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnMoonlight_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblPetals_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnPetals_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblRareEvents_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnRareEvents_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(lblContinuousRain_, innerX, y + S(4), innerW - toggleW - S(8), S(20));
    place(btnContinuousRain_, innerX + innerW - toggleW, y, toggleW, S(26));
    y += S(32);

    place(btnTriggerEvent_, innerX, y, innerW, S(28));
    y += S(32) + cardPad;

    cardAppearance_.bottom = y;
    y += S(10);

    // -----------------------------------------------------------------------
    // Card 4: System Settings
    // -----------------------------------------------------------------------
    cardSystem_.left = pad;
    cardSystem_.top = y;
    cardSystem_.right = pad + cardW;
    y += cardPad;

    place(lblSecSystem_, innerX, y, innerW, S(20));
    y += S(26);

    const int rightColX = innerX + S(130);
    const int rightColW = innerW - S(130);

    place(lblAquariumPace_, innerX, y + S(4), S(126), S(20));
    const int paceW = (rightColW - S(6)) / 2;
    place(btnPace_[0], rightColX, y, paceW, S(26));
    place(btnPace_[1], rightColX + paceW + S(6), y, paceW, S(26));
    y += S(34);

    place(lblTargetFps_, innerX, y + S(4), S(126), S(20));
    const int fpsW = (rightColW - S(12)) / 3;
    for (int i = 0; i < 3; ++i) {
        place(btnFps_[i], rightColX + i * (fpsW + S(6)), y, fpsW, S(26));
    }
    y += S(34);

    place(lblLanguage_, innerX, y + S(4), S(126), S(20));
    const int langW = (rightColW - S(6)) / 2;
    place(btnLang_[0], rightColX, y, langW, S(26));
    place(btnLang_[1], rightColX + langW + S(6), y, langW, S(26));
    y += S(36);

    auto placeToggleRow = [&](HWND lbl, HWND btn) {
        place(lbl, innerX, y + S(4), innerW - toggleW - S(8), S(20));
        place(btn, innerX + innerW - toggleW, y, toggleW, S(26));
        y += S(32);
    };
    placeToggleRow(lblSound_, btnSound_);
    placeToggleRow(lblAmbientSound_, btnAmbientSound_);

    place(lblAmbientVol_, innerX, y, innerW - S(52), S(18));
    place(lblAmbientVolVal_, innerX + innerW - S(50), y, S(50), S(18));
    y += S(20);
    place(sliderAmbientVol_, innerX, y, innerW, S(24));
    y += S(30);

    placeToggleRow(lblFoodBox_, btnFoodBox_);
    placeToggleRow(lblAutostart_, btnAutostart_);
    placeToggleRow(lblBatterySaver_, btnBatterySaver_);

    const int pauseBtnW = S(100);
    place(lblPauseResume_, innerX, y + S(4), innerW - pauseBtnW - S(8), S(20));
    place(btnPauseResume_, innerX + innerW - pauseBtnW, y, pauseBtnW, S(26));
    y += S(38);

    const int actionW = (innerW - S(10)) / 2;
    place(btnReset_, innerX, y, actionW, S(32));
    place(btnExit_, innerX + actionW + S(10), y, actionW, S(32));
    y += S(36) + cardPad;

    cardSystem_.bottom = y;
    contentHeight_ = y + pad;

    const int maxScroll = std::max(0, contentHeight_ - clientHeight_);
    scrollY_ = std::clamp(scrollY_, 0, maxScroll);
    SetWindowPos(contentHwnd_, nullptr, 0, -scrollY_, clientWidth_,
                 std::max(clientHeight_, contentHeight_), SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateScrollBar();
    InvalidateRect(contentHwnd_, nullptr, TRUE);
}

void ControlWindow::UpdateScrollBar() {
    if (!hwnd_) return;
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = std::max(0, contentHeight_ - 1);
    si.nPage = static_cast<UINT>(std::max(1, clientHeight_));
    si.nPos = scrollY_;
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void ControlWindow::ScrollTo(int newScrollY) {
    const int maxScroll = std::max(0, contentHeight_ - clientHeight_);
    const int clamped = std::clamp(newScrollY, 0, maxScroll);
    if (clamped == scrollY_) return;
    scrollY_ = clamped;
    SetWindowPos(contentHwnd_, nullptr, 0, -scrollY_, clientWidth_,
                 std::max(clientHeight_, contentHeight_), SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateScrollBar();
}

void ControlWindow::OnCommand(WORD id, WORD notifyCode, HWND ctrlHwnd) {
    (void)ctrlHwnd;
    if (updatingControls_) return;

    auto notifyConfig = [&]() {
        config_.Clamp();
        ApplyLanguageAndState();
        if (callbacks_.onConfigChanged) {
            callbacks_.onConfigChanged(config_);
        }
    };

    if (id == kIdCreaturesHeader && notifyCode == BN_CLICKED) {
        creaturesExpanded_ = !creaturesExpanded_;
        ApplyLanguageAndState();
        LayoutControls();
        return;
    }

    if (id >= kIdSpeciesCheckBase && id < kIdSpeciesCheckBase + kSpeciesCount && notifyCode == BN_CLICKED) {
        const size_t idx = id - kIdSpeciesCheckBase;
        config_.creatures[idx].enabled = !config_.creatures[idx].enabled;
        if (config_.creatures[idx].enabled && config_.creatures[idx].count < 1) {
            config_.creatures[idx].count = 1;
        }
        notifyConfig();
        return;
    }

    if (id >= kIdSpeciesMinusBase && id < kIdSpeciesMinusBase + kSpeciesCount && notifyCode == BN_CLICKED) {
        const size_t idx = id - kIdSpeciesMinusBase;
        if (config_.creatures[idx].enabled && config_.creatures[idx].count > 1) {
            config_.creatures[idx].count--;
            notifyConfig();
        }
        return;
    }

    if (id >= kIdSpeciesPlusBase && id < kIdSpeciesPlusBase + kSpeciesCount && notifyCode == BN_CLICKED) {
        const size_t idx = id - kIdSpeciesPlusBase;
        if (config_.creatures[idx].enabled && config_.creatures[idx].count < kSpeciesTable[idx].maxCount) {
            config_.creatures[idx].count++;
            notifyConfig();
        }
        return;
    }

    if (id >= kIdFontSizeBase && id < kIdFontSizeBase + 3 && notifyCode == BN_CLICKED) {
        config_.fontSizePreset = static_cast<FontSizePreset>(id - kIdFontSizeBase);
        notifyConfig();
        return;
    }

    if (id == kIdColorMotionCombo && notifyCode == CBN_SELCHANGE) {
        const LRESULT sel = SendMessageW(comboColorMotion_, CB_GETCURSEL, 0, 0);
        if (sel >= 0 && sel < static_cast<LRESULT>(ColorMotionMode::Count)) {
            config_.creatureColorMotion = static_cast<ColorMotionMode>(sel);
            notifyConfig();
        }
        return;
    }

    if (id >= kIdBgModeBase && id < kIdBgModeBase + 4 && notifyCode == BN_CLICKED) {
        config_.backgroundMode = static_cast<BackgroundMode>(id - kIdBgModeBase);
        notifyConfig();
        return;
    }

    if (id >= kIdThemeBase && id < kIdThemeBase + 6 && notifyCode == BN_CLICKED) {
        config_.theme = static_cast<ThemeId>(id - kIdThemeBase);
        if (config_.theme == ThemeId::MoonlitTide) {
            config_.driftingPetalsEnabled = true;
        }
        notifyConfig();
        return;
    }

    if (id == kIdSunbeamsToggle && notifyCode == BN_CLICKED) {
        config_.sunbeamsEnabled = !config_.sunbeamsEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdClockThermoToggle && notifyCode == BN_CLICKED) {
        config_.clockThermometerEnabled = !config_.clockThermometerEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdRealTimeLightingToggle && notifyCode == BN_CLICKED) {
        config_.realTimeLightingEnabled = !config_.realTimeLightingEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdMoonlightToggle && notifyCode == BN_CLICKED) {
        config_.moonlightReflectionEnabled = !config_.moonlightReflectionEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdPetalsToggle && notifyCode == BN_CLICKED) {
        config_.driftingPetalsEnabled = !config_.driftingPetalsEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdRareEventsToggle && notifyCode == BN_CLICKED) {
        config_.rareEventsEnabled = !config_.rareEventsEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdContinuousRainToggle && notifyCode == BN_CLICKED) {
        config_.continuousSurfaceRain = !config_.continuousSurfaceRain;
        notifyConfig();
        return;
    }

    if (id == kIdBtnTriggerEvent && notifyCode == BN_CLICKED) {
        if (callbacks_.onTriggerRareEvent) callbacks_.onTriggerRareEvent();
        return;
    }

    if (id >= kIdPaceBase && id < kIdPaceBase + 2 && notifyCode == BN_CLICKED) {
        config_.aquariumPace = static_cast<AquariumPace>(id - kIdPaceBase);
        notifyConfig();
        return;
    }

    if (id >= kIdFpsBase && id < kIdFpsBase + 3 && notifyCode == BN_CLICKED) {
        static constexpr int kFpsOptions[3] = {30, 45, 60};
        config_.targetFps = kFpsOptions[id - kIdFpsBase];
        notifyConfig();
        return;
    }

    if (id >= kIdLangBase && id < kIdLangBase + 2 && notifyCode == BN_CLICKED) {
        config_.language = static_cast<Language>(id - kIdLangBase);
        notifyConfig();
        return;
    }

    if (id == kIdSoundToggle && notifyCode == BN_CLICKED) {
        config_.soundEnabled = !config_.soundEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdAmbientToggle && notifyCode == BN_CLICKED) {
        config_.ambientSoundEnabled = !config_.ambientSoundEnabled;
        notifyConfig();
        return;
    }

    if (id == kIdFoodBoxToggle && notifyCode == BN_CLICKED) {
        config_.foodBoxVisible = !config_.foodBoxVisible;
        notifyConfig();
        return;
    }

    if (id == kIdAutostartToggle && notifyCode == BN_CLICKED) {
        config_.autostartWindows = !config_.autostartWindows;
        notifyConfig();
        return;
    }

    if (id == kIdBatteryToggle && notifyCode == BN_CLICKED) {
        config_.laptopBatterySaver = !config_.laptopBatterySaver;
        notifyConfig();
        return;
    }

    if (id == kIdPauseToggle && notifyCode == BN_CLICKED) {
        if (callbacks_.onTogglePause) callbacks_.onTogglePause();
        return;
    }

    if (id == kIdBtnReset && notifyCode == BN_CLICKED) {
        if (callbacks_.onResetSettings) callbacks_.onResetSettings();
        return;
    }

    if (id == kIdBtnExit && notifyCode == BN_CLICKED) {
        if (callbacks_.onExitRequested) callbacks_.onExitRequested();
        return;
    }
}

void ControlWindow::OnDrawItem(const DRAWITEMSTRUCT* dis) {
    if (!dis || dis->CtlType != ODT_BUTTON) return;

    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    const WORD id = static_cast<WORD>(dis->CtlID);
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    const bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    bool isActive = false;
    bool isDanger = (id == kIdBtnExit);
    bool isCheck = (id >= kIdSpeciesCheckBase && id < kIdSpeciesCheckBase + kSpeciesCount);
    bool isHeader = (id == kIdCreaturesHeader);
    bool isBgOption = (id >= kIdBgModeBase && id < kIdBgModeBase + 4);
    int themeSwatchIdx = -1;

    if (isCheck) {
        isActive = config_.creatures[id - kIdSpeciesCheckBase].enabled;
    } else if (id >= kIdFontSizeBase && id < kIdFontSizeBase + 3) {
        isActive = (static_cast<int>(config_.fontSizePreset) == id - kIdFontSizeBase);
    } else if (isBgOption) {
        isActive = (static_cast<int>(config_.backgroundMode) == id - kIdBgModeBase);
    } else if (id >= kIdThemeBase && id < kIdThemeBase + 6) {
        themeSwatchIdx = id - kIdThemeBase;
        isActive = (static_cast<int>(config_.theme) == themeSwatchIdx);
    } else if (id == kIdSunbeamsToggle) {
        isActive = config_.sunbeamsEnabled;
    } else if (id == kIdClockThermoToggle) {
        isActive = config_.clockThermometerEnabled;
    } else if (id == kIdRealTimeLightingToggle) {
        isActive = config_.realTimeLightingEnabled;
    } else if (id == kIdMoonlightToggle) {
        isActive = config_.moonlightReflectionEnabled;
    } else if (id == kIdPetalsToggle) {
        isActive = config_.driftingPetalsEnabled;
    } else if (id == kIdRareEventsToggle) {
        isActive = config_.rareEventsEnabled;
    } else if (id == kIdContinuousRainToggle) {
        isActive = config_.continuousSurfaceRain;
    } else if (id >= kIdPaceBase && id < kIdPaceBase + 2) {
        isActive = (static_cast<int>(config_.aquariumPace) == id - kIdPaceBase);
    } else if (id >= kIdFpsBase && id < kIdFpsBase + 3) {
        static constexpr int kFpsOptions[3] = {30, 45, 60};
        isActive = (config_.targetFps == kFpsOptions[id - kIdFpsBase]);
    } else if (id >= kIdLangBase && id < kIdLangBase + 2) {
        isActive = (static_cast<int>(config_.language) == id - kIdLangBase);
    } else if (id == kIdSoundToggle) {
        isActive = config_.soundEnabled;
    } else if (id == kIdAmbientToggle) {
        isActive = config_.ambientSoundEnabled;
    } else if (id == kIdFoodBoxToggle) {
        isActive = config_.foodBoxVisible;
    } else if (id == kIdAutostartToggle) {
        isActive = config_.autostartWindows;
    } else if (id == kIdBatteryToggle) {
        isActive = config_.laptopBatterySaver;
    } else if (id == kIdPauseToggle) {
        isActive = userPaused_;
    }

    COLORREF bg = kColBtnNormal;
    COLORREF border = kColBtnBorder;
    COLORREF textCol = kColTextPrimary;

    if (disabled) {
        bg = kColBtnDisabledBg;
        border = kColCardBorder;
        textCol = kColTextMuted;
    } else if (isDanger) {
        bg = pressed ? RGB(96, 30, 40) : kColDangerBg;
        border = kColDangerRed;
        textCol = RGB(255, 190, 196);
    } else if (isHeader) {
        bg = pressed ? kColBtnPressed : kColCardBg;
        border = kColCardBg;
        textCol = kColAccentCyan;
    } else if (isActive) {
        bg = pressed ? RGB(24, 72, 92) : kColBtnActiveBg;
        border = kColAccentCyan;
        textCol = kColAccentCyan;
    } else if (pressed) {
        bg = kColBtnPressed;
        border = kColAccentCyan;
    }

    // Fill behind rounded corners with card background
    FillRect(hdc, &rc, brushCard_);
    FillRoundRect(hdc, rc, S(6), bg, border);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textCol);

    wchar_t text[256]{};
    GetWindowTextW(dis->hwndItem, text, 255);

    if (isCheck) {
        const wchar_t* mark = isActive ? L"\u2713" : L"";
        DrawTextW(hdc, mark, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    if (isBgOption) {
        // Draw radio circle on the left + label
        const int cy = (rc.top + rc.bottom) / 2;
        const int r = S(5);
        const int cx = rc.left + S(14);
        HPEN pen = CreatePen(PS_SOLID, 1, isActive ? kColAccentCyan : kColTextSecondary);
        HBRUSH br = CreateSolidBrush(isActive ? kColAccentCyan : bg);
        HGDIOBJ op = SelectObject(hdc, pen);
        HGDIOBJ ob = SelectObject(hdc, br);
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        SelectObject(hdc, op);
        SelectObject(hdc, ob);
        DeleteObject(pen);
        DeleteObject(br);

        RECT tr = rc;
        tr.left += S(28);
        tr.right -= S(8);
        DrawTextW(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    if (themeSwatchIdx >= 0 && themeSwatchIdx < 6) {
        const int cy = (rc.top + rc.bottom) / 2;
        const int r = S(4);
        const int cx = rc.left + S(12);
        HBRUSH sw = CreateSolidBrush(kThemeSwatches[themeSwatchIdx]);
        HPEN sp = CreatePen(PS_SOLID, 1, kThemeSwatches[themeSwatchIdx]);
        HGDIOBJ op = SelectObject(hdc, sp);
        HGDIOBJ ob = SelectObject(hdc, sw);
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        SelectObject(hdc, op);
        SelectObject(hdc, ob);
        DeleteObject(sw);
        DeleteObject(sp);

        RECT tr = rc;
        tr.left += S(22);
        tr.right -= S(6);
        DrawTextW(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    if (isHeader) {
        RECT tr = rc;
        tr.left += S(6);
        tr.right -= S(6);
        DrawTextW(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void ControlWindow::PaintContentBackground(HDC hdc) {
    RECT rc{};
    GetClientRect(contentHwnd_, &rc);
    FillRect(hdc, &rc, brushBg_);

    FillRoundRect(hdc, cardMonitor_,    S(10), kColCardBg, kColCardBorder);
    FillRoundRect(hdc, cardCreatures_,  S(10), kColCardBg, kColCardBorder);
    FillRoundRect(hdc, cardAppearance_, S(10), kColCardBg, kColCardBorder);
    FillRoundRect(hdc, cardSystem_,     S(10), kColCardBg, kColCardBorder);

    // RAM progress bar inside Card 1
    FillRoundRect(hdc, ramBarRect_, S(4), kColBarTrack, kColCardBorder);
    const double ratio = std::clamp(
        stats_.ramLimitMB > 0.0 ? (stats_.ramMB / stats_.ramLimitMB) : 0.0, 0.0, 1.0);
    const int barW = ramBarRect_.right - ramBarRect_.left;
    const int fillW = static_cast<int>(std::lround(barW * ratio));
    if (fillW > 2) {
        RECT fr = ramBarRect_;
        fr.right = fr.left + fillW;
        COLORREF barCol = kColAccentCyan;
        if (ratio >= 0.85) barCol = kColDangerRed;
        else if (ratio >= 0.70) barCol = kColAccentAmber;
        FillRoundRect(hdc, fr, S(4), barCol, barCol);
    }
}

LRESULT CALLBACK ControlWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ControlWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<ControlWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<ControlWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->HandleMainMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK ControlWindow::StaticContentProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ControlWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<ControlWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->contentHwnd_ = hwnd;
    } else {
        self = reinterpret_cast<ControlWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->HandleContentMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ControlWindow::HandleMainMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (callbacks_.onExtraMessage && callbacks_.onExtraMessage(msg, wParam, lParam)) {
        return 0;
    }

    switch (msg) {
        case WM_CLOSE:
            // Close button X hides to System Tray; does NOT exit app
            HideToTray();
            return 0;

        case WM_ERASEBKGND: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            RECT rc{};
            GetClientRect(hwnd_, &rc);
            if (brushBg_) FillRect(hdc, &rc, brushBg_);
            return 1;
        }

        case WM_SIZE:
            clientWidth_ = LOWORD(lParam);
            clientHeight_ = HIWORD(lParam);
            if (contentHwnd_) {
                LayoutControls();
            }
            return 0;

        case WM_VSCROLL: {
            SCROLLINFO si{};
            si.cbSize = sizeof(si);
            si.fMask = SIF_ALL;
            GetScrollInfo(hwnd_, SB_VERT, &si);
            int y = si.nPos;
            switch (LOWORD(wParam)) {
                case SB_LINEUP:        y -= S(28); break;
                case SB_LINEDOWN:      y += S(28); break;
                case SB_PAGEUP:        y -= static_cast<int>(si.nPage); break;
                case SB_PAGEDOWN:      y += static_cast<int>(si.nPage); break;
                case SB_THUMBTRACK:    y = si.nTrackPos; break;
                case SB_THUMBPOSITION: y = si.nTrackPos; break;
                default: break;
            }
            ScrollTo(y);
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            ScrollTo(scrollY_ - (delta / WHEEL_DELTA) * S(48));
            return 0;
        }

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wParam);
            CreateResources();
            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd_, nullptr,
                             suggested->left, suggested->top,
                             suggested->right - suggested->left,
                             suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            LayoutControls();
            return 0;
        }

        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

LRESULT ControlWindow::HandleContentMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(contentHwnd_, &ps);
            PaintContentBackground(hdc);
            EndPaint(contentHwnd_, &ps);
            return 0;
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kColCardBg);

            if (ctrl == lblSecMonitor_ || ctrl == lblSecAppearance_ || ctrl == lblSecSystem_) {
                SetTextColor(hdc, kColAccentCyan);
            } else if (ctrl == lblWallpaperNote_) {
                SetTextColor(hdc, kColAccentAmber);
            } else if (ctrl == lblStatusVal_) {
                switch (stats_.status) {
                    case AppStatus::Running:      SetTextColor(hdc, kColAccentGreen); break;
                    case AppStatus::BatterySaver: SetTextColor(hdc, kColAccentAmber); break;
                    case AppStatus::Hibernating:  SetTextColor(hdc, kColTextSecondary); break;
                    case AppStatus::Paused:       SetTextColor(hdc, kColDangerRed); break;
                }
            } else if (ctrl == lblRam_ || ctrl == lblCpu_ || ctrl == lblFps_ ||
                       ctrl == lblStatus_ || ctrl == lblCareXp_) {
                SetTextColor(hdc, kColTextSecondary);
            } else {
                // Check if it's a species preview label
                bool isPreview = false;
                for (const auto& row : speciesRows_) {
                    if (ctrl == row.lblPreview) {
                        isPreview = true;
                        break;
                    }
                }
                SetTextColor(hdc, isPreview ? kColAccentCyan : kColTextPrimary);
            }
            return reinterpret_cast<LRESULT>(brushCard_);
        }

        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kColBtnNormal);
            SetTextColor(hdc, kColTextPrimary);
            return reinterpret_cast<LRESULT>(brushComboBg_);
        }

        case WM_DRAWITEM:
            OnDrawItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam));
            return 0;

        case WM_HSCROLL: {
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            if (ctrl == sliderOpacity_ && !updatingControls_) {
                const int pos = static_cast<int>(SendMessageW(sliderOpacity_, TBM_GETPOS, 0, 0));
                config_.opacity = std::clamp(pos / 100.0f, kMinOpacity, kMaxOpacity);
                SetWindowTextW(lblOpacityVal_, FormatOpacityPercent(config_.opacity).c_str());
                if (callbacks_.onConfigChanged) {
                    callbacks_.onConfigChanged(config_);
                }
            } else if (ctrl == sliderAmbientVol_ && !updatingControls_) {
                const int pos = static_cast<int>(SendMessageW(sliderAmbientVol_, TBM_GETPOS, 0, 0));
                config_.ambientVolume = std::clamp(pos / 100.0f, 0.0f, 1.0f);
                SetWindowTextW(lblAmbientVolVal_, FormatOpacityPercent(config_.ambientVolume).c_str());
                if (callbacks_.onConfigChanged) {
                    callbacks_.onConfigChanged(config_);
                }
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            ScrollTo(scrollY_ - (delta / WHEEL_DELTA) * S(48));
            return 0;
        }

        default:
            return DefWindowProcW(contentHwnd_, msg, wParam, lParam);
    }
}

} // namespace aq
