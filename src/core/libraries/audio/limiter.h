// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

#include "common/types.h"

namespace Libraries::AudioOut {

/// Turns loud moments down for as long as they last, instead of cutting their tops off.
struct Limiter {
    static constexpr float Top = 0.97f;
    static constexpr u32 ShortestFrames = 16; // to turn down in, a third of a millisecond
    static constexpr float BackAfterSeconds = 0.25f;

    float gain{1.0f};

    /// Left and right after each other, both turned down alike so that nothing moves.
    void Apply(float* samples, u32 frames, float sample_rate) {
        float peak = 0.0f;
        u32 first = frames; // where it would be too loud as it is
        for (u32 i = 0; i < frames; ++i) {
            const float size = std::max(std::abs(samples[i * 2]), std::abs(samples[i * 2 + 1]));
            peak = std::max(peak, size);
            if (first == frames && size * gain > Top) {
                first = i;
            }
        }
        const float room = peak > Top ? Top / peak : 1.0f;
        const float from = gain;
        u32 over = frames;
        if (room < gain) {
            gain = room;
            over = std::clamp(first, std::min(ShortestFrames, frames), frames);
        } else {
            gain +=
                (room - gain) *
                (1.0f - std::exp(-static_cast<float>(frames) / (sample_rate * BackAfterSeconds)));
            if (gain > 0.9999f && room == 1.0f) {
                gain = 1.0f;
            }
        }
        if (from == 1.0f && gain == 1.0f) {
            return;
        }
        for (u32 i = 0; i < frames; ++i) {
            const float at =
                i >= over
                    ? gain
                    : from + (gain - from) * (static_cast<float>(i) / static_cast<float>(over));
            samples[i * 2] *= at;
            samples[i * 2 + 1] *= at;
        }
    }
};

} // namespace Libraries::AudioOut
