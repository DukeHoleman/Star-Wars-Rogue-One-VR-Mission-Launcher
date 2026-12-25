// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include "common/elf_info.h"
#include "common/path_util.h"
#include "core/vr/htl_pose_telemetry.h"
#include "core/vr/htl5_pose_math.h"

namespace Core::Vr::Htl5 {
inline bool Enabled() {
    const char* v = std::getenv("SHADPS4_HTL5_DIAGNOSTIC");
    return v && std::string_view{v} == "1" &&
           Common::ElfInfo::Instance().GameSerial() == "CUSA05018";
}
inline bool RegistrationProbe() {
    const char* v = std::getenv("SHADPS4_HTL5_REGISTER_PROBE");
    return Enabled() && v && std::string_view{v} == "1";
}
inline bool CameraStartProbe() {
    const char* v = std::getenv("SHADPS4_HTL5_CAMERA_START_PROBE");
    return Enabled() && v && std::string_view{v} == "1";
}
inline bool LegacyCameraProbe() {
    const char* v = std::getenv("SHADPS4_HTL5_LEGACY_CAMERA_PROBE");
    return Enabled() && v && std::string_view{v} == "1";
}
inline std::string RequestedPose() {
    const char* phase10 = std::getenv("SHADPS4_HTL10_ALWAYS_ACTIVE");
    if (Enabled() && phase10 && std::string_view{phase10} == "1") return "host";
    if (!Enabled() || HtlPoseTelemetry::Scene() != "gameplay") return "host";
    std::ifstream in(Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "htl5_pose.txt");
    std::string value;
    if (std::getline(in, value) && (value == "neutral" || value == "left" || value == "right" ||
                                    value == "up" || value == "down")) return value;
    return "host";
}
}
