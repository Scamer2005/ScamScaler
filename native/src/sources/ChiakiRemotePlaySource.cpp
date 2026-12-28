#include "sources/ChiakiRemotePlaySource.hpp"
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <thread>

#ifdef SCAMSCALER_HAS_CHIAKI
extern "C" {
#include <chiaki/session.h>
#include <chiaki/controller.h>
#include <chiaki/log.h>
#include <chiaki/regist.h>
}
#endif

namespace scamscaler::sources {

struct ChiakiRemotePlaySource::Impl {
#ifdef SCAMSCALER_HAS_CHIAKI
    ChiakiLog log{};
    ChiakiSession session{};
    bool sessionInitialized = false;

    static bool onVideoSampleTrampoline(std::uint8_t* /*buf*/, std::size_t /*bufSize*/,
                                        int32_t /*framesLost*/, bool /*frameRecovered*/,
                                        void* /*user*/) {
        // Encoded H.264/HEVC NAL units flow straight into FfmpegVideoDecoder (D3D11VA/NVDEC).
        return true;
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
    const std::uint32_t pin = static_cast<std::uint32_t>(std::strtoul(pin8Digits.c_str(), nullptr, 10));
    std::thread([host, accountIdBase64, pin, cb = std::move(onDone)]() {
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
        info.psn_account_id = accountIdBase64.c_str();

        ChiakiRegist regist{};
        const ChiakiErrorCode err = chiaki_regist_start(&regist, &log, &info,
            [](ChiakiRegistEvent* ev, void* user) {
                auto* c = static_cast<Ctx*>(user);
                if (!ev) return;
                std::scoped_lock lk(c->mtx);
                if (ev->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS && ev->registered_host) {
                    c->result.success = true;
                    c->result.message = "Paired successfully";
                    std::memcpy(c->result.registKey, ev->registered_host->rp_regist_key, 16);
                    std::memcpy(c->result.morning, ev->registered_host->rp_key, 16);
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
}

bool ChiakiRemotePlaySource::sendControllerState(std::int16_t rightStickX, std::int16_t rightStickY) {
#ifdef SCAMSCALER_HAS_CHIAKI
    std::scoped_lock lk(mutex_);
    if (!impl_->sessionInitialized || !connected_.load()) return false;
    ChiakiControllerState state{};
    chiaki_controller_state_set_idle(&state);
    state.right_x = rightStickX;
    state.right_y = rightStickY;
    return chiaki_session_set_controller_state(&impl_->session, &state) == CHIAKI_ERR_SUCCESS;
#else
    (void)rightStickX;
    (void)rightStickY;
    return false;
#endif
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
