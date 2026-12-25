// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstdlib>
#include <memory>
#include <vector>
#include "common/logging/log.h"
#include "common/types.h"
#include "video_core/renderer_vulkan/vk_common.h"

/// SHADPS4_FIND_CRASH=1: leaves a mark in front of every command, so that a lost device can say which
/// of them it was at. NVIDIA only (VK_NV_device_diagnostic_checkpoints).
namespace Vulkan::GpuMarks {

struct Mark {
    const char* what{};
    u64 number{};
    std::array<u64, 8> values{};
};

inline constexpr u64 Capacity = 1 << 17;
inline bool available{};
inline std::unique_ptr<Mark[]> ring;
inline std::atomic<u64> next{1};

inline bool Wanted() {
    static const bool wanted = [] {
        const char* value = std::getenv("SHADPS4_FIND_CRASH");
        return value != nullptr && value[0] == '1';
    }();
    return wanted;
}

inline void Start() {
    ring = std::make_unique<Mark[]>(Capacity);
    available = true;
}

template <typename... Args>
void Set(vk::CommandBuffer cmdbuf, const char* what, const Args&... args) {
    static_assert(sizeof...(Args) <= 8);
    if (!available) {
        return;
    }
    const u64 number = next.fetch_add(1, std::memory_order_relaxed);
    Mark& mark = ring[number % Capacity];
    mark.what = what;
    mark.number = number;
    mark.values = {static_cast<u64>(args)...};
    VULKAN_HPP_DEFAULT_DISPATCHER.vkCmdSetCheckpointNV(static_cast<VkCommandBuffer>(cmdbuf), &mark);
}

inline void Print(const char* where, const Mark& mark) {
    LOG_CRITICAL(Render_Vulkan, "    {} #{} {} [{:#x} {:#x} {:#x} {:#x} {:#x} {:#x} {:#x} {:#x}]",
                 where, mark.number, mark.what ? mark.what : "-", mark.values[0], mark.values[1],
                 mark.values[2], mark.values[3], mark.values[4], mark.values[5], mark.values[6],
                 mark.values[7]);
}

inline void Report(vk::Queue queue) {
    if (!available) {
        return;
    }
    const auto get = VULKAN_HPP_DEFAULT_DISPATCHER.vkGetQueueCheckpointDataNV;
    u32 count{};
    get(static_cast<VkQueue>(queue), &count, nullptr);
    std::vector<VkCheckpointDataNV> data(count,
                                         {.sType = VK_STRUCTURE_TYPE_CHECKPOINT_DATA_NV});
    get(static_cast<VkQueue>(queue), &count, data.data());
    LOG_CRITICAL(Render_Vulkan, "  the GPU was at ({} marks, {} set):", count, next.load() - 1);
    u64 first = ~0ull;
    u64 last = 0;
    for (const auto& entry : data) {
        const auto address = reinterpret_cast<uintptr_t>(entry.pCheckpointMarker);
        const auto begin = reinterpret_cast<uintptr_t>(ring.get());
        if (address < begin || address >= begin + Capacity * sizeof(Mark)) {
            LOG_CRITICAL(Render_Vulkan, "    stage {:#x}: nothing",
                         static_cast<u32>(entry.stage));
            continue;
        }
        const Mark& mark = *static_cast<const Mark*>(entry.pCheckpointMarker);
        Print(entry.stage == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT      ? "begun"
              : entry.stage == VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT ? "ended"
                                                                    : "stage",
              mark);
        first = std::min(first, mark.number);
        last = std::max(last, mark.number);
    }
    if (last == 0) {
        return;
    }
    first = std::max<u64>(first > 12 ? first - 12 : 1, last > 120 ? last - 120 : 1);
    for (u64 number = first; number <= last + 6 && number < next.load(); ++number) {
        const Mark& mark = ring[number % Capacity];
        if (mark.number == number) {
            Print("  ", mark);
        }
    }
}

} // namespace Vulkan::GpuMarks
