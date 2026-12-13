#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include "../core/AppConfig.h"
#include "../sim/AquariumSim.h"
#include "ThemePalette.h"
#include <string>
#include <vector>

namespace aq {

struct RenderTimings {
    double copyMs = 0.0;
    double sunbeamMs = 0.0;
    double dynamicMs = 0.0;
    double endDrawMs = 0.0;
    double bitBltMs = 0.0;
};

class AquariumRenderer {
public:
    AquariumRenderer();
    ~AquariumRenderer();

    AquariumRenderer(const AquariumRenderer&) = delete;
    AquariumRenderer& operator=(const AquariumRenderer&) = delete;

    // Creates Direct2D, DirectWrite, and WIC factories and attaches to target HWND.
    bool Initialize(HWND hwnd, uint32_t width, uint32_t height, float dpiScale);

    // Resizes the render target and updates DPI-scaled fonts/geometries.
    void Resize(uint32_t width, uint32_t height, float dpiScale);

    // Renders a full frame with zero per-frame heap allocations.
    // Returns false only if a fatal unrecoverable device error occurred.
    bool Render(const AquariumSim& sim, const AppConfig& config);

    // Releases all Direct2D / DirectWrite / WIC resources cleanly.
    void Shutdown();

    // Returns current monospace character cell dimensions (pixels) for layout/hitboxes.
    void GetCharMetrics(float& outCharWidth, float& outCharHeight) const;

    // Reloads current Windows desktop wallpaper on demand (e.g. WM_SETTINGCHANGE).
    void InvalidateWallpaperCache();

    // Blits the latest rendered DIBSection backbuffer to a target HDC (e.g. WM_PAINT).
    void PresentToDC(HDC hdc) const;

    const RenderTimings& GetLastTimings() const { return lastTimings_; }

private:
    bool CreateDeviceIndependentResources();
    bool CreateDeviceResources();
    void DiscardDeviceResources();
    bool CopyPixelsToFrame(const std::vector<uint8_t>& src);
    bool CopyFrameToPixels(std::vector<uint8_t>& dst) const;
    void EnsureStaticBackdrop(const AquariumSim& sim,
                              const AppConfig& config,
                              const ThemeColors& palette,
                              float effectiveOpacity,
                              bool isEInk);
    void EnsureBeamBackdrop(const AquariumSim& sim,
                            const AppConfig& config,
                            const ThemeColors& palette,
                            float effectiveOpacity,
                            float beamAlphaMult);

    bool EnsureTextFormats(FontSizePreset preset, float dpiScale);
    bool EnsureWallpaperBitmap();
    bool EnsureSunbeamBitmap(Rgba color, float peakAlpha);
    void RebuildRareEventGeometries();

    void DrawBackground(const AppConfig& config, float width, float height);
    void DrawOverheadTankGlow(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, bool isEInk);
    void ComputeMoonAnchor(const AquariumSim& sim, float& outX, float& outY) const;
    bool ShouldShowMoonlight(const AppConfig& config) const;
    void DrawMoonlightStatic(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity);
    void DrawMoonWaterShimmer(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity);
    void DrawSunbeams(const ThemeColors& palette, BackgroundMode bgMode, float timeSec, float opacity, float beamAlphaMult);
    void DrawWaterSurface(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawSurfaceRain(const AquariumSim& sim, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawDeskShelf(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, bool isEInk);
    void DrawTankFloorAndDecor(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, bool isEInk);
    void DrawMarineSnow(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawSeaweed(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk, bool backgroundLayer);
    void DrawBubbles(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawDriftingPetals(const AquariumSim& sim, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawFoodPellets(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawTapRipples(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawWakeSpecks(const AquariumSim& sim, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawCreatures(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawRareEvent(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawPopups(const AquariumSim& sim, const ThemeColors& palette, float opacity, bool isEInk);
    void DrawClockThermometer(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity, bool isEInk);
    void DrawFoodBox(const AquariumSim& sim, const AppConfig& config, const ThemeColors& palette, float effectiveOpacity, bool isEInk);

    void RefreshLightingMoodIfDue();

    // Restrained 1-pass soft neon glow (alpha 0.22 offset) + crisp main text
    void DrawAsciiText(const wchar_t* text,
                       UINT32 length,
                       IDWriteTextFormat* format,
                       float x,
                       float y,
                       float boxW,
                       float boxH,
                       Rgba color,
                       bool enableGlow);

    HWND hwnd_ = nullptr;
    uint32_t width_ = 1920;
    uint32_t height_ = 1080;
    float dpiScale_ = 1.0f;

    // Device-independent resources
    ID2D1Factory* d2dFactory_ = nullptr;
    IDWriteFactory* dwriteFactory_ = nullptr;
    IWICImagingFactory* wicFactory_ = nullptr;
    ID2D1StrokeStyle* dashedStroke_ = nullptr;

    IDWriteTextFormat* mainTextFormat_ = nullptr;
    IDWriteTextFormat* smallTextFormat_ = nullptr;
    IDWriteTextFormat* boxTextFormat_ = nullptr;
    IDWriteTextFormat* boxTitleFormat_ = nullptr;
    IDWriteTextFormat* tinyTextFormat_ = nullptr;
    FontSizePreset cachedFontPreset_ = FontSizePreset::Count;
    float cachedFontDpi_ = 0.0f;
    float charWidth_ = 10.5f;
    float charHeight_ = 22.0f;
    std::wstring resolvedFontFamily_ = L"Consolas";

    // Device-dependent resources (in-place IWICBitmap + CreateWicBitmapRenderTarget -> zero BindDC roundtrip)
    IWICBitmap* frameWicBmp_ = nullptr;
    ID2D1RenderTarget* renderTarget_ = nullptr;
    uint32_t frameStride_ = 0;

    std::vector<uint8_t> staticPixels_;
    bool staticBackdropDirty_ = true;
    BackgroundMode cachedStaticBgMode_ = BackgroundMode::Count;
    ThemeId cachedStaticTheme_ = ThemeId::Count;
    FontSizePreset cachedStaticFont_ = FontSizePreset::Count;
    float cachedStaticOpacity_ = -1.0f;
    bool cachedStaticFoodBoxVis_ = true;
    bool cachedStaticRtLight_ = true;
    bool cachedStaticMoon_ = false;
    Rgba cachedStaticGlowTint_{};
    float cachedStaticGlowAlpha_ = -1.0f;

    std::vector<uint8_t> beamPixels_;
    bool beamBackdropDirty_ = true;
    float cachedBeamTimeSec_ = -100.0f;

    ID2D1SolidColorBrush* solidBrush_ = nullptr;
    ID2D1RadialGradientBrush* tankGlowBrush_ = nullptr;
    ID2D1RadialGradientBrush* tankVignetteBrush_ = nullptr;
    Rgba cachedTankGlowColor_{};
    float cachedTankGlowAlpha_ = -1.0f;
    BackgroundMode cachedVignetteBgMode_ = BackgroundMode::Count;

    ID2D1Bitmap* sunbeamBitmap_ = nullptr;
    Rgba cachedSunbeamColor_{};
    float cachedSunbeamAlpha_ = -1.0f;

    // Rare Ambient Events cached geometries & brushes (Submarine headlight cone + Anglerfish lure glow)
    ID2D1PathGeometry* subHeadlightOuterGeom_ = nullptr;
    ID2D1PathGeometry* subHeadlightInnerGeom_ = nullptr;
    ID2D1LinearGradientBrush* subHeadlightBrush_ = nullptr;
    ID2D1RadialGradientBrush* anglerLureBrush_ = nullptr;
    float cachedRareEffectAlpha_ = -1.0f;

    // Cached Windows wallpaper bitmap (loaded once when WindowsWallpaper mode active)
    ID2D1Bitmap* wallpaperBitmap_ = nullptr;
    std::wstring cachedWallpaperPath_;
    bool wallpaperDirty_ = true;

    // Real-Time Day / Sunset / Night lighting cache (checked every 60 seconds)
    uint64_t lastLightingCheckTick_ = 0;
    Rgba moodBeamTint_{ 0.85f, 0.96f, 1.0f, 1.0f };
    float moodBeamBlend_ = 0.0f;
    float moodBeamAlphaMult_ = 1.0f;
    float moodBrightnessMult_ = 1.0f;
    Rgba moodTankGlowTint_{ 0.35f, 0.85f, 1.0f, 1.0f };
    float moodTankGlowBlend_ = 0.0f;
    float moodTankGlowAlpha_ = 0.14f;

    RenderTimings lastTimings_{};
};

} // namespace aq
