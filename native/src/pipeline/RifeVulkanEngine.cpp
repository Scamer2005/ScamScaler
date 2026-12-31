#include "pipeline/RifeVulkanEngine.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef SCAMSCALER_HAS_NCNN
#include <net.h>
#include <layer.h>
#if defined(NCNN_VULKAN) && NCNN_VULKAN
#include <gpu.h>
#endif
#endif

namespace scamscaler::pipeline {

namespace {
#ifdef SCAMSCALER_HAS_NCNN
struct FlownetBlobs {
    std::string input0 = "in0";
    std::string input1 = "in1";
    std::string timestep; // Empty if the loaded model does not take a timestep tensor
    std::string output = "out0";
};

// Inspects the ncnn .param graph file so rife-v4.6 (in0/in1/in2/out0),
// older v2/v3 models (input0/input1/output), and custom exports all work automatically.
FlownetBlobs discoverFlownetBlobs(const std::string& paramPath) {
    FlownetBlobs blobs{};
    std::ifstream in(paramPath);
    if (!in.is_open()) return blobs;

    std::vector<std::string> inputs;
    std::string lastTop;
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        if (lineNo <= 2 || line.empty()) continue;
        std::istringstream iss(line);
        std::string layerType, layerName;
        int bottomCount = 0, topCount = 0;
        if (!(iss >> layerType >> layerName >> bottomCount >> topCount)) continue;
        std::string tok;
        for (int i = 0; i < bottomCount; ++i) {
            if (!(iss >> tok)) break;
        }
        std::string firstTop;
        for (int i = 0; i < topCount; ++i) {
            if (!(iss >> tok)) break;
            if (i == 0) firstTop = tok;
            lastTop = tok;
        }
        if (layerType == "Input" && !firstTop.empty()) {
            inputs.push_back(firstTop);
        }
    }

    if (inputs.size() >= 2) {
        blobs.input0 = inputs[0];
        blobs.input1 = inputs[1];
    }
    if (inputs.size() >= 3) {
        blobs.timestep = inputs[2];
    }
    if (!lastTop.empty()) {
        blobs.output = lastTop;
    }
    return blobs;
}
#endif
} // namespace

struct RifeVulkanEngine::Impl {
    RifeInitOptions options{};
#ifdef SCAMSCALER_HAS_NCNN
#if defined(NCNN_VULKAN) && NCNN_VULKAN
    ncnn::VulkanDevice* vkdev = nullptr;
#endif
    ncnn::Net flownet;
    FlownetBlobs blobs{};
#endif
};

RifeVulkanEngine::RifeVulkanEngine() : impl_(std::make_unique<Impl>()) {}

RifeVulkanEngine::~RifeVulkanEngine() {
    shutdown();
}

bool RifeVulkanEngine::isModuleAvailable() noexcept {
#ifdef SCAMSCALER_HAS_NCNN
    return true;
#else
    return false;
#endif
}

bool RifeVulkanEngine::initialize(const RifeInitOptions& opts) {
    shutdown();
    impl_->options = opts;
#ifdef SCAMSCALER_HAS_NCNN
#if defined(NCNN_VULKAN) && NCNN_VULKAN
    ncnn::create_gpu_instance();
    if (ncnn::get_gpu_count() <= opts.gpuIndex) {
        ncnn::destroy_gpu_instance();
        return false;
    }
    impl_->vkdev = ncnn::get_gpu_device(opts.gpuIndex);
    impl_->flownet.opt.use_vulkan_compute = true;
    impl_->flownet.opt.use_fp16_packed = true;     // Safe & fast on Pascal GTX 1060
    impl_->flownet.opt.use_fp16_storage = true;
    impl_->flownet.opt.use_fp16_arithmetic = false; // GTX 1060 Pascal has weak FP16 ALU (1:64 ratio)
    impl_->flownet.opt.num_threads = opts.numThreads;
    impl_->flownet.set_vulkan_device(impl_->vkdev);
#else
    impl_->flownet.opt.use_vulkan_compute = false;
    impl_->flownet.opt.num_threads = opts.numThreads;
#endif

    const std::string paramPath = opts.modelDir + "/flownet.param";
    const std::string binPath = opts.modelDir + "/flownet.bin";
    if (impl_->flownet.load_param(paramPath.c_str()) != 0 ||
        impl_->flownet.load_model(binPath.c_str()) != 0) {
        shutdown();
        return false;
    }
    impl_->blobs = discoverFlownetBlobs(paramPath);
    ready_ = true;
    return true;
#else
    ready_ = false;
    return false;
#endif
}

bool RifeVulkanEngine::interpolateRgb(const std::uint8_t* frame0,
                                      const std::uint8_t* frame1,
                                      std::uint8_t* outMidFrame,
                                      int width,
                                      int height,
                                      float timestep) {
    if (!ready_ || !frame0 || !frame1 || !outMidFrame || width <= 0 || height <= 0) {
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
#ifdef SCAMSCALER_HAS_NCNN
    // RIFE v4.x requires spatial dimensions divisible by 32 (64 in UHD mode).
    const int align = impl_->options.uhdMode ? 64 : 32;
    const int padW = ((width + align - 1) / align) * align;
    const int padH = ((height + align - 1) / align) * align;

    ncnn::Mat in0 = ncnn::Mat::from_pixels(frame0, ncnn::Mat::PIXEL_RGB, width, height);
    ncnn::Mat in1 = ncnn::Mat::from_pixels(frame1, ncnn::Mat::PIXEL_RGB, width, height);

    const float norm[3] = { 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f };
    in0.substract_mean_normalize(nullptr, norm);
    in1.substract_mean_normalize(nullptr, norm);

    ncnn::Mat in0Pad, in1Pad;
    ncnn::copy_make_border(in0, in0Pad, 0, padH - height, 0, padW - width, ncnn::BORDER_REPLICATE, 0.f);
    ncnn::copy_make_border(in1, in1Pad, 0, padH - height, 0, padW - width, ncnn::BORDER_REPLICATE, 0.f);

    ncnn::Extractor ex = impl_->flownet.create_extractor();
    ex.input(impl_->blobs.input0.c_str(), in0Pad);
    ex.input(impl_->blobs.input1.c_str(), in1Pad);

    if (!impl_->blobs.timestep.empty()) {
        ncnn::Mat ts(padW, padH, 1);
        ts.fill(std::clamp(timestep, 0.0f, 1.0f));
        ex.input(impl_->blobs.timestep.c_str(), ts);
    }

    ncnn::Mat out;
    if (ex.extract(impl_->blobs.output.c_str(), out) != 0 || out.empty()) {
        return false;
    }

    const float denorm[3] = { 255.0f, 255.0f, 255.0f };
    out.substract_mean_normalize(nullptr, denorm);

    // Crop away padding back to exact input dimensions
    ncnn::Mat cropped;
    ncnn::copy_cut_border(out, cropped, 0, std::max(0, out.h - height), 0, std::max(0, out.w - width));
    cropped.to_pixels(outMidFrame, ncnn::Mat::PIXEL_RGB);
#else
    (void)frame0;
    (void)frame1;
    (void)outMidFrame;
    (void)width;
    (void)height;
    (void)timestep;
    return false;
#endif
    const auto t1 = std::chrono::steady_clock::now();
    lastInferenceMs_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return true;
}

void RifeVulkanEngine::shutdown() {
#ifdef SCAMSCALER_HAS_NCNN
    if (impl_) {
        impl_->flownet.clear();
#if defined(NCNN_VULKAN) && NCNN_VULKAN
        if (impl_->vkdev) {
            impl_->vkdev = nullptr;
            ncnn::destroy_gpu_instance();
        }
#endif
    }
#endif
    ready_ = false;
}

} // namespace scamscaler::pipeline
