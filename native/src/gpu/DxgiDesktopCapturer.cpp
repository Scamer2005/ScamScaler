#include "gpu/DxgiDesktopCapturer.hpp"

namespace scamscaler::gpu {

DxgiDesktopCapturer::~DxgiDesktopCapturer() {
    release();
}

#ifdef _WIN32
bool DxgiDesktopCapturer::initialize(ID3D11Device* device) {
    release();
    if (!device) return false;
    device_ = device;
    device_->GetImmediateContext(&context_);
    if (!context_) return false;

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    if (FAILED(device_->QueryInterface(IID_PPV_ARGS(&dxgiDevice)))) return false;

    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    if (FAILED(dxgiDevice->GetAdapter(&adapter))) return false;

    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    if (FAILED(adapter->EnumOutputs(0, &output))) return false;

    Microsoft::WRL::ComPtr<IDXGIOutput1> output1;
    if (FAILED(output.As(&output1))) return false;

    if (FAILED(output1->DuplicateOutput(device_, &duplication_))) {
        duplication_.Reset();
        return false;
    }
    return true;
}

void DxgiDesktopCapturer::release() {
    releaseFrame();
    cachedTex_.Reset();
    duplication_.Reset();
    context_.Reset();
    device_ = nullptr;
    cachedW_ = 0;
    cachedH_ = 0;
    cachedFmt_ = DXGI_FORMAT_UNKNOWN;
}

CaptureResult DxgiDesktopCapturer::acquireFrame(UINT timeoutMs,
                                                Microsoft::WRL::ComPtr<ID3D11Texture2D>& outFrame,
                                                UINT& outW,
                                                UINT& outH) {
    if (!duplication_ || !device_ || !context_) return CaptureResult::Unavailable;
    releaseFrame();

    DXGI_OUTDUPL_FRAME_INFO info{};
    Microsoft::WRL::ComPtr<IDXGIResource> desktopRes;
    const HRESULT hr = duplication_->AcquireNextFrame(timeoutMs, &info, &desktopRes);

    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        return CaptureResult::NoChange;
    }
    if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL) {
        return CaptureResult::NeedReinit;
    }
    if (FAILED(hr) || !desktopRes) {
        return CaptureResult::Unavailable;
    }

    frameAcquired_ = true;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> srcTex;
    if (FAILED(desktopRes.As(&srcTex))) {
        releaseFrame();
        return CaptureResult::Unavailable;
    }

    D3D11_TEXTURE2D_DESC desc{};
    srcTex->GetDesc(&desc);
    if (!cachedTex_ || cachedW_ != desc.Width || cachedH_ != desc.Height || cachedFmt_ != desc.Format) {
        D3D11_TEXTURE2D_DESC copyDesc{};
        copyDesc.Width = desc.Width;
        copyDesc.Height = desc.Height;
        copyDesc.MipLevels = 1;
        copyDesc.ArraySize = 1;
        copyDesc.Format = desc.Format;
        copyDesc.SampleDesc.Count = 1;
        copyDesc.Usage = D3D11_USAGE_DEFAULT;
        copyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device_->CreateTexture2D(&copyDesc, nullptr, &cachedTex_))) {
            releaseFrame();
            return CaptureResult::Unavailable;
        }
        cachedW_ = desc.Width;
        cachedH_ = desc.Height;
        cachedFmt_ = desc.Format;
    }

    // GPU-only copy so DXGI can release its swapchain surface immediately
    context_->CopyResource(cachedTex_.Get(), srcTex.Get());
    releaseFrame();

    outFrame = cachedTex_;
    outW = cachedW_;
    outH = cachedH_;
    return CaptureResult::NewFrame;
}

void DxgiDesktopCapturer::releaseFrame() {
    if (frameAcquired_ && duplication_) {
        duplication_->ReleaseFrame();
        frameAcquired_ = false;
    }
}
#endif

} // namespace scamscaler::gpu
