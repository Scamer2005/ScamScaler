#pragma once
#include "updater/SemVer.hpp"
#include <functional>
#include <string>

namespace scamscaler::updater {

enum class UpdateCheckOutcome {
    UpToDate,
    UpdateAvailable,
    RepositoryUnavailable404, // Optional GitHub repo/release missing — silent non-fatal skip
    NetworkOrRateLimitError
};

struct UpdateCheckResult {
    UpdateCheckOutcome outcome = UpdateCheckOutcome::UpToDate;
    std::string currentVersion;
    std::string latestVersion;
    std::string releaseNotes;
    std::string msiDownloadUrl;
    std::string sha256Checksum;
    std::string detailMessage;
};

/**
 * Optional, non-blocking GitHub Releases API checker targeting Scamer2005/ScamScaler.
 * Verifies SHA-256 via Windows CNG (bcrypt.lib) and Authenticode via WinVerifyTrust before
 * invoking msiexec /i for a proper in-place MajorUpgrade.
 */
class GitHubUpdater {
public:
    explicit GitHubUpdater(std::string repo = "Scamer2005/ScamScaler",
                           std::string currentVersion = "1.0.0");

    void checkAsync(std::function<void(UpdateCheckResult)> callback);
    bool verifySha256File(const std::wstring& filePath, const std::string& expectedHex) const;
    bool verifyAuthenticodeOptional(const std::wstring& filePath) const;

private:
    std::string repo_;
    std::string currentVersion_;
};

} // namespace scamscaler::updater
