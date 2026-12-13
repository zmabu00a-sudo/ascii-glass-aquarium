#pragma once

#include "../core/AppConfig.h"
#include <string>

namespace aq {

class JsonStorage {
public:
    // Returns full path: %APPDATA%\AsciiAquarium\config_save.json
    static std::wstring GetConfigFilePath();

    // Ensures %APPDATA%\AsciiAquarium exists. Returns directory path.
    static std::wstring EnsureConfigDirectory();

    // Loads config_save.json into outConfig. If file doesn't exist or is invalid,
    // initializes outConfig with defaults and returns false.
    static bool Load(AppConfig& outConfig);

    // Atomically saves config to %APPDATA%\AsciiAquarium\config_save.json.
    static bool Save(const AppConfig& config);

    // Pure string serialization / deserialization (useful for testing)
    static std::string Serialize(const AppConfig& config);
    static bool Deserialize(const std::string& jsonText, AppConfig& outConfig);
};

} // namespace aq
