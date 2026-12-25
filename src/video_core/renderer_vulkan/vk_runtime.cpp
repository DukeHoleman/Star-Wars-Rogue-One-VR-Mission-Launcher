// SPDX-FileCopyrightText: Copyright 2025 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <tuple>
#include "video_core/renderer_vulkan/gpu_marks.h"
#include "video_core/amdgpu/htl_pm4_stats.h"
#include "common/alignment.h"
#include "video_core/buffer_cache/buffer.h"
#include "video_core/renderer_vulkan/liverpool_to_vk.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/blit_helper.h"
#include "video_core/texture_cache/image.h"

#include <vulkan/vulkan_format_traits.hpp>

namespace Vulkan {

static vk::ImageType ConvertImageType(AmdGpu::ImageType type) noexcept {
    switch (type) {
    case AmdGpu::ImageType::Color1D:
    case AmdGpu::ImageType::Color1DArray:
    case AmdGpu::ImageType::Color2D:
    case AmdGpu::ImageType::Color2DMsaa:
    case AmdGpu::ImageType::Color2DArray:
    case AmdGpu::ImageType::Cube:
        return vk::ImageType::e2D;
    case AmdGpu::ImageType::Color3D:
        return vk::ImageType::e3D;
    default:
        UNREACHABLE_MSG("Unexpected image type {}", u32(type));
    }
}

/// The size, in texels of `src`, that a copy between one mip of both images may have. Memory a title
/// uses again for a smaller picture brings pairs where the source does not fit the destination, and
/// a copy past its end is written over whatever lies behind it, or loses the device.
static std::pair<u32, u32> CommonCopySize(const VideoCore::ImageInfo& src,
                                          const VideoCore::ImageInfo& dst, u32 mip) {
    const u32 src_w = std::max(src.size.width >> mip, 1u);
    const u32 src_h = std::max(src.size.height >> mip, 1u);
    const u32 src_block = src.props.is_block ? 4 : 1;
    const u32 dst_block = dst.props.is_block ? 4 : 1;
    const auto fit = [&](u32 size) {
        return (std::max(size >> mip, 1u) + dst_block - 1) / dst_block * src_block;
    };
    const u32 width = std::min(src_w, fit(dst.size.width));
    const u32 height = std::min(src_h, fit(dst.size.height));
    if (width != src_w || height != src_h) {
        static u32 reported = 0;
        if (reported < 60) {
            ++reported;
            LOG_WARNING(Render_Vulkan,
                        "Copy of mip {} from {:#x} {}x{} {} to {:#x} {}x{} {} cut to {}x{}", mip,
                        src.guest_address, src.size.width, src.size.height,
                        vk::to_string(src.pixel_format), dst.guest_address, dst.size.width,
                        dst.size.height, vk::to_string(dst.pixel_format), width, height);
        }
    }
    return {width, height};
}

static std::pair<u32, u32> SanitizeCopyLayers(const VideoCore::ImageInfo& src_info,
                                              const VideoCore::ImageInfo& dst_info,
                                              const u32 depth) {
    const auto vk_src_type = ConvertImageType(src_info.type);
    const auto vk_dst_type = ConvertImageType(dst_info.type);

    u32 src_layers = src_info.resources.layers;
    u32 dst_layers = dst_info.resources.layers;

    // 3D images can only use 1 layer.
    if (vk_src_type == vk::ImageType::e3D && src_layers != 1) {
        LOG_WARNING(Render_Vulkan, "Coercing copy 3D source layers {} to 1.", src_layers);
        src_layers = 1;
    }
    if (vk_dst_type == vk::ImageType::e3D && dst_layers != 1) {
        LOG_WARNING(Render_Vulkan, "Coercing copy 3D destination layers {} to 1.", dst_layers);
        dst_layers = 1;
    }

    // If the image type is equal, layer count must match. Take the minimum of both.
    if (vk_src_type == vk_dst_type) {
        if (src_layers != dst_layers) {
            LOG_WARNING(Render_Vulkan,
                        "Coercing copy source layers {} and destination layers {} to minimum.",
                        src_layers, dst_layers);
            src_layers = dst_layers = std::min(src_layers, dst_layers);
        }
    } else {
        // For 2D <-> 3D copies, 2D layer count must equal 3D depth.
        if (vk_src_type == vk::ImageType::e2D && vk_dst_type == vk::ImageType::e3D &&
            src_layers != depth) {
            LOG_WARNING(Render_Vulkan,
                        "Coercing copy 2D source layers {} to 3D destination depth {}", src_layers,
                        depth);
            src_layers = depth;
        }
        if (vk_src_type == vk::ImageType::e3D && vk_dst_type == vk::ImageType::e2D &&
            dst_layers != depth) {
            LOG_WARNING(Render_Vulkan,
                        "Coercing copy 2D destination layers {} to 3D source depth {}", dst_layers,
                        depth);
            dst_layers = depth;
        }
    }

    return std::make_pair(src_layers, dst_layers);
}

/// Bytes a texel takes in a buffer. Depth and stencil are copied one at a time, each tightly packed.
static u32 CopyBlockSize(vk::ImageAspectFlags aspect, vk::Format format) {
    if (aspect == vk::ImageAspectFlagBits::eStencil) {
        return 1;
    }
    if (aspect == vk::ImageAspectFlagBits::eDepth) {
        return format == vk::Format::eD16Unorm || format == vk::Format::eD16UnormS8Uint ? 2 : 4;
    }
    return vk::blockSize(format);
}

static u32 BufferImageCopySize(const vk::BufferImageCopy& copy, const vk::Format pixel_format) {
    const u32 row_length = copy.bufferRowLength ? copy.bufferRowLength : copy.imageExtent.width;
    const u32 height = copy.bufferImageHeight ? copy.bufferImageHeight : copy.imageExtent.height;

    const auto block = vk::blockExtent(pixel_format);
    const u32 block_size = CopyBlockSize(copy.imageSubresource.aspectMask, pixel_format);
    const u32 row_pitch = (row_length / block[0]) * block_size;
    const u32 slice_pitch = (height / block[1]) * row_pitch;

    const u32 width_in_blocks = (copy.imageExtent.width + block[0] - 1) / block[0];
    const u32 height_in_blocks = (copy.imageExtent.height + block[1] - 1) / block[1];
    const u32 num_slices = copy.imageExtent.depth * copy.imageSubresource.layerCount;

    return (num_slices - 1) * slice_pitch + (height_in_blocks - 1) * row_pitch +
           width_in_blocks * block_size;
}

/// Checks what is about to be copied against what the GPU objects really hold. A copy past the end of
/// one is written over whatever lies behind it, or loses the device.
template <typename... Args>
static void ReportCut(const char* what, const VideoCore::Image* image,
                      fmt::format_string<Args...> format, Args&&... args) {
    static u32 reported = 0;
    if (reported >= 60) {
        return;
    }
    ++reported;
    const auto& extent = image->backing->image.image_ci.extent;
    LOG_WARNING(Render_Vulkan, "{} does not fit image {:#x} {}x{}x{} (known as {}x{}) {}: {}", what,
                image->info.guest_address, extent.width, extent.height, extent.depth,
                image->info.size.width, image->info.size.height,
                vk::to_string(image->info.pixel_format),
                fmt::format(format, std::forward<Args>(args)...));
}

/// Cuts a region to one side's mip and layers. False if nothing is left.
static bool CutToImage(const char* what, const VideoCore::Image* image,
                       vk::ImageSubresourceLayers& layers, const vk::Offset3D& offset,
                       vk::Extent3D& extent, bool other_texels = false) {
    const auto& ci = image->backing->image.image_ci;
    if (layers.mipLevel >= ci.mipLevels || layers.baseArrayLayer >= ci.arrayLayers) {
        ReportCut(what, image, "mip {} of {}, layer {} of {}", u32(layers.mipLevel),
                  u32(ci.mipLevels), u32(layers.baseArrayLayer), u32(ci.arrayLayers));
        return false;
    }
    const u32 num_layers = std::min(layers.layerCount, ci.arrayLayers - layers.baseArrayLayer);
    vk::Extent3D cut = extent;
    if (!other_texels) {
        const auto left = [&](u32 size, s32 at) {
            const u32 whole = std::max(size >> layers.mipLevel, 1u);
            return at < 0 || static_cast<u32>(at) >= whole ? 0u : whole - static_cast<u32>(at);
        };
        cut.width = std::min(cut.width, left(ci.extent.width, offset.x));
        cut.height = std::min(cut.height, left(ci.extent.height, offset.y));
        if (ci.imageType == vk::ImageType::e3D) {
            cut.depth = std::min(cut.depth, left(ci.extent.depth, offset.z));
        }
    }
    if (cut != extent || num_layers != layers.layerCount) {
        ReportCut(what, image, "mip {} area {}x{}x{} layers {}+{}, left {}x{}x{} and {}",
                  u32(layers.mipLevel), u32(extent.width), u32(extent.height), u32(extent.depth),
                  u32(layers.baseArrayLayer), u32(layers.layerCount), u32(cut.width),
                  u32(cut.height), u32(cut.depth), u32(num_layers));
    }
    extent = cut;
    layers.layerCount = num_layers;
    return cut.width != 0 && cut.height != 0 && cut.depth != 0;
}

static std::vector<vk::ImageCopy> CutCopies(const VideoCore::Image* src,
                                            const VideoCore::Image* dst,
                                            std::span<const vk::ImageCopy> regions) {
    // Block formats count their texels otherwise, so sizes are only checked against their like.
    const bool other_texels = src->info.props.is_block != dst->info.props.is_block;
    std::vector<vk::ImageCopy> result;
    for (vk::ImageCopy region : regions) {
        if (CutToImage("Copy source", src, region.srcSubresource, region.srcOffset,
                       region.extent) &&
            CutToImage("Copy target", dst, region.dstSubresource, region.dstOffset, region.extent,
                       other_texels)) {
            result.push_back(region);
        }
    }
    return result;
}

static std::vector<vk::BufferImageCopy> CutBufferCopies(
    const char* what, const VideoCore::Image* image, const VideoCore::Buffer* buffer,
    std::span<const vk::BufferImageCopy> regions) {
    std::vector<vk::BufferImageCopy> result;
    for (vk::BufferImageCopy region : regions) {
        if (!CutToImage(what, image, region.imageSubresource, region.imageOffset,
                        region.imageExtent)) {
            continue;
        }
        const u64 size = BufferImageCopySize(region, image->info.pixel_format);
        if (region.bufferOffset + size > buffer->SizeBytes()) {
            ReportCut(what, image, "buffer of {:#x} for {:#x} at {:#x}", u64(buffer->SizeBytes()),
                      u64(size), u64(region.bufferOffset));
            continue;
        }
        result.push_back(region);
    }
    return result;
}

static u64 Dims(const VideoCore::Image* image) {
    return u64(image->info.size.width) << 32 | image->info.size.height;
}

Runtime::Runtime(const Instance& instance_, Scheduler& scheduler_)
    : instance{instance_}, scheduler{scheduler_}, staging_pool{instance_, scheduler_} {
    blit_helper = std::make_unique<VideoCore::BlitHelper>(instance, scheduler);

    memory_barrier.dstStageMask = vk::PipelineStageFlagBits2::eAllCommands;
    memory_barrier.dstAccessMask =
        vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite;
}

bool Runtime::FitsGuestMemory(const VideoCore::Image* image,
                              std::span<const vk::BufferImageCopy> copies) {
    for (const auto& copy : copies) {
        const u64 size = BufferImageCopySize(copy, image->info.pixel_format);
        if (copy.bufferOffset + size > image->info.guest_size) {
            // A 16-bit depth buffer or a lone stencil is kept in a larger format than the title's.
            ReportCut("Write back", image, "{:#x} bytes at {:#x} into {:#x}", size,
                      u64(copy.bufferOffset), u64(image->info.guest_size));
            return false;
        }
    }
    return true;
}

void Runtime::TickFrame() {
    staging_pool.TickFrame();
}

void Runtime::CopyBuffer(const VideoCore::Buffer* src, const VideoCore::Buffer* dst,
                         std::span<const vk::BufferCopy> copies) {
    scheduler.EndRendering();

    bool needs_flush{};
    for (const auto& copy : copies) {
        needs_flush |= IsBufferAccessed(src, copy.srcOffset, copy.size);
        needs_flush |= IsBufferAccessed(dst, copy.dstOffset, copy.size, true);
    }
    if (needs_flush) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    std::vector<vk::BufferCopy> fitting;
    for (const auto& copy : copies) {
        if (copy.size != 0 && copy.srcOffset + copy.size <= src->SizeBytes() &&
            copy.dstOffset + copy.size <= dst->SizeBytes()) {
            fitting.push_back(copy);
            continue;
        }
        LOG_WARNING(Render_Vulkan, "Buffer copy of {:#x} left out: {:#x} of {:#x} to {:#x} of {:#x}",
                    u64(copy.size), u64(copy.srcOffset), u64(src->SizeBytes()),
                    u64(copy.dstOffset), u64(dst->SizeBytes()));
    }
    if (fitting.empty()) {
        return;
    }
    GpuMarks::Set(cmdbuf, "copy buffer (src, dst, offsets, size, count)", src->CpuAddr(),
                  dst->CpuAddr(), fitting[0].srcOffset, fitting[0].dstOffset, fitting[0].size,
                  fitting.size());
    cmdbuf.copyBuffer(src->Handle(), dst->Handle(), fitting);

    for (const auto& copy : copies) {
        AccessBuffer(src, copy.srcOffset, copy.size, vk::PipelineStageFlagBits2::eCopy,
                     vk::AccessFlagBits2::eTransferRead);
        AccessBuffer(dst, copy.dstOffset, copy.size, vk::PipelineStageFlagBits2::eCopy,
                     vk::AccessFlagBits2::eTransferWrite);
    }
}

void Runtime::FillBuffer(const VideoCore::Buffer* dst, u64 offset, u64 size, u32 value) {
    scheduler.EndRendering();

    if (IsBufferAccessed(dst, offset, size, true)) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    if (offset + size > dst->SizeBytes()) {
        LOG_WARNING(Render_Vulkan, "Buffer fill of {:#x} at {:#x} of {:#x} left out", size, offset,
                    u64(dst->SizeBytes()));
        return;
    }
    GpuMarks::Set(cmdbuf, "fill buffer (buffer, offset, size, value)", dst->CpuAddr(), offset, size,
                  value);
    cmdbuf.fillBuffer(dst->Handle(), offset, size, value);

    AccessBuffer(dst, offset, size, vk::PipelineStageFlagBits2::eClear,
                 vk::AccessFlagBits2::eTransferWrite);
}

void Runtime::InlineData(VideoCore::Buffer* dst, u64 offset, u32 value) {
    scheduler.EndRendering();

    if (IsBufferAccessed(dst, offset, sizeof(value), true)) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    cmdbuf.updateBuffer(dst->Handle(), offset, sizeof(value), &value);

    AccessBuffer(dst, offset, sizeof(value), vk::PipelineStageFlagBits2::eCopy,
                 vk::AccessFlagBits2::eTransferWrite);
}

bool Runtime::Transit(VideoCore::Image* image, vk::ImageLayout dst_layout,
                      vk::PipelineStageFlags2 dst_stage, vk::AccessFlags2 dst_access,
                      std::optional<VideoCore::SubresourceRange> subres_range) {
    const size_t prev_num_barriers = static_cast<size_t>(image_barriers.size());
    image->GetBarriers(image_barriers, dst_layout, dst_access, dst_stage, subres_range);
    return image_barriers.size() != prev_num_barriers;
}

void Runtime::UploadImage(VideoCore::Image* dst, const VideoCore::Buffer* src,
                          std::span<const vk::BufferImageCopy> upload_copies) {
    SetBackingSamples(dst, dst->info.num_samples, false);
    scheduler.EndRendering();

    bool needs_flush =
        Transit(dst, vk::ImageLayout::eTransferDstOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferWrite);
    for (const auto& copy : upload_copies) {
        const auto copy_size = BufferImageCopySize(copy, dst->info.pixel_format);
        needs_flush |= IsBufferAccessed(src, copy.bufferOffset, copy_size);
    }
    if (needs_flush) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    const auto regions = CutBufferCopies("Upload", dst, src, upload_copies);
    GpuMarks::Set(cmdbuf, "upload (image, size, format, regions)", dst->info.guest_address,
                  Dims(dst), dst->info.pixel_format, regions.size());
    if (!regions.empty()) {
        cmdbuf.copyBufferToImage(src->Handle(), dst->GetImage(),
                                 vk::ImageLayout::eTransferDstOptimal, regions);
    }

    for (const auto& copy : upload_copies) {
        const auto copy_size = BufferImageCopySize(copy, dst->info.pixel_format);
        AccessBuffer(src, copy.bufferOffset, copy_size, vk::PipelineStageFlagBits2::eCopy,
                     vk::AccessFlagBits2::eTransferRead);
    }

    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::DownloadImage(VideoCore::Image* src, const VideoCore::Buffer* dst,
                            std::span<const vk::BufferImageCopy> download_copies) {
    SetBackingSamples(src, src->info.num_samples);
    scheduler.EndRendering();

    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    for (const auto& copy : download_copies) {
        const auto copy_size = BufferImageCopySize(copy, src->info.pixel_format);
        needs_flush |= IsBufferAccessed(dst, copy.bufferOffset, copy_size, true);
    }
    if (needs_flush) {
        FlushBarriers();
    }

    auto cmdbuf = scheduler.CommandBuffer();
    const auto regions = CutBufferCopies("Download", src, dst, download_copies);
    GpuMarks::Set(cmdbuf, "download (image, size, format, regions, buffer, offset)",
                  src->info.guest_address, Dims(src), src->info.pixel_format, regions.size(),
                  dst->CpuAddr(), regions.empty() ? 0 : regions[0].bufferOffset);
    if (!regions.empty()) {
        cmdbuf.copyImageToBuffer(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                                 dst->Handle(), regions);
    }

    for (const auto& copy : download_copies) {
        const auto copy_size = BufferImageCopySize(copy, src->info.pixel_format);
        AccessBuffer(dst, copy.bufferOffset, copy_size, vk::PipelineStageFlagBits2::eCopy,
                     vk::AccessFlagBits2::eTransferWrite);
    }
}

void Runtime::CopyImage(VideoCore::Image* src, VideoCore::Image* dst) {
    const u32 num_mips = std::min(src->info.resources.levels, dst->info.resources.levels);

    // Format mismatch warning (safe but useful)
    if (src->info.pixel_format != dst->info.pixel_format) {
        LOG_DEBUG(Render_Vulkan,
                  "Copy between different formats: src={}, dst={}. "
                  "Result may be undefined.",
                  vk::to_string(src->info.pixel_format), vk::to_string(dst->info.pixel_format));
    }

    const u32 base_depth =
        dst->info.type == AmdGpu::ImageType::Color3D ? dst->info.size.depth : src->info.size.depth;

    // Match sample count before copying
    SetBackingSamples(dst, dst->info.num_samples, false);
    SetBackingSamples(src, src->info.num_samples);

    SmallVector<vk::ImageCopy, 8> regions;

    const vk::ImageAspectFlags src_aspect = src->aspect_mask & ~vk::ImageAspectFlagBits::eStencil;
    const vk::ImageAspectFlags dst_aspect = dst->aspect_mask & ~vk::ImageAspectFlagBits::eStencil;

    const bool src_is_2d = ConvertImageType(src->info.type) == vk::ImageType::e2D;
    const bool src_is_3d = ConvertImageType(src->info.type) == vk::ImageType::e3D;

    const bool dst_is_2d = ConvertImageType(dst->info.type) == vk::ImageType::e2D;
    const bool dst_is_3d = ConvertImageType(dst->info.type) == vk::ImageType::e3D;

    const bool is_2d_to_3d = src_is_2d && dst_is_3d;
    const bool is_3d_to_2d = src_is_3d && dst_is_2d;
    const bool is_same_type = !is_2d_to_3d && !is_3d_to_2d;

    for (u32 mip = 0; mip < num_mips; ++mip) {
        const auto [mip_w, mip_h] = CommonCopySize(src->info, dst->info, mip);
        const u32 mip_d = std::max(base_depth >> mip, 1u);

        const auto [src_layers, dst_layers] = SanitizeCopyLayers(src->info, dst->info, mip_d);

        vk::ImageCopy region{};
        region.srcSubresource.aspectMask = src_aspect;
        region.srcSubresource.mipLevel = mip;
        region.srcSubresource.baseArrayLayer = 0;
        region.dstSubresource.aspectMask = dst_aspect;
        region.dstSubresource.mipLevel = mip;
        region.dstSubresource.baseArrayLayer = 0;

        if (is_same_type) {
            // 2D->2D OR 3D->3D
            if (src_is_3d) {
                // 3D images must use layerCount=1
                region.srcSubresource.layerCount = 1;
                region.dstSubresource.layerCount = 1;
                region.extent = vk::Extent3D(mip_w, mip_h, mip_d);
            } else {
                // Array images
                const u32 copy_layers = std::min(src_layers, dst_layers);
                region.srcSubresource.layerCount = copy_layers;
                region.dstSubresource.layerCount = copy_layers;
                region.extent = vk::Extent3D(mip_w, mip_h, 1);
            }
        } else if (is_2d_to_3d) {
            // 2D array -> 3D volume
            region.srcSubresource.layerCount = src_layers;
            region.dstSubresource.layerCount = 1;
            region.extent = vk::Extent3D(mip_w, mip_h, src_layers);
        } else if (is_3d_to_2d) {
            // 3D volume -> 2D array
            region.srcSubresource.layerCount = 1;
            region.dstSubresource.layerCount = dst_layers;
            region.extent = vk::Extent3D(mip_w, mip_h, dst_layers);
        }

        regions.push_back(region);
    }

    scheduler.EndRendering();

    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal,
                           vk::PipelineStageFlagBits2::eCopy, vk::AccessFlagBits2::eTransferWrite);
    if (needs_flush) {
        FlushBarriers();
    }

    auto cmdbuf = scheduler.CommandBuffer();
    {
        const auto cut = CutCopies(src, dst, regions);
        GpuMarks::Set(cmdbuf, "copy image (from, size, format, to, size, format)",
                      src->info.guest_address, Dims(src), src->info.pixel_format,
                      dst->info.guest_address, Dims(dst), dst->info.pixel_format);
        if (!cut.empty()) {
            cmdbuf.copyImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                             dst->GetImage(), vk::ImageLayout::eTransferDstOptimal, cut);
        }
    }

    dst->flags |= (src->flags & VideoCore::ImageFlagBits::GpuModified);
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::CopyImageWithBuffer(VideoCore::Image* src, VideoCore::Image* dst,
                                  const VideoCore::Buffer* buffer, u64 offset) {
    const u32 num_mips = std::min(src->info.resources.levels, dst->info.resources.levels);
    const u32 num_layers = std::min(src->info.resources.layers, dst->info.resources.layers);

    SetBackingSamples(dst, dst->info.num_samples, false);
    SetBackingSamples(src, src->info.num_samples);

    vk::BufferImageCopy buffer_copy = {
        .bufferOffset = offset,
        .bufferRowLength = 0,
        .bufferImageHeight = 0,
        .imageSubresource{
            .aspectMask = src->aspect_mask & ~vk::ImageAspectFlagBits::eStencil,
            .mipLevel = 0u,
            .baseArrayLayer = 0,
            .layerCount = num_layers,
        },
        .imageOffset = {0, 0, 0},
        .imageExtent = {0, 0, std::min(src->info.size.depth, dst->info.size.depth)},
    };
    std::tie(buffer_copy.imageExtent.width, buffer_copy.imageExtent.height) =
        CommonCopySize(src->info, dst->info, 0);
    u64 copy_size = BufferImageCopySize(buffer_copy, src->info.pixel_format);
    SmallVector<vk::BufferImageCopy, 8> buffer_copies;
    buffer_copies.push_back(buffer_copy);
    for (u32 mip = 1; mip < num_mips; ++mip) {
        auto mip_copy = buffer_copy;
        mip_copy.bufferOffset = Common::AlignUp(offset + copy_size, 16);
        mip_copy.imageSubresource.mipLevel = mip;
        const auto [mip_w, mip_h] = CommonCopySize(src->info, dst->info, mip);
        mip_copy.imageExtent =
            vk::Extent3D{mip_w, mip_h, std::max(buffer_copy.imageExtent.depth >> mip, 1u)};
        copy_size =
            mip_copy.bufferOffset - offset + BufferImageCopySize(mip_copy, src->info.pixel_format);
        buffer_copies.push_back(mip_copy);
    }

    scheduler.EndRendering();

    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal,
                           vk::PipelineStageFlagBits2::eCopy, vk::AccessFlagBits2::eTransferWrite);
    needs_flush |= IsBufferAccessed(buffer, offset, copy_size);
    if (needs_flush) {
        FlushBarriers();
    }

    auto cmdbuf = scheduler.CommandBuffer();
    const auto to_buffer = CutBufferCopies("Copy source", src, buffer, buffer_copies);
    GpuMarks::Set(cmdbuf, "copy by buffer (from, size, format, to, size, format)",
                  src->info.guest_address, Dims(src), src->info.pixel_format,
                  dst->info.guest_address, Dims(dst), dst->info.pixel_format);
    if (to_buffer.empty()) {
        return;
    }
    cmdbuf.copyImageToBuffer(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                             buffer->Handle(), to_buffer);

    const vk::MemoryBarrier2 post_copy_barrier = {
        .srcStageMask = vk::PipelineStageFlagBits2::eCopy,
        .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eCopy,
        .dstAccessMask = vk::AccessFlagBits2::eTransferRead,
    };
    cmdbuf.pipelineBarrier2(vk::DependencyInfo{
        .dependencyFlags = vk::DependencyFlagBits::eByRegion,
        .memoryBarrierCount = 1u,
        .pMemoryBarriers = &post_copy_barrier,
    });

    for (auto& copy : buffer_copies) {
        copy.imageSubresource.aspectMask = dst->aspect_mask & ~vk::ImageAspectFlagBits::eStencil;
    }
    const auto from_buffer = CutBufferCopies("Copy target", dst, buffer, buffer_copies);
    if (!from_buffer.empty()) {
        cmdbuf.copyBufferToImage(buffer->Handle(), dst->GetImage(),
                                 vk::ImageLayout::eTransferDstOptimal, from_buffer);
    }

    dst->flags |= (src->flags & VideoCore::ImageFlagBits::GpuModified);
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::CopyMip(VideoCore::Image* src, VideoCore::Image* dst, u32 mip, u32 slice) {
    const auto dst_dim = dst->info.props.is_block ? 2 : 0;
    const auto mip_block_w = std::max(dst->info.size.width >> (mip + dst_dim), 1u);
    const auto mip_block_h = std::max(dst->info.size.height >> (mip + dst_dim), 1u);
    const auto mip_block_p = std::max<u32>(dst->info.mips_layout[mip].pitch >> dst_dim, 1u);

    const auto src_dim = src->info.props.is_block ? 2 : 0;
    ASSERT(mip_block_w == (src->info.size.width >> src_dim));
    ASSERT(mip_block_h == (src->info.size.height >> src_dim));
    ASSERT(mip_block_p == (src->info.pitch >> src_dim));

    const auto [src_layers, dst_layers] =
        SanitizeCopyLayers(src->info, dst->info, src->info.size.depth);

    const vk::ImageCopy image_copy{
        .srcSubresource{
            .aspectMask = src->aspect_mask,
            .mipLevel = 0,
            .baseArrayLayer = 0,
            .layerCount = src_layers,
        },
        .dstSubresource{
            .aspectMask = src->aspect_mask,
            .mipLevel = mip,
            .baseArrayLayer = slice,
            .layerCount = dst_layers,
        },
        .extent = {src->info.size.width, src->info.size.height, src->info.size.depth},
    };

    SetBackingSamples(dst, dst->info.num_samples);
    SetBackingSamples(src, src->info.num_samples);

    scheduler.EndRendering();

    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal,
                           vk::PipelineStageFlagBits2::eCopy, vk::AccessFlagBits2::eTransferWrite);
    if (needs_flush) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    {
        const auto cut = CutCopies(src, dst, {&image_copy, 1});
        GpuMarks::Set(cmdbuf, "copy image (from, size, format, to, size, format)",
                      src->info.guest_address, Dims(src), src->info.pixel_format,
                      dst->info.guest_address, Dims(dst), dst->info.pixel_format);
        if (!cut.empty()) {
            cmdbuf.copyImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                             dst->GetImage(), vk::ImageLayout::eTransferDstOptimal, cut);
        }
    }

    dst->flags |= (src->flags & VideoCore::ImageFlagBits::GpuModified);
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::CopyCommonArea(VideoCore::Image* src, VideoCore::Image* dst) {
    scheduler.EndRendering();
    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal,
                           vk::PipelineStageFlagBits2::eCopy, vk::AccessFlagBits2::eTransferWrite);
    if (needs_flush) {
        FlushBarriers();
    }
    const vk::ImageSubresourceLayers layers = {
        .aspectMask = src->aspect_mask & dst->aspect_mask,
        .mipLevel = 0,
        .baseArrayLayer = 0,
        .layerCount = static_cast<u32>(
            std::min(src->info.resources.layers, dst->info.resources.layers)),
    };
    const vk::ImageCopy region = {
        .srcSubresource = layers,
        .srcOffset = {0, 0, 0},
        .dstSubresource = layers,
        .dstOffset = {0, 0, 0},
        .extent = {std::min(src->info.size.width, dst->info.size.width),
                   std::min(src->info.size.height, dst->info.size.height), 1},
    };
    GpuMarks::Set(scheduler.CommandBuffer(), "resize (from, size, to, size)",
                  src->info.guest_address, Dims(src), dst->info.guest_address, Dims(dst));
    scheduler.CommandBuffer().copyImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                                        dst->GetImage(), vk::ImageLayout::eTransferDstOptimal,
                                        region);
    dst->flags |= VideoCore::ImageFlagBits::GpuModified;
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::CopyColorAndDepth(VideoCore::Image* src, VideoCore::Image* dst) {
    if (src->info.num_samples == 1 && dst->info.num_samples == 1) {
        if ((instance.IsMaintenance8Supported() ||
             src->info.props.is_depth == dst->info.props.is_depth) &&
            src->aspect_mask == dst->aspect_mask) {
            CopyImage(src, dst);
        } else {
            // Perform depth from/to color copy using the intermediate copy buffer.
            static constexpr size_t COPY_BUFFER_SIZE = 128_MB;
            const auto copy_ref =
                staging_pool.Request(COPY_BUFFER_SIZE, VideoCore::MemoryType::DeviceLocal);
            CopyImageWithBuffer(src, dst, copy_ref.buffer, copy_ref.offset);
        }
    } else if (src->info.num_samples == 1 && dst->info.num_samples > 1 &&
               dst->info.props.is_depth) {
        // Perform a rendering pass to transfer the channels of source as samples in dest.
        bool needs_flush =
            Transit(src, vk::ImageLayout::eShaderReadOnlyOptimal,
                    vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead);
        needs_flush |= Transit(dst, vk::ImageLayout::eDepthStencilAttachmentOptimal,
                               vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                                   vk::PipelineStageFlagBits2::eLateFragmentTests,
                               vk::AccessFlagBits2::eDepthStencilAttachmentWrite);
        if (needs_flush) {
            FlushBarriers();
        }

        blit_helper->ReinterpretColorAsMsDepth(
            dst->info.size.width, dst->info.size.height, dst->info.num_samples,
            src->info.pixel_format, dst->info.pixel_format, src->GetImage(), dst->GetImage());
    } else {
        LOG_WARNING(Render_Vulkan, "Unimplemented depth overlap copy");
    }
}

void Runtime::CopyDepthStencil(VideoCore::Image* src, VideoCore::Image* dst,
                               const VideoCore::SubresourceRange& sub_range) {
    scheduler.EndRendering();

    bool needs_flush =
        Transit(src, vk::ImageLayout::eTransferSrcOptimal, vk::PipelineStageFlagBits2::eCopy,
                vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal,
                           vk::PipelineStageFlagBits2::eCopy, vk::AccessFlagBits2::eTransferWrite);
    if (needs_flush) {
        FlushBarriers();
    }

    const auto aspect_mask = src->aspect_mask & dst->aspect_mask;

    const vk::ImageCopy region = {
        .srcSubresource{
            .aspectMask = aspect_mask,
            .mipLevel = 0,
            .baseArrayLayer = sub_range.base.layer,
            .layerCount = sub_range.extent.layers,
        },
        .srcOffset = {0, 0, 0},
        .dstSubresource{
            .aspectMask = aspect_mask,
            .mipLevel = 0,
            .baseArrayLayer = sub_range.base.layer,
            .layerCount = sub_range.extent.layers,
        },
        .dstOffset = {0, 0, 0},
        .extent = {std::min(src->info.size.width, dst->info.size.width),
                   std::min(src->info.size.height, dst->info.size.height), 1},
    };

    const auto cmdbuf = scheduler.CommandBuffer();
    {
        const auto cut = CutCopies(src, dst, {&region, 1});
        GpuMarks::Set(cmdbuf, "copy image (from, size, format, to, size, format)",
                      src->info.guest_address, Dims(src), src->info.pixel_format,
                      dst->info.guest_address, Dims(dst), dst->info.pixel_format);
        if (!cut.empty()) {
            cmdbuf.copyImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                             dst->GetImage(), vk::ImageLayout::eTransferDstOptimal, cut);
        }
    }

    dst->flags |= VideoCore::ImageFlagBits::GpuModified;
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::ResolveImage(VideoCore::Image* src, VideoCore::Image* dst,
                           const VideoCore::SubresourceRange& src_range,
                           const VideoCore::SubresourceRange& dst_range) {
    SetBackingSamples(dst, 1, false);
    scheduler.EndRendering();

    const bool needs_resolve = src->backing->num_samples != 1;
    const auto dst_stage =
        needs_resolve ? vk::PipelineStageFlagBits2::eResolve : vk::PipelineStageFlagBits2::eCopy;

    bool needs_flush = Transit(src, vk::ImageLayout::eTransferSrcOptimal, dst_stage,
                               vk::AccessFlagBits2::eTransferRead);
    needs_flush |= Transit(dst, vk::ImageLayout::eTransferDstOptimal, dst_stage,
                           vk::AccessFlagBits2::eTransferWrite);
    if (needs_flush) {
        FlushBarriers();
    }

    const auto cmdbuf = scheduler.CommandBuffer();
    const auto [copy_width, copy_height] = CommonCopySize(src->info, dst->info, 0);
    auto [src_layers, dst_layers] = SanitizeCopyLayers(src->info, dst->info, 1);
    src_layers = dst_layers =
        std::min({src_layers, dst_layers, u32(src->info.resources.layers - src_range.base.layer),
                  u32(dst->info.resources.layers - dst_range.base.layer)});
    if (!needs_resolve) {
        const vk::ImageCopy region = {
            .srcSubresource{
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .mipLevel = 0,
                .baseArrayLayer = src_range.base.layer,
                .layerCount = src_layers,
            },
            .srcOffset = {0, 0, 0},
            .dstSubresource{
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .mipLevel = 0,
                .baseArrayLayer = dst_range.base.layer,
                .layerCount = dst_layers,
            },
            .dstOffset = {0, 0, 0},
            .extent = {copy_width, copy_height, 1},
        };
        {
            const auto cut = CutCopies(src, dst, {&region, 1});
            GpuMarks::Set(cmdbuf, "copy image (from, size, format, to, size, format)",
                          src->info.guest_address, Dims(src), src->info.pixel_format,
                          dst->info.guest_address, Dims(dst), dst->info.pixel_format);
            if (!cut.empty()) {
                cmdbuf.copyImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal,
                                 dst->GetImage(), vk::ImageLayout::eTransferDstOptimal, cut);
            }
        }
    } else {
        const vk::ImageResolve region = {
            .srcSubresource{
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .mipLevel = 0,
                .baseArrayLayer = src_range.base.layer,
                .layerCount = src_layers,
            },
            .srcOffset = {0, 0, 0},
            .dstSubresource{
                .aspectMask = vk::ImageAspectFlagBits::eColor,
                .mipLevel = 0,
                .baseArrayLayer = dst_range.base.layer,
                .layerCount = dst_layers,
            },
            .dstOffset = {0, 0, 0},
            .extent = {copy_width, copy_height, 1},
        };
        GpuMarks::Set(cmdbuf, "resolve (from, size, to, size)", src->info.guest_address, Dims(src),
                      dst->info.guest_address, Dims(dst));
        cmdbuf.resolveImage(src->GetImage(), vk::ImageLayout::eTransferSrcOptimal, dst->GetImage(),
                            vk::ImageLayout::eTransferDstOptimal, region);
    }

    dst->flags |= VideoCore::ImageFlagBits::GpuModified;
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::ClearImage(VideoCore::Image* dst, const VideoCore::SubresourceRange& range,
                         const vk::ClearValue& clear_value) {
    scheduler.EndRendering();

    const bool needs_flush =
        Transit(dst, vk::ImageLayout::eTransferDstOptimal, vk::PipelineStageFlagBits2::eClear,
                vk::AccessFlagBits2::eTransferWrite, range);
    if (needs_flush) {
        FlushBarriers();
    }

    const bool is_depth = dst->info.props.is_depth;
    vk::ImageSubresourceRange vk_range = {
        .aspectMask = is_depth ? vk::ImageAspectFlagBits::eDepth : vk::ImageAspectFlagBits::eColor,
        .baseMipLevel = range.base.level,
        .levelCount = range.extent.levels,
        .baseArrayLayer = range.base.layer,
        .layerCount = range.extent.layers,
    };
    const auto cmdbuf = scheduler.CommandBuffer();
    const auto& ci = dst->backing->image.image_ci;
    if (vk_range.baseMipLevel >= ci.mipLevels || vk_range.baseArrayLayer >= ci.arrayLayers) {
        ReportCut("Clear", dst, "mip {} of {}, layer {} of {}", u32(vk_range.baseMipLevel),
                  u32(ci.mipLevels), u32(vk_range.baseArrayLayer), u32(ci.arrayLayers));
        return;
    }
    vk_range.levelCount = std::min(vk_range.levelCount, ci.mipLevels - vk_range.baseMipLevel);
    vk_range.layerCount = std::min(vk_range.layerCount, ci.arrayLayers - vk_range.baseArrayLayer);
    GpuMarks::Set(cmdbuf, "clear (image, size, format, mips, layers)", dst->info.guest_address,
                  Dims(dst), dst->info.pixel_format,
                  vk_range.baseMipLevel << 16 | vk_range.levelCount,
                  vk_range.baseArrayLayer << 16 | vk_range.layerCount);
    if (is_depth) {
        // Depth only: stencil is not part of these clears.
        cmdbuf.clearDepthStencilImage(dst->GetImage(), vk::ImageLayout::eTransferDstOptimal,
                                      clear_value.depthStencil, vk_range);
    } else {
        cmdbuf.clearColorImage(dst->GetImage(), vk::ImageLayout::eTransferDstOptimal,
                               clear_value.color, vk_range);
    }

    dst->flags |= VideoCore::ImageFlagBits::GpuModified;
    dst->flags &= ~VideoCore::ImageFlagBits::Dirty;
}

void Runtime::SetBackingSamples(VideoCore::Image* image, u32 num_samples, bool copy_backing) {
    auto& backing = image->backing;
    auto& backing_images = image->backing_images;
    const auto& info = image->info;
    if (!backing || backing->num_samples == num_samples) {
        return;
    }
    ASSERT_MSG(!image->info.props.is_depth, "Swapping samples is only valid for color images");
    VideoCore::Image::BackingImage* new_backing;
    auto it = std::ranges::find(backing_images, num_samples,
                                &VideoCore::Image::BackingImage::num_samples);
    if (it == backing_images.end()) {
        const auto previous_size = Common::AlignUp(image->SizeBytes(), 1024);
        auto new_image_ci = backing->image.image_ci;
        new_image_ci.samples = LiverpoolToVK::NumSamples(num_samples, image->supported_samples);

        new_backing = &backing_images.emplace_back();
        new_backing->num_samples = num_samples;
        new_backing->image = VideoCore::UniqueImage{instance.GetDevice(), instance.GetAllocator()};
        new_backing->image.Create(new_image_ci);
        if (image->memory_usage_counter) {
            *image->memory_usage_counter +=
                Common::AlignUp(image->SizeBytes(), 1024) - previous_size;
        }

        Vulkan::SetObjectName(instance.GetDevice(), new_backing->image.image,
                              "Image {}x{}x{} {} {} {:#x}:{:#x} L:{} M:{} S:{} (backing)",
                              info.size.width, info.size.height, info.size.depth,
                              AmdGpu::NameOf(info.tile_mode), vk::to_string(info.pixel_format),
                              info.guest_address, info.guest_size, info.resources.layers,
                              info.resources.levels, num_samples);
    } else {
        new_backing = std::addressof(*it);
    }

    if (copy_backing) {
        scheduler.EndRendering();
        ASSERT(image->info.resources.levels == 1 && image->info.resources.layers == 1);

        // Transition current backing to shader read layout
        Transit(image, vk::ImageLayout::eShaderReadOnlyOptimal,
                vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderRead);

        // Transition dest backing to color attachment layout, not caring of previous contents
        constexpr auto dst_stage = vk::PipelineStageFlagBits2::eColorAttachmentOutput;
        constexpr auto dst_access =
            vk::AccessFlagBits2::eColorAttachmentRead | vk::AccessFlagBits2::eColorAttachmentWrite;
        constexpr auto dst_layout = vk::ImageLayout::eColorAttachmentOptimal;
        image_barriers.push_back(vk::ImageMemoryBarrier2{
            .srcStageMask = vk::PipelineStageFlagBits2::eAllCommands,
            .srcAccessMask = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite,
            .dstStageMask = dst_stage,
            .dstAccessMask = dst_access,
            .oldLayout = vk::ImageLayout::eUndefined,
            .newLayout = dst_layout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = new_backing->image,
            .subresourceRange{
                .aspectMask = image->aspect_mask,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = image->info.resources.layers,
            },
        });
        FlushBarriers();

        // Copy between ms and non ms backing images
        blit_helper->CopyBetweenMsImages(
            info.size.width, info.size.height, new_backing->num_samples, info.pixel_format,
            backing->num_samples > 1, backing->image, new_backing->image);

        // Update current layout in tracker to new backings layout
        new_backing->state.layout = dst_layout;
        new_backing->state.access_mask = dst_access;
        new_backing->state.pl_stage = dst_stage;
    }

    backing = new_backing;
}

bool Runtime::IsBufferAccessed(const VideoCore::Buffer* handle, u64 offset, u64 size,
                               bool check_read_access) {
    MakeCurrent(handle);
    bool has_access = resource->write_ranges.Overlaps(offset, offset + size);
    if (check_read_access && !has_access) {
        has_access |= resource->read_ranges.Overlaps(offset, offset + size);
    }
    return has_access;
}

void Runtime::AccessBuffer(const VideoCore::Buffer* handle, u64 offset, u64 size,
                           vk::PipelineStageFlags2 src_stage, vk::AccessFlags2 src_access) {
    MakeCurrent(handle);

    const Interval range = {
        .start = offset,
        .end = offset + size,
    };

    constexpr static vk::AccessFlags2 READ_MASK =
        vk::AccessFlagBits2::eIndexRead | vk::AccessFlagBits2::eVertexAttributeRead |
        vk::AccessFlagBits2::eUniformRead | vk::AccessFlagBits2::eShaderRead |
        vk::AccessFlagBits2::eColorAttachmentRead |
        vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eTransferRead |
        vk::AccessFlagBits2::eMemoryRead;

    constexpr static vk::AccessFlags2 WRITE_MASK =
        vk::AccessFlagBits2::eShaderWrite | vk::AccessFlagBits2::eColorAttachmentWrite |
        vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eTransferWrite |
        vk::AccessFlagBits2::eMemoryWrite | vk::AccessFlagBits2::eTransformFeedbackWriteEXT;

    if (src_access & WRITE_MASK) {
        resource->write_ranges.Add(range);
    }
    if (src_access & READ_MASK) {
        resource->read_ranges.Add(range);
    }

    memory_barrier.srcStageMask |= src_stage;
    memory_barrier.srcAccessMask |= src_access & WRITE_MASK;
}

void Runtime::FlushBarriers() {
    HtlPm4::Sample timing{0xd6};
    vk::DependencyInfo dep_info{};

    if (memory_barrier.srcStageMask) {
        dep_info.pMemoryBarriers = &memory_barrier;
        dep_info.memoryBarrierCount = 1U;
    }
    if (!image_barriers.empty()) {
        dep_info.pImageMemoryBarriers = image_barriers.data();
        dep_info.imageMemoryBarrierCount = static_cast<u32>(image_barriers.size());
    }

    if (!dep_info.memoryBarrierCount && !dep_info.imageMemoryBarrierCount) {
        return;
    }

    scheduler.EndRendering();
    const auto cmdbuf = scheduler.CommandBuffer();
    cmdbuf.pipelineBarrier2(dep_info);

    memory_barrier.srcStageMask = vk::PipelineStageFlagBits2::eNone;
    memory_barrier.srcAccessMask = vk::AccessFlagBits2::eNone;

    image_barriers.clear();
    for (auto& resource : resources) {
        resource.read_ranges.Clear();
        resource.write_ranges.Clear();
    }
    resources.clear();
    resource = nullptr;
}

void Runtime::MakeCurrent(const VideoCore::Buffer* handle) {
    if (resource && resource->handle == handle) {
        return;
    }
    auto it = std::ranges::find(resources, handle, &BufferBarriers::handle);
    if (it != resources.end()) {
        resource = std::addressof(*it);
        return;
    }
    resource = &resources.emplace_back(handle);
}

} // namespace Vulkan
