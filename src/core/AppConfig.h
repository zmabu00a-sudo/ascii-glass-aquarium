#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace aq {

// ---------------------------------------------------------------------------
// Application constants
// ---------------------------------------------------------------------------
inline constexpr const wchar_t* kAppName = L"AsciiAquarium";
inline constexpr const wchar_t* kAppDisplayName = L"ASCII Glass Aquarium";
inline constexpr const wchar_t* kSingleInstanceMutex = L"Global\\AsciiAquarium_SingleInstance_Mutex";
inline constexpr const wchar_t* kWakeupMessageName = L"AsciiAquarium_ShowControlPanel_Msg";
inline constexpr const wchar_t* kAutostartRegValue = L"AsciiAquarium";

inline constexpr double kMaxRamBudgetMB = 100.0;
inline constexpr float kMinOpacity = 0.25f;
inline constexpr float kMaxOpacity = 1.00f;
inline constexpr float kDefaultOpacity = 0.85f;
inline constexpr float kMaxDeltaTime = 0.05f;
inline constexpr double kAutoSaveIntervalSec = 60.0;
inline constexpr int kDefaultFps = 30;
inline constexpr int kBatterySaverFps = 30;

// ---------------------------------------------------------------------------
// Enums
// ---------------------------------------------------------------------------
enum class Language : int {
    Vietnamese = 0,
    English = 1,
    Count = 2
};

enum class BackgroundMode : int {
    OledSlate = 0,        // #101720
    PitchBlack = 1,       // #080A0C
    SoftEInk = 2,         // #E3E5E0 (light mode, dark ink)
    WindowsWallpaper = 3, // Current Windows desktop wallpaper via WIC
    Count = 4
};

enum class ThemeId : int {
    OledCyan = 0,
    AmberRetro = 1,
    DeepEmerald = 2,
    MidnightSakura = 3,
    MonoGlass = 4,
    MoonlitTide = 5,
    Count = 6
};

enum class FontSizePreset : int {
    Small = 0,  // ~13.5 pt
    Medium = 1, // ~17.5 pt (default)
    Large = 2,  // ~22.5 pt
    Count = 3
};

enum class ColorMotionMode : int {
    Static = 0,
    SoftBreathing = 1,
    SmoothNeonShift = 2,
    Count = 3
};

enum class AquariumPace : int {
    SuperChill = 0,
    Normal = 1,
    Count = 2
};

enum class SpeciesId : int {
    CyanFish = 0,
    AmberFish = 1,
    MiniSchool = 2,
    Crab = 3,
    Jellyfish = 4,
    Turtle = 5,
    MiniWhale = 6,
    Count = 7
};

inline constexpr size_t kSpeciesCount = static_cast<size_t>(SpeciesId::Count);

enum class AppStatus : int {
    Running = 0,
    Hibernating = 1,
    BatterySaver = 2,
    Paused = 3
};

// ---------------------------------------------------------------------------
// Species metadata (counts, Care XP milestones, ASCII preview)
// ---------------------------------------------------------------------------
struct SpeciesMeta {
    SpeciesId id;
    const char* jsonKey;
    const wchar_t* previewAscii;
    int defaultCount;
    int maxCount;
    bool defaultEnabled;
    int unlockXpMilestone;
    int milestoneNumber; // 0 = starter, 1..4 = Care XP milestones
};

inline constexpr std::array<SpeciesMeta, kSpeciesCount> kSpeciesTable = {{
    { SpeciesId::CyanFish,   "cyan_fish",   L"><(((o>",        2, 12, true,  0,   0 },
    { SpeciesId::AmberFish,  "amber_fish",  L"><(((^>",        1, 10, true,  0,   0 },
    { SpeciesId::MiniSchool, "mini_school", L"><>",            3, 15, true,  0,   0 },
    { SpeciesId::Crab,       "crab",        L"(o _ o)",        1,  5, false, 15,  1 },
    { SpeciesId::Jellyfish,  "jellyfish",   L"( °° )",         1,  6, false, 40,  2 },
    { SpeciesId::Turtle,     "turtle",      L"=((#))>°",       1,  4, false, 80,  3 },
    { SpeciesId::MiniWhale,  "mini_whale",  L"<(   o  )>",     1,  2, false, 150, 4 }
}};

inline const SpeciesMeta& GetSpeciesMeta(SpeciesId id) {
    const size_t idx = static_cast<size_t>(id);
    return kSpeciesTable[idx < kSpeciesCount ? idx : 0];
}

inline float GetFontSizePt(FontSizePreset preset) {
    switch (preset) {
        case FontSizePreset::Small:  return 13.5f;
        case FontSizePreset::Medium: return 17.5f;
        case FontSizePreset::Large:  return 22.5f;
        default:                     return 17.5f;
    }
}

// ---------------------------------------------------------------------------
// Configuration & Runtime Stats
// ---------------------------------------------------------------------------
struct CreatureConfig {
    bool enabled = false;
    int count = 1;
};

struct AppConfig {
    Language language = Language::Vietnamese;
    int targetFps = kDefaultFps; // 30, 45, or 60
    BackgroundMode backgroundMode = BackgroundMode::OledSlate;
    ThemeId theme = ThemeId::OledCyan;
    bool sunbeamsEnabled = true;
    bool clockThermometerEnabled = true;
    bool realTimeLightingEnabled = true;
    bool rareEventsEnabled = true;
    bool continuousSurfaceRain = false;
    bool moonlightReflectionEnabled = true;
    bool driftingPetalsEnabled = false;
    float opacity = kDefaultOpacity;
    FontSizePreset fontSizePreset = FontSizePreset::Medium;
    ColorMotionMode creatureColorMotion = ColorMotionMode::Static;
    AquariumPace aquariumPace = AquariumPace::SuperChill;
    bool soundEnabled = true;
    bool ambientSoundEnabled = true;
    float ambientVolume = 0.25f;
    bool foodBoxVisible = true;
    bool autostartWindows = true;
    bool laptopBatterySaver = true;
    int careXp = 0;
    std::array<CreatureConfig, kSpeciesCount> creatures{};

    static AppConfig MakeDefault() {
        AppConfig cfg;
        for (size_t i = 0; i < kSpeciesCount; ++i) {
            cfg.creatures[i].enabled = kSpeciesTable[i].defaultEnabled;
            cfg.creatures[i].count = kSpeciesTable[i].defaultCount;
        }
        return cfg;
    }

    void Clamp() {
        if (targetFps != 30 && targetFps != 45 && targetFps != 60) {
            if (targetFps < 38) targetFps = 30;
            else if (targetFps < 53) targetFps = 45;
            else targetFps = 60;
        }
        opacity = std::clamp(opacity, kMinOpacity, kMaxOpacity);
        ambientVolume = std::clamp(ambientVolume, 0.0f, 1.0f);
        if (careXp < 0) careXp = 0;

        for (size_t i = 0; i < kSpeciesCount; ++i) {
            creatures[i].count = std::clamp(creatures[i].count, 1, kSpeciesTable[i].maxCount);
        }
    }

    // Resets visual/system settings to defaults while preserving Care XP
    // and any species already unlocked via Care XP milestones.
    void ResetSettingsPreserveProgress() {
        const int savedXp = careXp;
        *this = MakeDefault();
        careXp = savedXp;
        for (size_t i = 0; i < kSpeciesCount; ++i) {
            if (kSpeciesTable[i].unlockXpMilestone > 0 && careXp >= kSpeciesTable[i].unlockXpMilestone) {
                creatures[i].enabled = true;
                if (creatures[i].count < 1) {
                    creatures[i].count = kSpeciesTable[i].defaultCount;
                }
            }
        }
    }

    bool IsSpeciesUnlockedByXp(SpeciesId id) const {
        const auto& meta = GetSpeciesMeta(id);
        return careXp >= meta.unlockXpMilestone;
    }

    // Call after incrementing careXp. Auto-enables any newly unlocked species.
    // Returns true if at least one new milestone was crossed.
    bool CheckAndApplyXpUnlocks(int previousXp) {
        bool unlockedAny = false;
        for (size_t i = 0; i < kSpeciesCount; ++i) {
            const int milestone = kSpeciesTable[i].unlockXpMilestone;
            if (milestone > 0 && previousXp < milestone && careXp >= milestone) {
                creatures[i].enabled = true;
                if (creatures[i].count < 1) {
                    creatures[i].count = kSpeciesTable[i].defaultCount;
                }
                unlockedAny = true;
            }
        }
        return unlockedAny;
    }

    int TotalEnabledSpecies() const {
        int n = 0;
        for (const auto& c : creatures) {
            if (c.enabled && c.count > 0) ++n;
        }
        return n;
    }

    int TotalActiveCreatures() const {
        int total = 0;
        for (const auto& c : creatures) {
            if (c.enabled) total += c.count;
        }
        return total;
    }
};

struct RuntimeStats {
    double ramMB = 0.0;
    double ramLimitMB = kMaxRamBudgetMB;
    double cpuPercent = 0.0;
    float currentFps = 0.0f;
    bool onBattery = false;
    int batteryPercent = 100;
    AppStatus status = AppStatus::Running;
    int activeCreatures = 0;
    int activeFoodParticles = 0;
    int activeBubbles = 0;
};

// ---------------------------------------------------------------------------
// String conversion helpers (for JSON persistence)
// ---------------------------------------------------------------------------
inline const char* LanguageToKey(Language lang) {
    return lang == Language::English ? "en" : "vi";
}
inline Language LanguageFromKey(const std::string& key) {
    return key == "en" ? Language::English : Language::Vietnamese;
}

inline const char* BackgroundModeToKey(BackgroundMode mode) {
    switch (mode) {
        case BackgroundMode::OledSlate:        return "oled_slate";
        case BackgroundMode::PitchBlack:       return "pitch_black";
        case BackgroundMode::SoftEInk:         return "soft_eink";
        case BackgroundMode::WindowsWallpaper: return "windows_wallpaper";
        default:                               return "oled_slate";
    }
}
inline BackgroundMode BackgroundModeFromKey(const std::string& key) {
    if (key == "pitch_black")       return BackgroundMode::PitchBlack;
    if (key == "soft_eink")         return BackgroundMode::SoftEInk;
    if (key == "windows_wallpaper") return BackgroundMode::WindowsWallpaper;
    return BackgroundMode::OledSlate;
}

inline const char* ThemeIdToKey(ThemeId id) {
    switch (id) {
        case ThemeId::OledCyan:       return "oled_cyan";
        case ThemeId::AmberRetro:     return "amber_retro";
        case ThemeId::DeepEmerald:    return "deep_emerald";
        case ThemeId::MidnightSakura: return "midnight_sakura";
        case ThemeId::MonoGlass:      return "mono_glass";
        case ThemeId::MoonlitTide:    return "moonlit_tide";
        default:                      return "oled_cyan";
    }
}
inline ThemeId ThemeIdFromKey(const std::string& key) {
    if (key == "amber_retro")     return ThemeId::AmberRetro;
    if (key == "deep_emerald")    return ThemeId::DeepEmerald;
    if (key == "midnight_sakura") return ThemeId::MidnightSakura;
    if (key == "mono_glass")      return ThemeId::MonoGlass;
    if (key == "moonlit_tide")    return ThemeId::MoonlitTide;
    return ThemeId::OledCyan;
}

inline const char* FontSizePresetToKey(FontSizePreset preset) {
    switch (preset) {
        case FontSizePreset::Small:  return "small";
        case FontSizePreset::Medium: return "medium";
        case FontSizePreset::Large:  return "large";
        default:                     return "medium";
    }
}
inline FontSizePreset FontSizePresetFromKey(const std::string& key) {
    if (key == "small") return FontSizePreset::Small;
    if (key == "large") return FontSizePreset::Large;
    return FontSizePreset::Medium;
}

inline const char* ColorMotionModeToKey(ColorMotionMode mode) {
    switch (mode) {
        case ColorMotionMode::Static:          return "static";
        case ColorMotionMode::SoftBreathing:   return "soft_breathing";
        case ColorMotionMode::SmoothNeonShift: return "smooth_neon_shift";
        default:                               return "static";
    }
}
inline ColorMotionMode ColorMotionModeFromKey(const std::string& key) {
    if (key == "soft_breathing")    return ColorMotionMode::SoftBreathing;
    if (key == "smooth_neon_shift") return ColorMotionMode::SmoothNeonShift;
    return ColorMotionMode::Static;
}

inline const char* AquariumPaceToKey(AquariumPace pace) {
    return pace == AquariumPace::Normal ? "normal" : "super_chill";
}
inline AquariumPace AquariumPaceFromKey(const std::string& key) {
    return key == "normal" ? AquariumPace::Normal : AquariumPace::SuperChill;
}

} // namespace aq
