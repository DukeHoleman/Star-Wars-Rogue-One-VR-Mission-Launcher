// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>
namespace Core::Vr::Htl5 {
template <typename Q>
inline bool ApplyPose(std::string_view name, Q& q) {
    constexpr float yaw = 0.2588190451f, yaw_w = 0.9659258263f;
    constexpr float pitch = 0.1736481777f, pitch_w = 0.9848077530f;
    if (name == "neutral") q = {0, 0, 0, 1};
    else if (name == "left") q = {0, yaw, 0, yaw_w};
    else if (name == "right") q = {0, -yaw, 0, yaw_w};
    else if (name == "up") q = {pitch, 0, 0, pitch_w};
    else if (name == "down") q = {-pitch, 0, 0, pitch_w};
    else return false;
    return true;
}
}
