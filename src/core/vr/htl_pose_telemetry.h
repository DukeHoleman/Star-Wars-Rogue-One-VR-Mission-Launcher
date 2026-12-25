// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <fstream>
#include <mutex>
#include "common/elf_info.h"
#include "common/path_util.h"
#include "core/vr/vr_runtime.h"

namespace Core::Vr::HtlPoseTelemetry {
inline std::mutex mutex;
inline HtlTrackingSample last_sample;
inline std::atomic<u64> api_calls{}, api_errors{}, hmd_requests{}, hmd_not_tracking{}, hmd_results{};
inline unsigned Interval() {
    static const unsigned n = [] {
        const char* s = std::getenv("SHADPS4_HTL_POSE_TELEMETRY");
        const int value = s ? std::atoi(s) : 0;
        return value > 0 ? static_cast<unsigned>(value) : 0u;
    }();
    return n && Common::ElfInfo::Instance().GameSerial() == "CUSA05018" ? n : 0;
}
inline void Store(const HtlTrackingSample& sample) {
    std::scoped_lock lock{mutex};
    last_sample = sample;
}
inline HtlTrackingSample Latest() {
    std::scoped_lock lock{mutex};
    return last_sample;
}
inline std::string Scene() {
    std::ifstream in(Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "htl_scene.txt");
    std::string value;
    if (std::getline(in, value) && (value == "instructions" || value == "main-menu" ||
                                     value == "train" || value == "gameplay")) return value;
    return "unmarked";
}
inline std::string Tag() {
    const char* p = std::getenv("SHADPS4_HTL_CAPTURE_TAG");
    if (p && *p && std::strlen(p) < 100 && std::all_of(p, p + std::strlen(p), [](unsigned char c) {
            return std::isalnum(c) || c == '-' || c == '_';
        })) return p;
    return "untagged";
}
}
