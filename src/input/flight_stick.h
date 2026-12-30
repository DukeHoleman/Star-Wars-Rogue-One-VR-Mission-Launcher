// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// A flight stick that plays the first player's controller, for titles that know no such thing.
//
// "flightstick.ini" in the user folder says what does what. Launchers write it:
//   on=1
//   device=044f:b67b          vendor and product, as the USB device gives them
//   right_x=X+                a stick's axis: X Y Z R U V, + the same way or - the other way
//   left_y=Z+                 (a controller's stick is at its greatest to the right and down)
//   gamepad_no_dead_zone=1   for whoever plays with a gamepad, also without a flight stick
//   pad_left_x=RX+           the game's stick from the gamepad's: LX LY RX RY, + or - as below
//   pad_target=up            and for the targeting computer. The flight stick's is up
//   pad_level=r3             the gamepad's button for AutoLevel. The flight stick's is r3
//   roll=1                   Battlefront's X-wing rolls with the left stick sideways, for both
//   head_tilt=0              on the desktop, the head stays still while the player steers
//   keyboard=1, mouse_speed=100, mouse_reverse=0   see keyboard_mouse.h
//   no_dead_zone=1            begin where the title begins to listen
//   direct_throttle=1         left_y sets the engine and is no stick
//   r2=B1                     a button, counted from 1, or the hat: HU HR HD HL
//
// This part knows nothing of Windows, see flight_stick_windows.h for that.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <istream>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

#include "common/types.h"

namespace Input::FlightStick {

/// Whether one is connected and used, for those who ask whether anything plays the controller.
inline std::atomic_bool present{false};

/// How far the throttle is forward, 0 to 1, for titles whose engine can be set. Below 0: not used.
/// (See core/battlefront_flight.h.)
inline std::atomic<float> energy{-1.0f};

/// The flight stick and a gamepad take turns: whichever was used last plays, engine and all. The
/// gamepad's side calls this with each use of it, before its own input is passed on.
inline std::atomic<void (*)()> gamepad_used{nullptr};

/// The player chose keyboard and mouse: they play from the start (see keyboard_mouse.h).
inline std::atomic_bool keyboard_begins{false};
/// The same for as long as the title runs. In a headset they only play if they were chosen.
inline std::atomic_bool keyboard_chosen{false};

/// Vendor and product of the flight stick, in case it passes for a gamepad too.
inline std::atomic<u32> device_id{0};

/// The gamepad's stick axes as the player wants them, by the number SDL gives them: left x and y,
/// right x and y. What each one is for the title, with the highest bit if it is turned around.
constexpr u8 TurnedAround = 0x80;
inline std::array<std::atomic<u8>, 4> gamepad_axes{0, 1, 2, 3};

/// Changes an axis and its value (-32768 to 32767) to what the title is to get.
inline void GamepadAxis(u8& axis, s16& value) {
    if (axis >= gamepad_axes.size()) {
        return; // a trigger
    }
    const u8 wanted = gamepad_axes[axis];
    axis = wanted & 3;
    if ((wanted & TurnedAround) != 0) {
        value = static_cast<s16>(std::min(-static_cast<int>(value), 32767));
    }
}

/// Whether a ship that can roll comes back to level by itself, which the player switches while
/// flying: a button held for some time turns it on, pressed once more off again. Rolling the ship
/// far enough turns it off as well.
class AutoLevel {
public:
    static constexpr double HoldSeconds = 1.0;
    static constexpr float OffDegrees = 45.0f;

    enum class Source : u8 { FlightStick = 1, Gamepad = 2, Keyboard = 4 };

    /// May be told the same again and again. Times are in seconds of any one steady clock.
    void Button(Source source, bool down, double now) {
        std::scoped_lock lock{mutex};
        const u8 bit = static_cast<u8>(source);
        if (down == ((held & bit) != 0)) {
            return;
        }
        held ^= bit;
        if (down) {
            since = now;
            counts = !on; // what turns it off does not turn it on again
            on = false;
        }
    }

    bool IsOn(double now) {
        std::scoped_lock lock{mutex};
        if (held != 0 && counts && now - since >= HoldSeconds) {
            counts = false;
            on = true;
            reached = false;
        }
        return on;
    }

    /// How far the ship is from level, 0 to 180. Turned on upside down it has to get close to
    /// level first, before rolling it away again turns it off.
    void At(float degrees, bool player_rolls) {
        std::scoped_lock lock{mutex};
        reached = reached || degrees < OffDegrees - 10.0f;
        if (on && reached && player_rolls && degrees > OffDegrees) {
            on = false;
        }
    }

private:
    std::mutex mutex;
    double since{};
    u8 held{};
    bool counts{};
    bool on{};
    bool reached{};
};
inline AutoLevel auto_level;

/// The gamepad's button for it.
inline std::atomic<u8> gamepad_level{8};

/// The size of the round middle of a stick that the title ignores, and of the cross through it.
/// The title's own code writes them here. The third is how large the first may be: 1 leaves it as
/// it is. The flight stick begins beyond the title's own, so this is only for the gamepad.
alignas(16) inline volatile float dead_zone[3]{0.22f, 0.0f, 1.0f};

/// What is left of it for a gamepad. (The emulator has taken away what a worn stick says at rest.)
constexpr float GamepadDeadZone = 0.02f;

constexpr int AxisCount = 6;
constexpr int NotHeld = -1;

/// The cockpit's targeting computer goes up or down, see BattlefrontFlight::Targeting.
class TargetingKey {
public:
    void Press() {
        pressed = Now();
    }
    /// A press is forgotten soon where there is no such thing.
    bool Waits() const {
        const s64 at = pressed;
        return at != 0 && Now() - at < 300'000'000;
    }
    /// For some frames already
    bool WaitsLong() const {
        return Waits() && Now() - pressed > 80'000'000;
    }
    /// Not faster than the title's own button
    bool Take() {
        if (!Waits() || pressed.exchange(0) == 0 || Now() - taken < 250'000'000) {
            return false;
        }
        taken = Now();
        return true;
    }

private:
    static s64 Now() {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }
    std::atomic<s64> pressed{0};
    std::atomic<s64> taken{0};
};
inline TargetingKey targeting_key;
/// The gamepad's button for it, as SDL counts them: D-pad up. 255: none
inline std::atomic<u8> gamepad_targeting{11};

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
    LeftX,
    LeftY,
    RightX,
    RightY, // the axes come first
    L2,
    R2,
    L1,
    R1,
    L3,
    R3,
    Cross,
    Circle,
    Square,
    Triangle,
    Up,
    Right,
    Down,
    Left,
    Options,
    TouchPad,
    Count
};
constexpr size_t PadCount = static_cast<size_t>(Pad::Count);
constexpr size_t PadAxes = 4;
constexpr std::array<std::string_view, PadCount> PadNames{
    "left_x", "left_y", "right_x", "right_y", "l2",      "r2",      "l1",
    "r1",     "l3",     "r3",      "cross",   "circle",  "square",  "triangle",
    "up",     "right",  "down",    "left",    "options", "touchpad"};

struct Settings {
    bool on{};
    u16 vendor{};
    u16 product{};
    bool no_dead_zone{};
    bool gamepad_no_dead_zone{};
    bool roll{};
    bool head_tilt{true};
    u8 gamepad_level{8};
    u8 gamepad_targeting{11};
    /// For each of the gamepad's stick axes the one that the title gets, see GamepadAxis.
    std::array<u8, 4> gamepad_axes{0, 1, 2, 3};
    bool direct_throttle{};
    bool keyboard{};
    float mouse_speed{1.0f};
    bool mouse_reversed{};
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
    std::array<int, 4> gamepad{-1, -1, -1, -1};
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
        } else if (key == "no_dead_zone") {
            settings.no_dead_zone = value == "1";
        } else if (key == "gamepad_no_dead_zone") {
            settings.gamepad_no_dead_zone = value == "1";
        } else if (key == "roll") {
            settings.roll = value == "1";
        } else if (key == "head_tilt") {
            settings.head_tilt = value != "0";
        } else if (key == "keyboard") {
            settings.keyboard = value == "1";
        } else if (key == "mouse_reverse") {
            settings.mouse_reversed = value == "1";
        } else if (key == "mouse_speed") {
            int percent = 0;
            for (const char c : value) {
                percent = c >= '0' && c <= '9' && percent <= 1000 ? percent * 10 + (c - '0') : 0;
            }
            if (percent >= 10 && percent <= 500) {
                settings.mouse_speed = static_cast<float>(percent) / 100.0f;
            }
        } else if (key == "direct_throttle") {
            settings.direct_throttle = value == "1";
        } else if (key == "device" && value.size() == 9 && value[4] == ':') {
            settings.vendor = hex(value.substr(0, 4));
            settings.product = hex(value.substr(5));
        } else if (key == "pad_level" || key == "pad_target") {
            const bool level = key == "pad_level";
            if (!level && value == "none") {
                settings.gamepad_targeting = 255;
            }
            // As SDL counts a gamepad's buttons
            constexpr std::array<std::pair<std::string_view, u8>, 7> buttons{{{"square", 2},
                                                                              {"l3", 7},
                                                                              {"r3", 8},
                                                                              {"up", 11},
                                                                              {"down", 12},
                                                                              {"left", 13},
                                                                              {"right", 14}}};
            for (const auto& [name, number] : buttons) {
                if (name == value) {
                    (level ? settings.gamepad_level : settings.gamepad_targeting) = number;
                }
            }
        } else if (key.starts_with("pad_") && value.size() == 3) {
            const auto name = std::ranges::find(PadNames, key.substr(4));
            const size_t to = static_cast<size_t>(name - PadNames.begin());
            const size_t side = std::string_view{"LR"}.find(value[0]);
            const size_t way = std::string_view{"XY"}.find(value[1]);
            if (to < PadAxes && side < 2 && way < 2) {
                gamepad[side * 2 + way] =
                    static_cast<int>(to) | (value[2] == '-' ? TurnedAround : 0);
            }
        } else {
            const auto name = std::ranges::find(PadNames, key);
            if (name != PadNames.end()) {
                settings.sources[static_cast<size_t>(name - PadNames.begin())] = ParseSource(value);
            }
        }
    }
    // Each one has to do something, and with four of each none is there twice.
    if (std::ranges::find(gamepad, -1) == gamepad.end()) {
        std::ranges::copy(gamepad, settings.gamepad_axes.begin());
    }
    return settings;
}

/// Whether the flight stick plays, and not a gamepad.
inline std::atomic_bool stick_plays{false};
/// A gamepad's sticks work from the middle.
inline std::atomic_bool gamepad_exact{false};

/// Each time it may have changed who plays.
inline void SetPlayer(bool stick) {
    stick_plays = stick;
    dead_zone[2] = gamepad_exact && !stick ? GamepadDeadZone : 1.0f;
}

/// The player may change it while he plays, see BattlefrontOptions.
inline void ChooseGamepadExact(bool exact) {
    gamepad_exact = exact;
    SetPlayer(stick_plays);
}

/// Nothing happens close to the middle, and what is beyond begins at nothing.
inline float WithoutMiddle(float value, float middle) {
    const float size = std::min(std::abs(value), 1.0f);
    if (size <= middle) {
        return 0.0f;
    }
    return std::copysign((size - middle) / (1.0f - middle), value);
}

/// Two axes that the title takes for one stick, so that what it does not ignore begins at once.
inline void BeyondDeadZone(float& x, float& y, float dead_zone_size) {
    const float size = std::sqrt(x * x + y * y);
    if (size <= 0.0f || !(dead_zone_size > 0.0f) || dead_zone_size >= 0.9f) {
        return;
    }
    const float wanted = dead_zone_size + (1.0f - dead_zone_size) * std::min(size, 1.0f);
    x *= wanted / size;
    y *= wanted / size;
}

inline float AxisOf(const Source& source, const Reading& reading) {
    const float value = reading.axes[static_cast<size_t>(source.number)];
    return source.reversed ? -value : value;
}

/// How far the throttle is forward, 0 to 1, or -1 if it does not set the engine.
inline float EnergyOf(const Settings& settings, const Reading& reading) {
    const Source& throttle = settings.sources[static_cast<size_t>(Pad::LeftY)];
    if (!settings.direct_throttle || throttle.kind != Source::Kind::Axis) {
        return -1.0f;
    }
    // (Both ends are reached a little early: not every throttle gets there.)
    return std::clamp(0.5f - AxisOf(throttle, reading) * 0.515f, 0.0f, 1.0f);
}

inline bool HatHeld(int hat, int side) {
    if (hat < 0 || hat >= 36000) {
        return false;
    }
    int away = std::abs(hat - side * 9000);
    away = std::min(away, 36000 - away);
    return away <= 4500; // between two sides both are held
}

inline PadState Play(const Settings& settings, const Reading& reading,
                     float dead_zone_size = 0.22f) {
    PadState state = AtRest();
    std::array<float, PadAxes> sticks{};
    for (size_t i = 0; i < PadCount; ++i) {
        const Source& source = settings.sources[i];
        const auto pad = static_cast<Pad>(i);
        const bool is_axis = i < PadAxes;
        switch (source.kind) {
        case Source::Kind::None:
            break;
        case Source::Kind::Axis: {
            const float value = AxisOf(source, reading);
            if (is_axis) {
                if (pad == Pad::LeftY && settings.direct_throttle) {
                    break;
                }
                // The throttle has a notch in its middle, and a twisted grip never rests well.
                const bool exact = settings.no_dead_zone;
                const float middle = pad == Pad::LeftX   ? (exact ? 0.025f : 0.10f)
                                     : pad == Pad::LeftY ? 0.08f
                                                         : (exact ? 0.012f : 0.04f);
                sticks[i] = WithoutMiddle(value, middle);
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
    if (settings.no_dead_zone) {
        BeyondDeadZone(sticks[0], sticks[1], dead_zone_size);
        BeyondDeadZone(sticks[2], sticks[3], dead_zone_size);
    }
    for (size_t i = 0; i < PadAxes; ++i) {
        // (A button can play a stick as well, and has set it already.)
        if (sticks[i] != 0.0f) {
            state[i] =
                std::clamp(static_cast<int>(std::lround(127.5f + sticks[i] * 127.5f)), 0, 255);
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

/// Whose turn it is, the flight stick's or a gamepad's. (Not guarded against several threads.)
class Turn {
public:
    /// It begins with what the player chose, and either can be used from then on.
    explicit Turn(const Settings& settings) : plain{settings}, stick{settings.on} {
        // A use is judged by how far something really moved, and the throttle is one of them.
        plain.no_dead_zone = false;
        plain.direct_throttle = false;
    }

    /// The stick was just connected: where it stands is not a use.
    void Begin(const Reading& reading) {
        counted = Play(plain, reading);
    }

    /// Whether the stick was used since the last time. Then it is its turn.
    bool Update(const Reading& reading) {
        latest = Play(plain, reading);
        if (Used(counted, latest)) {
            counted = latest;
            stick = true;
            return true;
        }
        for (size_t i = PadAxes; i < PadCount; ++i) {
            counted[i] = latest[i]; // let go
        }
        return false;
    }

    /// True if that ends the stick's turn.
    bool GamepadUsed() {
        if (!stick) {
            return false;
        }
        stick = false;
        counted = latest;
        return true;
    }

    bool StickPlays() const {
        return stick;
    }

    /// Other controls do the same things now, see Bound.
    void Rebind(const std::array<Source, PadCount>& sources, const Reading& reading) {
        plain.sources = sources;
        Begin(reading);
        latest = counted;
    }

private:
    Settings plain;
    PadState counted = AtRest();
    PadState latest = AtRest();
    bool stick;
};

// ---- Choosing other controls while the title runs, see BattlefrontMenu -------------------------

/// As it is in the file, see ParseSource
inline std::string TextOf(const Source& source) {
    switch (source.kind) {
    case Source::Kind::Axis:
        return {"XYZRUV"[source.number], source.reversed ? '-' : '+'};
    case Source::Kind::Button:
        return "B" + std::to_string(source.number + 1);
    case Source::Kind::Hat:
        return {'H', "URDL"[source.number]};
    default:
        return "";
    }
}

/// And for the player
inline std::string WordsOf(const Source& source) {
    switch (source.kind) {
    case Source::Kind::Axis:
        return std::string{"XYZRUV"[source.number]} + (source.reversed ? " Axis (-)" : " Axis (+)");
    case Source::Kind::Button:
        return "Button " + std::to_string(source.number + 1);
    case Source::Kind::Hat:
        return std::array{"Hat Up", "Hat Right", "Hat Down", "Hat Left"}[source.number];
    default:
        return "Nothing";
    }
}

/// What of the flight stick does what now. The thread that reads it takes over what is changed
/// here.
class Bound {
public:
    std::array<Source, PadCount> All() {
        std::scoped_lock lock{mutex};
        return sources;
    }
    void Set(const std::array<Source, PadCount>& wanted) {
        std::scoped_lock lock{mutex};
        sources = wanted;
        ++changes;
    }
    /// How often it was changed
    std::atomic<u32> changes{0};
    /// Whether the player has chosen a flight stick at all
    std::atomic_bool chosen{false};

private:
    std::mutex mutex;
    std::array<Source, PadCount> sources{};
};
inline Bound bound;

/// Waits for the player to move or press what he wants to use. Meanwhile the title gets nothing of
/// the flight stick.
class Catcher {
public:
    /// Nothing may have moved for so many seconds before it counts: the player has just chosen the
    /// line, maybe with this same stick.
    static constexpr double Still = 0.35;
    /// So far an axis has to go
    static constexpr float Far = 0.7f;
    /// Until what was pressed is let go of, at most
    static constexpr double LetGo = 2.0;

    /// `up`: the axis is moved to where the controller's stick is at its lowest.
    void Begin(bool axis_, bool up_) {
        std::scoped_lock lock{mutex};
        axis = axis_;
        up = up_;
        state = State::Settling;
        since = -1.0;
        found = {};
    }

    void Stop() {
        std::scoped_lock lock{mutex};
        state = State::Idle;
        found = {};
    }

    /// Whoever reads the flight stick calls this each time. True if nothing is for the title.
    bool Feed(const Reading& reading, double now) {
        std::scoped_lock lock{mutex};
        switch (state) {
        case State::Idle:
            return false;
        case State::Settling:
            if (since < 0.0 || !Same(reading)) {
                base = reading;
                since = now;
            } else if (now - since >= Still) {
                state = State::Waiting;
            }
            return true;
        case State::Waiting:
            found = axis ? Moved(reading) : Pressed(reading);
            if (found.kind != Source::Kind::None) {
                state = State::Releasing;
                since = now;
            }
            return true;
        default:
            if (((reading.buttons & ~base.buttons) == 0 && reading.hat == base.hat) ||
                now - since > LetGo) {
                state = State::Idle;
                return false;
            }
            return true;
        }
    }

    /// What it was, once
    Source Take() {
        std::scoped_lock lock{mutex};
        return std::exchange(found, {});
    }

private:
    enum class State : u8 { Idle, Settling, Waiting, Releasing };

    bool Same(const Reading& reading) const {
        if (reading.buttons != base.buttons || reading.hat != base.hat) {
            return false;
        }
        for (size_t i = 0; i < AxisCount; ++i) {
            if (std::abs(reading.axes[i] - base.axes[i]) > 0.05f) {
                return false;
            }
        }
        return true;
    }

    /// The axis that was moved most
    Source Moved(const Reading& reading) const {
        size_t best = 0;
        const auto moved = [&](size_t i) { return reading.axes[i] - base.axes[i]; };
        for (size_t i = 1; i < AxisCount; ++i) {
            if (std::abs(moved(i)) > std::abs(moved(best))) {
                best = i;
            }
        }
        if (std::abs(moved(best)) < Far) {
            return {};
        }
        return {Source::Kind::Axis, static_cast<int>(best), (moved(best) > 0.0f) == up};
    }

    Source Pressed(const Reading& reading) const {
        if (const u32 fresh = reading.buttons & ~base.buttons; fresh != 0) {
            return {Source::Kind::Button, std::countr_zero(fresh), false};
        }
        if (base.hat < 0 && reading.hat >= 0 && reading.hat % 9000 == 0) {
            return {Source::Kind::Hat, reading.hat / 9000 % 4, false};
        }
        return {};
    }

    std::mutex mutex;
    State state{};
    bool axis{};
    bool up{};
    double since{};
    Reading base;
    Source found;
};
inline Catcher catcher;

} // namespace Input::FlightStick
