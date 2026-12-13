#include "Localization.h"

#include <cstdio>

namespace aq {

namespace {

struct BilingualPair {
    const wchar_t* vi;
    const wchar_t* en;
};

constexpr BilingualPair kStrings[static_cast<size_t>(StrId::Count)] = {
    // AppTitle
    { L"ASCII Glass Aquarium", L"ASCII Glass Aquarium" },
    // TrayTooltip
    { L"ASCII Glass Aquarium", L"ASCII Glass Aquarium" },
    // TrayOpenControlPanel
    { L"Mở bảng điều khiển", L"Open Control Panel" },
    // TrayPause
    { L"Tạm dừng", L"Pause" },
    // TrayResume
    { L"Tiếp tục", L"Resume" },
    // TraySoundOn
    { L"Âm thanh (Bật)", L"Sound (On)" },
    // TraySoundOff
    { L"Âm thanh (Tắt)", L"Sound (Off)" },
    // TrayExit
    { L"Thoát hẳn", L"Exit" },

    // DropHere
    { L"Đặt hộp", L"Drop here" },

    // SecMonitorTitle
    { L"Giám sát tài nguyên trực tiếp", L"Live Resource Monitor" },
    // LabelRam
    { L"RAM", L"RAM" },
    // LabelCpu
    { L"CPU", L"CPU" },
    // LabelFps
    { L"FPS hiện tại", L"Current FPS" },
    // LabelStatus
    { L"Trạng thái", L"Status" },
    // LabelCareXp
    { L"Điểm Chăm Sóc", L"Care XP" },
    // StatusRunning
    { L"Đang chạy", L"Running" },
    // StatusHibernating
    { L"Ngủ đông", L"Hibernating" },
    // StatusBatterySaver
    { L"Tiết kiệm pin", L"Battery Saver" },
    // StatusPaused
    { L"Tạm dừng", L"Paused" },

    // SecCreaturesTitle
    { L"Sinh vật biển", L"Sea Creatures" },
    // LabelOpacity
    { L"Độ sáng / Độ mờ", L"Brightness / Opacity" },
    // LabelFontSize
    { L"Cỡ chữ ASCII", L"ASCII Font Size" },
    // FontSmall
    { L"Nhỏ", L"Small" },
    // FontMedium
    { L"Vừa", L"Medium" },
    // FontLarge
    { L"Lớn", L"Large" },
    // LabelColorMotion
    { L"Hiệu ứng chuyển động màu", L"Color Motion Effect" },
    // ColorMotionStatic
    { L"Tĩnh theo Theme", L"Static (Theme)" },
    // ColorMotionBreathing
    { L"Nhịp thở sáng dịu", L"Soft Breathing" },
    // ColorMotionNeonShift
    { L"Chuyển màu Neon mượt", L"Smooth Neon Shift" },

    // SecAppearanceTitle
    { L"Phông nền & Giao diện", L"Background & Appearance" },
    // LabelBackground
    { L"Phông nền", L"Background" },
    // WallpaperNote
    {
        L"Lưu ý: Chế độ dùng ảnh nền sẽ tiêu tốn thêm một chút tài nguyên hơn nền phẳng.",
        L"Note: Using your desktop wallpaper uses slightly more memory/GPU than solid backgrounds."
    },
    // LabelTheme
    { L"Theme màu ký tự", L"Color Theme" },
    // LabelSunbeams
    { L"Hiệu ứng chiếu nắng (Sunbeams)", L"Sunbeams Effect" },
    // LabelClockThermometer
    { L"Đồng hồ & Nhiệt kế bể cá", L"Tank Clock & Thermometer" },
    // LabelRealTimeLighting
    { L"Ánh sáng theo giờ thực", L"Real-Time Lighting" },
    // LabelMoonlightReflection
    { L"Ánh trăng mặt nước", L"Moonlight Reflection" },
    // LabelDriftingPetals
    { L"Cánh hoa rơi mặt nước", L"Drifting Petals" },
    // LabelRareEvents
    { L"Sự kiện ngẫu nhiên (3–5 phút)", L"Rare Events (3–5 min)" },
    // LabelContinuousRain
    { L"Mưa liên tục trên mặt nước", L"Continuous Surface Rain" },
    // BtnTriggerEvent
    { L"Gọi thử sự kiện ngay", L"Trigger Event Now" },

    // SecSystemTitle
    { L"Cài đặt hệ thống", L"System Settings" },
    // LabelAquariumPace
    { L"Nhịp độ bể cá", L"Aquarium Pace" },
    // PaceSuperChill
    { L"Siêu Chill", L"Super Chill" },
    // PaceNormal
    { L"Bình thường", L"Normal" },
    // LabelTargetFps
    { L"Giới hạn FPS", L"FPS Limit" },
    // LabelLanguage
    { L"Ngôn ngữ", L"Language" },
    // LangVietnamese
    { L"Tiếng Việt", L"Tiếng Việt" },
    // LangEnglish
    { L"English", L"English" },
    // ToggleSound
    { L"Âm thanh hiệu ứng", L"Sound Effects" },
    // ToggleAmbientSound
    { L"Âm thanh nền bể cá (Ambient)", L"Ambient Tank Sound" },
    // LabelAmbientVolume
    { L"Âm lượng nền", L"Ambient Volume" },
    // ToggleFoodBox
    { L"Hiển thị hộp thức ăn FISH FOOD", L"Show FISH FOOD Box" },
    // ToggleAutostart
    { L"Tự khởi động cùng Windows", L"Start with Windows" },
    // ToggleBatterySaver
    { L"Tiết kiệm pin khi rút sạc laptop", L"Laptop Battery Saver" },
    // TogglePauseResume
    { L"Tạm dừng / Tiếp tục bể cá", L"Pause / Resume Aquarium" },
    // BtnPause
    { L"Tạm dừng bể cá", L"Pause Aquarium" },
    // BtnResume
    { L"Tiếp tục bể cá", L"Resume Aquarium" },
    // BtnReset
    { L"Khôi phục mặc định", L"Reset Settings" },
    // BtnExit
    { L"Thoát hẳn ứng dụng", L"Exit App" },

    // StateOn
    { L"Bật", L"On" },
    // StateOff
    { L"Tắt", L"Off" }
};

constexpr BilingualPair kSpeciesNames[kSpeciesCount] = {
    { L"Cá Neon Cổ Điển",  L"Classic Cyan Fish" },
    { L"Cá Cam Vui Vẻ",    L"Happy Amber Fish" },
    { L"Cá Con Bơi Đàn",   L"Mini Schooling Fish" },
    { L"Cua Đáy Bể",       L"Bottom Crab" },
    { L"Sứa Phát Sáng",    L"Glowing Jellyfish" },
    { L"Rùa Biển Mini",    L"Mini Sea Turtle" },
    { L"Cá Voi Mini",      L"Mini Whale" }
};

constexpr BilingualPair kBackgroundNames[static_cast<size_t>(BackgroundMode::Count)] = {
    { L"Kính OLED Xám Xanh",             L"OLED Slate Glass" },
    { L"Đen Tuyền Terminal",             L"Pitch Black Terminal" },
    { L"Giấy E-Ink Sáng Mờ",             L"Soft E-Ink Paper" },
    { L"Giữ Hình Nền Windows Hiện Tại",  L"Current Windows Wallpaper" }
};

constexpr BilingualPair kThemeNames[static_cast<size_t>(ThemeId::Count)] = {
    { L"OLED Cyan",        L"OLED Cyan" },
    { L"Amber Retro",      L"Amber Retro" },
    { L"Deep Emerald",     L"Deep Emerald" },
    { L"Midnight Sakura",  L"Midnight Sakura" },
    { L"Mono Glass",       L"Mono Glass" },
    { L"Đêm Thơ Mộng",     L"Moonlit Tide" }
};

} // namespace

const wchar_t* Tr(Language lang, StrId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(StrId::Count)) {
        return L"";
    }
    return lang == Language::English ? kStrings[idx].en : kStrings[idx].vi;
}

const wchar_t* GetSpeciesName(Language lang, SpeciesId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= kSpeciesCount) {
        return L"";
    }
    return lang == Language::English ? kSpeciesNames[idx].en : kSpeciesNames[idx].vi;
}

const wchar_t* GetBackgroundName(Language lang, BackgroundMode mode) {
    const size_t idx = static_cast<size_t>(mode);
    if (idx >= static_cast<size_t>(BackgroundMode::Count)) {
        return L"";
    }
    return lang == Language::English ? kBackgroundNames[idx].en : kBackgroundNames[idx].vi;
}

const wchar_t* GetThemeName(Language lang, ThemeId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(ThemeId::Count)) {
        return L"";
    }
    return lang == Language::English ? kThemeNames[idx].en : kThemeNames[idx].vi;
}

const wchar_t* GetFontSizeName(Language lang, FontSizePreset preset) {
    switch (preset) {
        case FontSizePreset::Small:  return Tr(lang, StrId::FontSmall);
        case FontSizePreset::Medium: return Tr(lang, StrId::FontMedium);
        case FontSizePreset::Large:  return Tr(lang, StrId::FontLarge);
        default:                     return Tr(lang, StrId::FontMedium);
    }
}

const wchar_t* GetColorMotionName(Language lang, ColorMotionMode mode) {
    switch (mode) {
        case ColorMotionMode::Static:          return Tr(lang, StrId::ColorMotionStatic);
        case ColorMotionMode::SoftBreathing:   return Tr(lang, StrId::ColorMotionBreathing);
        case ColorMotionMode::SmoothNeonShift: return Tr(lang, StrId::ColorMotionNeonShift);
        default:                               return Tr(lang, StrId::ColorMotionStatic);
    }
}

const wchar_t* GetStatusName(Language lang, AppStatus status) {
    switch (status) {
        case AppStatus::Running:      return Tr(lang, StrId::StatusRunning);
        case AppStatus::Hibernating:  return Tr(lang, StrId::StatusHibernating);
        case AppStatus::BatterySaver: return Tr(lang, StrId::StatusBatterySaver);
        case AppStatus::Paused:       return Tr(lang, StrId::StatusPaused);
        default:                      return Tr(lang, StrId::StatusRunning);
    }
}

std::wstring FormatCreaturesHeader(Language lang, bool expanded, int enabledSpecies, int totalCreatures) {
    wchar_t buf[160]{};
    const wchar_t* arrow = expanded ? L"\x25BE" : L"\x25B8"; // ▾ or ▸
    if (lang == Language::English) {
        std::swprintf(buf, 160, L"%ls Sea Creatures (Active: %d species, Total: %d)",
                      arrow, enabledSpecies, totalCreatures);
    } else {
        std::swprintf(buf, 160, L"%ls Sinh vật biển (Đang bật: %d loài, Tổng: %d con)",
                      arrow, enabledSpecies, totalCreatures);
    }
    return buf;
}

std::wstring FormatRamUsage(double ramMB, double limitMB) {
    wchar_t buf[64]{};
    std::swprintf(buf, 64, L"%.1f MB / %.0f MB", ramMB, limitMB);
    return buf;
}

std::wstring FormatCpuUsage(double cpuPercent) {
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"%.1f%%", cpuPercent);
    return buf;
}

std::wstring FormatFpsValue(float fps) {
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"%.0f FPS", fps);
    return buf;
}

std::wstring FormatOpacityPercent(float opacity) {
    wchar_t buf[32]{};
    int pct = static_cast<int>(opacity * 100.0f + 0.5f);
    std::swprintf(buf, 32, L"%d%%", pct);
    return buf;
}

std::wstring FormatMilestoneHint(Language lang, SpeciesId id, int currentXp) {
    const auto& meta = GetSpeciesMeta(id);
    if (meta.unlockXpMilestone <= 0) {
        return L"";
    }
    wchar_t buf[64]{};
    if (currentXp >= meta.unlockXpMilestone) {
        if (lang == Language::English) {
            std::swprintf(buf, 64, L"Tier %d unlocked", meta.milestoneNumber);
        } else {
            std::swprintf(buf, 64, L"Đã mở Mốc %d", meta.milestoneNumber);
        }
    } else {
        if (lang == Language::English) {
            std::swprintf(buf, 64, L"Tier %d (%d XP)", meta.milestoneNumber, meta.unlockXpMilestone);
        } else {
            std::swprintf(buf, 64, L"Mốc %d (%d XP)", meta.milestoneNumber, meta.unlockXpMilestone);
        }
    }
    return buf;
}

} // namespace aq
