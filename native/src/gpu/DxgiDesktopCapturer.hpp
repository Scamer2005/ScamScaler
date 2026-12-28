#pragma once
#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#endif

namespace scamscaler::gpu {

enum class CaptureResult {
    NewFrame,
    NoChange,
    NeedReinit,
    Unavailable
};

/**
 * Official Microsoft DXGI Desktop Duplication (IDXGIOutputDuplication) capturer.
 * Zero-copy GPU frames with no cursor flicker and near-zero CPU load on Windows 10/11.
 */
class DxgiDesktopCapturer {
public:
    DxgiDesktopCapturer() = default;
    ~DxgiDesktopCapturer();

    DxgiDesktopCapturer(const DxgiDesktopCapturer&) = delete;
    DxgiDesktopCapturer& operator=(const DxgiDesktopCapturer&) = delete;

#ifdef _WIN32
    bool initialize(ID3D11Device* device);
    void release();
    bool isReady() const { return duplication_ != nullptr; }

    // Copies the latest desktop frame into dstTex (GPU-only) when changed.
    // Returns NoChange when the screen is idle so the app uses almost 0% GPU/CPU.
    CaptureResult acquireFrame(UINT timeoutMs, Microsoft::WRL::ComPtr<ID3D11Texture2D>& outFrame, UINT& outW, UINT& outH);
    void releaseFrame();

private:
    ID3D11Device* device_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> duplication_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> cachedTex_;
    UINT cachedW_ = 0;
    UINT cachedH_ = 0;
    DXGI_FORMAT cachedFmt_ = DXGI_FORMAT_UNKNOWN;
    bool frameAcquired_ = false;
#else
    bool isReady() const { return false; }
    void release() {}
#endif
};

} // namespace scamscaler::gpu
