#pragma once
#include <QImage>
#include <QString>
#include "pipeline/ColorGradingMath.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#endif

namespace scamscaler::gpu {

struct GpuProcessParams {
    int targetMaxW = 1920;
    int targetMaxH = 1080;
    bool splitCompare = false;
    double splitPos = 0.5;
    double sharpness = 0.35;
    QString upscalerMode = QStringLiteral("sharp"); // "off", "sharp", "crisp", "soft"
    pipeline::ColorGradingParams color{};
};

/**
 * Hardware-accelerated Direct3D 11 compute pipeline running:
 *  - shaders/color_grade.hlsl (full exact GPU color grading + ACES Filmic)
 *  - shaders/fsr1_rcas.hlsl   (adaptive RCAS sharpening / soft scaling)
 * Runs on NVIDIA Pascal (GTX 1060) SM 5.0 with zero Tensor Core requirements.
 */
class D3D11VideoProcessor {
public:
    D3D11VideoProcessor() = default;
    ~D3D11VideoProcessor();

    D3D11VideoProcessor(const D3D11VideoProcessor&) = delete;
    D3D11VideoProcessor& operator=(const D3D11VideoProcessor&) = delete;

#ifdef _WIN32
    bool initialize();
    void shutdown();
    bool isReady() const { return ready_; }
    ID3D11Device* device() const { return device_.Get(); }

    // Processes a GPU texture (e.g. from DXGI Desktop Duplication) and returns BGRA QImage.
    QImage processGpuTexture(ID3D11Texture2D* srcTex, UINT srcW, UINT srcH, const GpuProcessParams& p);

    // Uploads a CPU QImage (e.g. from Qt Multimedia QCamera / HDMI capture card), runs GPU shaders, returns result.
    QImage processCpuImage(const QImage& srcImg, const GpuProcessParams& p);

private:
    bool compileShaders();
    bool ensureTargets(UINT dstW, UINT dstH);
    bool ensureUploadTex(UINT srcW, UINT srcH);
    QImage runComputeAndReadback(ID3D11Texture2D* srcTex, UINT srcW, UINT srcH, const GpuProcessParams& p);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> colorShader_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> rcasShader_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> scaleShader_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> linearSampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> colorCB_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> rcasCB_;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> uploadTex_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> scaledTex_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gradedTex_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> finalTex_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> stagingTex_;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> scaledSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> scaledUav_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> gradedSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> gradedUav_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> finalUav_;

    UINT uploadW_ = 0, uploadH_ = 0;
    UINT targetW_ = 0, targetH_ = 0;
    bool ready_ = false;
#else
    bool initialize() { return false; }
    void shutdown() {}
    bool isReady() const { return false; }
#endif
};

} // namespace scamscaler::gpu
