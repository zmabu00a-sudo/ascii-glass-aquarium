#include "JsonStorage.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <variant>
#include <vector>

namespace aq {

namespace {

// Lightweight zero-dependency JSON value & recursive-descent parser
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::map<std::string, JsonValue> objVal;

    const JsonValue* Get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = objVal.find(key);
        return it != objVal.end() ? &it->second : nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src) {}

    bool Parse(JsonValue& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ == s_.size();
    }

private:
    void SkipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool Consume(char c) {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool ParseValue(JsonValue& out) {
        SkipWs();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return ParseString(out.strVal);
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.type = JsonValue::Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.type = JsonValue::Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.type = JsonValue::Type::Null;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber(out);
        }
        return false;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"');  break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/');  break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) return false;
                        pos_ += 4; // skip hex escape (config keys are ASCII)
                        break;
                    }
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        double val = std::strtod(start, &end);
        if (end == start) return false;
        pos_ = static_cast<size_t>(end - s_.c_str());
        out.type = JsonValue::Type::Number;
        out.numVal = val;
        return true;
    }

    bool ParseArray(JsonValue& out) {
        if (!Consume('[')) return false;
        out.type = JsonValue::Type::Array;
        out.arrVal.clear();
        if (Consume(']')) return true;
        while (true) {
            JsonValue elem;
            if (!ParseValue(elem)) return false;
            out.arrVal.push_back(std::move(elem));
            if (Consume(']')) return true;
            if (!Consume(',')) return false;
        }
    }

    bool ParseObject(JsonValue& out) {
        if (!Consume('{')) return false;
        out.type = JsonValue::Type::Object;
        out.objVal.clear();
        if (Consume('}')) return true;
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            if (!Consume(':')) return false;
            JsonValue val;
            if (!ParseValue(val)) return false;
            out.objVal[std::move(key)] = std::move(val);
            if (Consume('}')) return true;
            if (!Consume(',')) return false;
        }
    }

    const std::string& s_;
    size_t pos_ = 0;
};

} // namespace

std::wstring JsonStorage::EnsureConfigDirectory() {
    std::wstring baseDir;
    PWSTR appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath)) && appDataPath) {
        baseDir = appDataPath;
        CoTaskMemFree(appDataPath);
    } else {
        wchar_t envBuf[MAX_PATH]{};
        DWORD len = GetEnvironmentVariableW(L"APPDATA", envBuf, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            baseDir = envBuf;
        }
    }

    if (baseDir.empty()) {
        return L"";
    }

    std::wstring appDir = baseDir + L"\\AsciiAquarium";
    CreateDirectoryW(appDir.c_str(), nullptr);
    return appDir;
}

std::wstring JsonStorage::GetConfigFilePath() {
    std::wstring dir = EnsureConfigDirectory();
    if (dir.empty()) {
        return L"config_save.json";
    }
    return dir + L"\\config_save.json";
}

std::string JsonStorage::Serialize(const AppConfig& config) {
    char opacityBuf[32]{};
    std::snprintf(opacityBuf, sizeof(opacityBuf), "%.2f", config.opacity);
    char ambientVolBuf[32]{};
    std::snprintf(ambientVolBuf, sizeof(ambientVolBuf), "%.2f", config.ambientVolume);

    std::ostringstream os;
    os << "{\n";
    os << "  \"language\": \"" << LanguageToKey(config.language) << "\",\n";
    os << "  \"target_fps\": " << config.targetFps << ",\n";
    os << "  \"aquarium_pace\": \"" << AquariumPaceToKey(config.aquariumPace) << "\",\n";
    os << "  \"background_mode\": \"" << BackgroundModeToKey(config.backgroundMode) << "\",\n";
    os << "  \"theme\": \"" << ThemeIdToKey(config.theme) << "\",\n";
    os << "  \"sunbeams_enabled\": " << (config.sunbeamsEnabled ? "true" : "false") << ",\n";
    os << "  \"clock_thermometer_enabled\": " << (config.clockThermometerEnabled ? "true" : "false") << ",\n";
    os << "  \"real_time_lighting\": " << (config.realTimeLightingEnabled ? "true" : "false") << ",\n";
    os << "  \"rare_events_enabled\": " << (config.rareEventsEnabled ? "true" : "false") << ",\n";
    os << "  \"continuous_surface_rain\": " << (config.continuousSurfaceRain ? "true" : "false") << ",\n";
    os << "  \"moonlight_reflection\": " << (config.moonlightReflectionEnabled ? "true" : "false") << ",\n";
    os << "  \"drifting_petals\": " << (config.driftingPetalsEnabled ? "true" : "false") << ",\n";
    os << "  \"opacity\": " << opacityBuf << ",\n";
    os << "  \"font_size_preset\": \"" << FontSizePresetToKey(config.fontSizePreset) << "\",\n";
    os << "  \"creature_color_motion\": \"" << ColorMotionModeToKey(config.creatureColorMotion) << "\",\n";
    os << "  \"sound_enabled\": " << (config.soundEnabled ? "true" : "false") << ",\n";
    os << "  \"ambient_sound_enabled\": " << (config.ambientSoundEnabled ? "true" : "false") << ",\n";
    os << "  \"ambient_volume\": " << ambientVolBuf << ",\n";
    os << "  \"food_box_visible\": " << (config.foodBoxVisible ? "true" : "false") << ",\n";
    os << "  \"autostart_windows\": " << (config.autostartWindows ? "true" : "false") << ",\n";
    os << "  \"laptop_battery_saver\": " << (config.laptopBatterySaver ? "true" : "false") << ",\n";
    os << "  \"care_xp\": " << config.careXp << ",\n";
    os << "  \"creatures\": {\n";
    for (size_t i = 0; i < kSpeciesCount; ++i) {
        const auto& meta = kSpeciesTable[i];
        const auto& c = config.creatures[i];
        os << "    \"" << meta.jsonKey << "\": { \"enabled\": "
           << (c.enabled ? "true" : "false")
           << ", \"count\": " << c.count << " }";
        if (i + 1 < kSpeciesCount) os << ",";
        os << "\n";
    }
    os << "  }\n";
    os << "}\n";
    return os.str();
}

bool JsonStorage::Deserialize(const std::string& jsonText, AppConfig& outConfig) {
    outConfig = AppConfig::MakeDefault();

    JsonValue root;
    JsonParser parser(jsonText);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
        return false;
    }

    if (auto* v = root.Get("language"); v && v->type == JsonValue::Type::String) {
        outConfig.language = LanguageFromKey(v->strVal);
    }
    if (auto* v = root.Get("target_fps"); v && v->type == JsonValue::Type::Number) {
        outConfig.targetFps = static_cast<int>(v->numVal + 0.5);
    }
    if (auto* v = root.Get("aquarium_pace"); v && v->type == JsonValue::Type::String) {
        outConfig.aquariumPace = AquariumPaceFromKey(v->strVal);
    }
    if (auto* v = root.Get("background_mode"); v && v->type == JsonValue::Type::String) {
        outConfig.backgroundMode = BackgroundModeFromKey(v->strVal);
    }
    if (auto* v = root.Get("theme"); v && v->type == JsonValue::Type::String) {
        outConfig.theme = ThemeIdFromKey(v->strVal);
    }
    if (auto* v = root.Get("sunbeams_enabled"); v && v->type == JsonValue::Type::Bool) {
        outConfig.sunbeamsEnabled = v->boolVal;
    }
    if (auto* v = root.Get("clock_thermometer_enabled"); v && v->type == JsonValue::Type::Bool) {
        outConfig.clockThermometerEnabled = v->boolVal;
    }
    if (auto* v = root.Get("real_time_lighting"); v && v->type == JsonValue::Type::Bool) {
        outConfig.realTimeLightingEnabled = v->boolVal;
    }
    if (auto* v = root.Get("rare_events_enabled"); v && v->type == JsonValue::Type::Bool) {
        outConfig.rareEventsEnabled = v->boolVal;
    }
    if (auto* v = root.Get("continuous_surface_rain"); v && v->type == JsonValue::Type::Bool) {
        outConfig.continuousSurfaceRain = v->boolVal;
    }
    if (auto* v = root.Get("moonlight_reflection"); v && v->type == JsonValue::Type::Bool) {
        outConfig.moonlightReflectionEnabled = v->boolVal;
    }
    if (auto* v = root.Get("drifting_petals"); v && v->type == JsonValue::Type::Bool) {
        outConfig.driftingPetalsEnabled = v->boolVal;
    }
    if (auto* v = root.Get("opacity"); v && v->type == JsonValue::Type::Number) {
        outConfig.opacity = static_cast<float>(v->numVal);
    }
    if (auto* v = root.Get("font_size_preset"); v && v->type == JsonValue::Type::String) {
        outConfig.fontSizePreset = FontSizePresetFromKey(v->strVal);
    }
    if (auto* v = root.Get("creature_color_motion"); v && v->type == JsonValue::Type::String) {
        outConfig.creatureColorMotion = ColorMotionModeFromKey(v->strVal);
    }
    if (auto* v = root.Get("sound_enabled"); v && v->type == JsonValue::Type::Bool) {
        outConfig.soundEnabled = v->boolVal;
    }
    if (auto* v = root.Get("ambient_sound_enabled"); v && v->type == JsonValue::Type::Bool) {
        outConfig.ambientSoundEnabled = v->boolVal;
    }
    if (auto* v = root.Get("ambient_volume"); v && v->type == JsonValue::Type::Number) {
        outConfig.ambientVolume = static_cast<float>(v->numVal);
    }
    if (auto* v = root.Get("food_box_visible"); v && v->type == JsonValue::Type::Bool) {
        outConfig.foodBoxVisible = v->boolVal;
    }
    if (auto* v = root.Get("autostart_windows"); v && v->type == JsonValue::Type::Bool) {
        outConfig.autostartWindows = v->boolVal;
    }
    if (auto* v = root.Get("laptop_battery_saver"); v && v->type == JsonValue::Type::Bool) {
        outConfig.laptopBatterySaver = v->boolVal;
    }
    if (auto* v = root.Get("care_xp"); v && v->type == JsonValue::Type::Number) {
        outConfig.careXp = static_cast<int>(v->numVal + 0.5);
    }

    if (auto* creaturesObj = root.Get("creatures"); creaturesObj && creaturesObj->type == JsonValue::Type::Object) {
        for (size_t i = 0; i < kSpeciesCount; ++i) {
            if (auto* sp = creaturesObj->Get(kSpeciesTable[i].jsonKey); sp && sp->type == JsonValue::Type::Object) {
                if (auto* en = sp->Get("enabled"); en && en->type == JsonValue::Type::Bool) {
                    outConfig.creatures[i].enabled = en->boolVal;
                }
                if (auto* cnt = sp->Get("count"); cnt && cnt->type == JsonValue::Type::Number) {
                    outConfig.creatures[i].count = static_cast<int>(cnt->numVal + 0.5);
                }
            }
        }
    }

    outConfig.Clamp();
    return true;
}

bool JsonStorage::Load(AppConfig& outConfig) {
    outConfig = AppConfig::MakeDefault();
    const std::wstring path = GetConfigFilePath();

    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }

    std::string content(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr);
    CloseHandle(hFile);

    if (!ok || bytesRead == 0) {
        return false;
    }
    content.resize(bytesRead);
    return Deserialize(content, outConfig);
}

bool JsonStorage::Save(const AppConfig& config) {
    const std::wstring path = GetConfigFilePath();
    const std::wstring tmpPath = path + L".tmp";
    const std::string data = Serialize(config);

    HANDLE hFile = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD bytesWritten = 0;
    const BOOL ok = WriteFile(hFile, data.data(), static_cast<DWORD>(data.size()), &bytesWritten, nullptr);
    CloseHandle(hFile);

    if (!ok || bytesWritten != data.size()) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

} // namespace aq
