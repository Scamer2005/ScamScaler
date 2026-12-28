#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace scamscaler::sources {

enum class SourceKind {
    Ps5RemotePlay,
    CaptureCard,
    LocalDesktopOrWindow
};

struct FramePacket {
    std::uint64_t timestampUs = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool isGpuTextureHandle = false;
    void* gpuSharedHandle = nullptr;     // D3D11/Vulkan shareable NT handle when zero-copy is available
    const std::uint8_t* cpuPixels = nullptr; // Fallback single-upload buffer
};

struct SourceStatus {
    bool connected = false;
    std::string label;
    double nativeFps = 0.0;
    double bitrateMbps = 0.0;
    bool hasControllerReturnPath = false;
};

using FrameCallback = std::function<void(const FramePacket&)>;

/**
 * Unified interface shared by chiaki-ng Remote Play, Windows Media Foundation capture cards,
 * and Windows Graphics Capture (WGC) desktop/window capture.
 */
class IVideoSource {
public:
    virtual ~IVideoSource() = default;
    virtual SourceKind kind() const noexcept = 0;
    virtual bool start(FrameCallback onFrame) = 0;
    virtual void stop() = 0;
    virtual SourceStatus status() const = 0;
};

} // namespace scamscaler::sources
