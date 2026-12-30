// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reads the flight stick of flight_stick.h and hands what it does to the first controller.
// A gamepad that is connected as well goes on working: whichever was used last plays.

#pragma once

#ifdef _WIN32

#include <chrono>
#include <cstring>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>

#include <windows.h>

#include <mmsystem.h>

#include "common/logging/log.h"
#include "common/path_util.h"
#include "common/singleton.h"
#include "common/thread.h"
#include "core/battlefront_flight.h"
#include "core/battlefront_switches.h"
#include "input/controller.h"
#include "input/flight_stick.h"
#include "input/keyboard_mouse.h"
#include "input/pad_send.h"
#include "input/pad_source.h"

#pragma comment(lib, "winmm.lib")

namespace Input::FlightStick {

struct Device {
    UINT id{};
    JOYCAPSW caps{};
};

/// Windows makes its list of sticks once for each program. One that is connected later is not in it
/// until Windows is told to look again, which is only worth it when something was connected.
inline void LookAgain() {
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0) {
        return;
    }
    static UINT known = count;
    static int again = 0;
    if (count != known) {
        known = count;
        again = 3; // it may take a moment until the new one answers
    }
    if (again > 0) {
        --again;
        joyConfigChanged(0);
    }
}

inline std::optional<Device> FindDevice(const Settings& settings) {
    LookAgain();
    const UINT count = joyGetNumDevs();
    for (UINT id = 0; id < count; ++id) {
        JOYINFOEX info{};
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNALL;
        Device device{id, {}};
        if (joyGetPosEx(id, &info) == JOYERR_NOERROR &&
            joyGetDevCapsW(id, &device.caps, sizeof(device.caps)) == JOYERR_NOERROR &&
            device.caps.wMid == settings.vendor && device.caps.wPid == settings.product) {
            return device;
        }
    }
    return std::nullopt;
}

inline bool Read(const Device& device, Reading& reading) {
    JOYINFOEX info{};
    info.dwSize = sizeof(info);
    info.dwFlags = JOY_RETURNALL;
    if (joyGetPosEx(device.id, &info) != JOYERR_NOERROR) {
        return false;
    }
    const auto& caps = device.caps;
    const auto part = [](DWORD value, UINT low, UINT high) {
        return high <= low ? 0.0f
                           : std::clamp((static_cast<float>(value) - static_cast<float>(low)) /
                                                static_cast<float>(high - low) * 2.0f -
                                            1.0f,
                                        -1.0f, 1.0f);
    };
    const bool has_z = (caps.wCaps & JOYCAPS_HASZ) != 0;
    const bool has_r = (caps.wCaps & JOYCAPS_HASR) != 0;
    const bool has_u = (caps.wCaps & JOYCAPS_HASU) != 0;
    const bool has_v = (caps.wCaps & JOYCAPS_HASV) != 0;
    reading.axes = {part(info.dwXpos, caps.wXmin, caps.wXmax),
                    part(info.dwYpos, caps.wYmin, caps.wYmax),
                    has_z ? part(info.dwZpos, caps.wZmin, caps.wZmax) : 0.0f,
                    has_r ? part(info.dwRpos, caps.wRmin, caps.wRmax) : 0.0f,
                    has_u ? part(info.dwUpos, caps.wUmin, caps.wUmax) : 0.0f,
                    has_v ? part(info.dwVpos, caps.wVmin, caps.wVmax) : 0.0f};
    reading.buttons = info.dwButtons;
    reading.hat = (caps.wCaps & JOYCAPS_HASPOV) != 0 && info.dwPOV <= 35999
                      ? static_cast<int>(info.dwPOV)
                      : NotHeld;
    return true;
}

inline void Run(Settings settings) {
    using namespace std::chrono_literals;
    Common::SetCurrentThreadName("shadPS4:FlightStick");
    std::optional<Device> device;
    // (Never destroyed: the gamepad's side may ask until the very end.)
    struct Shared {
        std::mutex mutex;
        Settings settings;
        Turn turn;
        PadState sent = AtRest();
    };
    static Shared& shared = *new Shared{.settings = settings, .turn = Turn{settings}};
    auto& mutex = shared.mutex;
    auto& turn = shared.turn;
    auto& sent = shared.sent;
    gamepad_used = [] {
        std::scoped_lock lock{shared.mutex};
        if (shared.turn.GamepadUsed()) {
            // What the stick held is let go of, and the engine is the gamepad's.
            energy = -1.0f;
            SetPlayer(false);
            auto_level.Button(AutoLevel::Source::FlightStick, false, 0.0);
            Send(*(*Common::Singleton<GameControllers>::Instance())[0], AtRest(), shared.sent,
                 false);
            shared.sent = AtRest();
            LOG_INFO(Input, "Something else was used: the flight stick waits");
        }
    };
    int failures = 0;
    u32 changes = bound.changes;
    for (;;) {
        auto* const controller = (*Common::Singleton<GameControllers>::Instance())[0];
        if (!device) {
            device = FindDevice(settings);
            if (!device) {
                std::this_thread::sleep_for(2s);
                continue;
            }
            Reading first;
            Read(*device, first);
            {
                std::scoped_lock lock{mutex};
                turn.Begin(first);
            }
            failures = 0;
            present = true;
            LOG_INFO(Input, "Flight stick {:04x}:{:04x} connected: {} axes, {} buttons",
                     settings.vendor, settings.product, device->caps.wNumAxes,
                     device->caps.wNumButtons);
        }
        Reading reading;
        if (!Read(*device, reading)) {
            if (++failures >= 25) {
                LOG_WARNING(Input, "The flight stick is gone");
                device.reset();
                present = false;
                std::scoped_lock lock{mutex};
                energy = -1.0f;
                SetPlayer(false);
                auto_level.Button(AutoLevel::Source::FlightStick, false, 0.0);
                Send(*controller, AtRest(), sent, false);
                sent = AtRest();
            }
            std::this_thread::sleep_for(20ms);
            continue;
        }
        failures = 0;
        if (controller->user_id == Libraries::UserService::ORBIS_USER_SERVICE_USER_ID_INVALID) {
            std::this_thread::sleep_for(100ms); // nobody plays yet
            continue;
        }
        const auto seconds = [] {
            return std::chrono::duration<double>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        };
        if (const u32 latest = bound.changes; latest != changes) {
            changes = latest;
            settings.sources = bound.All();
            std::scoped_lock lock{mutex};
            turn.Rebind(settings.sources, reading);
        }
        if (catcher.Feed(reading, seconds())) {
            // The player chooses something for BattlefrontMenu.
            std::scoped_lock lock{mutex};
            turn.Begin(reading);
            if (turn.StickPlays()) {
                Send(*controller, AtRest(), sent, false);
                sent = AtRest();
            }
            std::this_thread::sleep_for(8ms);
            continue;
        }
        bool all = false;
        const PadState state = Play(settings, reading, dead_zone[0]);
        {
            std::scoped_lock lock{mutex};
            const bool played = turn.StickPlays();
            const double now = seconds();
            if (turn.Update(reading)) {
                if (FirstPadSource().GamepadUsed(now)) {
                    controller->SetHeadsetPlays(false);
                    all = true;
                }
                if (!played) {
                    LOG_INFO(Input, "The flight stick was used: it plays");
                }
            }
            if (turn.StickPlays() && !controller->ReadState().connected) {
                controller->ConnectController(nullptr);
                all = true;
            }
            if (turn.StickPlays()) {
                constexpr auto up = static_cast<size_t>(Pad::Up);
                if (state[up] != 0 && sent[up] == 0) {
                    targeting_key.Press();
                }
                Send(*controller, state, sent, all);
                sent = state;
                auto_level.Button(AutoLevel::Source::FlightStick,
                                  state[static_cast<size_t>(Pad::R3)] != 0, now);
            }
            // (The headset's own controllers take turns with both, see PadSource.)
            const bool plays = turn.StickPlays() && !FirstPadSource().HeadsetPlays();
            energy = plays ? EnergyOf(settings, reading) : -1.0f;
            SetPlayer(plays);
        }
        std::this_thread::sleep_for(8ms);
    }
}

/// Once a title's window is there, before the title itself is loaded.
inline void Start(std::string_view title) {
    static bool started = false;
    if (started) {
        return;
    }
    started = true;
    std::ifstream file{Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "flightstick.ini"};
    Settings settings = file ? ParseSettings(file) : Settings{};
    if (const auto& ticked = Core::BattlefrontSwitches::ticked;
        title == "CUSA00640" && ticked.found) {
        // From another launcher: these are as they are ticked there, also if there is a file.
        settings.roll = ticked.roll;
        settings.gamepad_no_dead_zone = ticked.no_dead_zone;
        settings.head_tilt = ticked.head_tilt;
    }
    for (size_t i = 0; i < gamepad_axes.size(); ++i) {
        gamepad_axes[i] = settings.gamepad_axes[i];
    }
    gamepad_level = settings.gamepad_level;
    gamepad_targeting = settings.gamepad_targeting;
    KeyboardMouse::player.Choose({settings.mouse_speed, settings.mouse_reversed});
    if (file.is_open()) {
        file.clear(); // it was read to its end
        file.seekg(0);
        KeyboardMouse::Bind(KeyboardMouse::ParseKeys(file));
    }
    // (Also while the gamepad is chosen: whichever is used plays.)
    const bool stick = settings.vendor != 0;
    bound.Set(settings.sources);
    bound.chosen = stick;
    KeyboardMouse::layout_words = [](KeyboardMouse::Key key) -> std::string {
        std::array<wchar_t, 40> wide{};
        std::array<char, 120> text{};
        const int size = GetKeyNameTextW(static_cast<LONG>(key) << 16, wide.data(),
                                         static_cast<int>(wide.size()));
        CharUpperBuffW(wide.data(), static_cast<DWORD>(std::max(size, 0)));
        const int length =
            WideCharToMultiByte(CP_UTF8, 0, wide.data(), std::max(size, 0), text.data(),
                                static_cast<int>(text.size()) - 1, nullptr, nullptr);
        return {text.data(), static_cast<size_t>(std::max(length, 0))};
    };
    if (stick) {
        device_id = static_cast<u32>(settings.vendor) << 16 | settings.product;
    }
    DesktopSim01::lean_wanted = settings.head_tilt;
    if (title == "CUSA00640") {
        Core::BattlefrontFlight::hooks = {
            [](u64 from, void* to, u64 size) {
                SIZE_T copied = 0;
                return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from),
                                         to, size, &copied) != 0 &&
                       copied == size;
            },
            [](const char* what, u64 address) { LOG_INFO(Input, "{} ({:#x})", what, address); },
            settings.roll,
            settings.gamepad_no_dead_zone || settings.roll ||
                (stick && (settings.no_dead_zone || settings.direct_throttle))};
        ChooseGamepadExact(settings.gamepad_no_dead_zone);
    }
    keyboard_begins = keyboard_chosen = settings.keyboard && !settings.on;
    if (stick) {
        std::thread{Run, settings}.detach();
    }
}

} // namespace Input::FlightStick

#endif
