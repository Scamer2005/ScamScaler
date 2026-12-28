#pragma once
#include <cstdint>
#include <span>

namespace scamscaler::pipeline {

struct DuplicateConfig {
    bool enabled = true;
    bool auto60To30Cadence = true;
    double madThreshold = 1.6;      // Mean absolute luma diff (0-255 scale)
    int consecutiveHitsFor30 = 4;   // Hysteresis so real 60 FPS gameplay isn't clipped
};

struct DuplicateDecision {
    bool isDuplicate = false;
    bool detected30FpsIn60Hz = false;
    double meanAbsDiff = 0.0;
};

class DuplicateFrameDetector {
public:
    DuplicateDecision evaluate(std::span<const std::uint8_t> prevLuma,
                               std::span<const std::uint8_t> currLuma,
                               const DuplicateConfig& config) noexcept;

    void reset() noexcept;

private:
    int duplicateStreak_ = 0;
    int uniqueStreak_ = 0;
    bool locked30HzCadence_ = false;
};

} // namespace scamscaler::pipeline
