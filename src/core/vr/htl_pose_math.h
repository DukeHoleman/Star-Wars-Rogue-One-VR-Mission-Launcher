// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include "core/vr/vr_runtime.h"

namespace Core::Vr::HtlPoseMath {
struct Angles { float yaw, pitch, roll; };
inline bool Usable(const Quat& q) {
    const float n = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    return std::isfinite(n) && n > 0.25f;
}
inline float Difference(const Quat& a, const Quat& b) {
    if (!Usable(a) || !Usable(b)) return std::numeric_limits<float>::quiet_NaN();
    const auto x = Normalize(a), y = Normalize(b);
    const float dot = std::abs(x.x*y.x + x.y*y.y + x.z*y.z + x.w*y.w);
    return 2.0f * std::acos(std::clamp(dot, 0.0f, 1.0f)) * 57.2957795f;
}
inline Angles Ypr(const Quat& q) {
    if (!Usable(q)) {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        return {nan, nan, nan};
    }
    const auto n = Normalize(q);
    const auto f = Rotate(n, {0, 0, -1});
    const auto r = Rotate(n, {1, 0, 0});
    const auto u = Rotate(n, {0, 1, 0});
    return {std::atan2(-f.x, -f.z)*57.2957795f,
            std::asin(std::clamp(f.y, -1.0f, 1.0f))*57.2957795f,
            std::atan2(r.y, u.y)*57.2957795f};
}
}
