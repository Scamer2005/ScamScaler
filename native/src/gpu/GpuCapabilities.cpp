#include "gpu/GpuCapabilities.hpp"
#include <algorithm>
#include <cctype>

#ifdef _WIN32
#include <dxgi1_6.h>
#include <wrl/client.h>
#endif

namespace scamscaler::gpu {

namespace {
std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

GpuInfo GpuCapabilities::detectPrimaryAdapter() {
    GpuInfo info{};
#ifdef _WIN32
    Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT idx = 0;
             factory->EnumAdapterByGpuPreference(idx, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)) != DXGI_ERROR_NOT_FOUND;
             ++idx) {
            DXGI_ADAPTER_DESC1 desc{};
            adapter->GetDesc1(&desc);
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

            // Convert UTF-16 description to UTF-8
            int utf8Len = WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nullptr, 0, nullptr, nullptr);
            std::string name(utf8Len > 1 ? utf8Len - 1 : 0, '\0');
            if (utf8Len > 1) {
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name.data(), utf8Len, nullptr, nullptr);
            }

            info.adapterName = name;
            info.vendorId = desc.VendorId;
            info.deviceId = desc.DeviceId;
            info.dedicatedVramMb = desc.DedicatedVideoMemory / (1024ull * 1024ull);

            Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter3;
            if (SUCCEEDED(adapter.As(&adapter3))) {
                DXGI_QUERY_VIDEO_MEMORY_INFO memInfo{};
                if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memInfo))) {
                    const std::uint64_t usedMb = memInfo.CurrentUsage / (1024ull * 1024ull);
                    info.availableVramMb = info.dedicatedVramMb > usedMb ? (info.dedicatedVramMb - usedMb) : 0;
                }
            }

            const std::string lower = toLower(name);
            info.isGtx1060 = lower.find("1060") != std::string::npos;
            info.hasTensorCores = lower.find("rtx") != std::string::npos;
            info.supportsNvdec = (desc.VendorId == 0x10DE); // NVIDIA NVDEC check refined via CUDA/FFmpeg probe
            info.supportsVulkan = true;

            if (info.isGtx1060 && info.dedicatedVramMb < 4200) {
                info.recommendedPreset = HardwarePreset::Gtx1060_3GB;
            } else if (info.isGtx1060) {
                info.recommendedPreset = HardwarePreset::Gtx1060_6GB;
            } else {
                info.recommendedPreset = HardwarePreset::GenericPascalOrHigher;
            }
            return info;
        }
    }
#endif
    info.adapterName = "Kein DXGI-Hardwareadapter erkannt";
    info.recommendedPreset = HardwarePreset::SoftwareFallback;
    return info;
}

std::string GpuCapabilities::presetLabel(HardwarePreset preset) {
    switch (preset) {
        case HardwarePreset::Gtx1060_3GB: return "GTX 1060 3 GB (Strict VRAM Cap)";
        case HardwarePreset::Gtx1060_6GB: return "GTX 1060 6 GB (Balanced Pascal)";
        case HardwarePreset::GenericPascalOrHigher: return "Standard Pascal/Modern GPU";
        case HardwarePreset::SoftwareFallback: return "Software-Fallback";
    }
    return "Unbekannt";
}

} // namespace scamscaler::gpu
