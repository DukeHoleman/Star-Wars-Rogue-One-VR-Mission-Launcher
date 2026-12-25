#pragma once
// The refreshes of a real headset as a steady grid in time. The title is held to it, and its frames
// are handed over at a fixed point before each refresh. Three clocks of "about 60 Hz" each drift
// past one another instead, and for many seconds at a time frames come just too late to be shown.
#include <chrono>
#include <cmath>
#include <mutex>
#include <optional>
#include <thread>
#include "common/logging/log.h"
#include "common/types.h"

namespace DisplayGrid {
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;

/// Frames are handed over this long before the headset asks for one, and half a period earlier.
constexpr Ns HandOverLead{3'500'000};
/// The title may present this long after a refresh: a little behind the first hand-over point.
constexpr Ns PresentAfter{6'000'000};

struct Grid {
    Clock::time_point phase; ///< a refresh
    Ns period;

    /// First point `offset` after a multiple of `step` from a refresh that is later than `after`.
    Clock::time_point Next(Clock::time_point after, Ns offset, Ns step) const {
        const auto from = phase + offset;
        const auto gap = after - from;
        auto n = gap / step;
        if (gap.count() < 0 && gap % step != Ns{0}) {
            --n;
        }
        return from + (n + 1) * step;
    }
};

inline std::mutex mutex;
inline Clock::time_point phase{};
inline Clock::time_point last_note{};
inline double period_ns = 0.0;
inline u32 steady = 0;

/// The headset's runtime asked for a picture at `woke`, and says it refreshes `rate` times a second.
inline void Note(float rate, Clock::time_point woke) {
    std::scoped_lock lock{mutex};
    const auto start_over = [&] {
        phase = woke;
        steady = 0;
    };
    const bool usable = rate > 57.0f && rate < 63.0f;
    if (!usable || woke - last_note > std::chrono::milliseconds{100}) {
        last_note = woke;
        period_ns = usable ? 1e9 / rate : 0.0;
        start_over();
        return;
    }
    last_note = woke;
    period_ns = 1e9 / rate;
    const double gone = static_cast<double>(Ns{woke - phase}.count());
    const double periods = std::round(gone / period_ns);
    const double error = gone - periods * period_ns;
    if (std::abs(error) > 5e6 && steady < 60) {
        start_over();
        return;
    }
    // The thread wakes up a little late now and then: follow slowly.
    const double follow = steady < 60 ? 0.2 : 0.03;
    const double limit = steady < 60 ? 5e6 : 1e6;
    phase += Ns{static_cast<s64>(periods * period_ns +
                                 follow * std::clamp(error, -limit, limit))};
    if (++steady == 60) {
        LOG_INFO(Core_Vr, "Frames are timed by the headset now, {:.2f} Hz", rate);
    }
}

inline std::optional<Grid> Get() {
    std::scoped_lock lock{mutex};
    if (steady < 60 || period_ns == 0.0 ||
        Clock::now() - last_note > std::chrono::milliseconds{300}) {
        return std::nullopt;
    }
    return Grid{phase, Ns{static_cast<s64>(period_ns)}};
}

/// Sleeps up to shortly before `due` and sees the rest through awake.
inline void WaitUntil(Clock::time_point due) {
    auto now = Clock::now();
    if (due - now > std::chrono::milliseconds{2}) {
        std::this_thread::sleep_until(due - std::chrono::microseconds{1500});
    }
    while (Clock::now() < due) {
        std::this_thread::yield();
    }
}
} // namespace DisplayGrid
