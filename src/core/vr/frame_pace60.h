#pragma once
// From VRSim04's pace04.h: hold headset frames to 60 a second, or DisplayGrid::FrameRate, when no
// real headset paces them.
#include <chrono>
#include <mutex>
#include <thread>
#include "core/vr/display_grid.h"
namespace FramePace60 {
using Clock = std::chrono::steady_clock;
/// How long the title itself takes for its frames, without the waiting here
struct Work {
    int frames;
    float usual; // milliseconds
    float longest;
    int late; // took longer than there is for one
};
inline std::mutex work_mutex;
inline Work work{};
inline float work_sum = 0.0f;
inline Work TakeWork() {
    std::scoped_lock lock{work_mutex};
    Work done = work;
    done.usual = done.frames > 0 ? work_sum / static_cast<float>(done.frames) : 0.0f;
    work = {};
    work_sum = 0.0f;
    return done;
}

inline void pace() {
    using namespace std::chrono;
    static Clock::time_point went{};
    const auto came = Clock::now();
    if (went != Clock::time_point{} && came - went < seconds(1)) {
        const float took = duration<float, std::milli>(came - went).count();
        std::scoped_lock lock{work_mutex};
        ++work.frames;
        work_sum += took;
        work.longest = std::max(work.longest, took);
        work.late += took > duration<float, std::milli>(DisplayGrid::FramePeriod()).count();
    }
    struct Leave {
        ~Leave() {
            went = Clock::now();
        }
    } leave;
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
    due = base + ceil<Clock::duration>(DisplayGrid::FramePeriod());
}
} // namespace FramePace60
