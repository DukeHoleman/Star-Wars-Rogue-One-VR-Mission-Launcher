#pragma once
// When the title may begin its next headset frame.
//
// Having handed one in, Battlefront waits for the "reprojection started" event and then looks
// whether its pictures are free again. That event comes with the emulated refreshes, twice for each
// frame, and after the graphics card is done with the frame before. Up to half of the time for a
// frame is lost that way, and the processor and the graphics card work in turns. Where frames need
// that time, the event is sent as soon as the pictures are free. Where they do not, all stays as it
// was: a frame begun later knows better where the head is.
#include <algorithm>
#include <chrono>

class EarlyStart {
public:
    using Clock = std::chrono::steady_clock;
    using Ms = std::chrono::duration<double, std::milli>;
    enum class Mode { AsNeeded, Never, Always };

    explicit EarlyStart(Ms period_, Mode mode_ = Mode::AsNeeded) : period{period_}, mode{mode_} {}

    /// The headset may turn out to refresh more often than was thought.
    void SetPeriod(Ms wanted) {
        period = wanted;
    }

    /// The title comes with a finished frame.
    void Arrived(Clock::time_point now) {
        if (began == Clock::time_point{}) {
            return;
        }
        const double took = Ms{now - began}.count();
        began = {};
        waiting = false;
        if (took > 100.0) { // it was loading something
            return;
        }
        // The longest of late, forgotten slowly.
        needed = std::max(took, needed + (took - needed) * 0.02);
        if (period.count() / 2 + needed + Margin > period.count()) {
            early = true;
            pressed = now;
        } else if (now - pressed > std::chrono::seconds{2}) {
            early = false;
        }
    }

    /// Its pictures are free again. True if it is to be told at once.
    bool Released(Clock::time_point now) {
        const bool at_once = mode == Mode::Always || (mode == Mode::AsNeeded && early);
        waiting = !at_once;
        if (at_once) {
            began = now;
            ++started_early;
        }
        return at_once;
    }

    /// It is told now, as with every refresh.
    void Refreshed(Clock::time_point now) {
        if (waiting) {
            waiting = false;
            began = now;
        }
    }

    int TakeCount() {
        const int count = started_early;
        started_early = 0;
        return count;
    }

    double Needed() const {
        return needed;
    }

private:
    static constexpr double Margin = 1.0;
    Ms period;
    Mode mode;
    Clock::time_point began{};
    Clock::time_point pressed{};
    double needed{};
    bool waiting{};
    bool early{};
    int started_early{};
};
