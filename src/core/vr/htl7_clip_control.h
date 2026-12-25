// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>
#include "core/vr/htl6_clip_policy.h"
namespace Core::Vr::Htl7 {
inline bool ParseClipMode(std::string_view s, Htl6::ClipMode& result) {
    if (s == "off") result = Htl6::ClipMode::Off;
    else if (s == "varying") result = Htl6::ClipMode::Varying;
    else if (s == "depth-native") result = Htl6::ClipMode::DepthNative;
    else if (s == "both") result = Htl6::ClipMode::Both;
    else if (s == "native-all") result = Htl6::ClipMode::NativeAll;
    else return false;
    return true;
}
inline const char* ClipModeName(Htl6::ClipMode mode) {
    switch (mode) {
    case Htl6::ClipMode::Off: return "off";
    case Htl6::ClipMode::Varying: return "varying";
    case Htl6::ClipMode::DepthNative: return "depth-native";
    case Htl6::ClipMode::Both: return "both";
    case Htl6::ClipMode::NativeAll: return "native-all";
    }
    return "unknown";
}
}
