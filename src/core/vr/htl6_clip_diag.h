// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>
#include <cstdlib>
#include <string_view>
#include "common/elf_info.h"
#include "core/vr/htl_pose_telemetry.h"
#include "core/vr/htl6_clip_policy.h"
#include "core/vr/htl7_clip_control.h"

namespace Core::Vr::Htl6 {
inline bool TraceEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("SHADPS4_HTL6_TRACE");
        return value && std::string_view{value} == "1";
    }();
    return enabled && Common::ElfInfo::Instance().GameSerial() == "CUSA05018";
}
inline ClipMode RequestedMode() {
    static const ClipMode mode = [] {
        const char* value = std::getenv("SHADPS4_HTL6_CLIP_MODE");
        const std::string_view s = value ? value : "";
        ClipMode result = ClipMode::Off;
        (void)Htl7::ParseClipMode(s, result);
        return result;
    }();
    static const bool dynamic = [] {
        const char* v = std::getenv("SHADPS4_HTL7_DYNAMIC_CLIP");
        return v && std::string_view{v} == "1";
    }();
    if (!dynamic || Common::ElfInfo::Instance().GameSerial() != "CUSA05018") return mode;
    using Clock = std::chrono::steady_clock;
    thread_local Clock::time_point check{};
    thread_local ClipMode current = mode;
    const auto now = Clock::now();
    if (now >= check) {
        std::ifstream input(Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "htl7_clip_mode.txt");
        std::string text;
        ClipMode parsed = current;
        if (std::getline(input, text) && Htl7::ParseClipMode(text, parsed)) current = parsed;
        check = now + std::chrono::milliseconds(100);
    }
    return current;
}
inline bool Gameplay() {
    if (Common::ElfInfo::Instance().GameSerial() != "CUSA05018") return false;
    // Phase 10 uses the proven gameplay rendering policy from the first frame,
    // including the three-dimensional main menu, without scene markers.
    static const bool always_active = [] {
        const char* v = std::getenv("SHADPS4_HTL10_ALWAYS_ACTIVE");
        return v && std::string_view{v} == "1";
    }();
    if (always_active) return true;
    using Clock = std::chrono::steady_clock;
    thread_local Clock::time_point check{};
    thread_local bool gameplay = false;
    const auto now = Clock::now();
    if (now >= check) {
        gameplay = HtlPoseTelemetry::Scene() == "gameplay";
        check = now + std::chrono::milliseconds(100);
    }
    return gameplay;
}
}
