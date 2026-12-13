#pragma once

#include "../core/AppConfig.h"
#include <algorithm>
#include <cmath>

namespace aq {

struct Rgba {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct ThemeColors {
    Rgba primaryFish;
    Rgba secondaryFish;
    Rgba seaweed;
    Rgba bubble;
    Rgba food;
    Rgba uiAccent;
    Rgba dropZone;
    Rgba sunbeam;
};

namespace detail {

inline constexpr Rgba HexRgba(uint32_t rgb, float a = 1.0f) {
    return Rgba{
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(rgb & 0xFF) / 255.0f,
        a
    };
}

inline void RgbToHsv(float r, float g, float b, float& h, float& s, float& v) {
    const float maxC = (std::max)({r, g, b});
    const float minC = (std::min)({r, g, b});
    const float delta = maxC - minC;

    v = maxC;
    s = (maxC > 1e-5f) ? (delta / maxC) : 0.0f;

    if (delta < 1e-5f) {
        h = 0.0f;
        return;
    }

    if (maxC == r) {
        h = 60.0f * std::fmod(((g - b) / delta), 6.0f);
    } else if (maxC == g) {
        h = 60.0f * (((b - r) / delta) + 2.0f);
    } else {
        h = 60.0f * (((r - g) / delta) + 4.0f);
    }
    if (h < 0.0f) h += 360.0f;
}

inline void HsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
    h = std::fmod(h, 360.0f);
    if (h < 0.0f) h += 360.0f;

    const float c = v * s;
    const float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    const float m = v - c;

    float rp = 0.0f, gp = 0.0f, bp = 0.0f;
    if (h < 60.0f)       { rp = c; gp = x; bp = 0.0f; }
    else if (h < 120.0f) { rp = x; gp = c; bp = 0.0f; }
    else if (h < 180.0f) { rp = 0.0f; gp = c; bp = x; }
    else if (h < 240.0f) { rp = 0.0f; gp = x; bp = c; }
    else if (h < 300.0f) { rp = x; gp = 0.0f; bp = c; }
    else                 { rp = c; gp = 0.0f; bp = x; }

    r = std::clamp(rp + m, 0.0f, 1.0f);
    g = std::clamp(gp + m, 0.0f, 1.0f);
    b = std::clamp(bp + m, 0.0f, 1.0f);
}

// Convert bright OLED theme color into crisp dark-ink tone for Soft E-Ink Paper (#E3E5E0)
inline Rgba ToEInkTone(Rgba c, float targetValue = 0.24f, float satScale = 0.72f) {
    float h = 0.0f, s = 0.0f, v = 0.0f;
    RgbToHsv(c.r, c.g, c.b, h, s, v);
    const float newS = std::clamp(s * satScale, 0.0f, 0.78f);
    const float newV = std::clamp(targetValue, 0.14f, 0.36f);
    Rgba out{0.0f, 0.0f, 0.0f, c.a};
    HsvToRgb(h, newS, newV, out.r, out.g, out.b);
    return out;
}

} // namespace detail

inline Rgba GetBackgroundColor(BackgroundMode mode) {
    switch (mode) {
        case BackgroundMode::OledSlate:        return detail::HexRgba(0x101720);
        case BackgroundMode::PitchBlack:       return detail::HexRgba(0x080A0C);
        case BackgroundMode::SoftEInk:         return detail::HexRgba(0xE3E5E0);
        case BackgroundMode::WindowsWallpaper: return detail::HexRgba(0x101720);
        default:                               return detail::HexRgba(0x101720);
    }
}

inline ThemeColors GetThemePalette(ThemeId theme, BackgroundMode bgMode) {
    ThemeColors p{};
    switch (theme) {
        case ThemeId::OledCyan:
            p.primaryFish   = detail::HexRgba(0x38E8FF);
            p.secondaryFish = detail::HexRgba(0xFF9E44);
            p.seaweed       = detail::HexRgba(0x3BD188);
            p.bubble        = detail::HexRgba(0x5CE1FF);
            p.food          = detail::HexRgba(0xFFD15C);
            p.uiAccent      = detail::HexRgba(0x38E8FF);
            p.dropZone      = detail::HexRgba(0x5CE1FF);
            p.sunbeam       = detail::HexRgba(0x7BE8FF);
            break;

        case ThemeId::AmberRetro:
            p.primaryFish   = detail::HexRgba(0xFFB84D);
            p.secondaryFish = detail::HexRgba(0xFF6B4A);
            p.seaweed       = detail::HexRgba(0x9EC956);
            p.bubble        = detail::HexRgba(0xFFE09E);
            p.food          = detail::HexRgba(0xFFF0A8);
            p.uiAccent      = detail::HexRgba(0xFFB84D);
            p.dropZone      = detail::HexRgba(0xFFE09E);
            p.sunbeam       = detail::HexRgba(0xFFD98A);
            break;

        case ThemeId::DeepEmerald:
            p.primaryFish   = detail::HexRgba(0x45F0A8);
            p.secondaryFish = detail::HexRgba(0x7CF2E6);
            p.seaweed       = detail::HexRgba(0x2AA876);
            p.bubble        = detail::HexRgba(0x80FFD4);
            p.food          = detail::HexRgba(0xFFE066);
            p.uiAccent      = detail::HexRgba(0x45F0A8);
            p.dropZone      = detail::HexRgba(0x80FFD4);
            p.sunbeam       = detail::HexRgba(0x80FFD4);
            break;

        case ThemeId::MidnightSakura:
            p.primaryFish   = detail::HexRgba(0xFF82B2);
            p.secondaryFish = detail::HexRgba(0xB794FF);
            p.seaweed       = detail::HexRgba(0x63D2B6);
            p.bubble        = detail::HexRgba(0xFFC2DB);
            p.food          = detail::HexRgba(0xFFE28A);
            p.uiAccent      = detail::HexRgba(0xFF82B2);
            p.dropZone      = detail::HexRgba(0xFFC2DB);
            p.sunbeam       = detail::HexRgba(0xFFD6E7);
            break;

        case ThemeId::MoonlitTide:
            p.primaryFish   = detail::HexRgba(0x7DE2F0);
            p.secondaryFish = detail::HexRgba(0xF6B092);
            p.seaweed       = detail::HexRgba(0x5BB89A);
            p.bubble        = detail::HexRgba(0xB8E4F0);
            p.food          = detail::HexRgba(0xF6D8A4);
            p.uiAccent      = detail::HexRgba(0x93C5D8);
            p.dropZone      = detail::HexRgba(0xB8E4F0);
            p.sunbeam       = detail::HexRgba(0xA5B4FC);
            break;

        case ThemeId::MonoGlass:
        default:
            p.primaryFish   = detail::HexRgba(0xD8E2EC);
            p.secondaryFish = detail::HexRgba(0x9FB3C8);
            p.seaweed       = detail::HexRgba(0x7B8E9F);
            p.bubble        = detail::HexRgba(0xBCCCDC);
            p.food          = detail::HexRgba(0xF0F4F8);
            p.uiAccent      = detail::HexRgba(0xD8E2EC);
            p.dropZone      = detail::HexRgba(0xBCCCDC);
            p.sunbeam       = detail::HexRgba(0xDCE6F0);
            break;
    }

    if (bgMode == BackgroundMode::SoftEInk) {
        if (theme == ThemeId::MonoGlass) {
            p.primaryFish   = detail::HexRgba(0x1E2428);
            p.secondaryFish = detail::HexRgba(0x3A4852);
            p.seaweed       = detail::HexRgba(0x3B4A44);
            p.bubble        = detail::HexRgba(0x4D5C66);
            p.food          = detail::HexRgba(0x5A4620);
            p.uiAccent      = detail::HexRgba(0x1E2428);
            p.dropZone      = detail::HexRgba(0x3A4852);
            p.sunbeam       = detail::HexRgba(0xFFFFFF);
        } else {
            p.primaryFish   = detail::ToEInkTone(p.primaryFish,   0.24f, 0.80f);
            p.secondaryFish = detail::ToEInkTone(p.secondaryFish, 0.28f, 0.82f);
            p.seaweed       = detail::ToEInkTone(p.seaweed,       0.26f, 0.72f);
            p.bubble        = detail::ToEInkTone(p.bubble,        0.34f, 0.60f);
            p.food          = detail::ToEInkTone(p.food,          0.32f, 0.85f);
            p.uiAccent      = detail::ToEInkTone(p.uiAccent,      0.22f, 0.75f);
            p.dropZone      = detail::ToEInkTone(p.dropZone,      0.30f, 0.65f);
            p.sunbeam       = detail::HexRgba(0xFFFFFF);
        }
    }

    return p;
}

inline Rgba ApplyColorMotion(Rgba base, ColorMotionMode mode, float timeSec, float phase, bool isEInk) {
    if (mode == ColorMotionMode::Static) {
        return base;
    }

    constexpr float kTwoPi = 6.28318530718f;

    if (mode == ColorMotionMode::SoftBreathing) {
        // Gentle ~4 second breathing cycle
        const float wave = std::sin(timeSec * (kTwoPi / 4.0f) + phase);
        if (isEInk) {
            const float factor = 1.0f + 0.14f * wave;
            return Rgba{
                std::clamp(base.r * factor, 0.05f, 0.48f),
                std::clamp(base.g * factor, 0.05f, 0.48f),
                std::clamp(base.b * factor, 0.05f, 0.48f),
                base.a
            };
        } else {
            const float factor = 1.0f + 0.11f * wave;
            return Rgba{
                std::clamp(base.r * factor, 0.0f, 1.0f),
                std::clamp(base.g * factor, 0.0f, 1.0f),
                std::clamp(base.b * factor, 0.0f, 1.0f),
                base.a
            };
        }
    }

    // SmoothNeonShift: slow gentle hue rotation
    float h = 0.0f, s = 0.0f, v = 0.0f;
    detail::RgbToHsv(base.r, base.g, base.b, h, s, v);
    if (s < 0.08f) {
        // Mono theme: add a very subtle tint so SmoothNeonShift still feels alive
        s = isEInk ? 0.25f : 0.22f;
    }
    const float hueShift = std::fmod(timeSec * 16.0f + phase * 32.0f, 360.0f);
    Rgba out{0.0f, 0.0f, 0.0f, base.a};
    detail::HsvToRgb(h + hueShift, s, v, out.r, out.g, out.b);
    return out;
}

inline Rgba WithOpacity(Rgba c, float opacity) {
    c.a = std::clamp(c.a * opacity, 0.0f, 1.0f);
    return c;
}

} // namespace aq
