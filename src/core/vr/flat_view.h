// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <numbers>
#include <string>

namespace Core::Vr {

/// Without a headset a title for one can be played on the monitor like any other: one picture over
/// the whole window, from the middle of the head, instead of what each eye would see through its
/// lens. (Read from desktop.ini in the user folder.)
struct FlatView {
    bool on{true};
    /// Degrees from the top of the picture to its bottom
    float field_of_view{90.0f};
    /// The title is told of a wide display as well, so that its pictures have as many pixels to the
    /// side as they need. Else they are as they are for a headset, and get stretched.
    bool wide{true};

    static constexpr float Aspect = 16.0f / 9.0f;

    float TanVertical() const {
        return std::tan(field_of_view * std::numbers::pi_v<float> / 360.0f);
    }
    float TanHorizontal() const {
        return TanVertical() * Aspect;
    }
};

inline constexpr const char* FlatViewText =
    "# How the mission is shown on the monitor when no headset is used.\n"
    "# view: flat (one picture over the whole window) or eyes (what a headset would show)\n"
    "view=flat\n"
    "# fov: how much is seen from top to bottom, in degrees, 40 to 100\n"
    "fov=90\n"
    "# wide: 1 draws wide pictures. If the game does not start with it: 0\n"
    "wide=1\n";

inline FlatView ParseFlatView(std::istream& file) {
    FlatView view;
    std::string line;
    while (std::getline(file, line)) {
        std::erase_if(line, [](unsigned char c) { return std::isspace(c) != 0; });
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        if (key == "view") {
            view.on = value != "eyes";
        } else if (key == "wide") {
            view.wide = value != "0";
        } else if (key == "fov") {
            const float degrees = std::strtof(value.c_str(), nullptr);
            if (std::isfinite(degrees) && degrees > 0.0f) {
                view.field_of_view = std::clamp(degrees, 40.0f, 100.0f);
            }
        }
    }
    return view;
}

} // namespace Core::Vr
