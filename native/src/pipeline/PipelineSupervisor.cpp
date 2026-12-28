#include "pipeline/PipelineSupervisor.hpp"

namespace scamscaler::pipeline {

FallbackDecision PipelineSupervisor::evaluateFrameBudget(
    double smoothedFrameTimeMs,
    int currentVramUsageMb,
    const PipelineRuntimeConfig& cfg) noexcept {
    FallbackDecision d{};
    d.nextConfig = cfg;

    const double budgetMs = 1000.0 / static_cast<double>(cfg.targetOutputFps > 0 ? cfg.targetOutputFps : 60);
    const bool timeOverload = smoothedFrameTimeMs > budgetMs * 1.08;
    const bool vramOverload = currentVramUsageMb > static_cast<int>(cfg.vramLimitMb * 0.94);

    if (!timeOverload && !vramOverload) {
        overloadTicks_ = 0;
        return d;
    }

    ++overloadTicks_;
    if (overloadTicks_ < 15 && !vramOverload) {
        return d; // Brief spike tolerance
    }

    overloadTicks_ = 0;
    d.downgraded = true;

    // 1. Disable optional neural enhancement first
    if (d.nextConfig.neuralEnhanceEnabled) {
        d.nextConfig.neuralEnhanceEnabled = false;
        d.reason = "Neuronales Enhancement deaktiviert, um GTX-1060-Frame-Budget zu halten.";
        return d;
    }
    // 2. Step down RIFE model to lighter variant
    if (d.nextConfig.model != RifeModelTier::V4_6_Lite) {
        d.nextConfig.model = RifeModelTier::V4_6_Lite;
        d.reason = "RIFE-Modell auf v4.6-lite gewechselt (geringerer Vulkan-Overhead).";
        return d;
    }
    // 3. Lower internal interpolation resolution
    if (d.nextConfig.internalHeight > 720) {
        d.nextConfig.internalHeight = 720;
        d.reason = "Interne Interpolationsauflösung auf 720p reduziert.";
        return d;
    }
    if (d.nextConfig.internalHeight > 540) {
        d.nextConfig.internalHeight = 540;
        d.reason = "Interne Interpolationsauflösung auf 540p reduziert (GTX 1060 3 GB Schutz).";
        return d;
    }
    // 4. Last resort: disable interpolation to keep responsive native frames
    d.nextConfig.interpolationMultiplier = 1;
    d.reason = "Frame Generation pausiert, um Eingabelatenz und Frame-Pacing stabil zu halten.";
    return d;
}

} // namespace scamscaler::pipeline
