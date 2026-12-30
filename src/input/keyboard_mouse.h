// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Keyboard and mouse that play the first player's controller, when a title for a headset is shown
// flat on the monitor, or in the headset if the player chose them.
//
// The mouse turns the head as long as there is nothing to steer. In flight it steers: how far it
// is moved says how far the ship is to turn, and once it rests the stick comes back to the middle.
// (In a headset the player turns his own head, and the mouse only steers.)
//
// "flightstick.ini" in the user folder has the player's choices (see flight_stick.h):
//   keyboard=1          they play from the start. Otherwise a click or a key takes over
//   mouse_speed=100     in percent
//   mouse_reverse=1     up and down the other way
//   key_boost=39        what does what, see Keys below
//
// This part knows nothing of windows and events, see sdl_window.cpp for that.

#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <istream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "common/types.h"
#include "input/flight_stick.h"

namespace Input::KeyboardMouse {

/// What a key does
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
    Fire,
    Lock,
    Look, // as long as it is held the mouse turns the head, also in flight
    Targeting,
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
/// A notch of the wheel presses the D-pad for so many seconds, and lets go of it for as long
constexpr float WheelPress = 0.06f;
constexpr float WheelRest = 0.05f;
/// In a menu a key is pressed for so many seconds at least, however short the player's tap is
constexpr float LeastPress = 0.06f;
/// Where the wheel goes: nowhere, or from one thing of a menu to the next
enum class Wheeled : u8 { Nowhere, Down, Across };
/// How much a count turns the head, in radians
constexpr float LookTurn = 0.0016f;

/// A key by its place: the code that PC keyboards have for it, with e0 before it for those that do.
/// A button of the mouse: f001 the left one, f002 the right one, f003 the middle one, and so on.
using Key = u16;
constexpr Key MouseKey = 0xf000;
constexpr std::array<std::pair<std::string_view, Key>, DoCount> Keys{{
    {"faster", 0x11},     // W
    {"slower", 0x1f},     // S
    {"roll_left", 0x1e},  // A
    {"roll_right", 0x20}, // D
    {"shield", 0x10},     // Q
    {"missile", MouseKey | 3},
    {"boost", 0x2a},   // left shift
    {"level", 0x21},   // F
    {"select", 0x1c},  // enter
    {"back", 0x0e},    // backspace
    {"options", 0x0f}, // tab
    {"up", 0xe048},
    {"down", 0xe050},
    {"left", 0xe04b},
    {"right", 0xe04d},
    {"touchpad", 0x14}, // T
    {"square", 0x2d},   // X
    {"fire", MouseKey | 1},
    {"lock", MouseKey | 2},
    {"look", 0x39},   // space
    {"target", 0x13}, // R
}};

/// Whether it goes from one thing in a menu to the next, in a headset
constexpr bool IsWay(Do what) {
    return what == Do::Up || what == Do::Down || what == Do::Left || what == Do::Right ||
           what == Do::Faster || what == Do::Slower || what == Do::RollLeft ||
           what == Do::RollRight;
}

using Bindings = std::array<Key, DoCount>;

/// "key_boost=39" and so on, in the same file. What is not there is as above.
inline Bindings ParseKeys(std::istream& in) {
    Bindings bindings;
    for (size_t i = 0; i < DoCount; ++i) {
        bindings[i] = Keys[i].second;
    }
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        const auto at = line.find('=');
        if (at == std::string::npos || !line.starts_with("key_")) {
            continue;
        }
        const std::string_view name = std::string_view{line}.substr(4, at - 4);
        const std::string_view value = std::string_view{line}.substr(at + 1);
        u32 key = 0;
        const auto [end, error] =
            std::from_chars(value.data(), value.data() + value.size(), key, 16);
        if (error != std::errc{} || end != value.data() + value.size() || key > 0xffff) {
            continue;
        }
        if (key == 0x01) {
            key = 0x0f; // Once Esc could be chosen, and tab let go of the mouse.
        }
        for (size_t i = 0; i < DoCount; ++i) {
            if (Keys[i].first == name) {
                bindings[i] = static_cast<Key>(key);
            }
        }
    }
    // These are not in the launcher: what the player chose for something else goes before.
    for (const Do spare : {Do::Touchpad, Do::Square}) {
        Key& one = bindings[static_cast<size_t>(spare)];
        if (std::ranges::count(bindings, one) > 1) {
            one = 0;
        }
    }
    return bindings;
}

/// (To be used through Bind, Bound and WhatDoes: the player may change it while the title runs.)
inline std::mutex bindings_mutex;
inline Bindings bindings = [] {
    std::istringstream nothing;
    return ParseKeys(nothing);
}();

inline void Bind(const Bindings& wanted) {
    std::scoped_lock lock{bindings_mutex};
    bindings = wanted;
}
inline Bindings Bound() {
    std::scoped_lock lock{bindings_mutex};
    return bindings;
}

inline std::optional<Do> WhatDoes(Key key) {
    std::scoped_lock lock{bindings_mutex};
    for (size_t i = 0; key != 0 && i < DoCount; ++i) {
        if (bindings[i] == key) {
            return static_cast<Do>(i);
        }
    }
    return std::nullopt;
}

// ---- Choosing other keys while the title runs, see BattlefrontMenu -----------------------------

/// What is printed on it, where that depends on the keyboard. (Windows knows.)
inline std::string (*layout_words)(Key key){};

/// For the player. Nothing if he may not use it: some belong to the emulator. (The same ones as in
/// launcher/Stick.cs.)
inline std::string WordsOf(Key key) {
    constexpr std::array<std::string_view, 0x54> plain{
        "",      "",         "1",          "2",         "3",
        "4",     "5",        "6",          "7",         "8",
        "9",     "0",        "-",          "=",         "Backspace",
        "Tab",   "Q",        "W",          "E",         "R",
        "T",     "Y",        "U",          "I",         "O",
        "P",     "[",        "]",          "Enter",     "Left Ctrl",
        "A",     "S",        "D",          "F",         "G",
        "H",     "J",        "K",          "L",         ";",
        "'",     "`",        "Left Shift", "\\",        "Z",
        "X",     "C",        "V",          "B",         "N",
        "M",     ",",        ".",          "/",         "Right Shift",
        "Num *", "Left Alt", "Space",      "Caps Lock", "",
        "",      "",         "",           "",          "",
        "",      "",         "",           "",          "",
        "",      "Num 7",    "Num 8",      "Num 9",     "Num -",
        "Num 4", "Num 5",    "Num 6",      "Num +",     "Num 1",
        "Num 2", "Num 3",    "Num 0",      "Num ."};
    static_assert(plain[0x1c] == "Enter" && plain[0x2a] == "Left Shift" && plain[0x39] == "Space" &&
                  plain[0x47] == "Num 7" && plain[0x53] == "Num .");
    constexpr std::array<std::pair<Key, std::string_view>, 17> others{{{0x56, "< >"},
                                                                       {0xe01c, "Num Enter"},
                                                                       {0xe01d, "Right Ctrl"},
                                                                       {0xe035, "Num /"},
                                                                       {0xe038, "Right Alt"},
                                                                       {0xe048, "Arrow Up"},
                                                                       {0xe049, "Page Up"},
                                                                       {0xe04b, "Arrow Left"},
                                                                       {0xe04d, "Arrow Right"},
                                                                       {0xe050, "Arrow Down"},
                                                                       {0xe051, "Page Down"},
                                                                       {0xe053, "Delete"},
                                                                       {0xf001, "Left Mouse"},
                                                                       {0xf002, "Right Mouse"},
                                                                       {0xf003, "Middle Mouse"},
                                                                       {0xf004, "Mouse 4"},
                                                                       {0xf005, "Mouse 5"}}};
    if (key < plain.size()) {
        const std::string_view usual = plain[key];
        if (usual.size() == 1 && layout_words != nullptr) {
            if (std::string own = layout_words(key); !own.empty()) {
                return own;
            }
        }
        return std::string{usual};
    }
    const auto other = std::ranges::find(others, key, &std::pair<Key, std::string_view>::first);
    return other != others.end() ? std::string{other->second} : std::string{};
}

/// Waits for the player to press the key that he wants. Meanwhile the title gets none.
class Catcher {
public:
    static constexpr Key Escape = 0x01;

    void Begin() {
        found = 0;
        waits = true;
    }
    void Stop() {
        waits = false;
        found = 0;
    }
    /// The window tells of each key and button that is pressed. True if it is for nobody else.
    bool Pressed(Key key) {
        if (!waits || (key != Escape && WordsOf(key).empty())) {
            return false;
        }
        found = key;
        waits = false;
        return true;
    }
    /// What it was, once. Escape: he wants none.
    Key Take() {
        return found.exchange(0);
    }

private:
    std::atomic_bool waits{false};
    std::atomic<Key> found{0};
};
inline Catcher catcher;

struct Settings {
    float speed{1.0f};
    bool reversed{};
};

struct Played {
    PadState state{FlightStick::AtRest()};
    float look_x{}; // radians to the right and down
    float look_y{};
    bool look_around{};
    bool level{};
};

class Player {
public:
    void Choose(const Settings& wanted) {
        std::scoped_lock lock{mutex};
        settings = wanted;
    }

    Settings Chosen() {
        std::scoped_lock lock{mutex};
        return settings;
    }

    void Press(Do what, bool down) {
        std::scoped_lock lock{mutex};
        held[static_cast<size_t>(what)] = down;
        if (down) {
            tapped[static_cast<size_t>(what)] = LeastPress;
        }
    }

    void Move(float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) {
            return;
        }
        std::scoped_lock lock{mutex};
        moved_x += x;
        moved_y += y;
    }

    /// The wheel, in notches away from the player. In a menu each is a press of the D-pad.
    void Wheel(float notches) {
        if (!std::isfinite(notches)) {
            return;
        }
        std::scoped_lock lock{mutex};
        if (notches * wheel < 0.0f) {
            wheel = 0.0f; // the other way: at once
        }
        wheel = std::clamp(wheel + notches, -6.0f, 6.0f);
    }

    /// Everything is let go of.
    void LetGo() {
        std::scoped_lock lock{mutex};
        held = {};
        tapped = {};
        wheel = pulse = 0.0f;
        moved_x = moved_y = aim_x = aim_y = roll = energy = 0.0f;
    }

    /// Every few milliseconds. `dead_zone`: how much of the middle the title ignores. `looks`: the
    /// mouse turns the head. `menu`: how its things are ordered, for the wheel. In a headset the
    /// keys that move the left stick go through it as well, as the D-pad.
    Played Play(float dt, bool steering, float dead_zone, bool looks = true,
                Wheeled menu = Wheeled::Nowhere) {
        std::scoped_lock lock{mutex};
        dt = std::clamp(dt, 0.0f, 0.05f);
        const float x = std::exchange(moved_x, 0.0f) * settings.speed;
        const float y = std::exchange(moved_y, 0.0f) * settings.speed;
        Played played;
        played.look_around = steering && looks && Held(Do::Look);
        if (steering && !played.look_around) {
            aim_x += x / Counts;
            aim_y += (settings.reversed ? -y : y) / Counts;
            const float size = std::hypot(aim_x, aim_y);
            if (size > Reach) {
                aim_x *= Reach / size;
                aim_y *= Reach / size;
            }
        } else {
            if (!steering) {
                aim_x = aim_y = 0.0f;
            }
            played.look_x = looks ? x * LookTurn : 0.0f;
            played.look_y = looks ? y * LookTurn : 0.0f;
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
        const bool keys_choose = menu != Wheeled::Nowhere && !looks;
        if (keys_choose) {
            roll = energy = 0.0f;
        } else {
            toward(roll, Do::RollLeft, Do::RollRight);
            toward(energy, Do::Faster, Do::Slower);
        }
        Stick(played.state, Pad::LeftX, roll, energy, dead_zone);

        const auto button = [&](Pad pad, bool on) {
            if (on) {
                played.state[static_cast<size_t>(pad)] = 255;
            }
        };
        button(Pad::R2, Held(Do::Fire));
        button(Pad::L2, Held(Do::Lock));
        const auto pressed = [&](Do what) {
            const float left_of_it = tapped[static_cast<size_t>(what)];
            return Held(what) || (menu != Wheeled::Nowhere && left_of_it > 0.0f);
        };
        button(Pad::Cross, pressed(Do::Select));
        button(Pad::Circle, pressed(Do::Back));
        button(Pad::L1, Held(Do::Shield));
        button(Pad::R1, Held(Do::Missile));
        button(Pad::Triangle, Held(Do::Boost));
        button(Pad::Square, Held(Do::Square));
        button(Pad::R3, Held(Do::Level));
        button(Pad::Options, Held(Do::Options));
        button(Pad::TouchPad, Held(Do::Touchpad));
        pulse = std::max(pulse - dt, 0.0f);
        if (menu == Wheeled::Nowhere) {
            wheel = pulse = 0.0f;
        } else if (pulse == 0.0f && std::abs(wheel) >= 1.0f) {
            wheel_up = wheel > 0.0f;
            wheel += wheel_up ? -1.0f : 1.0f;
            pulse = WheelPress + WheelRest;
        }
        const bool down = pulse > WheelRest && menu == Wheeled::Down;
        const bool across = pulse > WheelRest && menu == Wheeled::Across;
        const auto way = [&](Do arrow, Do stick) {
            return pressed(arrow) || (keys_choose && pressed(stick));
        };
        button(Pad::Up, way(Do::Up, Do::Faster) || (down && wheel_up));
        button(Pad::Down, way(Do::Down, Do::Slower) || (down && !wheel_up));
        button(Pad::Left, way(Do::Left, Do::RollLeft) || (across && wheel_up));
        button(Pad::Right, way(Do::Right, Do::RollRight) || (across && !wheel_up));
        for (float& one : tapped) {
            one = std::max(one - dt, 0.0f);
        }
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
    std::array<float, DoCount> tapped{}; // how long each is pressed yet, at least
    float moved_x{}, moved_y{};
    float aim_x{}, aim_y{};
    float roll{}, energy{};
    float wheel{}, pulse{};
    bool wheel_up{};
};
inline Player player;

/// Whether they play now, and not a gamepad or a flight stick
inline std::atomic_bool plays{false};

} // namespace Input::KeyboardMouse
