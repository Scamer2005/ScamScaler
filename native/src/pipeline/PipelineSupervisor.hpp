#pragma once
#include <string>

namespace scamscaler::pipeline {

enum class RifeModelTier {
    V4_6_Lite,
    V4_6,
    V4_15_Lite,
};

struct PipelineRuntimeConfig {
    int internalHeight = 720;       // 540, 720, 900, 1080
    RifeModelTier model = RifeModelTier::V4_6_Lite;
    bool neuralEnhanceEnabled = false;
    int interpolationMultiplier = 2; // 1 (Off), 2 (30->60)
    int targetOutputFps = 60;
    int vramLimitMb = 2600;         // Safe default for GTX 1060 3 GB
};

struct FallbackDecision {
    bool downgraded = false;
    std::string reason;
    PipelineRuntimeConfig nextConfig;
};

/**
 * Adaptive performance supervisor that prevents queue build-up on GTX 1060
 * by stepping down resolution, model, or optional enhancements before stuttering occurs.
 */
class PipelineSupervisor {
public:
    FallbackDecision evaluateFrameBudget(double smoothedFrameTimeMs,
                                         int currentVramUsageMb,
                                         const PipelineRuntimeConfig& cfg) noexcept;

private:
    int overloadTicks_ = 0;
};

} // namespace scamscaler::pipeline
