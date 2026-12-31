#pragma once
#include "sources/VideoSource.hpp"
#include "input/Ps5InputMapper.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace scamscaler::sources {

struct Ps5PairingResult {
    bool success = false;
    std::string message;
    std::uint8_t registKey[16]{};
    std::uint8_t morning[16]{};
};

/**
 * Wraps upstream chiaki-ng (libchiaki, AGPL-3.0) for real PlayStation 5 Remote Play.
 * Uses the upstream C API directly for pairing (PIN registration), H.264/HEVC video packet
 * delivery to FfmpegVideoDecoder, and full DualSense controller state return channel.
 * Fetch upstream source via: native/scripts/fetch-third-party.ps1
 */
class ChiakiRemotePlaySource final : public IVideoSource {
public:
    using PairingCallback = std::function<void(Ps5PairingResult)>;
    // Returns true if the packet was accepted by the decoder; false requests a fresh IDR keyframe from PS5.
    using VideoPacketCallback = std::function<bool(const std::uint8_t* data, std::size_t size)>;

    ChiakiRemotePlaySource();
    ~ChiakiRemotePlaySource() override;

    static bool isModuleAvailable() noexcept;

    SourceKind kind() const noexcept override { return SourceKind::Ps5RemotePlay; }

    bool pairAsync(const std::string& host,
                   const std::string& accountIdBase64,
                   const std::string& pin8Digits,
                   PairingCallback onDone);

    bool configure(const std::string& host,
                   const std::uint8_t registKey[16],
                   const std::uint8_t morning[16],
                   std::uint32_t width = 1920,
                   std::uint32_t height = 1080,
                   std::uint32_t fps = 60,
                   std::uint32_t bitrate = 15000);

    bool start(FrameCallback onFrame) override;
    bool startStream(VideoPacketCallback onVideoPacket);
    void stop() override;

    // Sends full DualSense state (sticks, L2/R2 triggers, all buttons) directly over Remote Play.
    bool sendFullControllerState(const input::Ps5ControllerState& state);
    // Convenience wrapper for right-stick-only updates.
    bool sendControllerState(std::int16_t rightStickX, std::int16_t rightStickY);

    bool isConnected() const noexcept { return connected_.load(); }
    SourceStatus status() const override;

private:
    struct Impl;
    Impl* impl_ = nullptr;

    bool startInternal();
    void stopLocked();

    mutable std::mutex mutex_;
    FrameCallback callback_;
    VideoPacketCallback videoPacketCb_;
    std::string host_;
    std::uint8_t registKey_[16]{};
    std::uint8_t morning_[16]{};
    std::uint32_t width_ = 1920;
    std::uint32_t height_ = 1080;
    std::uint32_t fps_ = 60;
    std::uint32_t bitrate_ = 15000;
    bool configured_ = false;
    std::atomic<bool> connected_{false};
};

} // namespace scamscaler::sources
