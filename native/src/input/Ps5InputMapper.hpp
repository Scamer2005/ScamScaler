#pragma once
#include "input/KmTranslator.hpp"
#include <cstdint>
#include <unordered_set>

namespace scamscaler::input {

/**
 * Platform-independent PlayStation controller button bitmask.
 * Mapped explicitly onto libchiaki's CHIAKI_CONTROLLER_BUTTON_* flags at the transport boundary.
 */
enum class Ps5Button : std::uint32_t {
    Cross     = 1u << 0,
    Circle    = 1u << 1,
    Square    = 1u << 2,
    Triangle  = 1u << 3,
    DpadLeft  = 1u << 4,
    DpadRight = 1u << 5,
    DpadUp    = 1u << 6,
    DpadDown  = 1u << 7,
    L1        = 1u << 8,
    R1        = 1u << 9,
    L3        = 1u << 10,
    R3        = 1u << 11,
    Options   = 1u << 12,
    Share     = 1u << 13,
    Touchpad  = 1u << 14,
    Ps        = 1u << 15,
};

struct Ps5ControllerState {
    std::uint32_t buttons = 0;
    std::uint8_t l2 = 0;       // 0 .. 255
    std::uint8_t r2 = 0;       // 0 .. 255
    std::int16_t leftX = 0;    // -32768 .. 32767
    std::int16_t leftY = 0;    // -32768 .. 32767
    std::int16_t rightX = 0;   // -32768 .. 32767
    std::int16_t rightY = 0;   // -32768 .. 32767

    bool operator==(const Ps5ControllerState& o) const noexcept {
        return buttons == o.buttons && l2 == o.l2 && r2 == o.r2
            && leftX == o.leftX && leftY == o.leftY
            && rightX == o.rightX && rightY == o.rightY;
    }
    bool operator!=(const Ps5ControllerState& o) const noexcept { return !(*this == o); }
};

/**
 * Translates keyboard (Qt key codes) and mouse input directly into a PS5 DualSense state
 * for chiaki-ng Remote Play. Requires NO virtual Windows driver (no ViGEmBus).
 *
 * Default mapping:
 *  WASD        -> Left Stick
 *  Mouse move  -> Right Stick (via KmTranslator)
 *  LMB / RMB   -> R2 / L2
 *  Space       -> Cross (X)
 *  C / Ctrl    -> Circle (O)
 *  R           -> Square
 *  E           -> Triangle
 *  Q / G       -> L1 / R1
 *  Shift / V   -> L3 / R3
 *  Arrows      -> D-Pad
 *  Tab         -> Touchpad
 *  Enter       -> Options
 *  Backspace   -> Share / Create
 *  F1          -> PS button
 */
class Ps5InputMapper {
public:
    enum class KeyCode : int {
        Unknown = 0,
        W, A, S, D,
        Space,
        C, Ctrl,
        R, E, Q, G,
        Shift, V,
        Up, Down, Left, Right,
        Tab, Enter, Backspace, F1
    };

    void setKeyDown(KeyCode key, bool down);
    void setMouseButtons(bool leftDown, bool rightDown);
    void applyMouseDelta(float dx, float dy, const MouseTranslationConfig& cfg);
    void clearRightStick() noexcept;
    void reset() noexcept;

    Ps5ControllerState currentState() const noexcept;

private:
    std::unordered_set<int> pressedKeys_;
    bool mouseLeft_ = false;
    bool mouseRight_ = false;
    std::int16_t rightX_ = 0;
    std::int16_t rightY_ = 0;
    KmTranslator translator_;
};

} // namespace scamscaler::input
