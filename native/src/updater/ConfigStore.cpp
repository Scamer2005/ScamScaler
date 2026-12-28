#include "updater/ConfigStore.hpp"
#include <cstdlib>
#include <fstream>

namespace scamscaler::updater {

#ifdef _WIN32
static std::string getEnvSafe(const char* name) {
    char* buf = nullptr;
    size_t len = 0;
    if (_dupenv_s(&buf, &len, name) == 0 && buf != nullptr) {
        std::string val(buf);
        std::free(buf);
        return val;
    }
    return {};
}
#endif

std::filesystem::path ConfigStore::appDataDir() {
#ifdef _WIN32
    if (const auto appData = getEnvSafe("APPDATA"); !appData.empty()) {
        return std::filesystem::path(appData) / "ScamScaler";
    }
#endif
    return std::filesystem::current_path() / "user_config";
}

std::filesystem::path ConfigStore::localCacheDir() {
#ifdef _WIN32
    if (const auto local = getEnvSafe("LOCALAPPDATA"); !local.empty()) {
        return std::filesystem::path(local) / "ScamScaler" / "cache";
    }
#endif
    return std::filesystem::current_path() / "user_cache";
}

std::filesystem::path ConfigStore::configFilePath() {
    return appDataDir() / "config.json";
}

bool ConfigStore::migrateIfNeeded(int foundSchemaVersion, const std::string& rawJson, std::string& outError) {
    if (foundSchemaVersion >= kCurrentSchemaVersion) {
        return true;
    }
    try {
        const auto dir = appDataDir();
        std::filesystem::create_directories(dir);
        const auto backupPath = dir / ("config.v" + std::to_string(foundSchemaVersion) + ".backup.json");
        std::ofstream bak(backupPath, std::ios::binary | std::ios::trunc);
        bak << rawJson;
        bak.close();
        return true;
    } catch (const std::exception& ex) {
        outError = std::string("Konfigurations-Backup fehlgeschlagen, Original bleibt unverändert: ") + ex.what();
        return false;
    }
}

} // namespace scamscaler::updater
