#pragma once
#include <cstdint>
#include <string>

namespace scamscaler::gpu {

enum class HardwarePreset {
    Gtx1060_3GB,
    Gtx1060_6GB,
    GenericPascalOrHigher,
    SoftwareFallback
};

struct GpuInfo {
    std::string adapterName;
    std::uint32_t vendorId = 0;
    std::uint32_t deviceId = 0;
    std::uint64_t dedicatedVramMb = 0;
    std::uint64_t availableVramMb = 0;
    bool supportsNvdec = false;
    bool supportsVulkan = false;
    bool hasTensorCores = false;
    bool isGtx1060 = false;
    HardwarePreset recommendedPreset = HardwarePreset::GenericPascalOrHigher;
};

class GpuCapabilities {
public:
    static GpuInfo detectPrimaryAdapter();
    static std::string presetLabel(HardwarePreset preset);
};

} // namespace scamscaler::gpu
