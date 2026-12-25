// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string_view>

namespace Core::Vr::HtlPerf {
inline bool Enabled() {
    static const bool enabled = [] {
        const char* v = std::getenv("SHADPS4_HTL_PERF_OVERLAY");
        return v && std::string_view{v} == "1";
    }();
    return enabled;
}

struct Summary {
    double fps{};
    double low_1pct{};
    double mean_ms{};
    unsigned samples{};
};

// Present-thread timestamps measure guest HMD-frame handoffs, not headset
// refreshes, compositor reprojections, or GPU completion times.
class FrameWindow {
public:
    void Record(std::chrono::steady_clock::time_point now) {
        std::scoped_lock lock{mutex};
        if (previous != std::chrono::steady_clock::time_point{} && now > previous) {
            intervals[next] = std::chrono::duration<double, std::milli>(now - previous).count();
            next = (next + 1) % intervals.size();
            count = std::min(count + 1, intervals.size());
        }
        previous = now;
    }

    Summary Read() {
        std::array<double, 600> copy{};
        size_t n;
        {
            std::scoped_lock lock{mutex};
            copy = intervals;
            n = count;
        }
        if (n == 0) return {};
        std::sort(copy.begin(), copy.begin() + n);
        double sum = 0;
        for (size_t i = 0; i < n; ++i) sum += copy[i];
        const size_t slow_count = std::max<size_t>(1, (n + 99) / 100);
        double slow_sum = 0;
        for (size_t i = n - slow_count; i < n; ++i) slow_sum += copy[i];
        const double mean = sum / n;
        const double slow_mean = slow_sum / slow_count;
        return {mean > 0 ? 1000.0 / mean : 0.0,
                slow_mean > 0 ? 1000.0 / slow_mean : 0.0, mean, static_cast<unsigned>(n)};
    }

private:
    std::mutex mutex;
    std::array<double, 600> intervals{};
    size_t next{};
    size_t count{};
    std::chrono::steady_clock::time_point previous{};
};

inline FrameWindow frames;
inline void NoteFrame() {
    if (!Enabled()) return;
    const auto now = std::chrono::steady_clock::now();
    frames.Record(now);
    static std::ofstream raw = [] {
        const char* path = std::getenv("SHADPS4_HTL_FRAME_TIMES");
        std::ofstream out;
        if (path && *path) {
            out.open(path, std::ios::out | std::ios::trunc);
            if (out) out << "unix_ms,elapsed_seconds,interval_ms\n";
        }
        return out;
    }();
    if (raw.is_open()) {
        static auto previous = now;
        static const auto start = now;
        static auto next = now + std::chrono::seconds{1};
        if (now > previous) {
            raw << std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch()).count() << ','
                << std::chrono::duration<double>(now - start).count() << ','
                << std::chrono::duration<double, std::milli>(now - previous).count() << '\n';
        }
        previous = now;
        if (now >= next) { raw.flush(); next = now + std::chrono::seconds{1}; }
    }
    // Optional capture reports the same rolling handoff intervals shown by the overlay.
    // It does not measure GPU completion or headset display/reprojection rates.
    static std::ofstream capture = [] {
        const char* path = std::getenv("SHADPS4_HTL_PERF_CAPTURE");
        std::ofstream out;
        if (path && *path) {
            out.open(path, std::ios::out | std::ios::trunc);
            if (out) out << "elapsed_seconds,handoff_fps,mean_ms,low_1pct_fps,samples\n";
        }
        return out;
    }();
    if (!capture.is_open()) return;
    static const auto start = now;
    static auto next = now + std::chrono::seconds{1};
    if (now >= next) {
        const auto sample = frames.Read();
        capture << std::chrono::duration<double>(now - start).count() << ',' << sample.fps << ','
                << sample.mean_ms << ',' << sample.low_1pct << ',' << sample.samples << '\n';
        capture.flush();
        next = now + std::chrono::seconds{1};
    }
}
} // namespace Core::Vr::HtlPerf
