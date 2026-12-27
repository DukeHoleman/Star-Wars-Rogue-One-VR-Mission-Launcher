// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Keyboard and mouse that play the first player's controller, when a title for a headset is shown
// flat on the monitor.
//
// The mouse turns the head as long as there is nothing to steer. In flight it steers: how far it
// is moved says how far the ship is to turn, and once it rests the stick comes back to the middle.
//
// "flightstick.ini" in the user folder has the player's choices (see flight_stick.h):
//   keyboard=1          they play from the start. Otherwise a click or a key takes over
//   mouse_speed=100     in percent
//   mouse_reverse=1     up and down the other way
//
// This part knows nothing of windows and events, see sdl_window.cpp for that.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <optional>
#include <utility>

#include "common/types.h"
#include "input/flight_stick.h"

namespace Input::KeyboardMouse {

/// What a key does. (The first ones are the same for the hangar and the flight.)
enum class Do : u8 {
    Faster,
    Slower,
    RollLeft,
    RollRight,
    Shield,
    Missile,
    Boost,
    Level,
    Select,
    Back,
    Options,
    Up,
    Down,
    Left,
    Right,
    Touchpad,
    Square,
    Fire, // the left button of the mouse: in a menu it selects
    Lock, // the right one: in a menu it goes back
    Count
};
constexpr size_t DoCount = static_cast<size_t>(Do::Count);

using FlightStick::Pad;
using FlightStick::PadState;

/// Counts of the mouse that push the stick all the way over
constexpr float Counts = 260.0f;
/// Seconds in which most of the way back to the middle is done
constexpr float Rest = 0.32f;
/// A quick move is not lost: the stick stays all the way over for longer. (Up to this many times.)
constexpr float Reach = 2.6f;
/// Seconds until a key has pushed its stick all the way over
constexpr float Push = 0.12f;
/// How much a count turns the head, in radians
constexpr float Look = 0.0016f;

struct Settings {
    float speed{1.0f};
    bool reversed{};
};

struct Played {
    PadState state{FlightStick::AtRest()};
    float look_x{}; // radians to the right and down
    float look_y{};
    bool level{};
};

class Player {
public:
    void Choose(const Settings& wanted) {
        std::scoped_lock lock{mutex};
        settings = wanted;
    }

    /// `flying`: what a button of the mouse means is settled when it is pressed.
    void Key(Do what, bool down, bool flying) {
        std::scoped_lock lock{mutex};
        if (down && (what == Do::Fire || what == Do::Lock)) {
            in_menu[what == Do::Lock] = !flying;
        }
        held[static_cast<size_t>(what)] = down;
    }

    void Move(float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) {
            return;
        }
        std::scoped_lock lock{mutex};
        moved_x += x;
        moved_y += y;
    }

    /// Everything is let go of.
    void LetGo() {
        std::scoped_lock lock{mutex};
        held = {};
        moved_x = moved_y = aim_x = aim_y = roll = energy = 0.0f;
    }

    /// Every few milliseconds. `dead_zone`: how much of the middle the title ignores.
    Played Play(float dt, bool flying, float dead_zone) {
        std::scoped_lock lock{mutex};
        dt = std::clamp(dt, 0.0f, 0.05f);
        const float x = std::exchange(moved_x, 0.0f) * settings.speed;
        const float y = std::exchange(moved_y, 0.0f) * settings.speed;
        Played played;
        if (flying) {
            aim_x += x / Counts;
            aim_y += (settings.reversed ? -y : y) / Counts;
            const float size = std::hypot(aim_x, aim_y);
            if (size > Reach) {
                aim_x *= Reach / size;
                aim_y *= Reach / size;
            }
        } else {
            aim_x = aim_y = 0.0f;
            played.look_x = x * Look;
            played.look_y = y * Look;
        }
        const float size = std::hypot(aim_x, aim_y);
        const float over = std::max(size, 1.0f);
        Stick(played.state, Pad::RightX, aim_x / over, aim_y / over, dead_zone);
        const float left = std::exp(-dt / Rest);
        aim_x = size < 0.01f ? 0.0f : aim_x * left;
        aim_y = size < 0.01f ? 0.0f : aim_y * left;

        const auto toward = [&](float& now, Do less, Do more) {
            const float wanted = static_cast<float>(Held(more)) - static_cast<float>(Held(less));
            // Let go of, or the other way: at once.
            if (wanted == 0.0f || now * wanted < 0.0f) {
                now = 0.0f;
            }
            now = std::clamp(now + wanted * dt / Push, -1.0f, 1.0f);
        };
        toward(roll, Do::RollLeft, Do::RollRight);
        toward(energy, Do::Faster, Do::Slower);
        Stick(played.state, Pad::LeftX, roll, energy, dead_zone);

        const auto button = [&](Pad pad, bool on) {
            if (on) {
                played.state[static_cast<size_t>(pad)] = 255;
            }
        };
        const bool first = Held(Do::Fire), second = Held(Do::Lock);
        button(Pad::R2, first && !in_menu[0]);
        button(Pad::L2, second && !in_menu[1]);
        button(Pad::Cross, Held(Do::Select) || (first && in_menu[0]));
        button(Pad::Circle, Held(Do::Back) || (second && in_menu[1]));
        button(Pad::L1, Held(Do::Shield));
        button(Pad::R1, Held(Do::Missile));
        button(Pad::Triangle, Held(Do::Boost));
        button(Pad::Square, Held(Do::Square));
        button(Pad::R3, Held(Do::Level));
        button(Pad::Options, Held(Do::Options));
        button(Pad::TouchPad, Held(Do::Touchpad));
        button(Pad::Up, Held(Do::Up));
        button(Pad::Down, Held(Do::Down));
        button(Pad::Left, Held(Do::Left));
        button(Pad::Right, Held(Do::Right));
        played.level = Held(Do::Level);
        return played;
    }

private:
    bool Held(Do what) const {
        return held[static_cast<size_t>(what)];
    }

    static void Stick(PadState& state, Pad first, float x, float y, float dead_zone) {
        FlightStick::BeyondDeadZone(x, y, dead_zone);
        const size_t at = static_cast<size_t>(first);
        const auto value = [](float v) {
            return std::clamp(static_cast<int>(std::lround(128.0f + v * 127.5f)), 0, 255);
        };
        state[at] = value(x);
        state[at + 1] = value(y);
    }

    std::mutex mutex;
    Settings settings;
    std::array<bool, DoCount> held{};
    std::array<bool, 2> in_menu{};
    float moved_x{}, moved_y{};
    float aim_x{}, aim_y{};
    float roll{}, energy{};
};
inline Player player;

/// Whether they play now, and not a gamepad or a flight stick
inline std::atomic_bool plays{false};

} // namespace Input::KeyboardMouse
