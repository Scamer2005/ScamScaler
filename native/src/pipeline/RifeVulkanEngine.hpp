#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace scamscaler::pipeline {

struct RifeInitOptions {
    int gpuIndex = 0;
    std::string modelDir = "models/rife-v4.6";
    int internalWidth = 1280;
    int internalHeight = 720;
    bool uhdMode = false;
    bool ttaMode = false; // Disabled by default on GTX 1060 (4x slower)
    int numThreads = 2;
};

/**
 * Persistent Vulkan ncnn inference engine wrapping nihui/rife-ncnn-vulkan.
 * Auto-discovers input/output blob names from flownet.param (works with rife-v4.6 and earlier).
 * Loads network weights ONCE at startup/profile change — NEVER spawns CLI per frame.
 */
class RifeVulkanEngine {
public:
    RifeVulkanEngine();
    ~RifeVulkanEngine();

    static bool isModuleAvailable() noexcept;

    bool initialize(const RifeInitOptions& opts);
    bool interpolateRgb(const std::uint8_t* frame0,
                        const std::uint8_t* frame1,
                        std::uint8_t* outMidFrame,
                        int width,
                        int height,
                        float timestep = 0.5f);
    void shutdown();
    bool isReady() const noexcept { return ready_; }
    double lastInferenceMs() const noexcept { return lastInferenceMs_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool ready_ = false;
    double lastInferenceMs_ = 0.0;
};

} // namespace scamscaler::pipeline
