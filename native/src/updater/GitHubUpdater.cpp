#include "updater/GitHubUpdater.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <fstream>
#endif

namespace scamscaler::updater {

GitHubUpdater::GitHubUpdater(std::string repo, std::string currentVersion)
    : repo_(std::move(repo)), currentVersion_(std::move(currentVersion)) {}

void GitHubUpdater::checkAsync(std::function<void(UpdateCheckResult)> callback) {
    // Primary update check with full JSON + SemVer parsing lives in BackendBridge::checkForUpdates()
    // using Qt6::Network (QNetworkAccessManager + QJsonDocument). This legacy helper reports
    // honestly rather than pretending HTTP 200 is always up to date.
    UpdateCheckResult res{};
    res.currentVersion = currentVersion_;
    res.outcome = UpdateCheckOutcome::NetworkOrRateLimitError;
    res.detailMessage = "Use BackendBridge::checkForUpdates() (Qt6::Network JSON updater).";
    callback(std::move(res));
}

bool GitHubUpdater::verifySha256File(const std::wstring& filePath, const std::string& expectedHex) const {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    DWORD hashLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cbData, 0);
    if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }
    std::vector<char> buf(65536);
    while (file.good()) {
        file.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto n = file.gcount();
        if (n > 0) BCryptHashData(hHash, reinterpret_cast<PUCHAR>(buf.data()), static_cast<ULONG>(n), 0);
    }
    std::vector<unsigned char> digest(hashLen);
    BCryptFinishHash(hHash, digest.data(), hashLen, 0);
    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    std::ostringstream hex;
    for (unsigned char b : digest) hex << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
    std::string lowerExpected = expectedHex;
    std::transform(lowerExpected.begin(), lowerExpected.end(), lowerExpected.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return hex.str() == lowerExpected;
#else
    (void)filePath;
    (void)expectedHex;
    return false;
#endif
}

bool GitHubUpdater::verifyAuthenticodeOptional(const std::wstring& filePath) const {
#ifdef _WIN32
    WINTRUST_FILE_INFO fileInfo{};
    fileInfo.cbStruct = sizeof(fileInfo);
    fileInfo.pcwszFilePath = filePath.c_str();
    GUID policyGuid = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &fileInfo;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    const LONG status = WinVerifyTrust(nullptr, &policyGuid, &data);
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policyGuid, &data);
    return status == ERROR_SUCCESS;
#else
    (void)filePath;
    return false;
#endif
}

} // namespace scamscaler::updater
