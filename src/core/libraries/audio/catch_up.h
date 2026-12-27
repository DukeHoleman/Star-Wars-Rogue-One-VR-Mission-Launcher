// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Lets a title that has fallen behind with its sound make up for it.
//
// Battlefront mixes a block of 10.7 ms whenever its main output has taken one, and keeps hardly any
// ready. Whenever it is only a little late, its main output plays a block of silence and the time
// is lost for good: all it can be heard through, the 3D output, gets that much less. A few of those
// a second and everything that is kept in reserve there is gone, which crackles, although the title
// is fast enough on average. So while the 3D output runs low, the main one takes what is silent
// without waiting for its turn. That makes the title mix as fast as it can until all is well again.

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>

#include "common/types.h"

namespace Libraries::AudioOut::CatchUp {

using Clock = std::chrono::steady_clock;

/// Until when the title should hurry, if it does not say otherwise before; 0 for not at all
inline std::atomic<s64> until{0};
/// Blocks that the main output took out of turn, for the log
inline std::atomic<u32> taken{0};
/// Blocks that it left because they can be heard, and times that there was none
inline std::atomic<u32> audible{0};
inline std::atomic<u32> missing{0};

/// Another block came for the 3D output, of which "waiting" ms are there. "wanted" is what should
/// be.
inline void Note(float waiting, float wanted) {
    const bool hurrying = until.load(std::memory_order_relaxed) != 0;
    // The device takes 10 ms at a time: that much up and down means nothing.
    const float low = wanted - std::max(12.0f, wanted * 0.25f);
    const bool hurry = waiting < (hurrying ? wanted : low);
    // Should it stop altogether, there is nothing to catch up with.
    const auto end = Clock::now() + std::chrono::milliseconds{60};
    until.store(hurry ? end.time_since_epoch().count() : 0, std::memory_order_relaxed);
}

inline bool Hurry() {
    const s64 end = until.load(std::memory_order_relaxed);
    return end != 0 && Clock::now().time_since_epoch().count() < end;
}

/// Too quiet to be missed. "unheard" is a channel that is not played, if there is one. (All that
/// Battlefront's main output can carry in the mission is low sound for a subwoofer.)
template <class Sample>
bool IsSilent(const Sample* samples, u32 frames, u32 channels, u32 unheard, float scale) {
    for (u32 i = 0; i < frames * channels; ++i) {
        if (i % channels != unheard && std::abs(static_cast<float>(samples[i])) * scale >= 0.005f) {
            return false;
        }
    }
    return true;
}

/// Between two turns of the main output, the next of which is at "next": "take" takes a silent
/// block if there is one, "sleep" sleeps for a while.
template <class Take, class Sleep>
void Between(Clock::time_point next, const Take& take, const Sleep& sleep) {
    // The last bit is left to the title, so that a block is there again when its turn comes.
    while (Hurry() && Clock::now() + std::chrono::microseconds{2500} < next) {
        sleep(std::chrono::microseconds{1000});
        if (take()) {
            taken.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

} // namespace Libraries::AudioOut::CatchUp
