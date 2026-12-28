#include "pipeline/DuplicateFrameDetector.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace scamscaler::pipeline {

DuplicateDecision DuplicateFrameDetector::evaluate(
    std::span<const std::uint8_t> prevLuma,
    std::span<const std::uint8_t> currLuma,
    const DuplicateConfig& config) noexcept {
    DuplicateDecision decision{};
    if (!config.enabled || prevLuma.empty() || prevLuma.size() != currLuma.size()) {
        return decision;
    }

    std::uint64_t sad = 0;
    for (std::size_t i = 0; i < prevLuma.size(); ++i) {
        sad += static_cast<std::uint64_t>(std::abs(static_cast<int>(currLuma[i]) - static_cast<int>(prevLuma[i])));
    }

    const double mad = static_cast<double>(sad) / static_cast<double>(prevLuma.size());
    decision.meanAbsDiff = mad;
    decision.isDuplicate = mad <= config.madThreshold;

    if (config.auto60To30Cadence) {
        if (decision.isDuplicate) {
            ++duplicateStreak_;
            uniqueStreak_ = 0;
            if (duplicateStreak_ >= config.consecutiveHitsFor30) {
                locked30HzCadence_ = true;
            }
        } else {
            ++uniqueStreak_;
            if (uniqueStreak_ >= 6) {
                // Sustained unique motion: return immediately to native 60 FPS pass-through.
                locked30HzCadence_ = false;
                duplicateStreak_ = 0;
            }
        }
        decision.detected30FpsIn60Hz = locked30HzCadence_;
    }

    return decision;
}

void DuplicateFrameDetector::reset() noexcept {
    duplicateStreak_ = 0;
    uniqueStreak_ = 0;
    locked30HzCadence_ = false;
}

} // namespace scamscaler::pipeline
