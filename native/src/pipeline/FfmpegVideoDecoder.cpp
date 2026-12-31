#include "pipeline/FfmpegVideoDecoder.hpp"

#ifdef SCAMSCALER_HAS_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#endif

namespace scamscaler::pipeline {

struct FfmpegVideoDecoder::Impl {
    FrameReadyCallback callback;
#ifdef SCAMSCALER_HAS_FFMPEG
    const AVCodec* codec = nullptr;
    AVCodecContext* ctx = nullptr;
    AVBufferRef* hwDeviceCtx = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* swFrame = nullptr;
    SwsContext* sws = nullptr;
    int swsW = 0;
    int swsH = 0;
    int swsFmt = -1;
#endif
};

FfmpegVideoDecoder::FfmpegVideoDecoder() : impl_(new Impl()) {}

FfmpegVideoDecoder::~FfmpegVideoDecoder() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool FfmpegVideoDecoder::isAvailable() noexcept {
#ifdef SCAMSCALER_HAS_FFMPEG
    return true;
#else
    return false;
#endif
}

bool FfmpegVideoDecoder::initialize(bool hevc, FrameReadyCallback onFrame) {
    shutdown();
    impl_->callback = std::move(onFrame);
#ifdef SCAMSCALER_HAS_FFMPEG
    const AVCodecID codecId = hevc ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    impl_->codec = avcodec_find_decoder(codecId);
    if (!impl_->codec) return false;

    impl_->ctx = avcodec_alloc_context3(impl_->codec);
    if (!impl_->ctx) return false;

    // Prefer D3D11VA hardware decoding on Windows (works great on NVIDIA Pascal GTX 1060)
#ifdef _WIN32
    if (av_hwdevice_ctx_create(&impl_->hwDeviceCtx, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) >= 0) {
        impl_->ctx->hw_device_ctx = av_buffer_ref(impl_->hwDeviceCtx);
        hwAccelActive_ = true;
    }
#endif

    impl_->ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    impl_->ctx->flags2 |= AV_CODEC_FLAG2_FAST;

    if (avcodec_open2(impl_->ctx, impl_->codec, nullptr) < 0) {
        shutdown();
        return false;
    }

    impl_->pkt = av_packet_alloc();
    impl_->frame = av_frame_alloc();
    impl_->swFrame = av_frame_alloc();
    return impl_->pkt && impl_->frame && impl_->swFrame;
#else
    (void)hevc;
    return false;
#endif
}

bool FfmpegVideoDecoder::decodePacket(const std::uint8_t* data, std::size_t size) {
#ifdef SCAMSCALER_HAS_FFMPEG
    if (!impl_->ctx || !impl_->pkt || !data || size == 0) return false;

    av_packet_unref(impl_->pkt);
    impl_->pkt->data = const_cast<uint8_t*>(data);
    impl_->pkt->size = static_cast<int>(size);

    const int sendRes = avcodec_send_packet(impl_->ctx, impl_->pkt);
    impl_->pkt->data = nullptr;
    impl_->pkt->size = 0;
    if (sendRes < 0) return false;

    bool decodedAny = false;
    while (avcodec_receive_frame(impl_->ctx, impl_->frame) == 0) {
        AVFrame* src = impl_->frame;
        if (hwAccelActive_ && impl_->frame->hw_frames_ctx) {
            av_frame_unref(impl_->swFrame);
            if (av_hwframe_transfer_data(impl_->swFrame, impl_->frame, 0) < 0) {
                av_frame_unref(impl_->frame);
                continue;
            }
            src = impl_->swFrame;
        }

        if (src->width > 0 && src->height > 0 && impl_->callback) {
            if (!impl_->sws || impl_->swsW != src->width || impl_->swsH != src->height || impl_->swsFmt != src->format) {
                if (impl_->sws) sws_freeContext(impl_->sws);
                impl_->sws = sws_getContext(
                    src->width, src->height, static_cast<AVPixelFormat>(src->format),
                    src->width, src->height, AV_PIX_FMT_RGBA,
                    SWS_BILINEAR, nullptr, nullptr, nullptr);
                impl_->swsW = src->width;
                impl_->swsH = src->height;
                impl_->swsFmt = src->format;
            }
            if (impl_->sws) {
                QImage out(src->width, src->height, QImage::Format_RGBX8888);
                uint8_t* dstData[4] = { out.bits(), nullptr, nullptr, nullptr };
                int dstStride[4] = { static_cast<int>(out.bytesPerLine()), 0, 0, 0 };
                sws_scale(impl_->sws, src->data, src->linesize, 0, src->height, dstData, dstStride);
                impl_->callback(std::move(out));
                decodedAny = true;
            }
        }
        av_frame_unref(impl_->frame);
    }
    return decodedAny;
#else
    (void)data;
    (void)size;
    return false;
#endif
}

void FfmpegVideoDecoder::shutdown() {
#ifdef SCAMSCALER_HAS_FFMPEG
    if (impl_->sws) { sws_freeContext(impl_->sws); impl_->sws = nullptr; }
    if (impl_->swFrame) av_frame_free(&impl_->swFrame);
    if (impl_->frame) av_frame_free(&impl_->frame);
    if (impl_->pkt) av_packet_free(&impl_->pkt);
    if (impl_->ctx) avcodec_free_context(&impl_->ctx);
    if (impl_->hwDeviceCtx) av_buffer_unref(&impl_->hwDeviceCtx);
    impl_->swsW = impl_->swsH = 0;
    impl_->swsFmt = -1;
#endif
    hwAccelActive_ = false;
}

} // namespace scamscaler::pipeline
