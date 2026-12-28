#pragma once
#include <array>

namespace scamscaler::pipeline {

struct Rgb {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct ColorGradingParams {
    float exposureEv = 0.0f;     // -2.0 .. +2.0 EV
    float brightness = 0.0f;     // -1.0 .. +1.0
    float contrast = 1.0f;       // 0.2  .. 2.0
    float saturation = 1.0f;     // 0.0  .. 2.5
    float vibrance = 0.0f;       // -1.0 .. +1.0
    float hueShiftDeg = 0.0f;    // -180 .. +180
    float gamma = 1.0f;          // 0.4  .. 2.6
    float temperature = 0.0f;    // -1.0 (cool) .. +1.0 (warm)
    float tint = 0.0f;           // -1.0 (green) .. +1.0 (magenta)
    float shadows = 0.0f;        // -1.0 .. +1.0
    float highlights = 0.0f;     // -1.0 .. +1.0
    float blackLevel = 0.0f;     // 0.0  .. 0.25
    float whiteLevel = 1.0f;     // 0.75 .. 1.0
    std::array<float, 3> rgbGain{1.0f, 1.0f, 1.0f};
    std::array<float, 3> lift{0.0f, 0.0f, 0.0f};
    std::array<float, 3> wheelGamma{0.0f, 0.0f, 0.0f};
    std::array<float, 3> gain{0.0f, 0.0f, 0.0f};
    bool acesToneMap = false;
};

Rgb applyColorGradePixel(Rgb in, const ColorGradingParams& p) noexcept;
Rgb applyAcesFilmic(Rgb c) noexcept;

} // namespace scamscaler::pipeline
