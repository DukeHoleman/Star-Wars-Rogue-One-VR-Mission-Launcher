#pragma once
// The refreshes of a real headset as a steady grid in time. The title is held to it, and its frames
// are handed over at a fixed point before each refresh. Three clocks of "about 60 Hz" each drift
// past one another instead, and for many seconds at a time frames come just too late to be shown.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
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

/// SHADPS4_VR_FPS=<60 to 165>: frames that the title may make in a second. On the console it was
/// 60. (Battlefront's game goes by a clock of its own, 30 times a second, whatever is drawn.) A real
/// headset has to refresh as often. "auto" is as often as the headset does.
inline bool FrameRateFits(int rate) {
    return rate >= 60 && rate <= 165;
}
inline std::atomic_int chosen_rate{0}; ///< while the title runs, see ChooseFrameRate
inline int FrameRate() {
    static const int rate = [] {
        const char* value = std::getenv("SHADPS4_VR_FPS");
        const int wanted = value != nullptr ? std::atoi(value) : 60;
        return FrameRateFits(wanted) ? wanted : 60;
    }();
    const int chosen = chosen_rate;
    return chosen != 0 ? chosen : rate;
}
/// How often the emulated headset refreshes: twice for each frame. "configured" is what was said
/// when it started.
inline u32 Refreshes(u32 configured) {
    return chosen_rate != 0 ? static_cast<u32>(FrameRate()) * 2 : configured;
}
inline Ns FramePeriod() {
    return Ns{(1'000'000'000 + FrameRate() / 2) / FrameRate()};
}
/// The title may present this long after a refresh: a little behind the first hand-over point.
/// (6 ms at 60 frames.)
inline Ns PresentAfter() {
    return FramePeriod() / 2 - HandOverLead + Ns{1'166'667};
}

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

/// With "auto": the headset's rate is taken once it has said the same for a while.
inline void FollowHeadset(float rate) {
    static const bool automatic = [] {
        const char* value = std::getenv("SHADPS4_VR_FPS");
        return value != nullptr && value[0] == 'a';
    }();
    static int last = 0;
    static int same = 0;
    if (!automatic) {
        return;
    }
    const int now = static_cast<int>(std::lround(rate));
    same = now == last ? same + 1 : 0;
    last = now;
    // (A runtime that makes up every other picture itself says half of it for that time.)
    if (same == 45 && FrameRateFits(now) && now != FrameRate()) {
        chosen_rate = now;
        LOG_INFO(Core_Vr, "The title may make {} frames a second now, as the headset shows", now);
    }
}

/// The headset's runtime asked for a picture at `woke`, and says it refreshes `rate` times a second.
inline void Note(float rate, Clock::time_point woke) {
    std::scoped_lock lock{mutex};
    FollowHeadset(rate);
    const auto start_over = [&] {
        phase = woke;
        steady = 0;
    };
    const float wanted = static_cast<float>(FrameRate());
    const bool usable = rate > wanted * 0.95f && rate < wanted * 1.05f;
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
    const double most = period_ns * 0.3; // 5 ms at 60
    if (std::abs(error) > most && steady < 60) {
        start_over();
        return;
    }
    // The thread wakes up a little late now and then: follow slowly.
    const double follow = steady < 60 ? 0.2 : 0.03;
    const double limit = steady < 60 ? most : 1e6;
    phase += Ns{static_cast<s64>(periods * period_ns +
                                 follow * std::clamp(error, -limit, limit))};
    if (++steady == 60) {
        LOG_INFO(Core_Vr, "Frames are timed by the headset now, {:.2f} Hz", rate);
    }
}

/// Without a headset there are no refreshes to follow. The emulated ones and the title still have to
/// keep the same time: each with a clock of its own, a frame now and then comes just before the
/// moment it is taken instead of just after, and is shown for one refresh or three instead of two.
inline bool own = false;
inline Clock::time_point own_start{};
/// How long after a refresh the title may present, so that its frame is there half way between two
/// moments at which one is taken. How long it takes to get there is only known by looking.
/// (Set in KeepOwnTime, not here: the frame rate may only be asked for once the title is known.)
inline Ns own_present{};

inline void KeepOwnTime() {
    std::scoped_lock lock{mutex};
    own = true;
    own_start = Clock::now();
    own_present = PresentAfter();
}

/// Another rate while the title runs, on the monitor
inline void ChooseFrameRate(int rate) {
    std::scoped_lock lock{mutex};
    if (!own || !FrameRateFits(rate) || rate == FrameRate()) {
        return;
    }
    chosen_rate = rate;
    own_start = Clock::now();
    own_present = PresentAfter();
    LOG_INFO(Core_Vr, "The title may make {} frames a second now", rate);
}

inline Ns PresentAt() {
    std::scoped_lock lock{mutex};
    return own ? own_present : PresentAfter();
}

/// A frame of the title is there to be taken, which happens every "step", see PresentThread.
inline void NoteArrival(Clock::time_point when, Ns step) {
    std::scoped_lock lock{mutex};
    if (!own) {
        return;
    }
    const Ns wait = Grid{own_start, FramePeriod()}.Next(when, step - HandOverLead, step) - when;
    // One that waits nearly a whole step has only just missed the moment before.
    const Ns early = wait > step * 7 / 8 ? wait - step : wait;
    const Ns off = early - step / 2;
    own_present += std::clamp(off / 32, Ns{-40'000}, Ns{40'000});
}

inline std::optional<Grid> Get() {
    std::scoped_lock lock{mutex};
    if (own) {
        return Grid{own_start, FramePeriod()};
    }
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
