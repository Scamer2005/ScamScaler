#include "input/KmTranslator.hpp"
#include <algorithm>
#include <cmath>

namespace scamscaler::input {

namespace {
float shapeAxis(float raw, float deadzone, float exponent, float maxOut) noexcept {
    const float mag = std::fabs(raw);
    if (mag < 0.0005f) {
        return 0.0f;
    }
    const float sign = raw < 0.0f ? -1.0f : 1.0f;
    const float clamped = std::min(1.0f, mag);
    const float curved = std::pow(clamped, std::max(0.4f, exponent));
    const float withDeadzone = deadzone + (1.0f - deadzone) * curved;
    return sign * std::min(maxOut, withDeadzone);
}
} // namespace

StickOutput KmTranslator::translateMouseDelta(float dx, float dy, const MouseTranslationConfig& cfg) noexcept {
    const float speed = std::hypot(dx, dy);
    const float accelFactor = 1.0f + std::min(1.5f, speed * 0.01f * cfg.acceleration);

    float nx = (dx * 0.045f) * cfg.sensitivityX * cfg.profileMultiplier * accelFactor;
    float ny = (dy * 0.045f) * cfg.sensitivityY * cfg.profileMultiplier * accelFactor;

    if (cfg.invertX) nx = -nx;
    if (cfg.invertY) ny = -ny;

    const float alpha = std::clamp(1.0f - cfg.smoothing, 0.1f, 1.0f);
    smoothX_ += (nx - smoothX_) * alpha;
    smoothY_ += (ny - smoothY_) * alpha;

    const float outX = shapeAxis(smoothX_, cfg.deadzone, cfg.curveExponent, cfg.maxStickOutput);
    const float outY = shapeAxis(smoothY_, cfg.deadzone, cfg.curveExponent, cfg.maxStickOutput);

    StickOutput out{};
    out.normX = outX;
    out.normY = outY;
    out.rx = static_cast<std::int16_t>(std::clamp(outX * 32767.0f, -32768.0f, 32767.0f));
    out.ry = static_cast<std::int16_t>(std::clamp(outY * 32767.0f, -32768.0f, 32767.0f));
    return out;
}

void KmTranslator::resetSmoothing() noexcept {
    smoothX_ = 0.0f;
    smoothY_ = 0.0f;
}

} // namespace scamscaler::input
