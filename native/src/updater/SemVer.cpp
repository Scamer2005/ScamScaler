#include "updater/SemVer.hpp"
#include <charconv>

namespace scamscaler::updater {

namespace {
bool parsePart(std::string_view part, int& out) noexcept {
    if (part.empty()) return false;
    auto res = std::from_chars(part.data(), part.data() + part.size(), out);
    return res.ec == std::errc{} && out >= 0;
}
} // namespace

SemVer SemVer::parse(std::string_view input) noexcept {
    SemVer v{};
    if (!input.empty() && (input.front() == 'v' || input.front() == 'V')) {
        input.remove_prefix(1);
    }
    const auto d1 = input.find('.');
    if (d1 == std::string_view::npos) return v;
    const auto d2 = input.find('.', d1 + 1);
    if (d2 == std::string_view::npos) return v;

    const auto p0 = input.substr(0, d1);
    const auto p1 = input.substr(d1 + 1, d2 - d1 - 1);
    auto p2 = input.substr(d2 + 1);
    // Reject prerelease tags (e.g. 1.2.0-beta.1) so automatic updater strictly uses stable releases
    if (p2.find('-') != std::string_view::npos || p2.find('+') != std::string_view::npos) {
        return v;
    }

    if (parsePart(p0, v.major) && parsePart(p1, v.minor) && parsePart(p2, v.patch)) {
        v.valid = true;
    }
    return v;
}

bool SemVer::operator>(const SemVer& other) const noexcept {
    if (major != other.major) return major > other.major;
    if (minor != other.minor) return minor > other.minor;
    return patch > other.patch;
}

bool SemVer::operator==(const SemVer& other) const noexcept {
    return major == other.major && minor == other.minor && patch == other.patch;
}

} // namespace scamscaler::updater
