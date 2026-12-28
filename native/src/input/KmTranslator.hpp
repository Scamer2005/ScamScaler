#pragma once
#include <cstdint>

namespace scamscaler::input {

struct MouseTranslationConfig {
    float sensitivityX = 1.0f;
    float sensitivityY = 0.85f;
    float profileMultiplier = 1.0f; // On-Foot=1.0, Aim=0.62, Vehicle=0.78
    float deadzone = 0.09f;         // DualSense inner deadzone compensation
    float curveExponent = 1.35f;    // Power curve for fine micro-aiming
    float smoothing = 0.18f;        // 0.0 (raw) .. 0.85 (smooth)
    float acceleration = 0.08f;     // Optional velocity boost
    float maxStickOutput = 1.0f;    // Clamp ceiling
    bool invertX = false;
    bool invertY = false;
};

struct StickOutput {
    std::int16_t rx = 0; // DualSense right stick X (-32768 .. +32767)
    std::int16_t ry = 0; // DualSense right stick Y (-32768 .. +32767)
    float normX = 0.0f;
    float normY = 0.0f;
};

class KmTranslator {
public:
    StickOutput translateMouseDelta(float dx, float dy, const MouseTranslationConfig& cfg) noexcept;
    void resetSmoothing() noexcept;

private:
    float smoothX_ = 0.0f;
    float smoothY_ = 0.0f;
};

} // namespace scamscaler::input
