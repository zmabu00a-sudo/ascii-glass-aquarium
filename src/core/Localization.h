#pragma once

#include "AppConfig.h"
#include <string>

namespace aq {

enum class StrId : int {
    AppTitle,
    TrayTooltip,
    TrayOpenControlPanel,
    TrayPause,
    TrayResume,
    TraySoundOn,
    TraySoundOff,
    TrayExit,

    DropHere,

    SecMonitorTitle,
    LabelRam,
    LabelCpu,
    LabelFps,
    LabelStatus,
    LabelCareXp,
    StatusRunning,
    StatusHibernating,
    StatusBatterySaver,
    StatusPaused,

    SecCreaturesTitle,
    LabelOpacity,
    LabelFontSize,
    FontSmall,
    FontMedium,
    FontLarge,
    LabelColorMotion,
    ColorMotionStatic,
    ColorMotionBreathing,
    ColorMotionNeonShift,

    SecAppearanceTitle,
    LabelBackground,
    WallpaperNote,
    LabelTheme,
    LabelSunbeams,
    LabelClockThermometer,
    LabelRealTimeLighting,
    LabelMoonlightReflection,
    LabelDriftingPetals,
    LabelRareEvents,
    LabelContinuousRain,
    BtnTriggerEvent,

    SecSystemTitle,
    LabelAquariumPace,
    PaceSuperChill,
    PaceNormal,
    LabelTargetFps,
    LabelLanguage,
    LangVietnamese,
    LangEnglish,
    ToggleSound,
    ToggleAmbientSound,
    LabelAmbientVolume,
    ToggleFoodBox,
    ToggleAutostart,
    ToggleBatterySaver,
    TogglePauseResume,
    BtnPause,
    BtnResume,
    BtnReset,
    BtnExit,

    StateOn,
    StateOff,

    Count
};

// Direct localized string lookup (always returns valid non-null wide string)
const wchar_t* Tr(Language lang, StrId id);

// Enum-specific localized names
const wchar_t* GetSpeciesName(Language lang, SpeciesId id);
const wchar_t* GetBackgroundName(Language lang, BackgroundMode mode);
const wchar_t* GetThemeName(Language lang, ThemeId id);
const wchar_t* GetFontSizeName(Language lang, FontSizePreset preset);
const wchar_t* GetColorMotionName(Language lang, ColorMotionMode mode);
const wchar_t* GetStatusName(Language lang, AppStatus status);

// Formatted dynamic labels
std::wstring FormatCreaturesHeader(Language lang, bool expanded, int enabledSpecies, int totalCreatures);
std::wstring FormatRamUsage(double ramMB, double limitMB);
std::wstring FormatCpuUsage(double cpuPercent);
std::wstring FormatFpsValue(float fps);
std::wstring FormatOpacityPercent(float opacity);
std::wstring FormatMilestoneHint(Language lang, SpeciesId id, int currentXp);

} // namespace aq
