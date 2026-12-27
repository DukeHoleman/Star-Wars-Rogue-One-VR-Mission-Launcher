// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "core/vr/desktop_sim.h"

namespace Vulkan {

/// What the title's reticle looks like from one moment to the next. It goes by the title's own data
/// for it (XP_VR/UI/InGame/Widgets/GazeReticule_Frontend): the same timelines, the same curves, the
/// same angles. Drawn by MenuReticle on the monitor and by post_process.frag in a headset.
class Reticle {
public:
    struct Shape {
        float hollow;   // how much of the hollow circle is seen
        float full;     // and of the full one with its frame and shadow
        float circle;   // the size of that,
        float frame;    // of its frame and shadow,
        float turned;   // how far the frame is turned, in degrees,
        float coloured; // and from black to gold
        float arrow;    // how much of the arrow is seen
        float way;      // where to, in radians from the right on, clockwise
    };
    /// A size of 1 as a tangent
    static constexpr float Unit = 2.0f / 1440.0f;

    Shape Next(const DesktopSim01::Aim& aim, float dt) {
        if (aim.beside) {
            last = aim;
        } else {
            last.degrees = 180.0f;
        }
        if (aim.on != hovered) {
            // "Hovering" went on or off: two timelines each, and the one that loops
            hovered = aim.on;
            since = 0.0f;
        } else {
            since += dt;
        }
        // Everything but the arrow, and the arrow, by how far away the thing is in degrees
        const float seen =
            last.alpha * (last.wide
                              ? Curve({{0.0f, 1.0f}, {25.0f, 1.0f}, {30.0f, 0.0f}}, last.degrees)
                              : Curve({{0.0f, 1.0f}, {12.0f, 1.0f}, {15.0f, 0.0f}}, last.degrees));
        const float arrow =
            last.alpha *
            (last.wide
                 ? Curve({{6.0f, 0.0f}, {10.0f, 1.0f}, {25.0f, 1.0f}, {30.0f, 0.0f}}, last.degrees)
                 : Curve({{3.0f, 0.0f}, {5.0f, 1.0f}, {12.0f, 1.0f}, {15.0f, 0.0f}}, last.degrees));
        Shape shape{};
        if (hovered) {
            // The full circle, its frame and the shadow grow in a quarter of a second. The hollow
            // circle goes a moment later.
            const float grown = std::min(since / 0.25f, 1.0f);
            // For as long as it is hovered, three seconds over and over: once around, and a beat
            const float time = std::fmod(since, 3.0f);
            const float beat =
                Curve({{0.0f, 1.0f}, {0.15f, 2.0f}, {0.35f, 0.75f}, {0.7f, 1.0f}}, time);
            shape.hollow = seen * Curve({{0.1f, 1.0f}, {0.12f, 0.0f}}, since);
            shape.full = seen;
            shape.circle = grown;
            shape.frame = grown * beat;
            shape.turned = 359.0f * time / 3.0f;
            shape.coloured = Curve({{0.0f, 0.0f}, {0.05f, 1.0f}}, since);
            was_full = true;
        } else {
            // They shrink in a tenth of a second, and the hollow circle is back.
            const float left = was_full ? 1.0f - std::min(since / 0.1f, 1.0f) : 0.0f;
            if (left > 0.0f) {
                shape.full = seen;
                shape.circle = shape.frame = left;
                shape.coloured = 1.0f;
            } else {
                was_full = false;
            }
            const float back = Curve({{0.0f, 0.0f}, {0.078f, 1.0f}}, since);
            shape.hollow = seen * back;
            if (last.x != 0.0f || last.y != 0.0f) {
                shape.arrow = arrow * back;
                shape.way = std::atan2(-last.y, last.x);
            }
        }
        return shape;
    }

private:
    struct Key {
        float at;
        float value;
    };

    /// As the title has them: level at each key
    static float Curve(std::initializer_list<Key> keys, float at) {
        const Key* before = keys.begin();
        if (at <= before->at) {
            return before->value;
        }
        for (const Key* key = before + 1; key != keys.end(); before = key++) {
            if (at < key->at) {
                const float t = (at - before->at) / (key->at - before->at);
                return before->value + (key->value - before->value) * t * t * (3.0f - 2.0f * t);
            }
        }
        return before->value;
    }

    DesktopSim01::Aim last{.degrees = 180.0f};
    bool hovered{};
    bool was_full{};
    float since{10.0f};
};

} // namespace Vulkan
