// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>

/// Launchers for shadPS4 show a title's patches with a box to tick for each. In the file for Star
/// Wars Battlefront's X-wing mission some of them are switches of this emulator: what is ticked is
/// known by its name, and the bytes that come with it change nothing, or only the picture's scale.
namespace Core::BattlefrontSwitches {

inline constexpr std::string_view FileName = "Rogue One VR X-Wing Mission.xml";
/// How each name in that file began up to version 1.3
inline constexpr std::string_view NamesBegan = "Rogue One VR X-Wing Mission ";

struct Switches {
    /// The file is there. Then what is not ticked is as in the original.
    bool found{};
    /// The picture for each eye, compared with the console's, or 0
    double eye_scale{};
    /// On the monitor, also if there is a headset. The size of the picture, or 0
    unsigned desktop_width{};
    unsigned desktop_height{};
    /// Frames a second, or 0
    int frame_rate{};
    /// At the mission's own menu, without a changed file
    bool start_at_mission{};
    /// For testing: right in the asteroids, past all menus
    bool start_at_asteroids{};
    bool roll{};
    bool no_dead_zone{};
    bool head_tilt{};
    /// How fast the X-wing rolls, in percent of what is usual here, or 0
    int roll_speed{};
    /// And how fast it turns to where the player aims, in percent of the original
    int aim_speed{};
    /// How late the world is shown, in hundredths of a second, or 0 for the original
    int control_delay{};
    /// In a headset: the ship does not push the head around in the cockpit
    bool no_head_movement{};
    bool no_recenter_message{};

    bool Desktop() const {
        return desktop_width != 0;
    }

    /// One that is ticked, by its name: "Desktop Resolution (1920x1080)". If there are several of a
    /// kind, the largest counts.
    void Take(std::string_view full_name) {
        if (full_name.starts_with(NamesBegan)) {
            full_name.remove_prefix(NamesBegan.size());
        }
        const std::string name{full_name};
        unsigned number = 0;
        unsigned width = 0;
        unsigned height = 0;
        // (With a number up to version 1.3: "Resolution 6 (1920x2160)", "Desktop 3 (1920x1080)".)
        if (std::sscanf(name.c_str(), "VR Resolution (%ux%u)", &width, &height) == 2 ||
            std::sscanf(name.c_str(), "Resolution %u (%ux%u)", &number, &width, &height) == 3) {
            eye_scale = std::max(eye_scale, width / 960.0);
        } else if (std::sscanf(name.c_str(), "Desktop Resolution (%ux%u)", &width, &height) == 2 ||
                   std::sscanf(name.c_str(), "Desktop %u (%ux%u)", &number, &width, &height) == 3) {
            if (width > desktop_width) {
                desktop_width = width;
                desktop_height = height;
            }
        } else if (std::sscanf(name.c_str(), "Frame Rate %u", &number) == 1) {
            frame_rate = std::max(frame_rate, static_cast<int>(number));
        } else if (std::sscanf(name.c_str(), "Roll Speed %u", &number) == 1) {
            roll_speed = std::max(roll_speed, static_cast<int>(std::clamp(number, 100u, 125u)));
        } else if (std::sscanf(name.c_str(), "Aim Speed %u", &number) == 1) {
            aim_speed = std::max(aim_speed, static_cast<int>(std::clamp(number, 100u, 125u)));
        } else if (std::sscanf(name.c_str(), "Control Delay 0.%2u", &number) == 1) {
            // (The shortest counts.)
            const int late = static_cast<int>(std::clamp(number, 1u, 10u));
            control_delay = control_delay == 0 ? late : std::min(control_delay, late);
        } else if (name == "Start at the Mission Menu") {
            start_at_mission = true;
        } else if (name == "Debug Start at the Asteroids") {
            start_at_mission = true;
            start_at_asteroids = true;
        } else if (name == "Roll") {
            roll = true;
        } else if (name == "No Dead Zone") {
            no_dead_zone = true;
        } else if (name == "Head Tilt") {
            head_tilt = true;
        } else if (name == "No Head Movement") {
            no_head_movement = true;
        } else if (name == "No Recenter Message") {
            no_recenter_message = true;
        }
    }

    /// For the log
    std::string Text() const {
        std::string text;
        const auto add = [&](const std::string& one) { text += (text.empty() ? "" : ", ") + one; };
        if (start_at_mission) {
            add(start_at_asteroids ? "start at the asteroids" : "start at the mission's menu");
        }
        if (Desktop()) {
            add("desktop " + std::to_string(desktop_width) + "x" + std::to_string(desktop_height));
        } else if (eye_scale > 0.0) {
            add("a picture of " + std::to_string(static_cast<int>(eye_scale * 960.0 + 0.5)) +
                " for each eye");
        }
        if (frame_rate != 0) {
            add(std::to_string(frame_rate) + " frames a second");
        }
        if (roll) {
            add("roll");
        }
        if (no_dead_zone) {
            add("no dead zone");
        }
        if (head_tilt) {
            add("head tilt");
        }
        if (roll_speed != 0) {
            add("roll speed " + std::to_string(roll_speed) + " %");
        }
        if (aim_speed != 0) {
            add("aim speed " + std::to_string(aim_speed) + " %");
        }
        if (control_delay != 0) {
            add("control delay of " + std::to_string(control_delay) + " hundredths of a second");
        }
        if (no_head_movement) {
            add("no head movement");
        }
        if (no_recenter_message) {
            add("no message to recenter");
        }
        return text.empty() ? "nothing" : text;
    }
};

/// What is ticked now. (Read before the title starts.)
inline Switches ticked;

} // namespace Core::BattlefrontSwitches
