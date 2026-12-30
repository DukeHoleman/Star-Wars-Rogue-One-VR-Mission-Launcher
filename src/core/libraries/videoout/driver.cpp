// SPDX-FileCopyrightText: Copyright 2025-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/assert.h"
#include "common/debug.h"
#include "common/thread.h"
#include "core/debug_state.h"
#include "core/emulator_settings.h"
#include "core/libraries/kernel/time.h"
#include "core/libraries/videoout/driver.h"
#include <algorithm>
#include "core/vr/display_grid.h"
#include "core/vr/htl_perf_stats.h"
#include "core/libraries/hmd/hmd.h"
#include "core/libraries/videoout/videoout_error.h"
#include "imgui/renderer/imgui_core.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/renderer_vulkan/vk_presenter.h"

extern std::unique_ptr<Vulkan::Presenter> presenter;
extern std::unique_ptr<AmdGpu::Liverpool> liverpool;

namespace Libraries::VideoOut {

constexpr static bool Is32BppPixelFormat(PixelFormat format) {
    switch (format) {
    case PixelFormat::A8R8G8B8Srgb:
    case PixelFormat::A8B8G8R8Srgb:
    case PixelFormat::A2R10G10B10:
    case PixelFormat::A2R10G10B10Srgb:
    case PixelFormat::A2R10G10B10Bt2020Pq:
        return true;
    default:
        return false;
    }
}

constexpr u32 PixelFormatBpp(PixelFormat pixel_format) {
    switch (pixel_format) {
    case PixelFormat::A16R16G16B16Float:
        return 8;
    default:
        return 4;
    }
}

VideoOutDriver::VideoOutDriver(u32 width, u32 height) {
    main_port.resolution.full_width = width;
    main_port.resolution.full_height = height;
    main_port.resolution.pane_width = width;
    main_port.resolution.pane_height = height;
    social_port.resolution = main_port.resolution;
    present_thread = std::jthread([&](std::stop_token token) { PresentThread(token); });
}

VideoOutDriver::~VideoOutDriver() = default;

int VideoOutDriver::Open(const ServiceThreadParams* params, s32 bus_type) {
    if (bus_type == SCE_VIDEO_OUT_BUS_TYPE_AUX_SOCIAL_SCREEN) {
        if (social_port.is_open) return ORBIS_VIDEO_OUT_ERROR_RESOURCE_BUSY;
        social_port.is_open = true;
        return 2;
    }
    if (main_port.is_open) {
        return ORBIS_VIDEO_OUT_ERROR_RESOURCE_BUSY;
    }
    main_port.is_open = true;
    liverpool->SetVoPort(&main_port);
    return 1;
}

void VideoOutDriver::Close(s32 handle) {
    std::scoped_lock lock{mutex};

    auto* selected = GetPort(handle);
    if (!selected) return;
    auto& port = *selected;

    // Mark as closed
    port.is_open = false;
    port.flip_rate = 0;
    port.prev_index = -1;

    // Clear port information
    std::memset(port.buffer_labels.data(), 0, sizeof(port.buffer_labels));
    std::memset(port.groups.data(), 0, sizeof(port.groups));
    std::memset(&port.vblank_status, 0, sizeof(port.vblank_status));
    port.flip_status = FlipStatus{};

    // Re-initialize buffers
    std::memset(port.buffer_slots.data(), 0, sizeof(port.buffer_slots));
    for (auto& buffer : port.buffer_slots) {
        buffer.group_index = -1;
    }

    // Clear events
    for (auto event : port.flip_events) {
        auto equeue = Kernel::GetEqueue(event);
        if (equeue != nullptr) {
            equeue->RemoveEvent(static_cast<u64>(OrbisVideoOutInternalEventId::Flip),
                                Kernel::OrbisKernelEvent::Filter::VideoOut);
        }
    }
    port.flip_events.clear();
    for (auto event : port.vblank_events) {
        auto equeue = Kernel::GetEqueue(event);
        if (equeue != nullptr) {
            equeue->RemoveEvent(static_cast<u64>(OrbisVideoOutInternalEventId::Vblank),
                                Kernel::OrbisKernelEvent::Filter::VideoOut);
        }
    }
    port.vblank_events.clear();
}

VideoOutPort* VideoOutDriver::GetPort(int handle) {
    if (handle == 1) return &main_port;
    if (handle == 2) return &social_port;
    return nullptr;
}

int VideoOutDriver::RegisterBuffers(VideoOutPort* port, s32 startIndex, void* const* addresses,
                                    s32 bufferNum, const BufferAttribute* attribute) {
    const s32 group_index = port->FindFreeGroup();
    if (group_index >= MaxDisplayBufferGroups) {
        return ORBIS_VIDEO_OUT_ERROR_NO_EMPTY_SLOT;
    }

    if (startIndex + bufferNum > MaxDisplayBuffers || startIndex > MaxDisplayBuffers ||
        bufferNum > MaxDisplayBuffers) {
        LOG_ERROR(Lib_VideoOut,
                  "Attempted to register too many buffers startIndex = {}, bufferNum = {}",
                  startIndex, bufferNum);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE;
    }

    const s32 end_index = startIndex + bufferNum;
    if (bufferNum > 0 &&
        std::any_of(port->buffer_slots.begin() + startIndex, port->buffer_slots.begin() + end_index,
                    [](auto& buffer) { return buffer.group_index != -1; })) {
        return ORBIS_VIDEO_OUT_ERROR_SLOT_OCCUPIED;
    }

    if (attribute->reserved0 != 0 || attribute->reserved1 != 0) {
        LOG_ERROR(Lib_VideoOut, "Invalid reserved members");
        return ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE;
    }
    if (attribute->aspect_ratio != 0) {
        LOG_ERROR(Lib_VideoOut, "Invalid aspect ratio = {}", attribute->aspect_ratio);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_ASPECT_RATIO;
    }
    if (attribute->width > attribute->pitch_in_pixel) {
        LOG_ERROR(Lib_VideoOut, "Buffer width {} is larger than pitch {}", attribute->width,
                  attribute->pitch_in_pixel);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_PITCH;
    }
    if (attribute->tiling_mode < TilingMode::Tile || attribute->tiling_mode > TilingMode::Linear) {
        LOG_ERROR(Lib_VideoOut, "Invalid tilingMode = {}",
                  static_cast<u32>(attribute->tiling_mode));
        return ORBIS_VIDEO_OUT_ERROR_INVALID_TILING_MODE;
    }

    LOG_INFO(Lib_VideoOut,
             "startIndex = {}, bufferNum = {}, pixelFormat = {}, aspectRatio = {}, "
             "tilingMode = {}, width = {}, height = {}, pitchInPixel = {}, option = {:#x}",
             startIndex, bufferNum, GetPixelFormatString(attribute->pixel_format),
             attribute->aspect_ratio, static_cast<u32>(attribute->tiling_mode), attribute->width,
             attribute->height, attribute->pitch_in_pixel, attribute->option);

    auto& group = port->groups[group_index];
    std::memcpy(&group.attrib, attribute, sizeof(BufferAttribute));
    group.is_occupied = true;

    for (u32 i = 0; i < bufferNum; i++) {
        const uintptr_t address = reinterpret_cast<uintptr_t>(addresses[i]);
        port->buffer_slots[startIndex + i] = VideoOutBuffer{
            .group_index = group_index,
            .address_left = address,
            .address_right = 0,
        };

        // Reset flip label also when registering buffer
        port->buffer_labels[startIndex + i] = 0;
        port->SignalVoLabel();

        if (port != &social_port) presenter->RegisterVideoOutSurface(group, address);
        LOG_INFO(Lib_VideoOut, "buffers[{}] = {:#x}", i + startIndex, address);
    }

    return group_index;
}

int VideoOutDriver::UnregisterBuffers(VideoOutPort* port, s32 attributeIndex) {
    if (attributeIndex >= MaxDisplayBufferGroups || !port->groups[attributeIndex].is_occupied) {
        LOG_ERROR(Lib_VideoOut, "Invalid attribute index {}", attributeIndex);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE;
    }

    auto& group = port->groups[attributeIndex];
    group.is_occupied = false;

    for (auto& buffer : port->buffer_slots) {
        if (buffer.group_index != attributeIndex) {
            continue;
        }
        buffer.group_index = -1;
    }

    return ORBIS_OK;
}

int VideoOutDriver::ChangeBufferAttribute(VideoOutPort* port, s32 attributeIndex,
                                          const BufferAttribute* attribute) {
    if (attributeIndex >= MaxDisplayBufferGroups || !port->groups[attributeIndex].is_occupied) {
        LOG_ERROR(Lib_VideoOut, "Invalid attribute index {}", attributeIndex);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE;
    }

    if (attribute->reserved0 != 0 || attribute->reserved1 != 0) {
        LOG_ERROR(Lib_VideoOut, "Invalid reserved members");
        return ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE;
    }
    if (attribute->aspect_ratio != 0) {
        LOG_ERROR(Lib_VideoOut, "Invalid aspect ratio = {}", attribute->aspect_ratio);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_ASPECT_RATIO;
    }
    if (attribute->width > attribute->pitch_in_pixel) {
        LOG_ERROR(Lib_VideoOut, "Buffer width {} is larger than pitch {}", attribute->width,
                  attribute->pitch_in_pixel);
        return ORBIS_VIDEO_OUT_ERROR_INVALID_PITCH;
    }
    if (attribute->tiling_mode < TilingMode::Tile || attribute->tiling_mode > TilingMode::Linear) {
        LOG_ERROR(Lib_VideoOut, "Invalid tilingMode = {}",
                  static_cast<u32>(attribute->tiling_mode));
        return ORBIS_VIDEO_OUT_ERROR_INVALID_TILING_MODE;
    }

    LOG_INFO(Lib_VideoOut,
             "attributeIndex = {}, pixelFormat = {}, aspectRatio = {}, "
             "tilingMode = {}, width = {}, height = {}, pitchInPixel = {}, option = {:#x}",
             attributeIndex, GetPixelFormatString(attribute->pixel_format), attribute->aspect_ratio,
             static_cast<u32>(attribute->tiling_mode), attribute->width, attribute->height,
             attribute->pitch_in_pixel, attribute->option);

    std::unique_lock lock{port->port_mutex};
    std::memcpy(&port->groups[attributeIndex].attrib, attribute, sizeof(BufferAttribute));
    return 0;
}

void VideoOutDriver::Flip(const Request& req) {
    // Update HDR status before presenting.
    if (req.frame) presenter->SetHDR(req.port->is_hdr);

    // Present the frame.
    bool delivered = false;
    if (req.is_hmd) {
        Core::Vr::HtlPerf::NoteFrame();
        Core::Vr::Runtime::Instance().NotifyFramePresented(req.hmd_frame);
        if (req.export_frame) presenter->DeliverHmdFrame(req.export_frame, req.hmd_frame);
        delivered = !req.frame || presenter->DeliverHmdFrame(req.frame, req.hmd_frame);
    }
    if (!delivered && req.frame) presenter->Present(req.frame);

    // Update flip status.
    auto* port = req.port;
    {
        std::unique_lock lock{port->port_mutex};
        auto& flip_status = port->flip_status;
        flip_status.count++;
        flip_status.process_time = Libraries::Kernel::sceKernelGetProcessTime();
        flip_status.tsc = Libraries::Kernel::sceKernelReadTsc();
        flip_status.flip_arg = req.flip_arg;
        flip_status.current_buffer = req.index;
        if (req.eop) {
            --flip_status.gc_queue_num;
        }
        --flip_status.flip_pending_num;
    }

    // Trigger flip events for the port.
    for (auto event : port->flip_events) {
        auto equeue = Kernel::GetEqueue(event);
        if (equeue != nullptr) {
            equeue->TriggerEvent(
                static_cast<u64>(OrbisVideoOutInternalEventId::Flip),
                Kernel::OrbisKernelEvent::Filter::VideoOut,
                reinterpret_cast<void*>(static_cast<u64>(OrbisVideoOutInternalEventId::Flip) |
                                        (req.flip_arg << 16)));
        }
    }

    // Reset prev flip label
    if (port->prev_index != -1) {
        port->buffer_labels[port->prev_index] = 0;
        port->SignalVoLabel();
    }
    // save to prev buf index
    port->prev_index = req.index;
}

void VideoOutDriver::DrawBlankFrame() {
    const auto empty_frame = presenter->PrepareBlankFrame(true);
    presenter->Present(empty_frame, false, false);
}

void VideoOutDriver::DrawLastFrame() {
    const auto frame = presenter->PrepareLastFrame();
    if (frame != nullptr) {
        presenter->Present(frame, true);
    }
}

bool VideoOutDriver::SubmitFlip(VideoOutPort* port, s32 index, s64 flip_arg,
                                bool is_eop /*= false*/) {
    {
        std::unique_lock lock{port->port_mutex};
        if (index != -1 && port->flip_status.flip_pending_num > 16) {
            LOG_ERROR(Lib_VideoOut, "Flip queue is full");
            return false;
        }

        if (is_eop) {
            ++port->flip_status.gc_queue_num;
        }
        ++port->flip_status.flip_pending_num; // integral GPU and CPU pending flips counter
        port->flip_status.submit_tsc = Libraries::Kernel::sceKernelReadTsc();
    }

    if (port == &social_port) {
        // Complete the TV-only flip without replacing the headset mirror.
        Flip(Request{.port = port, .flip_arg = flip_arg, .index = index, .eop = is_eop});
        return true;
    }

    if (!is_eop) {
        // Non EOP flips can arrive from any thread so ask GPU thread to perform them
        liverpool->SendCommand([=, this]() { SubmitFlipInternal(port, index, flip_arg, is_eop); });
    } else {
        SubmitFlipInternal(port, index, flip_arg, is_eop);
    }

    return true;
}

void VideoOutDriver::SubmitFlipInternal(VideoOutPort* port, s32 index, s64 flip_arg, bool is_eop) {
    Vulkan::Frame* frame;
    if (index == -1) {
        frame = presenter->PrepareBlankFrame(false);
    } else {
        const auto& buffer = port->buffer_slots[index];
        ASSERT_MSG(buffer.group_index >= 0, "Trying to flip an unregistered buffer!");
        const auto& group = port->groups[buffer.group_index];
        frame = presenter->PrepareFrame(group, buffer.address_left);
    }

    std::scoped_lock lock{mutex};
    requests.push({
        .frame = frame,
        .port = port,
        .flip_arg = flip_arg,
        .index = index,
        .eop = is_eop,
    });
}

bool VideoOutDriver::SubmitHmdFrame(VideoOutPort* port, const HmdFrame& input) {
    {
        std::unique_lock lock{port->port_mutex};
        if (port->flip_status.flip_pending_num > 16) return false;
        ++port->flip_status.flip_pending_num;
        port->flip_status.submit_tsc = Libraries::Kernel::sceKernelReadTsc();
    }
    HmdFrame frame = input;
    if (!frame.is_2d) {
        frame.render_pose = Core::Vr::Runtime::Instance().ToHostSpace(
            input.render_pose, frame.htl_trace.enabled ? &frame.htl_trace : nullptr);
    }
    const u32 frame_id = Core::Vr::Runtime::Instance().NextFrameId();
    liverpool->SendCommand([=, this] { SubmitHmdFrameInternal(port, frame, frame_id); });
    return true;
}

void VideoOutDriver::SubmitHmdFrameInternal(VideoOutPort* port, const HmdFrame& frame, u32 frame_id) {
    u32 eye_width = 0;
    u32 eye_height = 0;
    const auto frames = presenter->PrepareHmdFrame(frame.eye_textures, frame.fov, frame.eye_uv,
                                                    frame.packed_stereo_mode, frame_id,
                                                    eye_width, eye_height, &frame);
    if (!frames) {
        liverpool->SendCommand([=, this] { SubmitHmdFrameInternal(port, frame, frame_id); });
        return;
    }
    // The commands that read the title's pictures are submitted, and everything the title draws
    // from now on is submitted after them: it may have its pictures back.
    if (frame.release_label != nullptr) {
        *frame.release_label = 0;
        Libraries::Hmd::OnPicturesReleased();
    }
    std::scoped_lock lock{mutex};
    DisplayGrid::NoteArrival(DisplayGrid::Clock::now(),
                             DisplayGrid::Ns{1000000000 /
                                             DisplayGrid::Refreshes(
                                                 Core::Vr::Runtime::Instance().GetConfig().refresh_rate)});
    requests.push({
        .frame = frames.shown,
        .port = port,
        .flip_arg = frame.flip_arg,
        .index = frame.display_index,
        .eop = false,
        .is_hmd = true,
        .hmd_frame{
            .id = frame_id,
            .render_pose = frame.render_pose,
            .fov = frame.fov,
            .eye_fov = frame.eye_fov,
            .eye_uv = frame.eye_uv,
            .has_eye_fov = frame.packed_stereo_mode == 1,
            .is_2d = frame.is_2d,
            .htl_trace = frame.htl_trace,
            .eye_width = eye_width,
            .eye_height = eye_height,
        },
        .export_frame = frames.exported,
    });
}

void VideoOutDriver::PresentThread(std::stop_token token) {
    const auto& vr = Core::Vr::Runtime::Instance();
    const auto refreshes = [&vr] {
        return vr.IsHeadsetConnected() ? DisplayGrid::Refreshes(vr.GetConfig().refresh_rate)
                                       : EmulatorSettings.GetVblankFrequency();
    };
    u32 vblank_frequency = refreshes();
    std::chrono::nanoseconds vblank_period(1000000000 / vblank_frequency);
    u32 social_vblank_accumulator = 0;

    Common::SetCurrentThreadName("shadPS4:PresentThread");
    Common::SetCurrentThreadRealtime(vblank_period);

    Common::AccurateTimer timer{vblank_period};

    const auto receive_request = [this] -> Request {
        std::scoped_lock lk{mutex};
        if (!requests.empty()) {
            const auto request = requests.front();
            requests.pop();
            return request;
        }
        return {};
    };

    auto last_tick = DisplayGrid::Clock::now();
    while (!token.stop_requested()) {
        // (The player may choose another frame rate, see BattlefrontOptions.)
        if (const u32 now = refreshes(); now != vblank_frequency) {
            vblank_frequency = now;
            vblank_period = std::chrono::nanoseconds(1000000000 / vblank_frequency);
            timer = Common::AccurateTimer{vblank_period};
            social_vblank_accumulator = 0;
        }
        const auto grid = vr.IsHeadsetConnected() ? DisplayGrid::Get() : std::nullopt;
        if (grid) {
            // Keep the emulated refreshes at a fixed distance from those of the headset.
            const auto step =
                grid->period / std::max<s64>(1, (grid->period + vblank_period / 2) / vblank_period);
            auto tick = grid->Next(last_tick + step / 2, step - DisplayGrid::HandOverLead, step);
            const auto now = DisplayGrid::Clock::now();
            if (tick > now + 2 * step || now > tick + 5 * step) {
                tick = grid->Next(now, step - DisplayGrid::HandOverLead, step);
            }
            DisplayGrid::WaitUntil(tick);
            last_tick = tick;
            timer = Common::AccurateTimer{vblank_period};
        } else {
            timer.Start();
        }

        if (DebugState.IsGuestThreadsPaused()) {
            DrawLastFrame();
            if (!grid) {
                timer.End();
            }
            continue;
        }

        // Check if it's time to take a request.
        auto& vblank_status = main_port.vblank_status;
        if (vblank_status.count % (main_port.flip_rate + 1) == 0) {
            const auto request = receive_request();
            if (!request) {
                if (grid || timer.GetTotalWait().count() < 0) { // Dont draw too fast
                    if (!main_port.is_open) {
                        DrawBlankFrame();
                    } else if (ImGui::Core::MustKeepDrawing()) {
                        DrawLastFrame();
                    }
                }
            } else {
                Flip(request);
                FRAME_END;
            }
        }

        const auto signal_vblank = [](VideoOutPort& port) {
            std::scoped_lock lock{port.vo_mutex};
            auto& status = port.vblank_status;
            for (auto event : port.vblank_events) {
                auto equeue = Kernel::GetEqueue(event);
                if (equeue != nullptr) {
                    equeue->TriggerEvent(
                        static_cast<u64>(OrbisVideoOutInternalEventId::Vblank),
                        Kernel::OrbisKernelEvent::Filter::VideoOut,
                        reinterpret_cast<void*>(static_cast<u64>(OrbisVideoOutInternalEventId::Vblank) |
                                                (status.count << 16)));
                }
            }
            status.count++;
            status.process_time = Libraries::Kernel::sceKernelGetProcessTime();
            status.tsc = Libraries::Kernel::sceKernelReadTsc();
            port.vblank_cv.notify_all();
        };
        signal_vblank(main_port);
        social_vblank_accumulator += 60;
        while (social_vblank_accumulator >= vblank_frequency) {
            social_vblank_accumulator -= vblank_frequency;
            if (social_port.is_open) signal_vblank(social_port);
        }
        Libraries::Hmd::OnVblank();

        if (!grid) {
            timer.End();
        }
    }
}

} // namespace Libraries::VideoOut
