// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string_view>

namespace Core::Vr::HtlDiagnostics {
enum class EyeMode { Normal, Swap, MonoLeft, MonoRight };

constexpr EyeMode ParseEyeMode(std::string_view value) {
    if (value == "swap") return EyeMode::Swap;
    if (value == "mono-left") return EyeMode::MonoLeft;
    if (value == "mono-right") return EyeMode::MonoRight;
    return EyeMode::Normal;
}

constexpr unsigned SourceEye(EyeMode mode, unsigned physical_eye) {
    switch (mode) {
    case EyeMode::Swap: return physical_eye ^ 1u;
    case EyeMode::MonoLeft: return 0;
    case EyeMode::MonoRight: return 1;
    default: return physical_eye;
    }
}
struct SignedTangents { float left, right, up, down; };
constexpr SignedTangents ProjectionTangents(unsigned eye, float sx, float sy, float ox, float oy) {
    const float min_u = eye == 0 ? 0.0f : 0.5f;
    const float max_u = eye == 0 ? 0.5f : 1.0f;
    return {(min_u - ox) / sx, (max_u - ox) / sx, oy / sy, -(1.0f - oy) / sy};
}
static_assert(SourceEye(EyeMode::Normal, 0) == 0 && SourceEye(EyeMode::Normal, 1) == 1);
static_assert(SourceEye(EyeMode::Swap, 0) == 1 && SourceEye(EyeMode::Swap, 1) == 0);
static_assert(SourceEye(EyeMode::MonoLeft, 0) == 0 && SourceEye(EyeMode::MonoLeft, 1) == 0);
static_assert(SourceEye(EyeMode::MonoRight, 0) == 1 && SourceEye(EyeMode::MonoRight, 1) == 1);
}
