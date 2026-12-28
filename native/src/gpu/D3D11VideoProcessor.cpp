#include "gpu/D3D11VideoProcessor.hpp"
#include <QFile>
#include <QCoreApplication>
#include <QDir>
#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#include <d3dcompiler.h>
#endif

namespace scamscaler::gpu {

D3D11VideoProcessor::~D3D11VideoProcessor() {
    shutdown();
}

#ifdef _WIN32
namespace {

struct alignas(16) ColorGradeCBData {
    float exposureBrightnessContrastGamma[4];
    float satVibTempTint[4];
    float levelsShadowsHighlights[4];
    float rgbGainAndHue[4];
    float wheelLift[4];
    float wheelGamma[4];
    float wheelGain[4];
    float hudExcludeRect[4];
    float options[4];
};

struct alignas(16) RcasCBData {
    float params[4];
};

const char* kBilinearScaleHlsl = R"(
Texture2D<float4> SrcTex : register(t0);
SamplerState LinearClamp : register(s0);
RWTexture2D<float4> DstTex : register(u0);

[numthreads(8, 8, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID) {
    uint w, h;
    DstTex.GetDimensions(w, h);
    if (tid.x >= w || tid.y >= h) return;
    float2 uv = (float2(tid.xy) + 0.5) / float2(w, h);
    DstTex[tid.xy] = float4(SrcTex.SampleLevel(LinearClamp, uv, 0).rgb, 1.0);
}
)";

bool isColorNeutralGpu(const pipeline::ColorGradingParams& p) {
    return std::fabs(p.exposureEv) < 0.005f
        && std::fabs(p.brightness) < 0.005f
        && std::fabs(p.contrast - 1.0f) < 0.005f
        && std::fabs(p.saturation - 1.0f) < 0.005f
        && std::fabs(p.vibrance) < 0.005f
        && std::fabs(p.gamma - 1.0f) < 0.005f
        && std::fabs(p.temperature) < 0.005f
        && std::fabs(p.tint) < 0.005f
        && std::fabs(p.shadows) < 0.005f
        && std::fabs(p.highlights) < 0.005f
        && !p.acesToneMap;
}

QByteArray loadShaderBytes(const QString& fileName) {
    // 1. Try installed disk shader next to ScamScaler.exe
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString diskPath = QDir(appDir).filePath(QStringLiteral("shaders/") + fileName);
    QFile diskFile(diskPath);
    if (diskFile.open(QIODevice::ReadOnly)) {
        return diskFile.readAll();
    }
    // 2. Fallback to embedded Qt resource
    QFile resFile(QStringLiteral(":/qt/qml/ScamScaler/shaders/") + fileName);
    if (resFile.open(QIODevice::ReadOnly)) {
        return resFile.readAll();
    }
    return {};
}

bool compileCS(ID3D11Device* dev, const char* src, SIZE_T len, const char* name, Microsoft::WRL::ComPtr<ID3D11ComputeShader>& outCs) {
    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    Microsoft::WRL::ComPtr<ID3DBlob> err;
    const HRESULT hr = D3DCompile(src, len, name, nullptr, nullptr, "CSMain", "cs_5_0",
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
    if (FAILED(hr) || !blob) return false;
    return SUCCEEDED(dev->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &outCs));
}

} // namespace

bool D3D11VideoProcessor::initialize() {
    shutdown();

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL chosen{};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
                                   &device_, &chosen, &context_);
    if (FAILED(hr) || !device_ || !context_) {
        return false;
    }

    if (!compileShaders()) {
        shutdown();
        return false;
    }

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device_->CreateSamplerState(&samp, &linearSampler_))) {
        shutdown();
        return false;
    }

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.ByteWidth = sizeof(ColorGradeCBData);
    if (FAILED(device_->CreateBuffer(&cbDesc, nullptr, &colorCB_))) {
        shutdown();
        return false;
    }

    cbDesc.ByteWidth = sizeof(RcasCBData);
    if (FAILED(device_->CreateBuffer(&cbDesc, nullptr, &rcasCB_))) {
        shutdown();
        return false;
    }

    ready_ = true;
    return true;
}

bool D3D11VideoProcessor::compileShaders() {
    const QByteArray colorSrc = loadShaderBytes(QStringLiteral("color_grade.hlsl"));
    const QByteArray rcasSrc = loadShaderBytes(QStringLiteral("fsr1_rcas.hlsl"));
    if (colorSrc.isEmpty() || rcasSrc.isEmpty()) return false;

    if (!compileCS(device_.Get(), kBilinearScaleHlsl, std::strlen(kBilinearScaleHlsl), "scale.hlsl", scaleShader_)) return false;
    if (!compileCS(device_.Get(), colorSrc.constData(), static_cast<SIZE_T>(colorSrc.size()), "color_grade.hlsl", colorShader_)) return false;
    if (!compileCS(device_.Get(), rcasSrc.constData(), static_cast<SIZE_T>(rcasSrc.size()), "fsr1_rcas.hlsl", rcasShader_)) return false;
    return true;
}

void D3D11VideoProcessor::shutdown() {
    ready_ = false;
    finalUav_.Reset();
    gradedUav_.Reset();
    gradedSrv_.Reset();
    scaledUav_.Reset();
    scaledSrv_.Reset();
    stagingTex_.Reset();
    finalTex_.Reset();
    gradedTex_.Reset();
    scaledTex_.Reset();
    uploadTex_.Reset();
    rcasCB_.Reset();
    colorCB_.Reset();
    linearSampler_.Reset();
    scaleShader_.Reset();
    rcasShader_.Reset();
    colorShader_.Reset();
    context_.Reset();
    device_.Reset();
    uploadW_ = uploadH_ = 0;
    targetW_ = targetH_ = 0;
}

bool D3D11VideoProcessor::ensureUploadTex(UINT srcW, UINT srcH) {
    if (uploadTex_ && uploadW_ == srcW && uploadH_ == srcH) return true;
    uploadTex_.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = srcW;
    desc.Height = srcH;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&desc, nullptr, &uploadTex_))) return false;
    uploadW_ = srcW;
    uploadH_ = srcH;
    return true;
}

bool D3D11VideoProcessor::ensureTargets(UINT dstW, UINT dstH) {
    if (scaledTex_ && gradedTex_ && finalTex_ && stagingTex_ && targetW_ == dstW && targetH_ == dstH) {
        return true;
    }
    finalUav_.Reset();
    gradedUav_.Reset();
    gradedSrv_.Reset();
    scaledUav_.Reset();
    scaledSrv_.Reset();
    stagingTex_.Reset();
    finalTex_.Reset();
    gradedTex_.Reset();
    scaledTex_.Reset();

    D3D11_TEXTURE2D_DESC td{};
    td.Width = dstW;
    td.Height = dstH;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

    if (FAILED(device_->CreateTexture2D(&td, nullptr, &scaledTex_))) return false;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, &gradedTex_))) return false;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, &finalTex_))) return false;

    if (FAILED(device_->CreateShaderResourceView(scaledTex_.Get(), nullptr, &scaledSrv_))) return false;
    if (FAILED(device_->CreateUnorderedAccessView(scaledTex_.Get(), nullptr, &scaledUav_))) return false;
    if (FAILED(device_->CreateShaderResourceView(gradedTex_.Get(), nullptr, &gradedSrv_))) return false;
    if (FAILED(device_->CreateUnorderedAccessView(gradedTex_.Get(), nullptr, &gradedUav_))) return false;
    if (FAILED(device_->CreateUnorderedAccessView(finalTex_.Get(), nullptr, &finalUav_))) return false;

    D3D11_TEXTURE2D_DESC st{};
    st = td;
    st.Usage = D3D11_USAGE_STAGING;
    st.BindFlags = 0;
    st.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device_->CreateTexture2D(&st, nullptr, &stagingTex_))) return false;

    targetW_ = dstW;
    targetH_ = dstH;
    return true;
}

QImage D3D11VideoProcessor::processGpuTexture(ID3D11Texture2D* srcTex, UINT srcW, UINT srcH, const GpuProcessParams& p) {
    if (!ready_ || !srcTex || srcW == 0 || srcH == 0) return {};
    return runComputeAndReadback(srcTex, srcW, srcH, p);
}

QImage D3D11VideoProcessor::processCpuImage(const QImage& srcImg, const GpuProcessParams& p) {
    if (!ready_ || srcImg.isNull()) return {};
    QImage rgba = (srcImg.format() == QImage::Format_RGBX8888 || srcImg.format() == QImage::Format_RGBA8888)
        ? srcImg
        : srcImg.convertToFormat(QImage::Format_RGBX8888);
    const UINT w = static_cast<UINT>(rgba.width());
    const UINT h = static_cast<UINT>(rgba.height());
    if (!ensureUploadTex(w, h)) return {};

    context_->UpdateSubresource(uploadTex_.Get(), 0, nullptr, rgba.constBits(), static_cast<UINT>(rgba.bytesPerLine()), 0);
    return runComputeAndReadback(uploadTex_.Get(), w, h, p);
}

QImage D3D11VideoProcessor::runComputeAndReadback(ID3D11Texture2D* srcTex, UINT srcW, UINT srcH, const GpuProcessParams& p) {
    UINT dstW = srcW;
    UINT dstH = srcH;
    if (static_cast<int>(srcW) > p.targetMaxW || static_cast<int>(srcH) > p.targetMaxH) {
        const double scale = std::min(static_cast<double>(p.targetMaxW) / static_cast<double>(srcW),
                                      static_cast<double>(p.targetMaxH) / static_cast<double>(srcH));
        dstW = static_cast<UINT>(std::max(1L, std::lround(static_cast<double>(srcW) * scale)));
        dstH = static_cast<UINT>(std::max(1L, std::lround(static_cast<double>(srcH) * scale)));
    }
    if (!ensureTargets(dstW, dstH)) return {};

    const UINT gx = (dstW + 7u) / 8u;
    const UINT gy = (dstH + 7u) / 8u;

    ID3D11ShaderResourceView* nullSrv[2] = { nullptr, nullptr };
    ID3D11UnorderedAccessView* nullUav[1] = { nullptr };
    ID3D11SamplerState* samplers[1] = { linearSampler_.Get() };

    // Pass 1: GPU bilinear scale from srcTex -> scaledTex_
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srcSrv;
    if (FAILED(device_->CreateShaderResourceView(srcTex, nullptr, &srcSrv))) return {};

    ID3D11ShaderResourceView* p1Srv[1] = { srcSrv.Get() };
    ID3D11UnorderedAccessView* p1Uav[1] = { scaledUav_.Get() };
    context_->CSSetShader(scaleShader_.Get(), nullptr, 0);
    context_->CSSetSamplers(0, 1, samplers);
    context_->CSSetShaderResources(0, 1, p1Srv);
    context_->CSSetUnorderedAccessViews(0, 1, p1Uav, nullptr);
    context_->Dispatch(gx, gy, 1);
    context_->CSSetShaderResources(0, 2, nullSrv);
    context_->CSSetUnorderedAccessViews(0, 1, nullUav, nullptr);

    const bool doColor = !isColorNeutralGpu(p.color);
    const bool upscalerOn = p.upscalerMode != QStringLiteral("off");
    const bool isSoft = p.upscalerMode == QStringLiteral("soft");
    const bool isCrisp = p.upscalerMode == QStringLiteral("crisp");
    const bool doRcas = upscalerOn && (isSoft || p.sharpness > 0.04);

    ID3D11Texture2D* readSrc = scaledTex_.Get();
    ID3D11ShaderResourceView* afterColorSrv = scaledSrv_.Get();

    // Pass 2: Full exact GPU color grading (shaders/color_grade.hlsl)
    if (doColor) {
        ColorGradeCBData cb{};
        cb.exposureBrightnessContrastGamma[0] = std::pow(2.0f, p.color.exposureEv);
        cb.exposureBrightnessContrastGamma[1] = p.color.brightness;
        cb.exposureBrightnessContrastGamma[2] = p.color.contrast;
        cb.exposureBrightnessContrastGamma[3] = 1.0f / std::max(0.2f, p.color.gamma);

        cb.satVibTempTint[0] = p.color.saturation;
        cb.satVibTempTint[1] = p.color.vibrance;
        cb.satVibTempTint[2] = p.color.temperature;
        cb.satVibTempTint[3] = p.color.tint;

        cb.levelsShadowsHighlights[0] = p.color.blackLevel;
        cb.levelsShadowsHighlights[1] = p.color.whiteLevel;
        cb.levelsShadowsHighlights[2] = p.color.shadows;
        cb.levelsShadowsHighlights[3] = p.color.highlights;

        cb.rgbGainAndHue[0] = p.color.rgbGain[0];
        cb.rgbGainAndHue[1] = p.color.rgbGain[1];
        cb.rgbGainAndHue[2] = p.color.rgbGain[2];
        cb.rgbGainAndHue[3] = 0.0f;

        cb.wheelLift[0] = p.color.lift[0];
        cb.wheelLift[1] = p.color.lift[1];
        cb.wheelLift[2] = p.color.lift[2];
        cb.wheelGamma[0] = p.color.wheelGamma[0];
        cb.wheelGamma[1] = p.color.wheelGamma[1];
        cb.wheelGamma[2] = p.color.wheelGamma[2];
        cb.wheelGain[0] = p.color.gain[0];
        cb.wheelGain[1] = p.color.gain[1];
        cb.wheelGain[2] = p.color.gain[2];

        cb.options[0] = p.splitCompare ? static_cast<float>(std::clamp(p.splitPos, 0.05, 0.95)) : 0.0f;
        cb.options[1] = p.color.acesToneMap ? 1.0f : 0.0f;
        cb.options[2] = 0.0f;
        cb.options[3] = static_cast<float>(p.sharpness);

        context_->UpdateSubresource(colorCB_.Get(), 0, nullptr, &cb, 0, 0);
        ID3D11Buffer* cbs[1] = { colorCB_.Get() };
        ID3D11ShaderResourceView* cSrv[1] = { scaledSrv_.Get() };
        ID3D11UnorderedAccessView* cUav[1] = { gradedUav_.Get() };
        context_->CSSetShader(colorShader_.Get(), nullptr, 0);
        context_->CSSetConstantBuffers(0, 1, cbs);
        context_->CSSetShaderResources(0, 1, cSrv);
        context_->CSSetUnorderedAccessViews(0, 1, cUav, nullptr);
        context_->Dispatch(gx, gy, 1);
        context_->CSSetShaderResources(0, 2, nullSrv);
        context_->CSSetUnorderedAccessViews(0, 1, nullUav, nullptr);

        readSrc = gradedTex_.Get();
        afterColorSrv = gradedSrv_.Get();
    }

    // Pass 3: Adaptive RCAS sharpening / softening (shaders/fsr1_rcas.hlsl)
    if (doRcas || p.splitCompare) {
        RcasCBData rcb{};
        rcb.params[0] = doRcas ? static_cast<float>(std::clamp(p.sharpness, 0.0, 1.0)) : 0.0f;
        rcb.params[1] = isSoft ? 2.0f : (isCrisp ? 1.0f : 0.0f);
        rcb.params[2] = static_cast<float>(std::clamp(p.splitPos, 0.05, 0.95));
        rcb.params[3] = p.splitCompare ? 1.0f : 0.0f;

        context_->UpdateSubresource(rcasCB_.Get(), 0, nullptr, &rcb, 0, 0);
        ID3D11Buffer* cbs[1] = { rcasCB_.Get() };
        ID3D11ShaderResourceView* rSrv[1] = { afterColorSrv };
        ID3D11UnorderedAccessView* rUav[1] = { finalUav_.Get() };
        context_->CSSetShader(rcasShader_.Get(), nullptr, 0);
        context_->CSSetConstantBuffers(0, 1, cbs);
        context_->CSSetShaderResources(0, 1, rSrv);
        context_->CSSetUnorderedAccessViews(0, 1, rUav, nullptr);
        context_->Dispatch(gx, gy, 1);
        context_->CSSetShaderResources(0, 2, nullSrv);
        context_->CSSetUnorderedAccessViews(0, 1, nullUav, nullptr);

        readSrc = finalTex_.Get();
    }

    context_->CopyResource(stagingTex_.Get(), readSrc);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(stagingTex_.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return {};
    }

    QImage out(static_cast<int>(dstW), static_cast<int>(dstH), QImage::Format_RGBX8888);
    const std::size_t rowBytes = static_cast<std::size_t>(dstW) * 4;
    for (UINT y = 0; y < dstH; ++y) {
        std::memcpy(out.scanLine(static_cast<int>(y)),
                    static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                    rowBytes);
    }
    context_->Unmap(stagingTex_.Get(), 0);
    return out;
}
#endif

} // namespace scamscaler::gpu
