// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// What a flight stick or the keyboard and mouse make of the controller, given to the title.

#pragma once

#include "core/libraries/pad/pad.h"
#include "input/controller.h"
#include "input/flight_stick.h"

namespace Input::FlightStick {

inline void Send(GameController& controller, const PadState& state, const PadState& sent,
                 bool all) {
    using Buttons = Libraries::Pad::OrbisPadButtonDataOffset;
    static constexpr std::array<Buttons, PadCount> buttons{
        Buttons::None,  Buttons::None,   Buttons::None,   Buttons::None,     Buttons::L2,
        Buttons::R2,    Buttons::L1,     Buttons::R1,     Buttons::L3,       Buttons::R3,
        Buttons::Cross, Buttons::Circle, Buttons::Square, Buttons::Triangle, Buttons::Up,
        Buttons::Right, Buttons::Down,   Buttons::Left,   Buttons::Options,  Buttons::TouchPad};
    for (size_t i = 0; i < PadCount; ++i) {
        // (Everything again would also let go of what a gamepad holds: only what is not at rest.)
        if (state[i] == sent[i] && !(all && state[i] != (i < PadAxes ? 128 : 0))) {
            continue;
        }
        if (i < PadAxes) {
            controller.Axis(static_cast<Axis>(i), state[i], false);
        } else if (static_cast<Pad>(i) == Pad::L2) {
            controller.Axis(Axis::TriggerLeft, state[i], false);
        } else if (static_cast<Pad>(i) == Pad::R2) {
            controller.Axis(Axis::TriggerRight, state[i], false);
        } else {
            controller.Button(buttons[i], state[i] != 0);
        }
    }
}

} // namespace Input::FlightStick
