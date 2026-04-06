#pragma once

#include "common/types.h"
#include <array>

namespace aethernx {

struct TouchPoint {
    f32 x;
    f32 y;
    bool active;
};

struct ControllerState {
    u64 buttons;
    f32 left_stick_x;
    f32 left_stick_y;
    f32 right_stick_x;
    f32 right_stick_y;
    f32 gyro[3];
    f32 accel[3];
    std::array<TouchPoint, 16> touch_points;

    static ControllerState zero() {
        ControllerState state{};
        state.buttons = 0;
        state.left_stick_x = 0.0f;
        state.left_stick_y = 0.0f;
        state.right_stick_x = 0.0f;
        state.right_stick_y = 0.0f;
        state.gyro[0] = state.gyro[1] = state.gyro[2] = 0.0f;
        state.accel[0] = state.accel[1] = state.accel[2] = 0.0f;
        state.touch_points = {};
        return state;
    }
};

namespace button {
    constexpr u64 A      = 1ULL << 0;
    constexpr u64 B      = 1ULL << 1;
    constexpr u64 X      = 1ULL << 2;
    constexpr u64 Y      = 1ULL << 3;
    constexpr u64 LStick = 1ULL << 4;
    constexpr u64 RStick = 1ULL << 5;
    constexpr u64 L      = 1ULL << 6;
    constexpr u64 R      = 1ULL << 7;
    constexpr u64 ZL     = 1ULL << 8;
    constexpr u64 ZR     = 1ULL << 9;
    constexpr u64 Plus   = 1ULL << 10;
    constexpr u64 Minus  = 1ULL << 11;
    constexpr u64 DpadUp    = 1ULL << 12;
    constexpr u64 DpadDown  = 1ULL << 13;
    constexpr u64 DpadLeft  = 1ULL << 14;
    constexpr u64 DpadRight = 1ULL << 15;
    constexpr u64 Home   = 1ULL << 16;
    constexpr u64 Capture = 1ULL << 17;
}

} // namespace aethernx
