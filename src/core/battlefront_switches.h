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
inline constexpr std::string_view NamesBegin = "Rogue One VR X-Wing Mission ";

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
    bool roll{};
    bool no_dead_zone{};
    bool head_tilt{};

    bool Desktop() const {
        return desktop_width != 0;
    }

    /// One that is ticked, by its name: "... Desktop 3 (1920x1080)". If there are several of a
    /// kind, the largest counts.
    void Take(std::string_view full_name) {
        if (!full_name.starts_with(NamesBegin)) {
            return;
        }
        const std::string name{full_name.substr(NamesBegin.size())};
        unsigned number = 0;
        unsigned width = 0;
        unsigned height = 0;
        if (std::sscanf(name.c_str(), "Resolution %u (%ux%u)", &number, &width, &height) == 3) {
            eye_scale = std::max(eye_scale, width / 960.0);
        } else if (std::sscanf(name.c_str(), "Desktop %u (%ux%u)", &number, &width, &height) == 3) {
            if (width > desktop_width) {
                desktop_width = width;
                desktop_height = height;
            }
        } else if (std::sscanf(name.c_str(), "Frame Rate %u", &number) == 1) {
            frame_rate = std::max(frame_rate, static_cast<int>(number));
        } else if (name == "Start at the Mission Menu") {
            start_at_mission = true;
        } else if (name == "Roll") {
            roll = true;
        } else if (name == "No Dead Zone") {
            no_dead_zone = true;
        } else if (name == "Head Tilt") {
            head_tilt = true;
        }
    }

    /// For the log
    std::string Text() const {
        std::string text;
        const auto add = [&](const std::string& one) { text += (text.empty() ? "" : ", ") + one; };
        if (start_at_mission) {
            add("start at the mission's menu");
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
        return text.empty() ? "nothing" : text;
    }
};

/// What is ticked now. (Read before the title starts.)
inline Switches ticked;

} // namespace Core::BattlefrontSwitches
