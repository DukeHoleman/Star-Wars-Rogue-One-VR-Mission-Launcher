#pragma once
// From VRSim04's pace04.h: hold headset frames to 60 a second when no real headset paces them.
#include <chrono>
#include <mutex>
#include <thread>
#include "core/vr/display_grid.h"
namespace FramePace60 {
using Clock = std::chrono::steady_clock;
inline void pace() {
    using namespace std::chrono;
    static std::mutex gate;
    std::scoped_lock lock{gate};
    static Clock::time_point due = Clock::now();
    if (const auto grid = DisplayGrid::Get()) {
        // One frame for each refresh. A late one goes at once, and the next is due as ever.
        const auto after = DisplayGrid::PresentAt();
        const auto next = grid->Next(due + grid->period / 2, after, grid->period);
        const auto now = Clock::now();
        if (now < next + grid->period && next < now + 2 * grid->period) {
            due = next;
            DisplayGrid::WaitUntil(due);
        } else {
            due = grid->Next(now - grid->period, after, grid->period);
        }
        return;
    }
    auto now = Clock::now();
    if (now < due) {
        if (due - now > milliseconds(2)) {
            std::this_thread::sleep_until(due - milliseconds(1));
        }
        while ((now = Clock::now()) < due) {
            std::this_thread::yield();
        }
    }
    // Recover only small overshoots, never repay a loading stall in a burst.
    auto base = due;
    if (now - base > microseconds(250)) {
        base = now - microseconds(250);
    }
    due = base + ceil<Clock::duration>(nanoseconds(16666667));
}
} // namespace FramePace60
