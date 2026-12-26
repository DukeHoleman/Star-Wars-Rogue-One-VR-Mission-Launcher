// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "common/types.h"

namespace Libraries::AudioOut {

/// Turns loud moments down for as long as they last, instead of cutting their tops off. It hands
/// out what it was given the time before, so that it knows what comes and never has to hurry.
struct Limiter {
    static constexpr float Top = 0.97f;
    static constexpr float BackAfterSeconds = 0.25f;

    float gain{1.0f};

    /// Left and right after each other, both turned down alike so that nothing moves.
    void Apply(float* samples, u32 frames, float sample_rate) {
        if (held.size() != size_t{frames} * 2) {
            held.assign(size_t{frames} * 2, 0.0f);
            held_room = 1.0f;
        }
        float peak = 0.0f;
        for (u32 i = 0; i < frames * 2; ++i) {
            peak = std::max(peak, std::abs(samples[i]));
        }
        const float room = peak > Top ? Top / peak : 1.0f;
        const float from = gain;
        const float back =
            gain + (1.0f - gain) * (1.0f - std::exp(-static_cast<float>(frames) /
                                                    (sample_rate * BackAfterSeconds)));
        gain = std::min({back > 0.9999f ? 1.0f : back, room, held_room});
        const float step = (gain - from) / static_cast<float>(frames);
        for (u32 i = 0; i < frames; ++i) {
            const float at = from + step * static_cast<float>(i + 1);
            for (u32 side = 0; side < 2; ++side) {
                const float now = held[i * 2 + side] * at;
                held[i * 2 + side] = samples[i * 2 + side];
                samples[i * 2 + side] = now;
            }
        }
        held_room = room;
    }

private:
    std::vector<float> held;
    float held_room{1.0f};
};

} // namespace Libraries::AudioOut
