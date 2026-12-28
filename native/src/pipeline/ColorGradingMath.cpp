#include "pipeline/ColorGradingMath.hpp"
#include <algorithm>
#include <cmath>

namespace scamscaler::pipeline {

namespace {
constexpr float kLumaR = 0.2126f;
constexpr float kLumaG = 0.7152f;
constexpr float kLumaB = 0.0722f;

float clamp01(float v) noexcept {
    return std::clamp(v, 0.0f, 1.0f);
}

Rgb applyHueRotation(Rgb c, float deg) noexcept {
    if (std::fabs(deg) < 0.001f) {
        return c;
    }
    const float rad = deg * 0.017453292519943295f;
    const float cosA = std::cos(rad);
    const float sinA = std::sin(rad);
    const float r = c.r * (0.299f + 0.701f * cosA + 0.168f * sinA)
                  + c.g * (0.587f - 0.587f * cosA + 0.330f * sinA)
                  + c.b * (0.114f - 0.114f * cosA - 0.497f * sinA);
    const float g = c.r * (0.299f - 0.299f * cosA - 0.328f * sinA)
                  + c.g * (0.587f + 0.413f * cosA + 0.035f * sinA)
                  + c.b * (0.114f - 0.114f * cosA + 0.292f * sinA);
    const float b = c.r * (0.299f - 0.300f * cosA + 1.250f * sinA)
                  + c.g * (0.587f - 0.588f * cosA - 1.050f * sinA)
                  + c.b * (0.114f + 0.886f * cosA - 0.203f * sinA);
    return {r, g, b};
}
} // namespace

Rgb applyAcesFilmic(Rgb c) noexcept {
    auto map = [](float x) noexcept -> float {
        const float num = x * (2.51f * x + 0.03f);
        const float den = x * (2.43f * x + 0.59f) + 0.14f;
        return clamp01(num / den);
    };
    return {map(std::max(0.0f, c.r)), map(std::max(0.0f, c.g)), map(std::max(0.0f, c.b))};
}

Rgb applyColorGradePixel(Rgb in, const ColorGradingParams& p) noexcept {
    const float expMul = std::pow(2.0f, p.exposureEv);
    Rgb c{
        in.r * expMul * p.rgbGain[0] + p.brightness,
        in.g * expMul * p.rgbGain[1] + p.brightness,
        in.b * expMul * p.rgbGain[2] + p.brightness
    };

    // White balance approximation (temperature + tint)
    c.r *= 1.0f + p.temperature * 0.14f + p.tint * 0.06f;
    c.g *= 1.0f - p.tint * 0.08f;
    c.b *= 1.0f - p.temperature * 0.14f + p.tint * 0.06f;

    // Black / white level normalization
    const float range = std::max(0.05f, p.whiteLevel - p.blackLevel);
    c.r = (c.r - p.blackLevel) / range;
    c.g = (c.g - p.blackLevel) / range;
    c.b = (c.b - p.blackLevel) / range;

    // Contrast around mid-grey pivot
    c.r = (c.r - 0.5f) * p.contrast + 0.5f;
    c.g = (c.g - 0.5f) * p.contrast + 0.5f;
    c.b = (c.b - 0.5f) * p.contrast + 0.5f;

    // Shadows / Highlights recovery
    const float luma = kLumaR * c.r + kLumaG * c.g + kLumaB * c.b;
    const float shadowMask = std::pow(1.0f - clamp01(luma), 2.0f);
    const float highMask = std::pow(clamp01(luma), 2.0f);
    const float liftOffset = p.shadows * 0.18f * shadowMask + p.highlights * 0.18f * highMask;
    c.r += liftOffset + p.lift[0] * shadowMask + p.gain[0] * highMask;
    c.g += liftOffset + p.lift[1] * shadowMask + p.gain[1] * highMask;
    c.b += liftOffset + p.lift[2] * shadowMask + p.gain[2] * highMask;

    // Optional ACES tone mapping before final display gamma
    if (p.acesToneMap) {
        c = applyAcesFilmic(c);
    }

    // Hue shift
    c = applyHueRotation(c, p.hueShiftDeg);

    // Saturation + Vibrance
    const float l2 = kLumaR * c.r + kLumaG * c.g + kLumaB * c.b;
    const float maxC = std::max({c.r, c.g, c.b});
    const float minC = std::min({c.r, c.g, c.b});
    const float curSat = maxC - minC;
    const float effSat = p.saturation + p.vibrance * (1.0f - clamp01(curSat));
    c.r = l2 + (c.r - l2) * effSat;
    c.g = l2 + (c.g - l2) * effSat;
    c.b = l2 + (c.b - l2) * effSat;

    // Gamma + wheel midtone offset
    const float invGamma = 1.0f / std::max(0.2f, p.gamma);
    c.r = std::pow(clamp01(c.r + p.wheelGamma[0] * 0.25f), invGamma);
    c.g = std::pow(clamp01(c.g + p.wheelGamma[1] * 0.25f), invGamma);
    c.b = std::pow(clamp01(c.b + p.wheelGamma[2] * 0.25f), invGamma);
    return c;
}

} // namespace scamscaler::pipeline
