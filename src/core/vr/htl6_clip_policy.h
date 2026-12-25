// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Core::Vr::Htl6 {
enum class ClipMode { Off, Varying, DepthNative, Both, NativeAll };
struct ClipChoice { bool native; bool fix_varying; };
constexpr ClipChoice Choose(ClipMode mode, bool gameplay, bool has_fragment, bool supported) {
    if (!gameplay) return {false, false};
    return {
        supported && (mode == ClipMode::NativeAll ||
                      (!has_fragment && (mode == ClipMode::DepthNative || mode == ClipMode::Both))),
        has_fragment && (mode == ClipMode::Varying || mode == ClipMode::Both),
    };
}
}
