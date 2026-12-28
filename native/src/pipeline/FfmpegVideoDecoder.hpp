#pragma once
#include <QImage>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace scamscaler::pipeline {

/**
 * Hardware-accelerated H.264 / HEVC decoder powered by FFmpeg (libavcodec + D3D11VA).
 * Enabled automatically when FFmpeg is found at build time (SCAMSCALER_HAS_FFMPEG).
 */
class FfmpegVideoDecoder {
public:
    using FrameReadyCallback = std::function<void(QImage)>;

    FfmpegVideoDecoder();
    ~FfmpegVideoDecoder();

    FfmpegVideoDecoder(const FfmpegVideoDecoder&) = delete;
    FfmpegVideoDecoder& operator=(const FfmpegVideoDecoder&) = delete;

    static bool isAvailable() noexcept;

    bool initialize(bool hevc, FrameReadyCallback onFrame);
    bool decodePacket(const std::uint8_t* data, std::size_t size);
    void shutdown();

    bool isHardwareAccelerated() const noexcept { return hwAccelActive_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool hwAccelActive_ = false;
};

} // namespace scamscaler::pipeline
