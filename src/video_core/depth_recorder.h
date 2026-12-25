#pragma once
// Insert records for two seconds what happens to every depth surface, to user/log/depth-<n>.txt.
// Costs one relaxed load per call site while it is off.
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <fmt/format.h>
#include "common/path_util.h"
#include "common/types.h"

namespace DepthRecorder {
inline std::atomic<int> frames_left{0};
inline std::mutex mutex;
inline std::FILE* file{};
inline std::string last_line;

inline bool On() {
    return frames_left.load(std::memory_order_relaxed) > 0;
}

inline void Start() {
    std::scoped_lock lock{mutex};
    if (file != nullptr) {
        return;
    }
    static int number = 0;
    const auto path = Common::FS::GetUserPath(Common::FS::PathType::LogDir) /
                      fmt::format("depth-{}.txt", ++number);
    file = std::fopen(path.string().c_str(), "w");
    if (file != nullptr) {
        frames_left = 100;
    }
}

template <typename... Args>
void Log(fmt::format_string<Args...> format, Args&&... args) {
    auto line = fmt::format(format, std::forward<Args>(args)...);
    std::scoped_lock lock{mutex};
    if (file == nullptr || line == last_line) {
        return;
    }
    std::fputs(line.c_str(), file);
    std::fputc('\n', file);
    last_line = std::move(line);
}

inline void Frame(u32 id) {
    if (!On()) {
        return;
    }
    Log("FRAME {}", id);
    if (frames_left.fetch_sub(1) == 1) {
        std::scoped_lock lock{mutex};
        std::fclose(file);
        file = nullptr;
    }
}
} // namespace DepthRecorder
