// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// What the monitor shows while somebody plays in a headset: one ordinary picture, cut out of the
// left eye's with straight ahead in its middle. The headset's own pictures have nothing to do with it.

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Vulkan::MonitorView {

/// F8: both eyes side by side instead
inline std::atomic_bool both_eyes{false};
/// F9 and F10, in percent
inline std::atomic_int closer{100};

/// Whether the window fills the monitor now, and what changes that (see sdl_window.cpp). F11 too.
inline std::atomic_bool fullscreen{false};
inline void (*choose_fullscreen)(bool wanted){};
/// The same for how large it is otherwise
inline std::atomic_int window_width{1280};
inline void (*choose_window_size)(int width, int height){};

/// How far its corners may be from straight ahead, as a tangent: the round edge that the title draws
/// for the lenses begins at 1.27. In 16:9 that is 95 by 63 degrees.
constexpr float Corner = 1.26f;

/// Where a picture that reaches from -out to in and from top to -bottom has to be drawn, so that the
/// middle part of it fills one of this size.
struct Place {
    float x, y, width, height;
};
inline Place PlaceOf(float out, float in, float top, float bottom, float width, float height,
                     float percent) {
    float across = std::min({Corner / std::hypot(1.0f, height / width), out, in}) * 100.0f / std::max(percent, 100.0f);
    float up = across * height / width;
    if (const float most = std::min(top, bottom); up > most) {
        across *= most / up;
        up = most;
    }
    const float whole_width = width * (out + in) / (2.0f * across);
    const float whole_height = height * (top + bottom) / (2.0f * up);
    return {-whole_width * (out - across) / (out + in), -whole_height * (top - up) / (top + bottom),
            whole_width, whole_height};
}

} // namespace Vulkan::MonitorView
