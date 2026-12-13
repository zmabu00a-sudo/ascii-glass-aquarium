#include "AquariumRenderer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

namespace aq {

namespace {

template <typename T>
inline void SafeRelease(T*& ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

inline D2D1_COLOR_F ToD2DColor(Rgba c) {
    return D2D1_COLOR_F{ c.r, c.g, c.b, c.a };
}

inline D2D1_RECT_F MakeRectF(float l, float t, float r, float b) {
    return D2D1_RECT_F{ l, t, r, b };
}

inline D2D1_POINT_2F MakePoint2F(float x, float y) {
    return D2D1_POINT_2F{ x, y };
}

inline D2D1_MATRIX_3X2_F MatrixIdentity() {
    return D2D1_MATRIX_3X2_F{ 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
}

inline D2D1_MATRIX_3X2_F MatrixTranslation(float tx, float ty) {
    return D2D1_MATRIX_3X2_F{ 1.0f, 0.0f, 0.0f, 1.0f, tx, ty };
}

inline D2D1_MATRIX_3X2_F MatrixScaleAround(float sx, float sy, float cx, float cy) {
    return D2D1_MATRIX_3X2_F{
        sx, 0.0f,
        0.0f, sy,
        cx - sx * cx,
        cy - sy * cy
    };
}

inline D2D1_MATRIX_3X2_F MatrixRotationAround(float angleDeg, float cx, float cy) {
    const float rad = angleDeg * 0.01745329252f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return D2D1_MATRIX_3X2_F{
        c, s,
        -s, c,
        cx - c * cx + s * cy,
        cy - s * cx - c * cy
    };
}

inline bool ColorDiffers(Rgba a, Rgba b) {
    return std::fabs(a.r - b.r) > 0.004f
        || std::fabs(a.g - b.g) > 0.004f
        || std::fabs(a.b - b.b) > 0.004f;
}

} // namespace

AquariumRenderer::AquariumRenderer() = default;

AquariumRenderer::~AquariumRenderer() {
    Shutdown();
}

bool AquariumRenderer::Initialize(HWND hwnd, uint32_t width, uint32_t height, float dpiScale) {
    hwnd_ = hwnd;
    width_ = (std::max)(1u, width);
    height_ = (std::max)(1u, height);
    dpiScale_ = (std::max)(0.5f, dpiScale);

    if (!CreateDeviceIndependentResources()) {
        return false;
    }
    if (!EnsureTextFormats(FontSizePreset::Medium, dpiScale_)) {
        return false;
    }
    if (!CreateDeviceResources()) {
        return false;
    }
    RebuildRareEventGeometries();
    return true;
}

bool AquariumRenderer::CreateDeviceIndependentResources() {
    if (!d2dFactory_) {
        HRESULT hr = D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory),
            nullptr,
            reinterpret_cast<void**>(&d2dFactory_));
        if (FAILED(hr)) return false;
    }

    if (!dwriteFactory_) {
        HRESULT hr = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(&dwriteFactory_));
        if (FAILED(hr)) return false;

        // Resolve monospace font: Consolas -> Cascadia Mono -> Lucida Console
        IDWriteFontCollection* fonts = nullptr;
        if (SUCCEEDED(dwriteFactory_->GetSystemFontCollection(&fonts)) && fonts) {
            static constexpr const wchar_t* kCandidates[3] = {
                L"Consolas",
                L"Cascadia Mono",
                L"Lucida Console"
            };
            for (const wchar_t* name : kCandidates) {
                UINT32 idx = 0;
                BOOL exists = FALSE;
                if (SUCCEEDED(fonts->FindFamilyName(name, &idx, &exists)) && exists) {
                    resolvedFontFamily_ = name;
                    break;
                }
            }
            SafeRelease(fonts);
        }
    }

    // WIC factory is needed permanently for CreateWicBitmapRenderTarget (in-place frame buffer)
    if (!wicFactory_) {
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            __uuidof(IWICImagingFactory),
            reinterpret_cast<void**>(&wicFactory_));
        if (FAILED(hr) || !wicFactory_) return false;
    }

    if (!dashedStroke_ && d2dFactory_) {
        D2D1_STROKE_STYLE_PROPERTIES props{};
        props.startCap = D2D1_CAP_STYLE_FLAT;
        props.endCap = D2D1_CAP_STYLE_FLAT;
        props.dashCap = D2D1_CAP_STYLE_FLAT;
        props.lineJoin = D2D1_LINE_JOIN_MITER;
        props.miterLimit = 10.0f;
        props.dashStyle = D2D1_DASH_STYLE_CUSTOM;
        props.dashOffset = 0.0f;
        const float dashes[2] = { 5.0f, 4.0f };
        d2dFactory_->CreateStrokeStyle(&props, dashes, 2, &dashedStroke_);
    }

    return true;
}

bool AquariumRenderer::CopyPixelsToFrame(const std::vector<uint8_t>& src) {
    if (!frameWicBmp_ || src.empty()) return false;
    WICRect rc{ 0, 0, static_cast<INT>(width_), static_cast<INT>(height_) };
    IWICBitmapLock* lock = nullptr;
    if (FAILED(frameWicBmp_->Lock(&rc, WICBitmapLockWrite, &lock)) || !lock) {
        return false;
    }
    UINT cbSize = 0;
    BYTE* dstPtr = nullptr;
    bool ok = false;
    if (SUCCEEDED(lock->GetDataPointer(&cbSize, &dstPtr)) && dstPtr && cbSize >= src.size()) {
        std::memcpy(dstPtr, src.data(), src.size());
        ok = true;
    }
    SafeRelease(lock);
    return ok;
}

bool AquariumRenderer::CopyFrameToPixels(std::vector<uint8_t>& dst) const {
    if (!frameWicBmp_) return false;
    WICRect rc{ 0, 0, static_cast<INT>(width_), static_cast<INT>(height_) };
    IWICBitmapLock* lock = nullptr;
    if (FAILED(frameWicBmp_->Lock(&rc, WICBitmapLockRead, &lock)) || !lock) {
        return false;
    }
    UINT stride = 0;
    UINT cbSize = 0;
    BYTE* srcPtr = nullptr;
    bool ok = false;
    if (SUCCEEDED(lock->GetStride(&stride)) && SUCCEEDED(lock->GetDataPointer(&cbSize, &srcPtr)) && srcPtr) {
        const size_t totalBytes = static_cast<size_t>(stride) * static_cast<size_t>(height_);
        if (cbSize >= totalBytes) {
            if (dst.size() != totalBytes) {
                dst.resize(totalBytes);
            }
            std::memcpy(dst.data(), srcPtr, totalBytes);
            ok = true;
        }
    }
    SafeRelease(lock);
    return ok;
}

bool AquariumRenderer::CreateDeviceResources() {
    if (renderTarget_ && frameWicBmp_) return true;
    if (!d2dFactory_ || !wicFactory_ || !hwnd_) return false;

    HRESULT hr = wicFactory_->CreateBitmap(
        width_,
        height_,
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapCacheOnLoad,
        &frameWicBmp_);
    if (FAILED(hr) || !frameWicBmp_) {
        DiscardDeviceResources();
        return false;
    }
    frameStride_ = width_ * 4u;

    D2D1_RENDER_TARGET_PROPERTIES rtProps{};
    rtProps.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    rtProps.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    rtProps.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    rtProps.dpiX = 96.0f;
    rtProps.dpiY = 96.0f;
    rtProps.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    rtProps.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;

    hr = d2dFactory_->CreateWicBitmapRenderTarget(frameWicBmp_, &rtProps, &renderTarget_);
    if (FAILED(hr) || !renderTarget_) {
        DiscardDeviceResources();
        return false;
    }

    renderTarget_->SetDpi(96.0f, 96.0f);
    renderTarget_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    const D2D1_COLOR_F white{ 1.0f, 1.0f, 1.0f, 1.0f };
    hr = renderTarget_->CreateSolidColorBrush(&white, nullptr, &solidBrush_);
    if (FAILED(hr)) {
        DiscardDeviceResources();
        return false;
    }

    wallpaperDirty_ = true;
    staticBackdropDirty_ = true;
    beamBackdropDirty_ = true;
    cachedSunbeamAlpha_ = -1.0f;
    cachedTankGlowAlpha_ = -1.0f;
    cachedVignetteBgMode_ = BackgroundMode::Count;
    cachedRareEffectAlpha_ = -1.0f;
    return true;
}

void AquariumRenderer::DiscardDeviceResources() {
    SafeRelease(wallpaperBitmap_);
    SafeRelease(sunbeamBitmap_);
    SafeRelease(tankGlowBrush_);
    SafeRelease(tankVignetteBrush_);
    SafeRelease(subHeadlightBrush_);
    SafeRelease(anglerLureBrush_);
    SafeRelease(solidBrush_);
    SafeRelease(renderTarget_);
    SafeRelease(frameWicBmp_);
    staticPixels_.clear();
    beamPixels_.clear();
    frameStride_ = 0;
    cachedSunbeamAlpha_ = -1.0f;
    cachedTankGlowAlpha_ = -1.0f;
    cachedVignetteBgMode_ = BackgroundMode::Count;
    cachedRareEffectAlpha_ = -1.0f;
    wallpaperDirty_ = true;
    staticBackdropDirty_ = true;
    beamBackdropDirty_ = true;
}

bool AquariumRenderer::EnsureTextFormats(FontSizePreset preset, float dpiScale) {
    if (mainTextFormat_ && cachedFontPreset_ == preset && std::fabs(cachedFontDpi_ - dpiScale) < 0.01f) {
        return true;
    }
    if (!dwriteFactory_) return false;

    SafeRelease(mainTextFormat_);
    SafeRelease(smallTextFormat_);
    SafeRelease(boxTextFormat_);
    SafeRelease(boxTitleFormat_);
    SafeRelease(tinyTextFormat_);

    // Convert points -> physical pixels (1 pt = 96/72 = 1.3333 DIPs) * dpiScale
    const float mainPx = GetFontSizePt(preset) * (96.0f / 72.0f) * dpiScale;
    const float smallPx = (std::max)(11.0f * dpiScale, mainPx * 0.68f);
    const float boxPx = (std::max)(10.5f * dpiScale, 10.5f * (96.0f / 72.0f) * dpiScale);
    const float boxTitlePx = (std::max)(11.5f * dpiScale, 11.2f * (96.0f / 72.0f) * dpiScale);
    const float tinyPx = (std::max)(8.5f * dpiScale, 7.8f * (96.0f / 72.0f) * dpiScale);

    HRESULT hr = dwriteFactory_->CreateTextFormat(
        resolvedFontFamily_.c_str(),
        nullptr,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        mainPx,
        L"en-us",
        &mainTextFormat_);
    if (FAILED(hr)) return false;
    mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    mainTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    mainTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    hr = dwriteFactory_->CreateTextFormat(
        resolvedFontFamily_.c_str(),
        nullptr,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        smallPx,
        L"en-us",
        &smallTextFormat_);
    if (FAILED(hr)) return false;
    smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    smallTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    smallTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    hr = dwriteFactory_->CreateTextFormat(
        resolvedFontFamily_.c_str(),
        nullptr,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        boxPx,
        L"en-us",
        &boxTextFormat_);
    if (FAILED(hr)) return false;
    boxTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    boxTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    boxTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    hr = dwriteFactory_->CreateTextFormat(
        resolvedFontFamily_.c_str(),
        nullptr,
        DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        boxTitlePx,
        L"en-us",
        &boxTitleFormat_);
    if (FAILED(hr)) return false;
    boxTitleFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    boxTitleFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    boxTitleFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    hr = dwriteFactory_->CreateTextFormat(
        resolvedFontFamily_.c_str(),
        nullptr,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        tinyPx,
        L"en-us",
        &tinyTextFormat_);
    if (FAILED(hr)) return false;
    tinyTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    tinyTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    tinyTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    // Measure monospace cell width & height once
    IDWriteTextLayout* layout = nullptr;
    static constexpr const wchar_t* kSample = L"MMMMMMMMMM";
    if (SUCCEEDED(dwriteFactory_->CreateTextLayout(kSample, 10, mainTextFormat_, 2000.0f, 500.0f, &layout)) && layout) {
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(layout->GetMetrics(&metrics))) {
            charWidth_ = (std::max)(6.0f, metrics.widthIncludingTrailingWhitespace / 10.0f);
            charHeight_ = (std::max)(12.0f, metrics.height);
        }
        SafeRelease(layout);
    }

    cachedFontPreset_ = preset;
    cachedFontDpi_ = dpiScale;
    return true;
}

bool AquariumRenderer::EnsureSunbeamBitmap(Rgba color, float peakAlpha) {
    if (!renderTarget_) return false;
    if (sunbeamBitmap_
        && !ColorDiffers(cachedSunbeamColor_, color)
        && std::fabs(cachedSunbeamAlpha_ - peakAlpha) <= 0.003f) {
        return true;
    }

    SafeRelease(sunbeamBitmap_);

    constexpr uint32_t kW = 128;
    constexpr uint32_t kH = 256;
    constexpr float kPi = 3.14159265359f;
    std::vector<uint8_t> pixels(static_cast<size_t>(kW) * kH * 4u, 0);

    for (uint32_t y = 0; y < kH; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(kH - 1);
        const float vFade = std::pow(1.0f - v, 1.65f);
        for (uint32_t x = 0; x < kW; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(kW - 1);
            const float hFade = std::pow(std::sin(kPi * u), 1.85f);
            const float a = std::clamp(peakAlpha * hFade * vFade, 0.0f, 1.0f);

            const size_t idx = (static_cast<size_t>(y) * kW + x) * 4u;
            pixels[idx + 0] = static_cast<uint8_t>(std::clamp(color.b * a * 255.0f + 0.5f, 0.0f, 255.0f));
            pixels[idx + 1] = static_cast<uint8_t>(std::clamp(color.g * a * 255.0f + 0.5f, 0.0f, 255.0f));
            pixels[idx + 2] = static_cast<uint8_t>(std::clamp(color.r * a * 255.0f + 0.5f, 0.0f, 255.0f));
            pixels[idx + 3] = static_cast<uint8_t>(std::clamp(a * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }

    D2D1_BITMAP_PROPERTIES props{};
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    props.dpiX = 96.0f;
    props.dpiY = 96.0f;

    const HRESULT hr = renderTarget_->CreateBitmap(
        D2D1_SIZE_U{ kW, kH },
        pixels.data(),
        kW * 4u,
        &props,
        &sunbeamBitmap_);
    if (SUCCEEDED(hr) && sunbeamBitmap_) {
        cachedSunbeamColor_ = color;
        cachedSunbeamAlpha_ = peakAlpha;
        return true;
    }
    return false;
}

void AquariumRenderer::RebuildRareEventGeometries() {
    SafeRelease(subHeadlightOuterGeom_);
    SafeRelease(subHeadlightInnerGeom_);
    if (!d2dFactory_) return;

    const float s = dpiScale_;
    auto buildCone = [&](ID2D1PathGeometry*& geom, float len, float nearHalfH, float farHalfH) {
        if (FAILED(d2dFactory_->CreatePathGeometry(&geom)) || !geom) return;
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geom->Open(&sink)) && sink) {
            sink->BeginFigure(MakePoint2F(0.0f, -nearHalfH), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(MakePoint2F(len, -farHalfH));
            sink->AddLine(MakePoint2F(len, farHalfH));
            sink->AddLine(MakePoint2F(0.0f, nearHalfH));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            SafeRelease(sink);
        }
    };

    // Soft outer feather cone + inner core headlight cone (~140 px long)
    buildCone(subHeadlightOuterGeom_, 148.0f * s, 6.0f * s, 48.0f * s);
    buildCone(subHeadlightInnerGeom_, 140.0f * s, 4.0f * s, 36.0f * s);
}

bool AquariumRenderer::EnsureWallpaperBitmap() {
    if (!renderTarget_) return false;
    if (!wallpaperDirty_ && wallpaperBitmap_) return true;

    wallpaperDirty_ = false;

    wchar_t pathBuf[MAX_PATH] = {};
    if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, pathBuf, 0) || pathBuf[0] == L'\0') {
        SafeRelease(wallpaperBitmap_);
        cachedWallpaperPath_.clear();
        return false;
    }

    if (wallpaperBitmap_ && cachedWallpaperPath_ == pathBuf) {
        return true;
    }

    SafeRelease(wallpaperBitmap_);
    cachedWallpaperPath_ = pathBuf;

    if (!wicFactory_) {
        CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            __uuidof(IWICImagingFactory),
            reinterpret_cast<void**>(&wicFactory_));
    }
    if (!wicFactory_) return false;

    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;

    HRESULT hr = wicFactory_->CreateDecoderFromFilename(
        pathBuf,
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        &decoder);
    if (SUCCEEDED(hr) && decoder) {
        hr = decoder->GetFrame(0, &frame);
    }

    IWICBitmapSource* source = frame;
    if (SUCCEEDED(hr) && frame) {
        UINT srcW = 0, srcH = 0;
        if (SUCCEEDED(frame->GetSize(&srcW, &srcH)) && srcW > 0 && srcH > 0) {
            // Downscale oversized 4K/8K wallpapers to screen dimensions to save RAM/VRAM
            if (srcW > width_ || srcH > height_) {
                const float scale = (std::max)(
                    static_cast<float>(width_) / static_cast<float>(srcW),
                    static_cast<float>(height_) / static_cast<float>(srcH));
                const UINT dstW = (std::max)(1u, static_cast<UINT>(static_cast<float>(srcW) * scale + 0.5f));
                const UINT dstH = (std::max)(1u, static_cast<UINT>(static_cast<float>(srcH) * scale + 0.5f));
                if (SUCCEEDED(wicFactory_->CreateBitmapScaler(&scaler)) && scaler) {
                    if (SUCCEEDED(scaler->Initialize(frame, dstW, dstH, WICBitmapInterpolationModeFant))) {
                        source = scaler;
                    }
                }
            }
        }
    }

    if (SUCCEEDED(hr) && source) {
        hr = wicFactory_->CreateFormatConverter(&converter);
    }
    if (SUCCEEDED(hr) && converter) {
        hr = converter->Initialize(
            source,
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeMedianCut);
    }
    if (SUCCEEDED(hr) && converter) {
        hr = renderTarget_->CreateBitmapFromWicBitmap(converter, nullptr, &wallpaperBitmap_);
    }

    SafeRelease(converter);
    SafeRelease(scaler);
    SafeRelease(frame);
    SafeRelease(decoder);
    return SUCCEEDED(hr) && wallpaperBitmap_ != nullptr;
}

void AquariumRenderer::Resize(uint32_t width, uint32_t height, float dpiScale) {
    const uint32_t newW = (std::max)(1u, width);
    const uint32_t newH = (std::max)(1u, height);
    const bool sizeChanged = (newW != width_ || newH != height_);
    width_ = newW;
    height_ = newH;
    dpiScale_ = (std::max)(0.5f, dpiScale);

    if (sizeChanged) {
        DiscardDeviceResources();
    } else {
        SafeRelease(sunbeamBitmap_);
        SafeRelease(tankGlowBrush_);
        SafeRelease(tankVignetteBrush_);
        SafeRelease(subHeadlightBrush_);
        SafeRelease(anglerLureBrush_);
        cachedSunbeamAlpha_ = -1.0f;
        cachedTankGlowAlpha_ = -1.0f;
        cachedVignetteBgMode_ = BackgroundMode::Count;
        cachedRareEffectAlpha_ = -1.0f;
        staticBackdropDirty_ = true;
        beamBackdropDirty_ = true;
    }

    EnsureTextFormats(cachedFontPreset_ == FontSizePreset::Count ? FontSizePreset::Medium : cachedFontPreset_, dpiScale_);
    RebuildRareEventGeometries();
}

void AquariumRenderer::PresentToDC(HDC hdc) const {
    if (!hdc || !frameWicBmp_ || width_ == 0 || height_ == 0) return;

    WICRect rc{ 0, 0, static_cast<INT>(width_), static_cast<INT>(height_) };
    IWICBitmapLock* lock = nullptr;
    if (FAILED(frameWicBmp_->Lock(&rc, WICBitmapLockRead, &lock)) || !lock) {
        return;
    }

    UINT cbSize = 0;
    BYTE* srcPtr = nullptr;
    if (SUCCEEDED(lock->GetDataPointer(&cbSize, &srcPtr)) && srcPtr) {
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = static_cast<LONG>(width_);
        bmi.bmiHeader.biHeight = -static_cast<LONG>(height_); // Top-down 32-bit PBGRA
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        SetDIBitsToDevice(hdc, 0, 0, width_, height_, 0, 0, 0, height_, srcPtr, &bmi, DIB_RGB_COLORS);
    }
    SafeRelease(lock);
}

void AquariumRenderer::InvalidateWallpaperCache() {
    wallpaperDirty_ = true;
    staticBackdropDirty_ = true;
    beamBackdropDirty_ = true;
}

void AquariumRenderer::GetCharMetrics(float& outCharWidth, float& outCharHeight) const {
    outCharWidth = charWidth_;
    outCharHeight = charHeight_;
}

void AquariumRenderer::Shutdown() {
    DiscardDeviceResources();
    SafeRelease(subHeadlightOuterGeom_);
    SafeRelease(subHeadlightInnerGeom_);
    SafeRelease(mainTextFormat_);
    SafeRelease(smallTextFormat_);
    SafeRelease(boxTextFormat_);
    SafeRelease(boxTitleFormat_);
    SafeRelease(tinyTextFormat_);
    SafeRelease(dashedStroke_);
    SafeRelease(wicFactory_);
    SafeRelease(dwriteFactory_);
    SafeRelease(d2dFactory_);
    hwnd_ = nullptr;
}

void AquariumRenderer::DrawAsciiText(const wchar_t* text,
                                     UINT32 length,
                                     IDWriteTextFormat* format,
                                     float x,
                                     float y,
                                     float boxW,
                                     float boxH,
                                     Rgba color,
                                     bool enableGlow) {
    if (!text || length == 0 || !format || !solidBrush_ || color.a <= 0.01f) return;

    const D2D1_RECT_F rect = MakeRectF(x - boxW * 0.5f, y - boxH * 0.5f, x + boxW * 0.5f, y + boxH * 0.5f);

    // Restrained 1-pass soft neon glow (alpha ~0.22, 1px offset, NO Gaussian Blur)
    if (enableGlow) {
        const float off = (std::max)(1.0f, dpiScale_);
        Rgba glowColor = color;
        glowColor.a *= 0.22f;
        solidBrush_->SetColor(ToD2DColor(glowColor));
        const D2D1_RECT_F glowRect = MakeRectF(rect.left + off, rect.top + off, rect.right + off, rect.bottom + off);
        renderTarget_->DrawText(text, length, format, &glowRect, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    // Crisp foreground ASCII text
    solidBrush_->SetColor(ToD2DColor(color));
    renderTarget_->DrawText(text, length, format, &rect, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void AquariumRenderer::DrawBackground(const AppConfig& config, float width, float height) {
    if (config.backgroundMode == BackgroundMode::WindowsWallpaper) {
        if (EnsureWallpaperBitmap() && wallpaperBitmap_) {
            const D2D1_SIZE_F bmpSize = wallpaperBitmap_->GetSize();
            if (bmpSize.width > 0.0f && bmpSize.height > 0.0f) {
                const float scale = (std::max)(width / bmpSize.width, height / bmpSize.height);
                const float drawW = bmpSize.width * scale;
                const float drawH = bmpSize.height * scale;
                const float ox = (width - drawW) * 0.5f;
                const float oy = (height - drawH) * 0.5f;
                const D2D1_RECT_F dst = MakeRectF(ox, oy, ox + drawW, oy + drawH);
                renderTarget_->DrawBitmap(wallpaperBitmap_, &dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);

                // Subtle 0.15 dark veil so ASCII stays crisp over bright wallpapers
                solidBrush_->SetColor(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.15f });
                const D2D1_RECT_F full = MakeRectF(0.0f, 0.0f, width, height);
                renderTarget_->FillRectangle(&full, solidBrush_);
                return;
            }
        }
    } else if (wallpaperBitmap_) {
        // Free wallpaper bitmap when using lightweight solid backgrounds (keep wicFactory_ for WIC render target!)
        SafeRelease(wallpaperBitmap_);
        cachedWallpaperPath_.clear();
        wallpaperDirty_ = true;
        SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
    }

    if (config.theme == ThemeId::MoonlitTide
        && (config.backgroundMode == BackgroundMode::OledSlate
            || config.backgroundMode == BackgroundMode::PitchBlack)) {
        // Soft vertical deep-indigo night gradient (#121A2E -> #070B14) baked into static backdrop
        D2D1_GRADIENT_STOP stops[2]{};
        stops[0].position = 0.0f;
        stops[0].color = ToD2DColor(detail::HexRgba(0x121A2E, 1.0f));
        stops[1].position = 1.0f;
        stops[1].color = ToD2DColor(detail::HexRgba(0x070B14, 1.0f));

        ID2D1GradientStopCollection* stopCol = nullptr;
        ID2D1LinearGradientBrush* gradBrush = nullptr;
        if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stopCol)) && stopCol) {
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgProps{};
            lgProps.startPoint = MakePoint2F(0.0f, 0.0f);
            lgProps.endPoint = MakePoint2F(0.0f, height);
            if (SUCCEEDED(renderTarget_->CreateLinearGradientBrush(&lgProps, nullptr, stopCol, &gradBrush)) && gradBrush) {
                const D2D1_RECT_F full = MakeRectF(0.0f, 0.0f, width, height);
                renderTarget_->FillRectangle(&full, gradBrush);
                SafeRelease(gradBrush);
                SafeRelease(stopCol);
                return;
            }
            SafeRelease(stopCol);
        }
    }

    const Rgba bg = GetBackgroundColor(config.backgroundMode);
    renderTarget_->Clear(ToD2DColor(bg));
}

void AquariumRenderer::RefreshLightingMoodIfDue() {
    const uint64_t now = GetTickCount64();
    if (lastLightingCheckTick_ != 0 && (now - lastLightingCheckTick_) < 60000ULL) {
        return;
    }
    lastLightingCheckTick_ = now;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    const float hourF = static_cast<float>(st.wHour) + static_cast<float>(st.wMinute) / 60.0f;

    // Day:    06:00 - 16:59 -> gentle cool white-cyan sunbeams & bright tank lamp glow
    // Sunset: 17:00 - 18:59 -> warm amber sunset glow (smooth transition)
    // Night:  19:00 - 05:59 -> visible silver-blue moonlight (~78% alpha) & deep calm night glow
    const Rgba kDayTint        = detail::HexRgba(0xD8F4FF);
    const Rgba kSunsetTint     = detail::HexRgba(0xFFB86C);
    const Rgba kNightTint      = detail::HexRgba(0x98C6FF);

    const Rgba kDayGlowTint    = detail::HexRgba(0x7CE8FF);
    const Rgba kSunsetGlowTint = detail::HexRgba(0xFFA858);
    const Rgba kNightGlowTint  = detail::HexRgba(0x4A9CE8);

    auto lerpRgba = [](Rgba a, Rgba b, float t) -> Rgba {
        return Rgba{
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            1.0f
        };
    };

    if (hourF >= 6.0f && hourF < 17.0f) {
        moodBeamTint_ = kDayTint;
        moodBeamBlend_ = 0.40f;
        moodBeamAlphaMult_ = 1.00f;
        moodBrightnessMult_ = 1.00f;
        moodTankGlowTint_ = kDayGlowTint;
        moodTankGlowBlend_ = 0.30f;
        moodTankGlowAlpha_ = 0.15f;
    } else if (hourF >= 17.0f && hourF < 19.0f) {
        const float u = (hourF - 17.0f) / 2.0f; // 0..1
        if (u < 0.35f) {
            const float t = u / 0.35f;
            moodBeamTint_ = lerpRgba(kDayTint, kSunsetTint, t);
            moodBeamBlend_ = 0.40f + 0.22f * t;
            moodBeamAlphaMult_ = 1.00f - 0.04f * t;
            moodBrightnessMult_ = 1.00f - 0.04f * t;
            moodTankGlowTint_ = lerpRgba(kDayGlowTint, kSunsetGlowTint, t);
            moodTankGlowBlend_ = 0.30f + 0.25f * t;
            moodTankGlowAlpha_ = 0.15f;
        } else if (u > 0.75f) {
            const float t = (u - 0.75f) / 0.25f;
            moodBeamTint_ = lerpRgba(kSunsetTint, kNightTint, t);
            moodBeamBlend_ = 0.62f;
            moodBeamAlphaMult_ = 0.96f - 0.18f * t;
            moodBrightnessMult_ = 0.96f - 0.06f * t;
            moodTankGlowTint_ = lerpRgba(kSunsetGlowTint, kNightGlowTint, t);
            moodTankGlowBlend_ = 0.55f;
            moodTankGlowAlpha_ = 0.15f - 0.02f * t;
        } else {
            moodBeamTint_ = kSunsetTint;
            moodBeamBlend_ = 0.62f;
            moodBeamAlphaMult_ = 0.96f;
            moodBrightnessMult_ = 0.96f;
            moodTankGlowTint_ = kSunsetGlowTint;
            moodTankGlowBlend_ = 0.55f;
            moodTankGlowAlpha_ = 0.15f;
        }
    } else {
        moodBeamTint_ = kNightTint;
        moodBeamBlend_ = 0.62f;
        moodBeamAlphaMult_ = 0.78f;
        moodBrightnessMult_ = 0.90f;
        moodTankGlowTint_ = kNightGlowTint;
        moodTankGlowBlend_ = 0.55f;
        moodTankGlowAlpha_ = 0.13f;
    }
}

void AquariumRenderer::DrawOverheadTankGlow(const AquariumSim& sim,
                                            const AppConfig& config,
                                            const ThemeColors& palette,
                                            bool isEInk) {
    if (!renderTarget_) return;

    const float w = static_cast<float>(width_);
    const float h = static_cast<float>(height_);
    const D2D1_RECT_F full = MakeRectF(0.0f, 0.0f, w, h);

    Rgba glowColor = isEInk ? detail::HexRgba(0xFFFFFF) : palette.uiAccent;
    float baseAlpha = isEInk
        ? 0.11f
        : (config.realTimeLightingEnabled ? moodTankGlowAlpha_ : 0.14f);

    if (config.theme == ThemeId::MoonlitTide && !isEInk) {
        // Moonlit silver-lavender overhead glow (#A5B4FC, alpha ~10-14%)
        glowColor = detail::HexRgba(0xA5B4FC);
        if (config.realTimeLightingEnabled) {
            const float b = moodTankGlowBlend_ * 0.30f;
            glowColor = Rgba{
                glowColor.r * (1.0f - b) + moodTankGlowTint_.r * b,
                glowColor.g * (1.0f - b) + moodTankGlowTint_.g * b,
                glowColor.b * (1.0f - b) + moodTankGlowTint_.b * b,
                1.0f
            };
        }
        baseAlpha = 0.13f;
    } else if (config.realTimeLightingEnabled && !isEInk) {
        const float b = moodTankGlowBlend_;
        glowColor = Rgba{
            glowColor.r * (1.0f - b) + moodTankGlowTint_.r * b,
            glowColor.g * (1.0f - b) + moodTankGlowTint_.g * b,
            glowColor.b * (1.0f - b) + moodTankGlowTint_.b * b,
            1.0f
        };
    }

    const float glowAlpha = baseAlpha * std::clamp(config.opacity, 0.45f, 1.0f);

    if (!tankGlowBrush_
        || ColorDiffers(cachedTankGlowColor_, glowColor)
        || std::fabs(cachedTankGlowAlpha_ - glowAlpha) > 0.003f) {
        SafeRelease(tankGlowBrush_);

        D2D1_GRADIENT_STOP stops[4]{};
        stops[0].position = 0.00f;
        stops[0].color = D2D1_COLOR_F{ glowColor.r, glowColor.g, glowColor.b, glowAlpha };
        stops[1].position = 0.42f;
        stops[1].color = D2D1_COLOR_F{ glowColor.r, glowColor.g, glowColor.b, glowAlpha * 0.52f };
        stops[2].position = 0.78f;
        stops[2].color = D2D1_COLOR_F{ glowColor.r, glowColor.g, glowColor.b, glowAlpha * 0.14f };
        stops[3].position = 1.00f;
        stops[3].color = D2D1_COLOR_F{ glowColor.r, glowColor.g, glowColor.b, 0.0f };

        ID2D1GradientStopCollection* stopCol = nullptr;
        if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(stops, 4, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stopCol)) && stopCol) {
            D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rgProps{};
            rgProps.center = MakePoint2F(w * 0.50f, sim.GetWaterSurfaceY() - h * 0.04f);
            rgProps.gradientOriginOffset = MakePoint2F(0.0f, 0.0f);
            rgProps.radiusX = w * 0.66f;
            rgProps.radiusY = h * 0.76f;
            renderTarget_->CreateRadialGradientBrush(&rgProps, nullptr, stopCol, &tankGlowBrush_);
            SafeRelease(stopCol);
        }
        cachedTankGlowColor_ = glowColor;
        cachedTankGlowAlpha_ = glowAlpha;
    }

    if (tankGlowBrush_) {
        renderTarget_->FillRectangle(&full, tankGlowBrush_);
    }

    // Subtle bottom-corner vignette on dark solid backgrounds for real glass-tank depth
    const bool useVignette = (config.backgroundMode == BackgroundMode::OledSlate
                           || config.backgroundMode == BackgroundMode::PitchBlack);
    if (useVignette) {
        if (!tankVignetteBrush_ || cachedVignetteBgMode_ != config.backgroundMode) {
            SafeRelease(tankVignetteBrush_);

            D2D1_GRADIENT_STOP vStops[4]{};
            vStops[0].position = 0.00f;
            vStops[0].color = D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.0f };
            vStops[1].position = 0.55f;
            vStops[1].color = D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.04f };
            vStops[2].position = 0.85f;
            vStops[2].color = D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.18f };
            vStops[3].position = 1.00f;
            vStops[3].color = D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.34f };

            ID2D1GradientStopCollection* vCol = nullptr;
            if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(vStops, 4, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &vCol)) && vCol) {
                D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES vgProps{};
                vgProps.center = MakePoint2F(w * 0.50f, h * 0.28f);
                vgProps.gradientOriginOffset = MakePoint2F(0.0f, 0.0f);
                vgProps.radiusX = w * 0.72f;
                vgProps.radiusY = h * 0.82f;
                renderTarget_->CreateRadialGradientBrush(&vgProps, nullptr, vCol, &tankVignetteBrush_);
                SafeRelease(vCol);
            }
            cachedVignetteBgMode_ = config.backgroundMode;
        }
        if (tankVignetteBrush_) {
            renderTarget_->FillRectangle(&full, tankVignetteBrush_);
        }
    }
}

bool AquariumRenderer::ShouldShowMoonlight(const AppConfig& config) const {
    return config.moonlightReflectionEnabled
        && (config.backgroundMode == BackgroundMode::OledSlate
            || config.backgroundMode == BackgroundMode::PitchBlack);
}

void AquariumRenderer::ComputeMoonAnchor(const AquariumSim& sim, float& outX, float& outY) const {
    const float left = sim.GetWorkLeft();
    const float right = sim.GetWorkRight();
    const float spanW = (std::max)(120.0f, right - left);
    // Upper-right offset, guaranteed clear of top-right [ HH:MM | 24.x°C ] clock pill
    outX = (std::min)(left + spanW * 0.74f, right - 250.0f * dpiScale_);
    outY = sim.GetWaterSurfaceY() + 36.0f * dpiScale_;
}

void AquariumRenderer::DrawMoonlightStatic(const AquariumSim& sim,
                                           const AppConfig& config,
                                           const ThemeColors& palette,
                                           float effectiveOpacity) {
    if (!ShouldShowMoonlight(config) || !renderTarget_ || !smallTextFormat_ || !solidBrush_) {
        return;
    }

    float moonX = 0.0f;
    float moonY = 0.0f;
    ComputeMoonAnchor(sim, moonX, moonY);

    const float op = std::clamp(effectiveOpacity, 0.35f, 1.0f);

    // 1. Ultra-soft circular radial halo around the crescent moon (baked once into static backdrop)
    Rgba haloCol = (config.theme == ThemeId::MoonlitTide)
        ? detail::HexRgba(0xA5B4FC)
        : Rgba{
            0.78f * 0.863f + 0.22f * palette.sunbeam.r,
            0.78f * 0.902f + 0.22f * palette.sunbeam.g,
            0.78f * 0.961f + 0.22f * palette.sunbeam.b,
            1.0f
        };

    D2D1_GRADIENT_STOP stops[3]{};
    stops[0].position = 0.00f;
    stops[0].color = D2D1_COLOR_F{ haloCol.r, haloCol.g, haloCol.b, 0.12f * op };
    stops[1].position = 0.50f;
    stops[1].color = D2D1_COLOR_F{ haloCol.r, haloCol.g, haloCol.b, 0.048f * op };
    stops[2].position = 1.00f;
    stops[2].color = D2D1_COLOR_F{ haloCol.r, haloCol.g, haloCol.b, 0.0f };

    ID2D1GradientStopCollection* stopCol = nullptr;
    ID2D1RadialGradientBrush* haloBrush = nullptr;
    if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(stops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stopCol)) && stopCol) {
        const float r = 58.0f * dpiScale_;
        D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rgProps{};
        rgProps.center = MakePoint2F(moonX, moonY);
        rgProps.gradientOriginOffset = MakePoint2F(0.0f, 0.0f);
        rgProps.radiusX = r;
        rgProps.radiusY = r;
        if (SUCCEEDED(renderTarget_->CreateRadialGradientBrush(&rgProps, nullptr, stopCol, &haloBrush)) && haloBrush) {
            const D2D1_ELLIPSE ellipse{ MakePoint2F(moonX, moonY), r, r };
            renderTarget_->FillEllipse(&ellipse, haloBrush);
            SafeRelease(haloBrush);
        }
        SafeRelease(stopCol);
    }

    // 2. Delicate 3-line ASCII crescent moon (alpha ~32%, leading-aligned for exact spacing)
    static constexpr const wchar_t* kMoon[3] = {
        L"  _..",
        L" /   ",
        L" \\__ "
    };
    const float lineStep = charHeight_ * 0.56f;
    const float smallCellW = (std::max)(6.0f, charWidth_ * 0.68f);
    const float boxW = smallCellW * 5.2f;
    const float boxH = charHeight_ * 0.85f;
    Rgba moonCol = detail::HexRgba(0xDCE6FF, 0.32f * op);

    smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    const float startY = moonY - lineStep;
    for (int line = 0; line < 3; ++line) {
        DrawAsciiText(kMoon[line], 5, smallTextFormat_, moonX, startY + static_cast<float>(line) * lineStep, boxW, boxH, moonCol, false);
    }
    smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
}

void AquariumRenderer::DrawMoonWaterShimmer(const AquariumSim& sim,
                                            const AppConfig& config,
                                            const ThemeColors& palette,
                                            float effectiveOpacity) {
    if (!ShouldShowMoonlight(config) || !smallTextFormat_ || !solidBrush_) {
        return;
    }

    float moonX = 0.0f;
    float moonY = 0.0f;
    ComputeMoonAnchor(sim, moonX, moonY);

    const float surfaceY = sim.GetWaterSurfaceY();
    const float t = sim.GetTimeSec();
    const float op = std::clamp(effectiveOpacity, 0.35f, 1.0f);

    Rgba glintBase = (config.theme == ThemeId::MoonlitTide)
        ? detail::HexRgba(0xDCE6FF)
        : Rgba{
            0.70f * 0.88f + 0.30f * palette.bubble.r,
            0.70f * 0.92f + 0.30f * palette.bubble.g,
            0.70f * 0.98f + 0.30f * palette.bubble.b,
            1.0f
        };

    // 1. Subtle shimmering sparkles along the water surface directly aligned with the moon
    static constexpr float kSurfOffsets[3] = { -28.0f, 0.0f, 26.0f };
    static constexpr wchar_t kSurfGlyphs[3] = { L'\u00B7', L'~', L'\u00B7' };
    for (int i = 0; i < 3; ++i) {
        const float pulse = 0.55f + 0.45f * std::sin(t * (1.25f + 0.35f * static_cast<float>(i)) + static_cast<float>(i) * 2.1f);
        Rgba col = glintBase;
        col.a = (0.18f + 0.16f * pulse) * op;
        DrawAsciiText(&kSurfGlyphs[i], 1, smallTextFormat_,
                      moonX + kSurfOffsets[i] * dpiScale_,
                      surfaceY,
                      charWidth_ * 2.0f,
                      charHeight_ * 0.90f,
                      col,
                      false);
    }

    // 2. Soft vertical tapered reflection glints below the moon
    static constexpr const wchar_t* kReflLines[3] = { L"~ \u00B7 ~", L"\u00B7 ~", L"\u00B7" };
    static constexpr UINT32 kReflLens[3] = { 5, 3, 1 };
    static constexpr float kReflYOff[3] = { 26.0f, 42.0f, 58.0f };
    static constexpr float kReflAlpha[3] = { 0.24f, 0.17f, 0.11f };

    for (int i = 0; i < 3; ++i) {
        const float sway = std::sin(t * (0.95f + 0.22f * static_cast<float>(i)) + static_cast<float>(i) * 1.4f) * 3.5f * dpiScale_;
        const float pulse = 0.65f + 0.35f * std::sin(t * 1.1f + static_cast<float>(i) * 1.8f);
        Rgba col = glintBase;
        col.a = kReflAlpha[i] * pulse * op;
        DrawAsciiText(kReflLines[i], kReflLens[i], smallTextFormat_,
                      moonX + sway,
                      moonY + kReflYOff[i] * dpiScale_,
                      charWidth_ * 6.0f,
                      charHeight_ * 0.90f,
                      col,
                      false);
    }
}

void AquariumRenderer::DrawSunbeams(const ThemeColors& palette,
                                    BackgroundMode bgMode,
                                    float timeSec,
                                    float opacity,
                                    float beamAlphaMult) {
    // Soft feathered bitmap sunbeams / moonlight clearly visible day and night (~0.3 ms total)
    const float peakAlpha = (bgMode == BackgroundMode::SoftEInk ? 0.145f : 0.135f)
        * std::clamp(opacity, 0.45f, 1.0f)
        * beamAlphaMult;
    if (!EnsureSunbeamBitmap(palette.sunbeam, peakAlpha) || !sunbeamBitmap_) return;

    const float w = static_cast<float>(width_);
    const float h = static_cast<float>(height_);
    if (h <= 1.0f) return;

    static constexpr float kTopCenterFrac[3] = { 0.20f, 0.52f, 0.80f };
    static constexpr float kWidthFrac[3]     = { 0.26f, 0.30f, 0.23f };
    static constexpr float kSlantFrac[3]     = { 0.16f, 0.19f, 0.14f };

    const float swayAmp = 24.0f * dpiScale_;
    for (int i = 0; i < 3; ++i) {
        const float bw = w * kWidthFrac[i];
        const float skewX = (w * kSlantFrac[i]) / h;
        const float swayX = std::sin(timeSec * (0.22f + 0.05f * static_cast<float>(i)) + static_cast<float>(i) * 1.9f) * swayAmp;
        const float tx = (w * kTopCenterFrac[i] - bw * 0.5f) + swayX;

        const D2D1_MATRIX_3X2_F xf{ 1.0f, 0.0f, skewX, 1.0f, tx, 0.0f };
        renderTarget_->SetTransform(xf);
        const D2D1_RECT_F dst = MakeRectF(0.0f, 0.0f, bw, h);
        renderTarget_->DrawBitmap(sunbeamBitmap_, &dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
    }
    renderTarget_->SetTransform(MatrixIdentity());
}

void AquariumRenderer::DrawWaterSurface(const AquariumSim& sim,
                                        const ThemeColors& palette,
                                        float opacity,
                                        bool isEInk) {
    if (!smallTextFormat_ || !solidBrush_) return;

    const float left = sim.GetWorkLeft();
    const float right = sim.GetWorkRight();
    const float spanW = (std::max)(80.0f, right - left);
    const float surfaceY = sim.GetWaterSurfaceY();
    const float timeSec = sim.GetTimeSec();

    // Estimate small monospace cell width (~0.68x of main charWidth)
    const float cellW = (std::max)(6.0f, charWidth_ * 0.68f);
    const int cols = std::clamp(static_cast<int>(spanW / cellW), 16, 380);

    // Continuous, rhythmic sine-driven ribbon of '~' and '-' across the top edge
    // Slightly livelier when surface rain is active
    const float rainI = sim.GetRainIntensity();
    const float waveSpeed = 1.15f + 0.55f * rainI;
    wchar_t waveLine[384]{};
    for (int i = 0; i < cols; ++i) {
        const float fi = static_cast<float>(i);
        const float w1 = std::sin(fi * 0.34f + timeSec * waveSpeed);
        const float w2 = std::sin(fi * 0.15f - timeSec * (0.55f + 0.30f * rainI) + 1.1f);
        const float v = w1 + 0.35f * w2;
        waveLine[i] = (v > 0.05f) ? L'~' : L'-';
    }

    // Clear, soft ~50% opacity water surface line
    Rgba col = palette.bubble;
    col.a = (isEInk ? 0.54f : 0.50f) * std::clamp(opacity, 0.40f, 1.0f);
    DrawAsciiText(waveLine,
                  static_cast<UINT32>(cols),
                  smallTextFormat_,
                  (left + right) * 0.5f,
                  surfaceY,
                  spanW,
                  charHeight_ * 0.95f,
                  col,
                  !isEInk);
}

void AquariumRenderer::DrawSurfaceRain(const AquariumSim& sim,
                                       const ThemeColors& palette,
                                       float effectiveOpacity,
                                       bool isEInk) {
    if (!solidBrush_ || !smallTextFormat_) return;

    const float rainI = sim.GetRainIntensity();
    const auto& drops = sim.GetRainDrops();
    const auto& ripples = sim.GetRainRipples();

    bool anyActive = (rainI > 0.005f);
    if (!anyActive) {
        for (const auto& d : drops) {
            if (d.active) { anyActive = true; break; }
        }
    }
    if (!anyActive) {
        for (const auto& r : ripples) {
            if (r.active) { anyActive = true; break; }
        }
    }
    if (!anyActive) return;

    const float workTop = sim.GetWorkTop();
    const float surfaceY = sim.GetWaterSurfaceY();
    const float op = std::clamp(effectiveOpacity, 0.35f, 1.0f);
    const Rgba dropBase = isEInk ? detail::HexRgba(0x4A5B66) : palette.bubble;

    // 1. Ultra-thin gently slanted rain streaks falling onto the water surface
    for (const auto& d : drops) {
        if (!d.active || d.vy <= 1.0f) continue;
        const float tailDt = d.length / d.vy;
        const float x1 = d.x;
        const float y1 = (std::min)(d.y, surfaceY);
        const float x0 = d.x - d.vx * tailDt;
        const float y0 = (std::max)(workTop, d.y - d.vy * tailDt);
        if (y1 <= y0 + 0.5f) continue;

        Rgba col = dropBase;
        col.a = std::clamp(d.alpha * (0.4f + 0.6f * rainI) * op, 0.0f, 0.72f);
        solidBrush_->SetColor(ToD2DColor(col));
        renderTarget_->DrawLine(MakePoint2F(x0, y0), MakePoint2F(x1, y1), solidBrush_, 0.9f * dpiScale_);
    }

    // 2. Small ASCII surface impact ripples: '°' -> '~' -> fade out
    const float rBoxW = charWidth_ * 2.2f;
    const float rBoxH = charHeight_ * 0.95f;
    for (const auto& r : ripples) {
        if (!r.active || r.duration <= 0.0f) continue;
        const float u = std::clamp(r.age / r.duration, 0.0f, 1.0f);
        const wchar_t glyph = (u < 0.38f) ? L'\u00B0' : L'~';
        const float fade = (u < 0.38f)
            ? ((1.0f - u * 0.4f) * 0.64f)
            : (((1.0f - u) / 0.62f) * 0.58f);
        Rgba col = dropBase;
        col.a = std::clamp(fade * op, 0.0f, 0.80f);
        DrawAsciiText(&glyph, 1, smallTextFormat_, r.x, r.y, rBoxW, rBoxH, col, !isEInk && u < 0.38f);
    }
}

void AquariumRenderer::DrawTankFloorAndDecor(const AquariumSim& sim,
                                             const AppConfig& config,
                                             const ThemeColors& palette,
                                             bool isEInk) {
    if (!solidBrush_ || !smallTextFormat_ || !mainTextFormat_) return;

    const float left = sim.GetWorkLeft();
    const float right = sim.GetWorkRight();
    const float spanW = (std::max)(120.0f, right - left);
    const float deskTop = sim.GetDeskTopY();
    const float op = std::clamp(config.opacity, 0.35f, 1.0f);
    const float foodDockLeft = sim.GetFoodBox().GetRenderState().dockRect.left;

    // 1. Richer ASCII sand / gravel floor right above desk surface (~42% / 30% alpha)
    const float cellW = (std::max)(6.0f, charWidth_ * 0.68f);
    const int cols = std::clamp(static_cast<int>(spanW / cellW), 16, 380);
    wchar_t sandRow[384]{};

    auto hashU32 = [](uint32_t x) -> uint32_t {
        x ^= x >> 16;
        x *= 0x7FEB352Du;
        x ^= x >> 15;
        x *= 0x846CA68Bu;
        x ^= x >> 16;
        return x;
    };

    Rgba sandCol = isEInk
        ? detail::HexRgba(0x46504A)
        : Rgba{
            palette.seaweed.r * 0.40f + 0.30f,
            palette.seaweed.g * 0.40f + 0.34f,
            palette.seaweed.b * 0.40f + 0.38f,
            1.0f
        };

    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < cols; ++i) {
            const uint32_t h = hashU32(static_cast<uint32_t>(i * 31 + row * 997 + 17));
            const uint32_t m = h % 12u;
            if (row == 0) {
                // Ground layer (~42% fill density)
                if (m == 0 || m == 4) sandRow[i] = L'.';
                else if (m == 2) sandRow[i] = L',';
                else if (m == 6 || m == 9) sandRow[i] = L'_';
                else if (m == 10) sandRow[i] = L'\u00B0';
                else sandRow[i] = L' ';
            } else {
                // Upper scattered pebbles (~25% fill density)
                if (m == 1) sandRow[i] = L'.';
                else if (m == 5) sandRow[i] = L',';
                else if (m == 11) sandRow[i] = L'\u00B0';
                else sandRow[i] = L' ';
            }
        }
        const float rowY = deskTop - (row == 0 ? 7.0f : 15.0f) * dpiScale_;
        Rgba rCol = sandCol;
        rCol.a = (row == 0 ? (isEInk ? 0.44f : 0.42f) : (isEInk ? 0.32f : 0.30f)) * op;
        DrawAsciiText(sandRow,
                      static_cast<UINT32>(cols),
                      smallTextFormat_,
                      (left + right) * 0.5f,
                      rowY,
                      spanW,
                      charHeight_ * 0.85f,
                      rCol,
                      false);
    }

    // 2. Compact minimalist ASCII rock / cave clusters (muted calm backdrop)
    Rgba rockCol = isEInk
        ? detail::HexRgba(0x4E5752)
        : Rgba{
            palette.seaweed.r * 0.42f + 0.14f,
            palette.seaweed.g * 0.42f + 0.17f,
            palette.seaweed.b * 0.42f + 0.21f,
            1.0f
        };
    rockCol.a = (isEInk ? 0.58f : 0.55f) * op;

    const float rockLineStep = charHeight_ * 0.76f;
    const float rockBaseY = deskTop - charHeight_ * 0.46f;
    const float rockBoxH = charHeight_ * 1.05f;
    const float rx1 = left + spanW * 0.19f;
    const float rx2 = left + spanW * 0.56f;

    mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    {
        // Cluster 1 (just left of the 28% air stone, 3 lines)
        static constexpr const wchar_t* kRock1[3] = {
            L"  /^^^\\  ",
            L" /  _  \\ ",
            L"/__/ \\__\\"
        };
        const float rw1 = charWidth_ * 9.0f;
        for (int line = 0; line < 3; ++line) {
            const float ry = rockBaseY - static_cast<float>(2 - line) * rockLineStep;
            DrawAsciiText(kRock1[line], 9, mainTextFormat_, rx1, ry, rw1, rockBoxH, rockCol, false);
        }

        // Cluster 2 (mid-right tank, 2 lines)
        static constexpr const wchar_t* kRock2[2] = {
            L" /^^^\\ ",
            L"/  _  \\"
        };
        const float rw2 = charWidth_ * 7.0f;
        for (int line = 0; line < 2; ++line) {
            const float ry = rockBaseY - static_cast<float>(1 - line) * rockLineStep;
            DrawAsciiText(kRock2[line], 7, mainTextFormat_, rx2, ry, rw2, rockBoxH, rockCol, false);
        }
    }
    mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);

    // 3. Foreground branching ASCII corals (2-3 compact clusters) & 2 tiny starfish beside rocks
    Rgba coralCol = isEInk
        ? detail::HexRgba(0x524542)
        : Rgba{
            palette.secondaryFish.r * 0.62f + palette.seaweed.r * 0.38f,
            palette.secondaryFish.g * 0.62f + palette.seaweed.g * 0.38f,
            palette.secondaryFish.b * 0.62f + palette.seaweed.b * 0.38f,
            1.0f
        };
    coralCol.a = (isEInk ? 0.68f : 0.66f) * op;

    Rgba starCol = isEInk
        ? detail::HexRgba(0x5E4736)
        : Rgba{
            palette.secondaryFish.r * 0.65f + palette.food.r * 0.35f,
            palette.secondaryFish.g * 0.65f + palette.food.g * 0.35f,
            palette.secondaryFish.b * 0.65f + palette.food.b * 0.35f,
            1.0f
        };
    starCol.a = (isEInk ? 0.72f : 0.70f) * op;

    const float coralLineStep = charHeight_ * 0.58f;
    const float coralBaseY = deskTop - charHeight_ * 0.40f;
    const float coralBoxW = charWidth_ * 4.5f;
    const float coralBoxH = charHeight_ * 0.85f;

    smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    {
        // Coral 1 (~38% width)
        static constexpr const wchar_t* kCoral1[2] = { L" \\v/ ", L"{\\|/}" };
        const float cx1 = left + spanW * 0.38f;
        DrawAsciiText(kCoral1[0], 5, smallTextFormat_, cx1, coralBaseY - coralLineStep, coralBoxW, coralBoxH, coralCol, !isEInk);
        DrawAsciiText(kCoral1[1], 5, smallTextFormat_, cx1, coralBaseY, coralBoxW, coralBoxH, coralCol, !isEInk);

        // Coral 2 (~66% width)
        static constexpr const wchar_t* kCoral2[2] = { L"\\ | /", L" \\|/ " };
        const float cx2 = left + spanW * 0.66f;
        DrawAsciiText(kCoral2[0], 5, smallTextFormat_, cx2, coralBaseY - coralLineStep, coralBoxW, coralBoxH, coralCol, !isEInk);
        DrawAsciiText(kCoral2[1], 5, smallTextFormat_, cx2, coralBaseY, coralBoxW, coralBoxH, coralCol, !isEInk);

        // Coral 3 (~76% width, only when clear of FISH FOOD box)
        const float cx3 = left + spanW * 0.76f;
        if (!config.foodBoxVisible || cx3 < foodDockLeft - 48.0f * dpiScale_) {
            static constexpr const wchar_t* kCoral3[2] = { L" \\v/ ", L" \\|/ " };
            DrawAsciiText(kCoral3[0], 5, smallTextFormat_, cx3, coralBaseY - coralLineStep, coralBoxW, coralBoxH, coralCol, !isEInk);
            DrawAsciiText(kCoral3[1], 5, smallTextFormat_, cx3, coralBaseY, coralBoxW, coralBoxH, coralCol, !isEInk);
        }
    }
    smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);

    // 2 tiny ASCII starfish resting on the sand beside the rock clusters
    DrawAsciiText(L">*<", 3, smallTextFormat_, rx1 + charWidth_ * 6.0f, deskTop - 11.0f * dpiScale_, charWidth_ * 3.5f, charHeight_ * 0.8f, starCol, !isEInk);
    DrawAsciiText(L"\\*/", 3, smallTextFormat_, rx2 - charWidth_ * 5.0f, deskTop - 10.0f * dpiScale_, charWidth_ * 3.5f, charHeight_ * 0.8f, starCol, !isEInk);

    // 4. Mini air stone '[===]' resting cleanly on the tank floor at ~28% screen width
    const float stoneX = sim.GetAirStoneX();
    const float stoneY = sim.GetAirStoneY();

    Rgba stoneCol = isEInk
        ? detail::HexRgba(0x3B474F)
        : Rgba{
            palette.uiAccent.r * 0.68f + 0.16f,
            palette.uiAccent.g * 0.68f + 0.18f,
            palette.uiAccent.b * 0.68f + 0.22f,
            1.0f
        };
    stoneCol.a = (isEInk ? 0.80f : 0.76f) * op;
    DrawAsciiText(L"[===]", 5, smallTextFormat_, stoneX, stoneY, charWidth_ * 5.0f, charHeight_ * 0.95f, stoneCol, !isEInk);
}

void AquariumRenderer::DrawMarineSnow(const AquariumSim& sim,
                                      const ThemeColors& palette,
                                      float opacity,
                                      bool isEInk) {
    if (!smallTextFormat_ || !solidBrush_) return;

    const Rgba baseCol = isEInk
        ? detail::HexRgba(0x3E4C56)
        : Rgba{
            palette.bubble.r * 0.65f + 0.32f,
            palette.bubble.g * 0.65f + 0.34f,
            palette.bubble.b * 0.65f + 0.35f,
            1.0f
        };
    const float boxW = charWidth_ * 1.8f;
    const float boxH = charHeight_ * 1.0f;

    for (const auto& p : sim.GetMarineSnow()) {
        // Slow underwater firefly breathing twinkle
        const float breath = 0.55f + 0.45f * std::sin(p.twinklePhase);
        Rgba col = baseCol;
        col.a = std::clamp(p.baseAlpha * breath * opacity, 0.0f, 0.85f);
        DrawAsciiText(&p.glyph, 1, smallTextFormat_, p.x, p.y, boxW, boxH, col, !isEInk && breath > 0.72f);
    }
}

void AquariumRenderer::DrawDeskShelf(const AquariumSim& sim,
                                     const AppConfig& config,
                                     const ThemeColors& palette,
                                     bool isEInk) {
    const float left = sim.GetWorkLeft();
    const float right = sim.GetWorkRight();
    const float deskTop = sim.GetDeskTopY();
    const float deskBottom = sim.GetWorkBottom();
    const float deskH = (std::max)(8.0f, deskBottom - deskTop);
    const float slabH = deskH * 0.46f;
    const float op = std::clamp(config.opacity, 0.45f, 1.0f);

    // Harmonize muted stone/slate desk tones with the active theme (or soft stone on E-Ink)
    auto blend = [](Rgba a, Rgba b, float t) -> Rgba {
        return Rgba{
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            1.0f
        };
    };

    const Rgba baseSlab = isEInk
        ? detail::HexRgba(0xD3D6CE)
        : blend(detail::HexRgba(0x161E28), palette.uiAccent, 0.06f);
    const Rgba baseApron = isEInk
        ? detail::HexRgba(0xC2C6BC)
        : blend(detail::HexRgba(0x0E141C), palette.uiAccent, 0.04f);
    const Rgba baseLeg = isEInk
        ? detail::HexRgba(0xB4B8AE)
        : blend(detail::HexRgba(0x0A0F15), palette.uiAccent, 0.05f);

    // 1. Subtle glass-tank bottom rim line just above the desk surface
    Rgba glassRim = palette.uiAccent;
    glassRim.a = (isEInk ? 0.18f : 0.14f) * op;
    solidBrush_->SetColor(ToD2DColor(glassRim));
    renderTarget_->DrawLine(
        MakePoint2F(left, deskTop - 2.0f * dpiScale_),
        MakePoint2F(right, deskTop - 2.0f * dpiScale_),
        solidBrush_,
        1.0f * dpiScale_);

    // 2. Tabletop upper slab
    const D2D1_RECT_F slabRect = MakeRectF(left, deskTop, right, deskTop + slabH);
    solidBrush_->SetColor(ToD2DColor(Rgba{ baseSlab.r, baseSlab.g, baseSlab.b, isEInk ? 0.96f : 0.92f }));
    renderTarget_->FillRectangle(&slabRect, solidBrush_);

    // 3. Lower front apron (gives real physical thickness)
    const D2D1_RECT_F apronRect = MakeRectF(left, deskTop + slabH, right, deskBottom);
    solidBrush_->SetColor(ToD2DColor(Rgba{ baseApron.r, baseApron.g, baseApron.b, isEInk ? 0.98f : 0.96f }));
    renderTarget_->FillRectangle(&apronRect, solidBrush_);

    // 4. Minimalist architectural desk supports/legs at both outer corners
    const float legW = 20.0f * dpiScale_;
    const float legInset = 44.0f * dpiScale_;
    const float legTop = deskTop + slabH;
    const float legCoords[2] = { left + legInset, right - legInset - legW };

    Rgba legHighlight = palette.uiAccent;
    legHighlight.a = (isEInk ? 0.22f : 0.16f) * op;

    for (float lx : legCoords) {
        const D2D1_RECT_F legRect = MakeRectF(lx, legTop, lx + legW, deskBottom);
        solidBrush_->SetColor(ToD2DColor(Rgba{ baseLeg.r, baseLeg.g, baseLeg.b, 0.98f }));
        renderTarget_->FillRectangle(&legRect, solidBrush_);

        solidBrush_->SetColor(ToD2DColor(legHighlight));
        renderTarget_->DrawLine(MakePoint2F(lx, legTop), MakePoint2F(lx, deskBottom), solidBrush_, 1.0f * dpiScale_);
        renderTarget_->DrawLine(MakePoint2F(lx + legW, legTop), MakePoint2F(lx + legW, deskBottom), solidBrush_, 1.0f * dpiScale_);
    }

    // 5. Crisp top highlight edge & subtle bevel seam
    Rgba topEdge = isEInk ? detail::HexRgba(0x8D948A) : palette.uiAccent;
    topEdge.a = (isEInk ? 0.45f : 0.30f) * op;
    solidBrush_->SetColor(ToD2DColor(topEdge));
    renderTarget_->DrawLine(
        MakePoint2F(left, deskTop + 0.5f),
        MakePoint2F(right, deskTop + 0.5f),
        solidBrush_,
        1.25f * dpiScale_);

    Rgba seamEdge = isEInk ? detail::HexRgba(0xA6ACA2) : detail::HexRgba(0x06090D);
    seamEdge.a = isEInk ? 0.50f : 0.65f;
    solidBrush_->SetColor(ToD2DColor(seamEdge));
    renderTarget_->DrawLine(
        MakePoint2F(left, deskTop + slabH),
        MakePoint2F(right, deskTop + slabH),
        solidBrush_,
        1.0f * dpiScale_);
}

void AquariumRenderer::DrawSeaweed(const AquariumSim& sim,
                                   const ThemeColors& palette,
                                   float opacity,
                                   bool isEInk,
                                   bool backgroundLayer) {
    Rgba baseCol = palette.seaweed;
    if (backgroundLayer && !isEInk) {
        baseCol.r *= 0.78f;
        baseCol.g *= 0.78f;
        baseCol.b *= 0.82f;
    }
    const float layerAlpha = backgroundLayer
        ? (isEInk ? 0.36f : 0.35f)
        : (isEInk ? 0.76f : 0.75f);
    const Rgba col = WithOpacity(baseCol, opacity * layerAlpha);
    const float baseY = sim.GetDeskTopY() - charHeight_ * 0.48f;
    const float stepY = charHeight_ * (backgroundLayer ? 0.84f : 0.86f);
    const bool glow = !backgroundLayer && !isEInk;

    for (const auto& s : sim.GetSeaweeds()) {
        if (!s.active || s.isBackground != backgroundLayer) continue;
        for (int t = 0; t < s.tiers; ++t) {
            const wchar_t ch = (((t + s.phase) & 1) == 0) ? L'(' : L')';
            const float y = baseY - static_cast<float>(t) * stepY;
            DrawAsciiText(&ch, 1, mainTextFormat_, s.x, y, charWidth_ * 2.2f, charHeight_ * 1.1f, col, glow);
        }
    }
}

void AquariumRenderer::DrawBubbles(const AquariumSim& sim,
                                   const ThemeColors& palette,
                                   float opacity,
                                   bool isEInk) {
    for (const auto& b : sim.GetBubbles()) {
        if (!b.active) continue;
        const Rgba col = WithOpacity(palette.bubble, opacity * b.alpha * 0.85f);
        DrawAsciiText(&b.glyph, 1, smallTextFormat_, b.x, b.y, charWidth_ * 2.0f, charHeight_ * 1.0f, col, !isEInk);
    }
}

void AquariumRenderer::DrawDriftingPetals(const AquariumSim& sim,
                                          const ThemeColors& palette,
                                          float effectiveOpacity,
                                          bool isEInk) {
    if (!smallTextFormat_ || !solidBrush_) return;
    (void)palette;

    const Rgba blushPink = isEInk ? detail::HexRgba(0x8C4B5E) : detail::HexRgba(0xF6B8CC);
    const Rgba warmIvory = isEInk ? detail::HexRgba(0x6E6454) : detail::HexRgba(0xFAF0E4);
    const float deskTopY = sim.GetDeskTopY();
    const float floorFadeDist = 40.0f * dpiScale_;
    const float boxW = charWidth_ * 1.9f;
    const float boxH = charHeight_ * 0.95f;

    for (const auto& p : sim.GetDriftingPetals()) {
        if (!p.active) continue;
        float alpha = 0.45f * effectiveOpacity;
        if (!p.inWater) {
            alpha *= 0.78f;
        } else {
            const float u = std::clamp(p.age / (std::max)(0.1f, p.maxWaterLife), 0.0f, 1.0f);
            if (u > 0.60f) {
                const float fade = 1.0f - (u - 0.60f) / 0.40f;
                alpha *= fade * fade;
            }
            const float distToFloor = deskTopY - p.y;
            if (distToFloor < floorFadeDist) {
                alpha *= std::clamp(distToFloor / floorFadeDist, 0.0f, 1.0f);
            }
        }
        if (alpha <= 0.01f) continue;

        Rgba col = p.warmIvory ? warmIvory : blushPink;
        col.a = std::clamp(alpha, 0.0f, 0.60f);
        DrawAsciiText(&p.glyph, 1, smallTextFormat_, p.x, p.y, boxW, boxH, col, false);
    }
}

void AquariumRenderer::DrawWakeSpecks(const AquariumSim& sim,
                                      const ThemeColors& palette,
                                      float effectiveOpacity,
                                      bool isEInk) {
    if (!smallTextFormat_ || !solidBrush_) return;

    const float boxW = charWidth_ * 1.8f;
    const float boxH = charHeight_ * 0.95f;

    for (const auto& w : sim.GetWakeSpecks()) {
        if (!w.active || w.duration <= 0.0f) continue;
        const float u = std::clamp(w.age / w.duration, 0.0f, 1.0f);
        const float fade = (1.0f - u) * (1.0f - u * 0.35f);
        const float alpha = std::clamp(0.35f * fade * effectiveOpacity, 0.0f, 0.50f);
        if (alpha <= 0.01f) continue;

        Rgba col{};
        if (isEInk) {
            col = w.fromJellyfish ? detail::HexRgba(0x6B4454) : detail::HexRgba(0x2B545E);
        } else {
            const Rgba base = w.fromJellyfish ? palette.secondaryFish : palette.primaryFish;
            col = Rgba{
                base.r * 0.55f + palette.bubble.r * 0.45f,
                base.g * 0.55f + palette.bubble.g * 0.45f,
                base.b * 0.55f + palette.bubble.b * 0.45f,
                1.0f
            };
        }
        col.a = alpha;
        DrawAsciiText(&w.glyph, 1, smallTextFormat_, w.x, w.y, boxW, boxH, col, !isEInk && u < 0.45f);
    }
}

void AquariumRenderer::DrawFoodPellets(const AquariumSim& sim,
                                       const ThemeColors& palette,
                                       float opacity,
                                       bool isEInk) {
    for (const auto& p : sim.GetFoodPellets()) {
        if (!p.active) continue;
        float lifeAlpha = 1.0f;
        if (p.age > p.maxLife - 2.0f) {
            lifeAlpha = std::clamp((p.maxLife - p.age) * 0.5f, 0.0f, 1.0f);
        }
        const Rgba col = WithOpacity(palette.food, opacity * lifeAlpha);
        DrawAsciiText(&p.glyph, 1, mainTextFormat_, p.x, p.y, charWidth_ * 2.0f, charHeight_ * 1.0f, col, !isEInk);
    }
}

void AquariumRenderer::DrawTapRipples(const AquariumSim& sim,
                                      const ThemeColors& palette,
                                      float opacity,
                                      bool isEInk) {
    static constexpr const wchar_t* kRippleStages[3] = {
        L"( )",
        L"(   )",
        L"(     )"
    };
    static constexpr UINT32 kRippleLens[3] = { 3, 5, 7 };

    for (const auto& r : sim.GetRipples()) {
        if (!r.active) continue;
        const float progress = std::clamp(r.age / r.duration, 0.0f, 0.999f);
        const int stage = static_cast<int>(progress * 3.0f);
        const float fade = 1.0f - progress;
        const Rgba col = WithOpacity(palette.uiAccent, opacity * fade * 0.9f);
        DrawAsciiText(kRippleStages[stage],
                      kRippleLens[stage],
                      mainTextFormat_,
                      r.x,
                      r.y,
                      charWidth_ * 9.0f,
                      charHeight_ * 1.3f,
                      col,
                      !isEInk);
    }
}

void AquariumRenderer::DrawCreatures(const AquariumSim& sim,
                                     const AppConfig& config,
                                     const ThemeColors& palette,
                                     float effectiveOpacity,
                                     bool isEInk) {
    const float timeSec = sim.GetTimeSec();
    const float lineStep = charHeight_ * 0.88f;

    for (const auto& c : sim.GetCreatures()) {
        if (!c.active) continue;

        Rgba baseColor = palette.primaryFish;
        switch (c.species) {
            case SpeciesId::CyanFish:
            case SpeciesId::MiniSchool:
            case SpeciesId::MiniWhale:
                baseColor = palette.primaryFish;
                break;

            case SpeciesId::AmberFish:
            case SpeciesId::Crab:
            case SpeciesId::Jellyfish:
                baseColor = palette.secondaryFish;
                break;

            case SpeciesId::Turtle:
                baseColor = palette.seaweed;
                break;

            default:
                baseColor = palette.primaryFish;
                break;
        }

        Rgba finalColor = ApplyColorMotion(baseColor, config.creatureColorMotion, timeSec, c.colorPhase, isEInk);
        finalColor = WithOpacity(finalColor, effectiveOpacity);

        const CreatureAsciiView art = GetCreatureAscii(c.species, c.facingRight, c.animFrame);
        const bool multiLine = (art.lineCount > 1);
        const float speciesLineStep = (c.species == SpeciesId::MiniWhale)
            ? (charHeight_ * 0.72f)
            : lineStep;
        const float boxW = multiLine
            ? (charWidth_ * static_cast<float>(art.maxChars))
            : (charWidth_ * static_cast<float>(art.maxChars + 2));
        const float boxH = charHeight_ * 1.15f;

        const bool useScale = std::fabs(c.growthScale - 1.0f) > 0.005f;
        if (useScale) {
            renderTarget_->SetTransform(MatrixScaleAround(c.growthScale, c.growthScale, c.x, c.y));
        }

        if (multiLine) {
            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        }

        const float startY = c.y - (static_cast<float>(art.lineCount - 1) * 0.5f) * speciesLineStep;
        for (int line = 0; line < art.lineCount; ++line) {
            const wchar_t* str = art.lines[line];
            if (!str) continue;
            const UINT32 len = static_cast<UINT32>(std::wcslen(str));
            DrawAsciiText(str, len, mainTextFormat_, c.x, startY + static_cast<float>(line) * speciesLineStep, boxW, boxH, finalColor, !isEInk);
        }

        if (multiLine) {
            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        if (useScale) {
            renderTarget_->SetTransform(MatrixIdentity());
        }
    }
}

void AquariumRenderer::DrawRareEvent(const AquariumSim& sim,
                                     const AppConfig& config,
                                     const ThemeColors& palette,
                                     float effectiveOpacity,
                                     bool isEInk) {
    const RareEventState& ev = sim.GetRareEvent();
    if (!ev.active || !mainTextFormat_ || !solidBrush_) return;

    const float op = std::clamp(effectiveOpacity, 0.35f, 1.0f);
    if (!subHeadlightBrush_ || !anglerLureBrush_ || std::fabs(cachedRareEffectAlpha_ - op) > 0.02f) {
        SafeRelease(subHeadlightBrush_);
        SafeRelease(anglerLureBrush_);

        // Warm submarine headlight cone linear gradient (~10-15% peak alpha, ~140px long)
        D2D1_GRADIENT_STOP hStops[3]{};
        hStops[0].position = 0.00f;
        hStops[0].color = D2D1_COLOR_F{ 1.0f, 0.894f, 0.580f, 0.14f * op };
        hStops[1].position = 0.55f;
        hStops[1].color = D2D1_COLOR_F{ 1.0f, 0.894f, 0.580f, 0.065f * op };
        hStops[2].position = 1.00f;
        hStops[2].color = D2D1_COLOR_F{ 1.0f, 0.894f, 0.580f, 0.0f };

        ID2D1GradientStopCollection* hCol = nullptr;
        if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(hStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &hCol)) && hCol) {
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgProps{};
            lgProps.startPoint = MakePoint2F(0.0f, 0.0f);
            lgProps.endPoint = MakePoint2F(148.0f * dpiScale_, 0.0f);
            renderTarget_->CreateLinearGradientBrush(&lgProps, nullptr, hCol, &subHeadlightBrush_);
            SafeRelease(hCol);
        }

        // Warm anglerfish lure radial glow (~28px radius, ~18-22% alpha)
        D2D1_GRADIENT_STOP aStops[3]{};
        aStops[0].position = 0.00f;
        aStops[0].color = D2D1_COLOR_F{ 1.0f, 0.847f, 0.420f, 0.22f * op };
        aStops[1].position = 0.48f;
        aStops[1].color = D2D1_COLOR_F{ 1.0f, 0.847f, 0.420f, 0.11f * op };
        aStops[2].position = 1.00f;
        aStops[2].color = D2D1_COLOR_F{ 1.0f, 0.847f, 0.420f, 0.0f };

        ID2D1GradientStopCollection* aCol = nullptr;
        if (SUCCEEDED(renderTarget_->CreateGradientStopCollection(aStops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &aCol)) && aCol) {
            const float r = 28.0f * dpiScale_;
            D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rgProps{};
            rgProps.center = MakePoint2F(0.0f, 0.0f);
            rgProps.gradientOriginOffset = MakePoint2F(0.0f, 0.0f);
            rgProps.radiusX = r;
            rgProps.radiusY = r;
            renderTarget_->CreateRadialGradientBrush(&rgProps, nullptr, aCol, &anglerLureBrush_);
            SafeRelease(aCol);
        }

        cachedRareEffectAlpha_ = op;
    }

    const float lineStep = charHeight_ * 0.78f;
    const float boxH = charHeight_ * 1.12f;

    switch (ev.type) {
        case RareEventType::Submarine: {
            // 1. Soft warm headlight cone in front of nose
            const float noseX = ev.x + (ev.facingRight ? (charWidth_ * 6.8f) : (-charWidth_ * 6.8f));
            const float noseY = ev.y + charHeight_ * 0.42f;
            if (subHeadlightBrush_ && subHeadlightOuterGeom_ && subHeadlightInnerGeom_) {
                const D2D1_MATRIX_3X2_F xf{
                    ev.facingRight ? 1.0f : -1.0f, 0.0f,
                    0.0f, 1.0f,
                    noseX, noseY
                };
                renderTarget_->SetTransform(xf);
                subHeadlightBrush_->SetOpacity(0.45f);
                renderTarget_->FillGeometry(subHeadlightOuterGeom_, subHeadlightBrush_, nullptr);
                subHeadlightBrush_->SetOpacity(1.0f);
                renderTarget_->FillGeometry(subHeadlightInnerGeom_, subHeadlightBrush_, nullptr);
                renderTarget_->SetTransform(MatrixIdentity());
            }

            // 2. 3-line Mini Explorer Submarine ASCII hull
            Rgba hullCol = isEInk
                ? detail::HexRgba(0x2F3B42)
                : Rgba{
                    palette.uiAccent.r * 0.62f + 0.36f,
                    palette.uiAccent.g * 0.62f + 0.33f,
                    palette.uiAccent.b * 0.62f + 0.26f,
                    1.0f
                };
            hullCol = WithOpacity(hullCol, effectiveOpacity);

            static constexpr const wchar_t* kSubRight[3] = {
                L"      _|_     ",
                L"  .--( o )--. ",
                L"=<___________>"
            };
            static constexpr const wchar_t* kSubLeft[3] = {
                L"     _|_      ",
                L" .--( o )--.  ",
                L"<___________>="
            };
            const wchar_t* const* art = ev.facingRight ? kSubRight : kSubLeft;
            const float boxW = charWidth_ * 14.0f;
            const float startY = ev.y - lineStep;

            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            for (int line = 0; line < 3; ++line) {
                DrawAsciiText(art[line], 14, mainTextFormat_, ev.x, startY + static_cast<float>(line) * lineStep, boxW, boxH, hullCol, !isEInk);
            }
            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }

        case RareEventType::Pufferfish: {
            Rgba puffCol = isEInk
                ? detail::HexRgba(0x4E3E1E)
                : Rgba{
                    palette.food.r * 0.65f + palette.secondaryFish.r * 0.35f,
                    palette.food.g * 0.65f + palette.secondaryFish.g * 0.35f,
                    palette.food.b * 0.65f + palette.secondaryFish.b * 0.35f,
                    1.0f
                };
            puffCol = WithOpacity(puffCol, effectiveOpacity);

            if (ev.puffed) {
                const float pulse = 1.0f + 0.04f * std::sin(ev.phase * 10.0f);
                renderTarget_->SetTransform(MatrixScaleAround(pulse, pulse, ev.x, ev.y));

                static constexpr const wchar_t* kPuffed[3] = {
                    L"  \\ | /  ",
                    L"-( O_O )-",
                    L"  / | \\  "
                };
                const float boxW = charWidth_ * 9.0f;
                const float startY = ev.y - lineStep;
                mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                for (int line = 0; line < 3; ++line) {
                    DrawAsciiText(kPuffed[line], 9, mainTextFormat_, ev.x, startY + static_cast<float>(line) * lineStep, boxW, boxH, puffCol, !isEInk);
                }
                mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                renderTarget_->SetTransform(MatrixIdentity());
            } else {
                const wchar_t* art = ev.facingRight ? L"><(o)>" : L"<(o)><";
                DrawAsciiText(art, 6, mainTextFormat_, ev.x, ev.y, charWidth_ * 8.0f, boxH, puffCol, !isEInk);
            }
            break;
        }

        case RareEventType::Anglerfish: {
            const float lureX = ev.x + (ev.facingRight ? (charWidth_ * 3.0f) : (-charWidth_ * 3.0f));
            const float lureY = ev.y - lineStep * 0.5f;

            // 1. Soft ~28px warm golden radial halo around the '*' lure
            if (anglerLureBrush_) {
                const float r = 28.0f * dpiScale_;
                renderTarget_->SetTransform(MatrixTranslation(lureX, lureY));
                const D2D1_ELLIPSE halo{ MakePoint2F(0.0f, 0.0f), r, r };
                renderTarget_->FillEllipse(&halo, anglerLureBrush_);
                renderTarget_->SetTransform(MatrixIdentity());
            }

            // 2. 2-line Mini Anglerfish body (deep moody tone)
            Rgba bodyCol = isEInk
                ? detail::HexRgba(0x2B3842)
                : Rgba{
                    palette.primaryFish.r * 0.72f + 0.08f,
                    palette.primaryFish.g * 0.72f + 0.10f,
                    palette.primaryFish.b * 0.78f + 0.14f,
                    1.0f
                };
            bodyCol = WithOpacity(bodyCol, effectiveOpacity);

            static constexpr const wchar_t* kAnglerRight[2] = {
                L"    .- ",
                L"><((o> "
            };
            static constexpr const wchar_t* kAnglerLeft[2] = {
                L" -.    ",
                L" <o))><"
            };
            const wchar_t* const* bodyArt = ev.facingRight ? kAnglerRight : kAnglerLeft;
            const float boxW = charWidth_ * 7.0f;
            const float startY = ev.y - lineStep * 0.5f;

            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            for (int line = 0; line < 2; ++line) {
                DrawAsciiText(bodyArt[line], 7, mainTextFormat_, ev.x, startY + static_cast<float>(line) * lineStep, boxW, boxH, bodyCol, !isEInk);
            }
            mainTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);

            // 3. Glowing warm gold '*' lure tip
            Rgba lureCol = isEInk ? detail::HexRgba(0x7A540E) : detail::HexRgba(0xFFE680);
            lureCol = WithOpacity(lureCol, (std::min)(1.0f, effectiveOpacity * 1.12f));
            DrawAsciiText(L"*", 1, mainTextFormat_, lureX, lureY, charWidth_ * 2.0f, boxH, lureCol, !isEInk);
            break;
        }

        case RareEventType::SurfaceRain:
            // Rendered by DrawSurfaceRain() directly on the water surface pass
            break;

        case RareEventType::PaperBoat: {
            if (!smallTextFormat_) break;
            static constexpr const wchar_t* kBoat[2] = {
                L"  _/|\\_ ",
                L" \\_____/"
            };
            const float boatLineStep = charHeight_ * 0.48f;
            const float smallCellW = (std::max)(6.0f, charWidth_ * 0.68f);
            const float boatW = smallCellW * 8.0f;
            const float boatH = charHeight_ * 0.85f;

            Rgba paperCol = isEInk
                ? detail::HexRgba(0x242B30)
                : Rgba{
                    palette.uiAccent.r * 0.18f + 0.78f,
                    palette.uiAccent.g * 0.18f + 0.80f,
                    palette.uiAccent.b * 0.18f + 0.82f,
                    1.0f
                };
            paperCol = WithOpacity(paperCol, effectiveOpacity * 0.92f);

            renderTarget_->SetTransform(MatrixRotationAround(ev.tiltDeg, ev.x, ev.y));
            smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            DrawAsciiText(kBoat[0], 8, smallTextFormat_, ev.x, ev.y - boatLineStep, boatW, boatH, paperCol, !isEInk);
            DrawAsciiText(kBoat[1], 8, smallTextFormat_, ev.x, ev.y, boatW, boatH, paperCol, !isEInk);
            smallTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            renderTarget_->SetTransform(MatrixIdentity());
            break;
        }

        case RareEventType::BiolumWave:
        default: {
            if (!smallTextFormat_) break;
            const float waveFade = sim.GetBiolumWaveFade();
            if (waveFade <= 0.01f) break;

            const Rgba cyanCol = isEInk ? detail::HexRgba(0x1F5E56) : detail::HexRgba(0x5EF2D6);
            const Rgba goldCol = isEInk ? detail::HexRgba(0x785A18) : detail::HexRgba(0xFFE28A);
            const float pBoxW = charWidth_ * 1.8f;
            const float pBoxH = charHeight_ * 1.0f;

            for (const auto& p : sim.GetBiolumWave()) {
                if (!p.active) continue;
                const float breath = 0.45f + 0.55f * std::sin(p.twinklePhase);
                const float alpha = std::clamp(p.baseAlpha * breath * waveFade * effectiveOpacity, 0.0f, 0.92f);
                if (alpha <= 0.015f) continue;

                // Subtle tiny radial shimmer on '*' specks at the crest of their breath
                if (!isEInk && p.glyph == L'*' && anglerLureBrush_ && breath > 0.65f) {
                    const float r = 28.0f * dpiScale_;
                    const D2D1_MATRIX_3X2_F xf{ 0.42f, 0.0f, 0.0f, 0.42f, p.x, p.y };
                    renderTarget_->SetTransform(xf);
                    anglerLureBrush_->SetOpacity(alpha * 0.65f);
                    const D2D1_ELLIPSE halo{ MakePoint2F(0.0f, 0.0f), r, r };
                    renderTarget_->FillEllipse(&halo, anglerLureBrush_);
                    anglerLureBrush_->SetOpacity(1.0f);
                    renderTarget_->SetTransform(MatrixIdentity());
                }

                Rgba col = p.warmGold ? goldCol : cyanCol;
                col.a = alpha;
                DrawAsciiText(&p.glyph, 1, smallTextFormat_, p.x, p.y, pBoxW, pBoxH, col, !isEInk && breath > 0.55f);
            }
            break;
        }
    }
    (void)config;
}

void AquariumRenderer::DrawPopups(const AquariumSim& sim,
                                  const ThemeColors& palette,
                                  float opacity,
                                  bool isEInk) {
    for (const auto& pop : sim.GetPopups()) {
        if (!pop.active || !pop.text) continue;
        const float progress = std::clamp(pop.age / pop.duration, 0.0f, 1.0f);
        const float fade = 1.0f - progress * progress;
        const Rgba base = pop.isAccent ? palette.food : palette.uiAccent;
        const Rgba col = WithOpacity(base, opacity * fade);
        const UINT32 len = static_cast<UINT32>(std::wcslen(pop.text));
        DrawAsciiText(pop.text, len, smallTextFormat_, pop.x, pop.y, charWidth_ * 10.0f, charHeight_ * 1.1f, col, !isEInk);
    }
}

void AquariumRenderer::DrawClockThermometer(const AquariumSim& sim,
                                            const AppConfig& config,
                                            const ThemeColors& palette,
                                            float effectiveOpacity,
                                            bool isEInk) {
    if (!config.clockThermometerEnabled || !boxTextFormat_ || !solidBrush_) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);

    // Gentle simulated tank water temperature oscillating around 24.4°C - 24.8°C
    const float tempC = 24.6f + 0.2f * std::sin(sim.GetTimeSec() * 0.035f + 0.7f);

    wchar_t label[48]{};
    const int written = std::swprintf(
        label,
        48,
        L"[ %02u:%02u | %.1f\u00B0C ]",
        static_cast<unsigned>(st.wHour),
        static_cast<unsigned>(st.wMinute),
        tempC);
    if (written <= 0) return;

    const float op = std::clamp(effectiveOpacity, 0.30f, 1.0f);
    const float pillW = 148.0f * dpiScale_;
    const float pillH = 24.0f * dpiScale_;
    const float rightX = sim.GetWorkRight() - 24.0f * dpiScale_;
    const float topY = sim.GetWaterSurfaceY() + 16.0f * dpiScale_;
    const float leftX = rightX - pillW;
    const float centerX = (leftX + rightX) * 0.5f;
    const float centerY = topY + pillH * 0.5f;

    // Subtle minimalist OLED glass sticker backdrop & hairline border
    const D2D1_ROUNDED_RECT rr{
        MakeRectF(leftX, topY, rightX, topY + pillH),
        3.5f * dpiScale_,
        3.5f * dpiScale_
    };

    Rgba bg = isEInk ? detail::HexRgba(0xECEDE8) : detail::HexRgba(0x0B121A);
    bg.a = (isEInk ? 0.42f : 0.34f) * op;
    solidBrush_->SetColor(ToD2DColor(bg));
    renderTarget_->FillRoundedRectangle(&rr, solidBrush_);

    Rgba border = palette.uiAccent;
    border.a = (isEInk ? 0.26f : 0.22f) * op;
    solidBrush_->SetColor(ToD2DColor(border));
    renderTarget_->DrawRoundedRectangle(&rr, solidBrush_, 0.85f * dpiScale_);

    Rgba textCol = palette.uiAccent;
    textCol.a = (isEInk ? 0.68f : 0.62f) * op;
    DrawAsciiText(label,
                  static_cast<UINT32>(written),
                  boxTextFormat_,
                  centerX,
                  centerY,
                  pillW,
                  pillH,
                  textCol,
                  false);
}

void AquariumRenderer::DrawFoodBox(const AquariumSim& sim,
                                   const AppConfig& config,
                                   const ThemeColors& palette,
                                   float effectiveOpacity,
                                   bool isEInk) {
    if (!config.foodBoxVisible) return;

    const FoodBoxRenderState rs = sim.GetFoodBox().GetRenderState();

    // 1. Bottom-left dashed drop zone (visible when holding/feeding)
    if (rs.dropZoneAlpha > 0.01f) {
        const float zAlpha = rs.dropZoneAlpha * effectiveOpacity * (rs.dropZoneHovered ? 0.92f : 0.62f);
        const D2D1_RECT_F zr = MakeRectF(rs.dropZoneRect.left, rs.dropZoneRect.top, rs.dropZoneRect.right, rs.dropZoneRect.bottom);

        if (rs.dropZoneHovered) {
            Rgba fill = palette.dropZone;
            fill.a = zAlpha * 0.12f;
            solidBrush_->SetColor(ToD2DColor(fill));
            renderTarget_->FillRectangle(&zr, solidBrush_);
        }

        Rgba stroke = palette.dropZone;
        stroke.a = zAlpha;
        solidBrush_->SetColor(ToD2DColor(stroke));
        renderTarget_->DrawRectangle(&zr, solidBrush_, 1.25f * dpiScale_, dashedStroke_);

        const wchar_t* dropLabel = (config.language == Language::Vietnamese)
            ? L"\u0110\u1EB7t h\u1ED9p"  // "Đặt hộp"
            : L"Drop here";
        const UINT32 dropLen = static_cast<UINT32>(std::wcslen(dropLabel));
        DrawAsciiText(dropLabel,
                      dropLen,
                      boxTextFormat_,
                      rs.dropZoneRect.CenterX(),
                      rs.dropZoneRect.CenterY(),
                      rs.dropZoneRect.Width(),
                      rs.dropZoneRect.Height(),
                      stroke,
                      !isEInk);
    }

    // 1b. When box is lifted off the desk, show a subtle dashed footprint marker at its dock spot
    if (rs.state != FoodBoxState::Docked) {
        Rgba markCol = palette.uiAccent;
        markCol.a = config.opacity * 0.36f;
        solidBrush_->SetColor(ToD2DColor(markCol));

        const float padX = 2.0f * dpiScale_;
        const float padH = 8.0f * dpiScale_;
        const D2D1_RECT_F footprint = MakeRectF(
            rs.dockRect.left + padX,
            rs.dockRect.bottom - padH * 0.5f,
            rs.dockRect.right - padX,
            rs.dockRect.bottom + padH * 0.5f);
        renderTarget_->DrawRectangle(&footprint, solidBrush_, 1.1f * dpiScale_, dashedStroke_);
    }

    // 1c. Thin contact shadow under the docked box on the desk surface
    if (rs.state == FoodBoxState::Docked) {
        const float liftFrac = std::clamp(rs.hoverLift / (std::max)(1.0f, 3.0f * dpiScale_), 0.0f, 1.0f);
        const float shadowAlpha = (isEInk ? 0.24f : 0.48f) * (1.0f - 0.35f * liftFrac) * config.opacity;
        const float rx = rs.width * (0.48f - 0.05f * liftFrac);
        const float ry = 3.0f * dpiScale_;
        const D2D1_ELLIPSE shadow{ MakePoint2F(rs.dockRect.CenterX(), rs.dockRect.bottom + 1.5f * dpiScale_), rx, ry };
        solidBrush_->SetColor(D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, shadowAlpha });
        renderTarget_->FillEllipse(&shadow, solidBrush_);
    }

    // 2. Vertical 3-tier FISH FOOD shaker box (docked on desk or tilted/pouring at cursor)
    if (std::fabs(rs.rotationDeg) > 0.05f) {
        renderTarget_->SetTransform(MatrixRotationAround(rs.rotationDeg, rs.centerX, rs.centerY));
    }

    const float highlight = rs.hovered ? 1.0f : 0.88f;
    const Rgba borderCol = WithOpacity(palette.uiAccent, config.opacity * highlight);
    const Rgba innerBorderCol = WithOpacity(palette.uiAccent, config.opacity * (rs.hovered ? 0.55f : 0.34f));
    const Rgba dividerCol = WithOpacity(palette.uiAccent, config.opacity * 0.42f);
    const Rgba fishCol = WithOpacity(palette.primaryFish, config.opacity * highlight);
    const Rgba subtleTextCol = WithOpacity(palette.uiAccent, config.opacity * 0.72f);

    const float bx0 = rs.centerX - rs.width * 0.5f;
    const float by0 = rs.centerY - rs.height * 0.5f;
    const float bx1 = rs.centerX + rs.width * 0.5f;
    const float by1 = rs.centerY + rs.height * 0.5f;
    const float cornerR = 2.5f * dpiScale_;

    // Solid body fill slightly separated from tank background
    Rgba bodyFill = isEInk
        ? detail::HexRgba(0xECEDE7)
        : detail::HexRgba(0x131D29);
    bodyFill.a = isEInk ? 0.96f : 0.94f;

    Rgba lidFill = isEInk
        ? detail::HexRgba(0xDCDEC4)
        : detail::HexRgba(0x1A2736);
    if (isEInk) {
        lidFill = detail::HexRgba(0xD8DBD3);
    }
    lidFill.a = isEInk ? 0.96f : 0.95f;

    // 2a. Shaker lid protruding at top (~9px)
    const float lidW = rs.width * 0.66f;
    const float lidH = rs.lidHeight;
    const float lx0 = rs.centerX - lidW * 0.5f;
    const float lx1 = rs.centerX + lidW * 0.5f;
    const float ly0 = by0 - lidH;
    const float ly1 = by0 + 1.0f * dpiScale_;

    const D2D1_ROUNDED_RECT lidRR{ MakeRectF(lx0, ly0, lx1, ly1), 2.0f * dpiScale_, 2.0f * dpiScale_ };
    solidBrush_->SetColor(ToD2DColor(lidFill));
    renderTarget_->FillRoundedRectangle(&lidRR, solidBrush_);
    solidBrush_->SetColor(ToD2DColor(borderCol));
    renderTarget_->DrawRoundedRectangle(&lidRR, solidBrush_, 1.15f * dpiScale_);

    // Shaker cap spout grooves (3 crisp vertical ticks on the lid)
    solidBrush_->SetColor(ToD2DColor(dividerCol));
    const float tickY0 = ly0 + 2.5f * dpiScale_;
    const float tickY1 = by0 - 2.0f * dpiScale_;
    for (int t = -1; t <= 1; ++t) {
        const float tx = rs.centerX + static_cast<float>(t) * (lidW * 0.22f);
        renderTarget_->DrawLine(MakePoint2F(tx, tickY0), MakePoint2F(tx, tickY1), solidBrush_, 1.0f * dpiScale_);
    }

    // 2b. Main vertical box body with crisp double border
    const D2D1_ROUNDED_RECT bodyRR{ MakeRectF(bx0, by0, bx1, by1), cornerR, cornerR };
    solidBrush_->SetColor(ToD2DColor(bodyFill));
    renderTarget_->FillRoundedRectangle(&bodyRR, solidBrush_);

    if (rs.hovered) {
        Rgba hoverTint = palette.uiAccent;
        hoverTint.a = config.opacity * 0.08f;
        solidBrush_->SetColor(ToD2DColor(hoverTint));
        renderTarget_->FillRoundedRectangle(&bodyRR, solidBrush_);
    }

    solidBrush_->SetColor(ToD2DColor(borderCol));
    renderTarget_->DrawRoundedRectangle(&bodyRR, solidBrush_, (rs.hovered ? 1.5f : 1.2f) * dpiScale_);

    const float inset = 3.2f * dpiScale_;
    const D2D1_ROUNDED_RECT innerRR{ MakeRectF(bx0 + inset, by0 + inset, bx1 - inset, by1 - inset), 1.5f * dpiScale_, 1.5f * dpiScale_ };
    solidBrush_->SetColor(ToD2DColor(innerBorderCol));
    renderTarget_->DrawRoundedRectangle(&innerRR, solidBrush_, 0.85f * dpiScale_);

    // 2c. 3-tier printed label inside the inner frame
    const float ix0 = bx0 + inset + 2.0f * dpiScale_;
    const float ix1 = bx1 - inset - 2.0f * dpiScale_;
    const float iy0 = by0 + inset;
    const float iy1 = by1 - inset;
    const float innerH = iy1 - iy0;
    const float innerW = ix1 - ix0;

    const float div1Y = iy0 + innerH * 0.38f;
    const float div2Y = iy0 + innerH * 0.67f;

    // Tier 1: "FISH" and "FOOD" stacked neatly on 2 lines
    IDWriteTextFormat* titleFmt = boxTitleFormat_ ? boxTitleFormat_ : boxTextFormat_;
    const float tier1H = div1Y - iy0;
    DrawAsciiText(L"FISH", 4, titleFmt, rs.centerX, iy0 + tier1H * 0.30f, innerW, tier1H * 0.55f, borderCol, !isEInk);
    DrawAsciiText(L"FOOD", 4, titleFmt, rs.centerX, iy0 + tier1H * 0.72f, innerW, tier1H * 0.55f, borderCol, !isEInk);

    // Divider 1
    solidBrush_->SetColor(ToD2DColor(dividerCol));
    renderTarget_->DrawLine(MakePoint2F(ix0, div1Y), MakePoint2F(ix1, div1Y), solidBrush_, 0.9f * dpiScale_);

    // Tier 2: Centered ASCII fish "><(((o>"
    const float tier2CenterY = (div1Y + div2Y) * 0.5f;
    DrawAsciiText(L"><(((o>", 7, boxTextFormat_, rs.centerX, tier2CenterY, innerW + 6.0f * dpiScale_, div2Y - div1Y, fishCol, !isEInk);

    // Divider 2
    solidBrush_->SetColor(ToD2DColor(dividerCol));
    renderTarget_->DrawLine(MakePoint2F(ix0, div2Y), MakePoint2F(ix1, div2Y), solidBrush_, 0.9f * dpiScale_);

    // Tier 3: "FLAKES" small text + minimalist mini barcode
    const float tier3H = iy1 - div2Y;
    IDWriteTextFormat* tinyFmt = tinyTextFormat_ ? tinyTextFormat_ : smallTextFormat_;
    DrawAsciiText(L"FLAKES", 6, tinyFmt, rs.centerX, div2Y + tier3H * 0.28f, innerW, tier3H * 0.45f, subtleTextCol, false);

    // Mini barcode bars
    static constexpr float kBarWidths[9] = { 1.8f, 1.0f, 2.2f, 1.0f, 1.4f, 2.4f, 1.0f, 1.6f, 1.2f };
    const float barTop = div2Y + tier3H * 0.54f;
    const float barBot = iy1 - 3.5f * dpiScale_;
    const float barcodeTotalW = innerW * 0.74f;
    const float barStep = barcodeTotalW / 9.0f;
    float bx = rs.centerX - barcodeTotalW * 0.5f;
    solidBrush_->SetColor(ToD2DColor(subtleTextCol));
    for (int i = 0; i < 9; ++i) {
        const float bw = (std::min)(barStep * 0.65f, kBarWidths[i] * dpiScale_);
        const D2D1_RECT_F br = MakeRectF(bx, barTop, bx + bw, barBot);
        renderTarget_->FillRectangle(&br, solidBrush_);
        bx += barStep;
    }

    if (std::fabs(rs.rotationDeg) > 0.05f) {
        renderTarget_->SetTransform(MatrixIdentity());
    }
}

void AquariumRenderer::EnsureStaticBackdrop(const AquariumSim& sim,
                                            const AppConfig& config,
                                            const ThemeColors& palette,
                                            float effectiveOpacity,
                                            bool isEInk) {
    if (!frameWicBmp_ || !renderTarget_) return;

    const bool changed = staticBackdropDirty_
        || staticPixels_.empty()
        || (cachedStaticBgMode_ != config.backgroundMode)
        || (cachedStaticTheme_ != config.theme)
        || (cachedStaticFont_ != config.fontSizePreset)
        || (std::fabs(cachedStaticOpacity_ - effectiveOpacity) > 0.005f)
        || (cachedStaticFoodBoxVis_ != config.foodBoxVisible)
        || (cachedStaticRtLight_ != config.realTimeLightingEnabled)
        || (cachedStaticMoon_ != config.moonlightReflectionEnabled)
        || (config.realTimeLightingEnabled
            && (ColorDiffers(cachedStaticGlowTint_, moodTankGlowTint_)
                || std::fabs(cachedStaticGlowAlpha_ - moodTankGlowAlpha_) > 0.003f));

    if (!changed) return;

    renderTarget_->BeginDraw();
    renderTarget_->SetTransform(MatrixIdentity());

    DrawBackground(config, static_cast<float>(width_), static_cast<float>(height_));
    DrawOverheadTankGlow(sim, config, palette, isEInk);
    DrawMoonlightStatic(sim, config, palette, effectiveOpacity);
    DrawDeskShelf(sim, config, palette, isEInk);
    DrawTankFloorAndDecor(sim, config, palette, isEInk);

    if (SUCCEEDED(renderTarget_->EndDraw()) && CopyFrameToPixels(staticPixels_)) {
        cachedStaticBgMode_ = config.backgroundMode;
        cachedStaticTheme_ = config.theme;
        cachedStaticFont_ = config.fontSizePreset;
        cachedStaticOpacity_ = effectiveOpacity;
        cachedStaticFoodBoxVis_ = config.foodBoxVisible;
        cachedStaticRtLight_ = config.realTimeLightingEnabled;
        cachedStaticMoon_ = config.moonlightReflectionEnabled;
        cachedStaticGlowTint_ = moodTankGlowTint_;
        cachedStaticGlowAlpha_ = moodTankGlowAlpha_;
        staticBackdropDirty_ = false;
        beamBackdropDirty_ = true;
    }
}

void AquariumRenderer::EnsureBeamBackdrop(const AquariumSim& sim,
                                          const AppConfig& config,
                                          const ThemeColors& palette,
                                          float effectiveOpacity,
                                          float beamAlphaMult) {
    if (!frameWicBmp_ || !renderTarget_ || staticPixels_.empty()) return;

    const float timeSec = sim.GetTimeSec();
    const bool needRebuild = beamBackdropDirty_
        || beamPixels_.empty()
        || (std::fabs(timeSec - cachedBeamTimeSec_) >= 0.25f)
        || (cachedSunbeamAlpha_ < 0.0f)
        || !sunbeamBitmap_
        || ColorDiffers(cachedSunbeamColor_, palette.sunbeam);
    if (!needRebuild) return;

    if (!CopyPixelsToFrame(staticPixels_)) return;

    renderTarget_->BeginDraw();
    renderTarget_->SetTransform(MatrixIdentity());
    DrawSunbeams(palette, config.backgroundMode, timeSec, effectiveOpacity, beamAlphaMult);
    if (SUCCEEDED(renderTarget_->EndDraw()) && CopyFrameToPixels(beamPixels_)) {
        cachedBeamTimeSec_ = timeSec;
        beamBackdropDirty_ = false;
    }
}

bool AquariumRenderer::Render(const AquariumSim& sim, const AppConfig& config) {
    if (!CreateDeviceResources()) {
        return false;
    }

    EnsureTextFormats(config.fontSizePreset, dpiScale_);

    const bool isEInk = (config.backgroundMode == BackgroundMode::SoftEInk);
    ThemeColors palette = GetThemePalette(config.theme, config.backgroundMode);

    float beamAlphaMult = 1.0f;
    float effectiveOpacity = config.opacity;
    if (config.realTimeLightingEnabled) {
        RefreshLightingMoodIfDue();
        beamAlphaMult = moodBeamAlphaMult_;
        effectiveOpacity = std::clamp(config.opacity * moodBrightnessMult_, 0.18f, 1.0f);
        if (!isEInk) {
            const float b = moodBeamBlend_;
            palette.sunbeam = Rgba{
                palette.sunbeam.r * (1.0f - b) + moodBeamTint_.r * b,
                palette.sunbeam.g * (1.0f - b) + moodBeamTint_.g * b,
                palette.sunbeam.b * (1.0f - b) + moodBeamTint_.b * b,
                1.0f
            };
        }
    }

    // 1. Rebuild cached static backdrop ONLY when theme/bg/lighting/size changes
    EnsureStaticBackdrop(sim, config, palette, effectiveOpacity, isEInk);

    LARGE_INTEGER freq{}, tBeam0{}, t0{}, t1{}, t2{}, t3{}, t4{}, t5{};
    QueryPerformanceFrequency(&freq);
    const double toMs = 1000.0 / static_cast<double>(std::max<LONGLONG>(1, freq.QuadPart));

    // 1b. Update 4 Hz sunbeam composite backdrop (or reclaim RAM when disabled)
    QueryPerformanceCounter(&tBeam0);
    if (config.sunbeamsEnabled) {
        EnsureBeamBackdrop(sim, config, palette, effectiveOpacity, beamAlphaMult);
    } else if (!beamPixels_.empty()) {
        beamPixels_.clear();
        beamPixels_.shrink_to_fit();
    }

    // 2. Fast in-place memcpy of cached backdrop into frameWicBmp_ (ZERO BindDC GDI roundtrip!)
    QueryPerformanceCounter(&t0);
    const std::vector<uint8_t>& srcBuf = (config.sunbeamsEnabled && !beamPixels_.empty())
        ? beamPixels_
        : staticPixels_;
    CopyPixelsToFrame(srcBuf);
    QueryPerformanceCounter(&t1);

    // 3. Render ONLY dynamic ASCII layers directly into frameWicBmp_
    renderTarget_->BeginDraw();
    renderTarget_->SetTransform(MatrixIdentity());
    t2 = t1;

    DrawWaterSurface(sim, palette, effectiveOpacity, isEInk);
    DrawMoonWaterShimmer(sim, config, palette, effectiveOpacity);
    DrawSurfaceRain(sim, palette, effectiveOpacity, isEInk);
    DrawSeaweed(sim, palette, effectiveOpacity, isEInk, true);  // Distant muted tall seaweed
    DrawSeaweed(sim, palette, effectiveOpacity, isEInk, false); // Foreground crisp seaweed
    DrawMarineSnow(sim, palette, effectiveOpacity, isEInk);
    DrawBubbles(sim, palette, effectiveOpacity, isEInk);
    DrawDriftingPetals(sim, palette, effectiveOpacity, isEInk);
    DrawFoodPellets(sim, palette, effectiveOpacity, isEInk);
    DrawTapRipples(sim, palette, effectiveOpacity, isEInk);
    DrawWakeSpecks(sim, palette, effectiveOpacity, isEInk);
    DrawCreatures(sim, config, palette, effectiveOpacity, isEInk);
    DrawRareEvent(sim, config, palette, effectiveOpacity, isEInk);
    DrawPopups(sim, palette, effectiveOpacity, isEInk);
    DrawClockThermometer(sim, config, palette, effectiveOpacity, isEInk);
    DrawFoodBox(sim, config, palette, effectiveOpacity, isEInk);
    QueryPerformanceCounter(&t3);

    const HRESULT hr = renderTarget_->EndDraw();
    QueryPerformanceCounter(&t4);
    if (hr == D2DERR_RECREATE_TARGET) {
        DiscardDeviceResources();
        return true;
    }

    if (SUCCEEDED(hr) && hwnd_) {
        HDC wndDC = GetDC(hwnd_);
        if (wndDC) {
            PresentToDC(wndDC);
            ReleaseDC(hwnd_, wndDC);
        }
    }
    QueryPerformanceCounter(&t5);

    lastTimings_.copyMs    = static_cast<double>(t1.QuadPart - t0.QuadPart) * toMs;
    lastTimings_.sunbeamMs = static_cast<double>(t0.QuadPart - tBeam0.QuadPart) * toMs;
    lastTimings_.dynamicMs = static_cast<double>(t3.QuadPart - t2.QuadPart) * toMs;
    lastTimings_.endDrawMs = static_cast<double>(t4.QuadPart - t3.QuadPart) * toMs;
    lastTimings_.bitBltMs  = static_cast<double>(t5.QuadPart - t4.QuadPart) * toMs;
    return true;
}

} // namespace aq
