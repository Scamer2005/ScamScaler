#include "sources/ChiakiRemotePlaySource.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#ifdef SCAMSCALER_HAS_CHIAKI
extern "C" {
#include <chiaki/session.h>
#include <chiaki/controller.h>
#include <chiaki/log.h>
#include <chiaki/regist.h>
}
#endif

namespace scamscaler::sources {

#ifdef SCAMSCALER_HAS_CHIAKI
namespace {
int base64CharValue(char c) noexcept {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return 26 + (c - 'a');
    if (c >= '0' && c <= '9') return 52 + (c - '0');
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool decodeBase64Bytes(const std::string& input, std::vector<std::uint8_t>& out) {
    out.clear();
    std::string clean;
    clean.reserve(input.size());
    for (char c : input) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        clean.push_back(c);
    }
    if (clean.empty() || (clean.size() % 4) != 0) return false;
    out.reserve((clean.size() / 4) * 3);
    for (std::size_t i = 0; i < clean.size(); i += 4) {
        const char c0 = clean[i];
        const char c1 = clean[i + 1];
        const char c2 = clean[i + 2];
        const char c3 = clean[i + 3];
        const int v0 = base64CharValue(c0);
        const int v1 = base64CharValue(c1);
        if (v0 < 0 || v1 < 0) return false;

        const bool pad2 = (c2 == '=');
        const bool pad3 = (c3 == '=');
        if (pad2 && !pad3) return false;
        if ((pad2 || pad3) && (i + 4 < clean.size())) return false;

        const int v2 = pad2 ? 0 : base64CharValue(c2);
        const int v3 = pad3 ? 0 : base64CharValue(c3);
        if (v2 < 0 || v3 < 0) return false;

        const std::uint32_t triple = (static_cast<std::uint32_t>(v0) << 18)
                                   | (static_cast<std::uint32_t>(v1) << 12)
                                   | (static_cast<std::uint32_t>(v2) << 6)
                                   | static_cast<std::uint32_t>(v3);
        out.push_back(static_cast<std::uint8_t>((triple >> 16) & 0xFFu));
        if (!pad2) out.push_back(static_cast<std::uint8_t>((triple >> 8) & 0xFFu));
        if (!pad3) out.push_back(static_cast<std::uint8_t>(triple & 0xFFu));
    }
    return true;
}
} // namespace
#endif

struct ChiakiRemotePlaySource::Impl {
#ifdef SCAMSCALER_HAS_CHIAKI
    ChiakiLog log{};
    ChiakiSession session{};
    bool sessionInitialized = false;

    static bool onVideoSampleTrampoline(std::uint8_t* buf, std::size_t bufSize,
                                        int32_t /*framesLost*/, bool /*frameRecovered*/,
                                        void* user) {
        auto* self = static_cast<ChiakiRemotePlaySource*>(user);
        if (!self || !buf || bufSize == 0) {
            return true;
        }
        VideoPacketCallback cb;
        {
            std::scoped_lock lk(self->mutex_);
            cb = self->videoPacketCb_;
        }
        if (!cb) {
            return true;
        }
        return cb(buf, bufSize);
    }

    static std::uint32_t mapButtonsToChiaki(std::uint32_t mask) noexcept {
        using input::Ps5Button;
        std::uint32_t out = 0;
        const auto has = [mask](Ps5Button b) noexcept {
            return (mask & static_cast<std::uint32_t>(b)) != 0;
        };
        if (has(Ps5Button::Cross))     out |= CHIAKI_CONTROLLER_BUTTON_CROSS;
        if (has(Ps5Button::Circle))    out |= CHIAKI_CONTROLLER_BUTTON_MOON;
        if (has(Ps5Button::Square))    out |= CHIAKI_CONTROLLER_BUTTON_BOX;
        if (has(Ps5Button::Triangle))  out |= CHIAKI_CONTROLLER_BUTTON_PYRAMID;
        if (has(Ps5Button::DpadLeft))  out |= CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT;
        if (has(Ps5Button::DpadRight)) out |= CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT;
        if (has(Ps5Button::DpadUp))    out |= CHIAKI_CONTROLLER_BUTTON_DPAD_UP;
        if (has(Ps5Button::DpadDown))  out |= CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN;
        if (has(Ps5Button::L1))        out |= CHIAKI_CONTROLLER_BUTTON_L1;
        if (has(Ps5Button::R1))        out |= CHIAKI_CONTROLLER_BUTTON_R1;
        if (has(Ps5Button::L3))        out |= CHIAKI_CONTROLLER_BUTTON_L3;
        if (has(Ps5Button::R3))        out |= CHIAKI_CONTROLLER_BUTTON_R3;
        if (has(Ps5Button::Options))   out |= CHIAKI_CONTROLLER_BUTTON_OPTIONS;
        if (has(Ps5Button::Share))     out |= CHIAKI_CONTROLLER_BUTTON_SHARE;
        if (has(Ps5Button::Touchpad))  out |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
        if (has(Ps5Button::Ps))        out |= CHIAKI_CONTROLLER_BUTTON_PS;
        return out;
    }
#endif
};

ChiakiRemotePlaySource::ChiakiRemotePlaySource() : impl_(new Impl()) {}

ChiakiRemotePlaySource::~ChiakiRemotePlaySource() {
    stop();
    delete impl_;
    impl_ = nullptr;
}

bool ChiakiRemotePlaySource::isModuleAvailable() noexcept {
#ifdef SCAMSCALER_HAS_CHIAKI
    return true;
#else
    return false;
#endif
}

bool ChiakiRemotePlaySource::pairAsync(const std::string& host,
                                       const std::string& accountIdBase64,
                                       const std::string& pin8Digits,
                                       PairingCallback onDone) {
    if (!onDone) return false;
#ifdef SCAMSCALER_HAS_CHIAKI
    if (host.empty() || accountIdBase64.empty() || pin8Digits.size() != 8) {
        Ps5PairingResult r{};
        r.success = false;
        r.message = "Please enter PS5 IP, account ID, and 8-digit PIN.";
        onDone(std::move(r));
        return false;
    }
    std::vector<std::uint8_t> decodedAccountId;
    if (!decodeBase64Bytes(accountIdBase64, decodedAccountId) || decodedAccountId.size() != CHIAKI_PSN_ACCOUNT_ID_SIZE) {
        Ps5PairingResult r{};
        r.success = false;
        r.message = "Invalid PSN Account ID — expected 8 bytes encoded as Base64.";
        onDone(std::move(r));
        return false;
    }
    std::array<std::uint8_t, CHIAKI_PSN_ACCOUNT_ID_SIZE> accountIdBytes{};
    std::memcpy(accountIdBytes.data(), decodedAccountId.data(), CHIAKI_PSN_ACCOUNT_ID_SIZE);

    const std::uint32_t pin = static_cast<std::uint32_t>(std::strtoul(pin8Digits.c_str(), nullptr, 10));
    std::thread([host, accountIdBytes, pin, cb = std::move(onDone)]() {
        struct Ctx {
            Ps5PairingResult result{};
            bool done = false;
            std::mutex mtx;
            std::condition_variable cv;
        } ctx;

        ChiakiLog log{};
        chiaki_log_init(&log, CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR, nullptr, nullptr);

        ChiakiRegistInfo info{};
        info.target = CHIAKI_TARGET_PS5_1;
        info.host = host.c_str();
        info.broadcast = false;
        info.pin = pin;
        std::memcpy(info.psn_account_id, accountIdBytes.data(), sizeof(info.psn_account_id));

        ChiakiRegist regist{};
        const ChiakiErrorCode err = chiaki_regist_start(&regist, &log, &info,
            [](ChiakiRegistEvent* ev, void* user) {
                auto* c = static_cast<Ctx*>(user);
                if (!ev) return;
                std::scoped_lock lk(c->mtx);
                if (ev->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS && ev->registered_host) {
                    c->result.success = true;
                    c->result.message = "Paired successfully";
                    std::memcpy(c->result.registKey, ev->registered_host->rp_regist_key,
                                std::min(sizeof(c->result.registKey), sizeof(ev->registered_host->rp_regist_key)));
                    std::memcpy(c->result.morning, ev->registered_host->rp_key,
                                std::min(sizeof(c->result.morning), sizeof(ev->registered_host->rp_key)));
                } else {
                    c->result.success = false;
                    c->result.message = "Pairing failed — check PIN and IP.";
                }
                c->done = true;
                c->cv.notify_all();
            }, &ctx);

        if (err != CHIAKI_ERR_SUCCESS) {
            Ps5PairingResult r{};
            r.success = false;
            r.message = "Could not start pairing.";
            cb(std::move(r));
            return;
        }
        {
            std::unique_lock lk(ctx.mtx);
            if (!ctx.cv.wait_for(lk, std::chrono::seconds(15), [&ctx]() { return ctx.done; })) {
                ctx.result.success = false;
                ctx.result.message = "Pairing timed out — check IP and PIN.";
            }
        }
        chiaki_regist_stop(&regist);
        chiaki_regist_fini(&regist);
        cb(std::move(ctx.result));
    }).detach();
    return true;
#else
    (void)host;
    (void)accountIdBase64;
    (void)pin8Digits;
    Ps5PairingResult r{};
    r.success = false;
    r.message = "PS5 module not built yet — run fetch-third-party.ps1 and rebuild.";
    onDone(std::move(r));
    return false;
#endif
}

bool ChiakiRemotePlaySource::configure(const std::string& host,
                                       const std::uint8_t registKey[16],
                                       const std::uint8_t morning[16],
                                       std::uint32_t width,
                                       std::uint32_t height,
                                       std::uint32_t fps,
                                       std::uint32_t bitrate) {
    std::scoped_lock lk(mutex_);
    host_ = host;
    if (registKey) std::memcpy(registKey_, registKey, 16);
    if (morning) std::memcpy(morning_, morning, 16);
    width_ = width;
    height_ = height;
    fps_ = fps;
    bitrate_ = bitrate;
    configured_ = !host_.empty();
    return configured_;
}

bool ChiakiRemotePlaySource::start(FrameCallback onFrame) {
    std::scoped_lock lk(mutex_);
    callback_ = std::move(onFrame);
    videoPacketCb_ = nullptr;
    return startInternal();
}

bool ChiakiRemotePlaySource::startStream(VideoPacketCallback onVideoPacket) {
    std::scoped_lock lk(mutex_);
    callback_ = nullptr;
    videoPacketCb_ = std::move(onVideoPacket);
    return startInternal();
}

bool ChiakiRemotePlaySource::startInternal() {
#ifdef SCAMSCALER_HAS_CHIAKI
    if (!configured_) {
        connected_ = false;
        return false;
    }
    stopLocked();

    ChiakiConnectInfo info{};
    info.ps5 = true;
    info.host = host_.c_str();
    std::memcpy(info.regist_key, registKey_, sizeof(info.regist_key));
    std::memcpy(info.morning, morning_, sizeof(info.morning));
    info.video_profile.width = width_;
    info.video_profile.height = height_;
    info.video_profile.max_fps = fps_;
    info.video_profile.bitrate = bitrate_;
    info.video_profile.codec = CHIAKI_CODEC_H264;

    chiaki_log_init(&impl_->log, CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR, nullptr, nullptr);
    if (chiaki_session_init(&impl_->session, &info, &impl_->log) != CHIAKI_ERR_SUCCESS) {
        connected_ = false;
        return false;
    }
    impl_->sessionInitialized = true;
    chiaki_session_set_video_sample_cb(&impl_->session, &Impl::onVideoSampleTrampoline, this);

    if (chiaki_session_start(&impl_->session) != CHIAKI_ERR_SUCCESS) {
        chiaki_session_fini(&impl_->session);
        impl_->sessionInitialized = false;
        connected_ = false;
        return false;
    }
    connected_ = true;
    return true;
#else
    connected_ = false;
    return false;
#endif
}

void ChiakiRemotePlaySource::stop() {
    std::scoped_lock lk(mutex_);
    stopLocked();
    callback_ = nullptr;
    videoPacketCb_ = nullptr;
}

bool ChiakiRemotePlaySource::sendFullControllerState(const input::Ps5ControllerState& st) {
#ifdef SCAMSCALER_HAS_CHIAKI
    std::scoped_lock lk(mutex_);
    if (!impl_->sessionInitialized || !connected_.load()) return false;
    ChiakiControllerState state{};
    chiaki_controller_state_set_idle(&state);
    state.buttons = Impl::mapButtonsToChiaki(st.buttons);
    state.l2_state = st.l2;
    state.r2_state = st.r2;
    state.left_x = st.leftX;
    state.left_y = st.leftY;
    state.right_x = st.rightX;
    state.right_y = st.rightY;
    return chiaki_session_set_controller_state(&impl_->session, &state) == CHIAKI_ERR_SUCCESS;
#else
    (void)st;
    return false;
#endif
}

bool ChiakiRemotePlaySource::sendControllerState(std::int16_t rightStickX, std::int16_t rightStickY) {
    input::Ps5ControllerState st{};
    st.rightX = rightStickX;
    st.rightY = rightStickY;
    return sendFullControllerState(st);
}

SourceStatus ChiakiRemotePlaySource::status() const {
    SourceStatus s{};
    s.connected = connected_.load();
#ifdef SCAMSCALER_HAS_CHIAKI
    s.label = connected_.load() ? "PS5 connected" : "Waiting for PS5 pairing";
#else
    s.label = "PS5 module not fetched yet";
#endif
    s.hasControllerReturnPath = true;
    return s;
}

void ChiakiRemotePlaySource::stopLocked() {
#ifdef SCAMSCALER_HAS_CHIAKI
    if (impl_->sessionInitialized) {
        chiaki_session_stop(&impl_->session);
        chiaki_session_join(&impl_->session);
        chiaki_session_fini(&impl_->session);
        impl_->sessionInitialized = false;
    }
#endif
    connected_ = false;
}

} // namespace scamscaler::sources
