#pragma once
#include <string_view>

namespace scamscaler::updater {

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool valid = false;

    static SemVer parse(std::string_view input) noexcept;
    bool operator>(const SemVer& other) const noexcept;
    bool operator==(const SemVer& other) const noexcept;
};

} // namespace scamscaler::updater
