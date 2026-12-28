#include "pipeline/RifeVulkanEngine.hpp"
#include <chrono>
#include <cstring>

#ifdef SCAMSCALER_HAS_NCNN
#include <net.h>
#include <gpu.h>
#endif

namespace scamscaler::pipeline {

struct RifeVulkanEngine::Impl {
    RifeInitOptions options{};
#ifdef SCAMSCALER_HAS_NCNN
    ncnn::VulkanDevice* vkdev = nullptr;
    ncnn::Net flownet;
#endif
};

RifeVulkanEngine::RifeVulkanEngine() : impl_(std::make_unique<Impl>()) {}

RifeVulkanEngine::~RifeVulkanEngine() {
    shutdown();
}

bool RifeVulkanEngine::initialize(const RifeInitOptions& opts) {
    shutdown();
    impl_->options = opts;
#ifdef SCAMSCALER_HAS_NCNN
    ncnn::create_gpu_instance();
    if (ncnn::get_gpu_count() <= opts.gpuIndex) {
        ncnn::destroy_gpu_instance();
        return false;
    }
    impl_->vkdev = ncnn::get_gpu_device(opts.gpuIndex);
    impl_->flownet.opt.use_vulkan_compute = true;
    impl_->flownet.opt.use_fp16_packed = true;   // Safe & fast on Pascal GTX 1060
    impl_->flownet.opt.use_fp16_storage = true;
    impl_->flownet.opt.use_fp16_arithmetic = false; // GTX 1060 Pascal has weak FP16 ALU (1:64 ratio)
    impl_->flownet.opt.num_threads = opts.numThreads;
    impl_->flownet.set_vulkan_device(impl_->vkdev);

    const std::string paramPath = opts.modelDir + "/flownet.param";
    const std::string binPath = opts.modelDir + "/flownet.bin";
    if (impl_->flownet.load_param(paramPath.c_str()) != 0 ||
        impl_->flownet.load_model(binPath.c_str()) != 0) {
        shutdown();
        return false;
    }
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
                                      float /*timestep*/) {
    if (!ready_ || !frame0 || !frame1 || !outMidFrame || width <= 0 || height <= 0) {
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
#ifdef SCAMSCALER_HAS_NCNN
    ncnn::Mat in0 = ncnn::Mat::from_pixels(frame0, ncnn::Mat::PIXEL_RGB, width, height);
    ncnn::Mat in1 = ncnn::Mat::from_pixels(frame1, ncnn::Mat::PIXEL_RGB, width, height);
    ncnn::Extractor ex = impl_->flownet.create_extractor();
    ex.set_vulkan_compute(true);
    ex.input("input0", in0);
    ex.input("input1", in1);
    ncnn::Mat out;
    if (ex.extract("output", out) != 0) {
        return false;
    }
    out.to_pixels(outMidFrame, ncnn::Mat::PIXEL_RGB);
#else
    (void)frame0;
    (void)frame1;
    (void)outMidFrame;
    (void)width;
    (void)height;
    return false;
#endif
    const auto t1 = std::chrono::steady_clock::now();
    lastInferenceMs_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return true;
}

void RifeVulkanEngine::shutdown() {
#ifdef SCAMSCALER_HAS_NCNN
    if (impl_ && impl_->vkdev) {
        impl_->flownet.clear();
        impl_->vkdev = nullptr;
        ncnn::destroy_gpu_instance();
    }
#endif
    ready_ = false;
}

} // namespace scamscaler::pipeline
