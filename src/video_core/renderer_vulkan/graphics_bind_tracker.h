// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Vulkan {
template <typename T> class GraphicsBindTracker {
public:
    bool NeedsBind(const T& pipeline, bool enabled) {
        const bool needs_bind = !enabled || !valid || previous != pipeline;
        previous = pipeline;
        valid = true;
        return needs_bind;
    }
    void Invalidate() { valid = false; }
private:
    T previous{};
    bool valid{};
};
}
