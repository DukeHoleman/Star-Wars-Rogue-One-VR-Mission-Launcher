//  SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
//  SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/types.h"
#include <array>
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan {
class Frame;
}

namespace Vulkan::HostPasses {

class PostProcessingPass {
public:
    struct Settings {
        float gamma = 1.0f;
        u32 hdr = 0;
        u32 srgb_input = 0;
        float u_min = 0.0f;
        float u_max = 1.0f;
        u32 stereo_mode = 0;
        u32 linear_out = 0;
        u32 padding = 0;
        std::array<float, 4> inset_map{};
        std::array<float, 4> inset_oval{};
        std::array<float, 4> inset_ring{};
        std::array<float, 12> reticle{};
    };
    static_assert(sizeof(Settings) == 128); // more is not to be had everywhere

    /// For each eye, see post_process.frag. All 0: none.
    using Reticles = std::array<std::array<float, 12>, 2>;

    /// Sharper pictures of the middle of each eye's view (multi-resolution frames).
    struct Inset {
        std::array<vk::ImageView, 2> views;
        std::array<std::array<float, 4>, 2> map;
        std::array<std::array<float, 4>, 2> oval;
        float ring;
    };

    void Create(vk::Device device, vk::Format surface_format);

    void Render(vk::CommandBuffer cmdbuf, vk::ImageView input, vk::Extent2D input_size,
                Frame& output, Settings settings);

    void RenderEyes(vk::CommandBuffer cmdbuf, const std::array<vk::ImageView, 2>& inputs,
                    Frame& output, Settings settings, u32 packed_stereo_mode,
                    const Inset* inset = nullptr, bool one_eye = false,
                    const vk::Viewport* place = nullptr, ///< of the one eye, if not all of it
                    const Reticles* reticles = nullptr);

private:
    vk::UniquePipeline pipeline{};
    vk::UniquePipelineLayout pipeline_layout{};
    vk::UniqueDescriptorSetLayout desc_set_layout{};
    vk::UniqueSampler sampler{};
};

} // namespace Vulkan::HostPasses
