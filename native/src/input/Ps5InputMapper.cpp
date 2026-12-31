#include "input/Ps5InputMapper.hpp"
#include <algorithm>

namespace scamscaler::input {

namespace {
constexpr std::uint32_t bit(Ps5Button b) noexcept {
    return static_cast<std::uint32_t>(b);
}
} // namespace

void Ps5InputMapper::setKeyDown(KeyCode key, bool down) {
    if (key == KeyCode::Unknown) return;
    const int k = static_cast<int>(key);
    if (down) {
        pressedKeys_.insert(k);
    } else {
        pressedKeys_.erase(k);
    }
}

void Ps5InputMapper::setMouseButtons(bool leftDown, bool rightDown) {
    mouseLeft_ = leftDown;
    mouseRight_ = rightDown;
}

void Ps5InputMapper::applyMouseDelta(float dx, float dy, const MouseTranslationConfig& cfg) {
    const StickOutput out = translator_.translateMouseDelta(dx, dy, cfg);
    rightX_ = out.rx;
    rightY_ = out.ry;
}

void Ps5InputMapper::clearRightStick() noexcept {
    translator_.resetSmoothing();
    rightX_ = 0;
    rightY_ = 0;
}

void Ps5InputMapper::reset() noexcept {
    pressedKeys_.clear();
    mouseLeft_ = false;
    mouseRight_ = false;
    clearRightStick();
}

Ps5ControllerState Ps5InputMapper::currentState() const noexcept {
    Ps5ControllerState s{};
    auto isDown = [this](KeyCode k) noexcept {
        return pressedKeys_.count(static_cast<int>(k)) != 0;
    };

    // Left stick from WASD
    int lx = (isDown(KeyCode::D) ? 1 : 0) - (isDown(KeyCode::A) ? 1 : 0);
    int ly = (isDown(KeyCode::S) ? 1 : 0) - (isDown(KeyCode::W) ? 1 : 0);
    if (lx != 0 && ly != 0) {
        // Normalize diagonal so stick magnitude stays within unit circle
        constexpr std::int16_t kDiag = 23170; // round(32767 / sqrt(2))
        s.leftX = static_cast<std::int16_t>(lx * kDiag);
        s.leftY = static_cast<std::int16_t>(ly * kDiag);
    } else {
        s.leftX = static_cast<std::int16_t>(lx * 32767);
        s.leftY = static_cast<std::int16_t>(ly * 32767);
    }

    // Right stick from mouse delta translation
    s.rightX = rightX_;
    s.rightY = rightY_;

    // Analog triggers from mouse buttons
    s.r2 = mouseLeft_ ? 255 : 0;
    s.l2 = mouseRight_ ? 255 : 0;

    // Digital buttons
    if (isDown(KeyCode::Space))     s.buttons |= bit(Ps5Button::Cross);
    if (isDown(KeyCode::C) || isDown(KeyCode::Ctrl)) s.buttons |= bit(Ps5Button::Circle);
    if (isDown(KeyCode::R))         s.buttons |= bit(Ps5Button::Square);
    if (isDown(KeyCode::E))         s.buttons |= bit(Ps5Button::Triangle);
    if (isDown(KeyCode::Q))         s.buttons |= bit(Ps5Button::L1);
    if (isDown(KeyCode::G))         s.buttons |= bit(Ps5Button::R1);
    if (isDown(KeyCode::Shift))     s.buttons |= bit(Ps5Button::L3);
    if (isDown(KeyCode::V))         s.buttons |= bit(Ps5Button::R3);
    if (isDown(KeyCode::Left))      s.buttons |= bit(Ps5Button::DpadLeft);
    if (isDown(KeyCode::Right))     s.buttons |= bit(Ps5Button::DpadRight);
    if (isDown(KeyCode::Up))        s.buttons |= bit(Ps5Button::DpadUp);
    if (isDown(KeyCode::Down))      s.buttons |= bit(Ps5Button::DpadDown);
    if (isDown(KeyCode::Tab))       s.buttons |= bit(Ps5Button::Touchpad);
    if (isDown(KeyCode::Enter))     s.buttons |= bit(Ps5Button::Options);
    if (isDown(KeyCode::Backspace)) s.buttons |= bit(Ps5Button::Share);
    if (isDown(KeyCode::F1))        s.buttons |= bit(Ps5Button::Ps);

    return s;
}

} // namespace scamscaler::input
