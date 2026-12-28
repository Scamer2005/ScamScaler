#pragma once
#include <filesystem>
#include <string>

namespace scamscaler::updater {

/**
 * Manages user-persistent configuration strictly under %AppData%\ScamScaler
 * and cache data under %LocalAppData%\ScamScaler so MSI upgrades never delete user settings.
 */
class ConfigStore {
public:
    static constexpr int kCurrentSchemaVersion = 2;

    static std::filesystem::path appDataDir();
    static std::filesystem::path localCacheDir();
    static std::filesystem::path configFilePath();

    // Atomic migration with timestamped backup: preserves original file if migration fails.
    static bool migrateIfNeeded(int foundSchemaVersion, const std::string& rawJson, std::string& outError);
};

} // namespace scamscaler::updater
