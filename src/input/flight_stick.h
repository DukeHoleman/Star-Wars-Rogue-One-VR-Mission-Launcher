// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// A flight stick that plays the first player's controller, for titles that know no such thing.
//
// "flightstick.ini" in the user folder says what does what. Launchers write it:
//   on=1
//   device=044f:b67b          vendor and product, as the USB device gives them
//   right_x=X+                a stick's axis: X Y Z R U V, + the same way or - the other way
//   left_y=Z+                 (a controller's stick is at its greatest to the right and down)
//   r2=B1                     a button, counted from 1, or the hat: HU HR HD HL
//
// This part knows nothing of Windows, see flight_stick_windows.h for that.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <istream>
#include <string>
#include <string_view>
#include <utility>

#include "common/types.h"

namespace Input::FlightStick {

/// Whether one is connected and used, for those who ask whether anything plays the controller.
inline std::atomic_bool present{false};

constexpr int AxisCount = 6;
constexpr int NotHeld = -1;

/// What the stick says, from any system.
struct Reading {
    std::array<float, AxisCount> axes{}; // -1 to 1
    u32 buttons{};
    int hat{NotHeld}; // in hundredths of a degree, clockwise from the top
    bool operator==(const Reading&) const = default;
};

struct Source {
    enum class Kind : u8 { None, Axis, Button, Hat };
    Kind kind{};
    int number{}; // of the axis or button from 0, or the hat's side: up, right, down, left
    bool reversed{};
};

enum class Pad : u8 {
    LeftX, LeftY, RightX, RightY, // the axes come first
    L2, R2, L1, R1, L3, R3, Cross, Circle, Square, Triangle, Up, Right, Down, Left, Options,
    TouchPad,
    Count
};
constexpr size_t PadCount = static_cast<size_t>(Pad::Count);
constexpr size_t PadAxes = 4;
constexpr std::array<std::string_view, PadCount> PadNames{
    "left_x", "left_y", "right_x", "right_y", "l2",    "r2",     "l1",
    "r1",     "l3",     "r3",      "cross",   "circle", "square", "triangle",
    "up",     "right",  "down",    "left",    "options", "touchpad"};

struct Settings {
    bool on{};
    u16 vendor{};
    u16 product{};
    std::array<Source, PadCount> sources{};
};

/// What the controller does: axes from 0 to 255, everything else 0 or 255.
using PadState = std::array<int, PadCount>;

inline PadState AtRest() {
    PadState state{};
    std::fill_n(state.begin(), PadAxes, 128);
    return state;
}

inline Source ParseSource(std::string_view text) {
    if (text.size() < 2) {
        return {};
    }
    const std::string_view rest = text.substr(1);
    if (text[0] == 'B') {
        int number = 0;
        for (const char c : rest) {
            if (c < '0' || c > '9' || number > 99) {
                return {};
            }
            number = number * 10 + (c - '0');
        }
        return number >= 1 && number <= 32 ? Source{Source::Kind::Button, number - 1, false}
                                           : Source{};
    }
    if (text.size() != 2) {
        return {};
    }
    if (text[0] == 'H') {
        const auto side = std::string_view{"URDL"}.find(text[1]);
        return side != std::string_view::npos
                   ? Source{Source::Kind::Hat, static_cast<int>(side), false}
                   : Source{};
    }
    const auto axis = std::string_view{"XYZRUV"}.find(text[0]);
    if (axis == std::string_view::npos || (text[1] != '+' && text[1] != '-')) {
        return {};
    }
    return {Source::Kind::Axis, static_cast<int>(axis), text[1] == '-'};
}

inline Settings ParseSettings(std::istream& in) {
    Settings settings;
    const auto hex = [](std::string_view text) {
        u32 value = 0;
        for (const char c : text) {
            const auto digit = std::string_view{"0123456789abcdef"}.find(
                c >= 'A' && c <= 'F' ? static_cast<char>(c - 'A' + 'a') : c);
            if (digit == std::string_view::npos) {
                return u16{0};
            }
            value = value << 4 | static_cast<u32>(digit);
        }
        return static_cast<u16>(value);
    };
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        const auto at = line.find('=');
        if (at == std::string::npos) {
            continue;
        }
        const std::string_view key = std::string_view{line}.substr(0, at);
        const std::string_view value = std::string_view{line}.substr(at + 1);
        if (key == "on") {
            settings.on = value == "1";
        } else if (key == "device" && value.size() == 9 && value[4] == ':') {
            settings.vendor = hex(value.substr(0, 4));
            settings.product = hex(value.substr(5));
        } else {
            const auto name = std::ranges::find(PadNames, key);
            if (name != PadNames.end()) {
                settings.sources[static_cast<size_t>(name - PadNames.begin())] =
                    ParseSource(value);
            }
        }
    }
    return settings;
}

/// Nothing happens close to the middle, and what is beyond begins at nothing.
inline float WithoutMiddle(float value, float middle) {
    const float size = std::min(std::abs(value), 1.0f);
    if (size <= middle) {
        return 0.0f;
    }
    return std::copysign((size - middle) / (1.0f - middle), value);
}

inline bool HatHeld(int hat, int side) {
    if (hat < 0 || hat >= 36000) {
        return false;
    }
    int away = std::abs(hat - side * 9000);
    away = std::min(away, 36000 - away);
    return away <= 4500; // between two sides both are held
}

inline PadState Play(const Settings& settings, const Reading& reading) {
    PadState state = AtRest();
    for (size_t i = 0; i < PadCount; ++i) {
        const Source& source = settings.sources[i];
        const auto pad = static_cast<Pad>(i);
        const bool is_axis = i < PadAxes;
        switch (source.kind) {
        case Source::Kind::None:
            break;
        case Source::Kind::Axis: {
            float value = reading.axes[static_cast<size_t>(source.number)];
            value = source.reversed ? -value : value;
            if (is_axis) {
                // The throttle has a notch in its middle, and a twisted grip never rests well.
                const float middle = pad == Pad::LeftX ? 0.10f : pad == Pad::LeftY ? 0.08f : 0.04f;
                value = WithoutMiddle(value, middle);
                state[i] = std::clamp(static_cast<int>(std::lround(127.5f + value * 127.5f)), 0,
                                      255);
                if (value == 0.0f) {
                    state[i] = 128;
                }
            } else {
                state[i] = value > 0.5f ? 255 : 0;
            }
            break;
        }
        case Source::Kind::Button:
        case Source::Kind::Hat: {
            const bool held = source.kind == Source::Kind::Button
                                  ? (reading.buttons >> source.number & 1) != 0
                                  : HatHeld(reading.hat, source.number);
            if (held) {
                state[i] = 255;
            }
            break;
        }
        }
    }
    return state;
}

/// Whether the difference is a use of the stick and not a hand resting on it.
inline bool Used(const PadState& before, const PadState& after) {
    for (size_t i = 0; i < PadCount; ++i) {
        if (i < PadAxes ? std::abs(after[i] - before[i]) >= 24 : after[i] > before[i]) {
            return true;
        }
    }
    return false;
}

} // namespace Input::FlightStick
