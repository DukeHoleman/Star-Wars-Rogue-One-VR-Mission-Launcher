// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string_view>
#include <SDL3/SDL_events.h>

#include "common/elf_info.h"
#include "common/logging/log.h"
#include "core/battlefront_flight.h"
#include "core/guest_cpu/guest_watchdog.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/hmd/hmd.h"
#include "core/libraries/hmd/hmd_error.h"
#include "core/libraries/libs.h"
#include "core/libraries/videoout/video_out.h"
#include "core/vr/desktop_sim.h"
#include "core/vr/early_start.h"
#include "core/vr/frame_pace60.h"
#include "core/vr/vr_runtime.h"
#include "core/vr/htl_pose_telemetry.h"

namespace Libraries::Hmd {

namespace {

struct UserEvent {
    Libraries::Kernel::OrbisKernelEqueue eq{};
    s32 id{};
    bool is_set{};

    void Trigger() const {
        if (!is_set) {
            return;
        }
        if (auto* equeue = Libraries::Kernel::GetEqueue(eq); equeue != nullptr) {
            equeue->TriggerEvent(id, Libraries::Kernel::OrbisKernelEvent::Filter::User, nullptr);
        }
    }
};

// On real hardware a system thread warps the latest submitted frame to the current head pose
// and scans it out on every panel refresh. Here the host compositor does the warping, so this
// only has to keep the guest-visible timing alive and pass submitted frames along.
struct Reprojection {
    std::mutex mutex;
    bool initialized{};
    s32 video_out_handle{-1};
    s32 display_index[2]{-1, -1};
    u32 submitted_frames{};
    /// When the title gave the headset up, if that is to close it (SHADPS4_VR_EXIT_CLOSES=1).
    std::optional<std::chrono::steady_clock::time_point> given_up;
    UserEvent start_event;
    UserEvent end_event;
};

Reprojection g_reprojection;

Core::Vr::Fov FovFromUv(const OrbisHmdReprojectionEyeUv& left_eye) {
    // uv = tan * scale + offset, so the image edges (uv 0 and 1) give the half angles back.
    // On the left eye the left edge is the temple side.
    return {
        .tan_out = left_eye.offset_x / left_eye.scale_x,
        .tan_in = (1.0f - left_eye.offset_x) / left_eye.scale_x,
        .tan_top = left_eye.offset_y / left_eye.scale_y,
        .tan_bottom = (1.0f - left_eye.offset_y) / left_eye.scale_y,
    };
}

std::mutex g_early_mutex;

/// SHADPS4_VR_EARLY=0 never tells the title early that its pictures are free, =1 always.
EarlyStart& Early() {
    static EarlyStart early{DisplayGrid::FramePeriod(), [] {
                                const char* value = std::getenv("SHADPS4_VR_EARLY");
                                const char first = value != nullptr ? value[0] : 0;
                                // Only looked into for this title.
                                if (first == '0' ||
                                    Common::ElfInfo::Instance().GameSerial() != "CUSA00640") {
                                    return EarlyStart::Mode::Never;
                                }
                                if (first == '1') {
                                    return EarlyStart::Mode::Always;
                                }
                                // A headset turns each picture to where the head is by the time
                                // it is shown. On a monitor nothing makes up for an early start,
                                // and frames could queue up: the controls would lag.
                                return DisplayGrid::Get() && DisplayGrid::own
                                           ? EarlyStart::Mode::Never
                                           : EarlyStart::Mode::AsNeeded;
                            }()};
    early.SetPeriod(DisplayGrid::FramePeriod());
    return early;
}

/// How fast the title delivers frames, now and then.
void ReportFrameRate(u32 frame_number) {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point report_time = Clock::now();
    static u32 report_frame = 0;
    const auto now = Clock::now();
    if (frame_number < report_frame) { // the title has started over
        report_time = now;
        report_frame = frame_number;
    }
    if (now - report_time < std::chrono::seconds{10}) {
        return;
    }
    const float seconds = std::chrono::duration<float>(now - report_time).count();
    const auto work = FramePace60::TakeWork();
    int early;
    double needed;
    {
        std::scoped_lock lock{g_early_mutex};
        early = Early().TakeCount();
        needed = Early().Needed();
    }
    LOG_INFO(Lib_Hmd,
             "{} headset frames so far, {:.1f} per second of {}. The title takes {:.1f} ms for one, "
             "at most {:.1f}; {} of {} took too long. {} were begun early, they need {:.1f} ms",
             frame_number, static_cast<float>(frame_number - report_frame) / seconds,
             DisplayGrid::FrameRate(), work.usual, work.longest, work.late, work.frames,
             early, needed);
    report_time = now;
    report_frame = frame_number;
}

} // namespace

/// A title that is only here for its VR mission is left when the mission is. It also gives the
/// headset up to change to a flat picture (the mission's ending), but takes it back at once.
static void CloseAfterVr() {
    using namespace std::chrono_literals;
    auto& given_up = g_reprojection.given_up;
    if (!given_up || std::chrono::steady_clock::now() - *given_up < 1500ms) {
        return;
    }
    given_up.reset();
    LOG_INFO(Lib_Hmd, "The title has left VR: closing it");
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

void OnVblank() {
    UserEvent start_event;
    UserEvent end_event;
    {
        std::scoped_lock lock{g_reprojection.mutex};
        if (!g_reprojection.initialized) {
            CloseAfterVr();
            return;
        }
        start_event = g_reprojection.start_event;
        end_event = g_reprojection.end_event;
    }
    {
        std::scoped_lock lock{g_early_mutex};
        Early().Refreshed(std::chrono::steady_clock::now());
    }
    start_event.Trigger();
    end_event.Trigger();
}

void OnPicturesReleased() {
    {
        std::scoped_lock lock{g_early_mutex};
        if (!Early().Released(std::chrono::steady_clock::now())) {
            return;
        }
    }
    UserEvent start_event;
    {
        std::scoped_lock lock{g_reprojection.mutex};
        if (!g_reprojection.initialized) {
            return;
        }
        start_event = g_reprojection.start_event;
    }
    start_event.Trigger();
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartMultilayer(
    const OrbisHmdReprojectionLayer* layers, u32 num_layers,
    const OrbisHmdReprojectionMultilayerFrame* frame_info,
    const OrbisHmdReprojectionTrackerState* tracker_state, s64 flip_arg, s32 option) {
    volatile u64* const label = frame_info != nullptr ? frame_info->frame_label : nullptr;
    // Whatever becomes of the frame, a title left waiting for its label never draws again.
    const auto release = [label] {
        if (label != nullptr) {
            *label = 0;
        }
    };
    const bool one_eye = Core::BattlefrontFlight::one_eye;
    if (layers == nullptr || num_layers == 0 || layers[0].texture[0] == nullptr ||
        (layers[0].texture[1] == nullptr && !one_eye)) {
        release();
        return ORBIS_HMD_ERROR_PARAMETER_NULL;
    }
    const auto& layer = layers[0];

    Libraries::VideoOut::HmdFrame frame{};
    std::memcpy(&frame.eye_textures[0], layer.texture[0], sizeof(AmdGpu::Image));
    std::memcpy(&frame.eye_textures[1], layer.texture[one_eye ? 0 : 1], sizeof(AmdGpu::Image));
    if (frame.eye_textures[0].Address() == 0 || frame.eye_textures[1].Address() == 0) {
        static std::atomic<u32> skipped{};
        if (skipped.fetch_add(1) < 8) {
            LOG_WARNING(Lib_Hmd, "headset frame without pictures left out, flip_arg = {}", flip_arg);
        }
        release();
        return ORBIS_OK;
    }
    frame.fov = FovFromUv(layer.uv[0]);
    for (u32 eye = 0; eye < 2; ++eye) {
        const auto& uv = layer.uv[eye];
        frame.eye_uv[eye] = {uv.scale_x, uv.scale_y, uv.offset_x, uv.offset_y};
    }

    // With t the direction of a pixel in tangents, the eye picture is read at uv.scale * t +
    // uv.offset and the middle picture at inset_uv.scale * t + inset_uv.offset.
    if (layer.type == 1 && layer.texture[2] != nullptr && layer.texture[3] != nullptr &&
        layer.inset_inner > 0.0f && layer.inset_outer >= layer.inset_inner) {
        std::memcpy(&frame.inset_textures[0], layer.texture[2], sizeof(AmdGpu::Image));
        std::memcpy(&frame.inset_textures[1], layer.texture[3], sizeof(AmdGpu::Image));
        bool valid = frame.inset_textures[0].Address() != 0 && frame.inset_textures[1].Address() != 0;
        for (u32 eye = 0; eye < 2 && valid; ++eye) {
            const auto& eu = layer.uv[eye];
            const auto& in = layer.inset_uv[eye];
            valid = eu.scale_x > 0.0f && eu.scale_y > 0.0f && in.scale_x > 0.0f && in.scale_y > 0.0f;
            if (valid) {
                const float ax = in.scale_x / eu.scale_x;
                const float ay = in.scale_y / eu.scale_y;
                frame.inset_map[eye] = {ax, ay, in.offset_x - eu.offset_x * ax,
                                        in.offset_y - eu.offset_y * ay};
                frame.inset_oval[eye] = {eu.offset_x, eu.offset_y, layer.inset_inner * eu.scale_x,
                                         layer.inset_inner * eu.scale_y};
            }
        }
        const float ratio = layer.inset_outer / layer.inset_inner;
        frame.inset_ring = ratio * ratio;
        frame.has_inset = valid;
    }

    // The pose the title rendered with, if it is one; else where the head is now.
    const auto* pose = tracker_state;
    float norm = 0.0f;
    if (pose != nullptr) {
        for (const float q : pose->orientation) {
            norm += q * q;
        }
    }
    if (norm > 0.9f && norm < 1.1f) {
        frame.render_pose = {
            .position{pose->position[0], pose->position[1], pose->position[2]},
            .orientation{pose->orientation[0], pose->orientation[1], pose->orientation[2],
                         pose->orientation[3]},
        };
    } else {
        frame.render_pose = Core::Vr::Runtime::Instance().GetHead().pose;
    }
    frame.flip_arg = flip_arg;
    frame.release_label = label;

    s32 video_out_handle;
    u32 frame_number;
    {
        std::scoped_lock lock{g_reprojection.mutex};
        if (!g_reprojection.initialized || g_reprojection.video_out_handle < 0) {
            LOG_ERROR(Lib_Hmd, "called before the reprojection was ready");
            release();
            return ORBIS_HMD_ERROR_NOT_INITIALIZED;
        }
        video_out_handle = g_reprojection.video_out_handle;
        frame_number = g_reprojection.submitted_frames++;
        frame.display_index = g_reprojection.display_index[frame_number & 1];
    }

    static std::atomic<u64> last_shape{~0ULL};
    const auto& left = frame.eye_textures[0];
    const u64 shape = (static_cast<u64>(left.width) << 32) | (static_cast<u64>(left.height) << 8) |
                      (num_layers << 4) | layer.type;
    // (The title adapts its picture size to the load, so sizes alone change all the time.)
    static std::atomic<u32> shapes_logged{};
    if (frame_number < 3 || (last_shape.exchange(shape) != shape &&
                             shapes_logged.fetch_add(1) < 40)) {
        const auto& right = frame.eye_textures[1];
        LOG_INFO(Lib_Hmd,
                 "multilayer frame {}: {} layer(s), type {}, eyes {}x{} at {:#x} / {:#x}, format "
                 "{}/{}, slices {} / {}, tan out/in/top/bottom {:.4f}/{:.4f}/{:.4f}/{:.4f}, inset {} "
                 "({:.3f}..{:.3f}), pose norm {:.3f}, flags {:#x}, option {}",
                 frame_number, num_layers, layer.type, left.width + 1, left.height + 1,
                 left.Address(), right.Address(), static_cast<u32>(left.data_format),
                 static_cast<u32>(left.num_format), static_cast<u32>(left.base_array),
                 static_cast<u32>(right.base_array), frame.fov.tan_out, frame.fov.tan_in,
                 frame.fov.tan_top, frame.fov.tan_bottom, frame.has_inset, layer.inset_inner,
                 layer.inset_outer, norm, frame_info != nullptr ? frame_info->flags : 0, option);
        if (frame.has_inset) {
            LOG_INFO(Lib_Hmd, "  middle pictures {}x{} at {:#x} / {:#x}",
                     frame.inset_textures[0].width + 1, frame.inset_textures[0].height + 1,
                     frame.inset_textures[0].Address(), frame.inset_textures[1].Address());
        }
    }
    if (num_layers > 1) {
        static std::atomic<bool> warned{false};
        if (!warned.exchange(true)) {
            LOG_WARNING(Lib_Hmd, "only the first of {} layers is shown", num_layers);
        }
    }

    Core::GuestCpu::NoteGuestProgress();
    {
        std::scoped_lock lock{g_early_mutex};
        Early().Arrived(std::chrono::steady_clock::now());
    }
    FramePace60::pace();
    ReportFrameRate(frame_number);

    const s32 result = Libraries::VideoOut::SubmitHmdFrame(video_out_handle, frame);
    if (result != ORBIS_OK) {
        LOG_ERROR(Lib_Hmd, "Could not queue headset frame: {:#x}", static_cast<u32>(result));
        release();
    }
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionAddDisplayBuffer() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionClearUserEventEnd() {
    LOG_INFO(Lib_Hmd, "called");
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.end_event = {};
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionClearUserEventStart() {
    LOG_INFO(Lib_Hmd, "called");
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.start_event = {};
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionDebugGetLastInfo() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionDebugGetLastInfoMultilayer() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionFinalize() {
    LOG_INFO(Lib_Hmd, "called");
    // (Battlefront does this on its way from the mission back to the hangar.)
    DesktopSim01::stopFlying();
    const char* closes = std::getenv("SHADPS4_VR_EXIT_CLOSES");
    std::scoped_lock lock{g_reprojection.mutex};
    if (g_reprojection.initialized && g_reprojection.submitted_frames > 0 && closes != nullptr &&
        closes[0] == '1') {
        g_reprojection.given_up = std::chrono::steady_clock::now();
    }
    g_reprojection.initialized = false;
    g_reprojection.video_out_handle = -1;
    g_reprojection.start_event = {};
    g_reprojection.end_event = {};
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionFinalizeCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionInitialize(const OrbisHmdReprojectionResourceInfo* resource,
                                              s32 type, void* option) {
    if (resource == nullptr) {
        return ORBIS_HMD_ERROR_PARAMETER_NULL;
    }
    LOG_INFO(Lib_Hmd,
             "called, type = {}, thread_priority = {}, cpu_affinity_mask = {:#x}, pipe_id = {}, "
             "queue_id = {}",
             type, resource->thread_priority, resource->cpu_affinity_mask, resource->pipe_id,
             resource->queue_id);
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.initialized = true;
    g_reprojection.given_up.reset();
    g_reprojection.submitted_frames = 0;
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionInitializeCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionQueryGarlicBuffAlign() {
    return 0x100;
}

s32 PS4_SYSV_ABI sceHmdReprojectionQueryGarlicBuffSize() {
    return 0x100000;
}

s32 PS4_SYSV_ABI sceHmdReprojectionQueryOnionBuffAlign() {
    return 0x100;
}

s32 PS4_SYSV_ABI sceHmdReprojectionQueryOnionBuffSize() {
    return 0x810;
}

s32 PS4_SYSV_ABI sceHmdReprojectionSetCallback() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionSetDisplayBuffers(s32 video_out_handle, s32 index0, s32 index1,
                                                     void* option) {
    LOG_INFO(Lib_Hmd, "called, video_out_handle = {}, index0 = {}, index1 = {}", video_out_handle,
             index0, index1);
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.video_out_handle = video_out_handle;
    g_reprojection.display_index[0] = index0;
    g_reprojection.display_index[1] = index1;
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionSetOutputMinColor(float red, float green, float blue) {
    LOG_DEBUG(Lib_Hmd, "called, red = {}, green = {}, blue = {}", red, green, blue);
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionSetUserEventEnd(Libraries::Kernel::OrbisKernelEqueue eq,
                                                   s32 id) {
    LOG_INFO(Lib_Hmd, "called, eq = {}, id = {}", eq, id);
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.end_event = {.eq = eq, .id = id, .is_set = true};
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionSetUserEventStart(Libraries::Kernel::OrbisKernelEqueue eq,
                                                     s32 id) {
    LOG_INFO(Lib_Hmd, "called, eq = {}, id = {}", eq, id);
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.start_event = {.eq = eq, .id = id, .is_set = true};
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStart(const OrbisHmdReprojectionParam* param,
                                         const OrbisHmdReprojectionTrackerState* tracker_state,
                                         s64 flip_arg, s32 option) {
    if (param == nullptr || tracker_state == nullptr || param->texture[0] == nullptr ||
        param->texture[1] == nullptr) {
        return ORBIS_HMD_ERROR_PARAMETER_NULL;
    }

    Libraries::VideoOut::HmdFrame frame{};
    std::memcpy(&frame.eye_textures[0], param->texture[0], sizeof(AmdGpu::Image));
    std::memcpy(&frame.eye_textures[1], param->texture[1], sizeof(AmdGpu::Image));
    frame.fov = FovFromUv(param->uv[0]);
    for (u32 eye = 0; eye < 2; ++eye) {
        const auto& uv = param->uv[eye];
        frame.eye_uv[eye] = {uv.scale_x, uv.scale_y, uv.offset_x, uv.offset_y};
    }
    // An opt-in hypothesis for this title's observed shared 1920x1080 texture.
    const char* requested = std::getenv("SHADPS4_HTL_STEREO");
    const std::string_view mode = requested ? requested : "";
    const auto& l = param->uv[0];
    const auto& r = param->uv[1];
    const auto valid = [](const OrbisHmdReprojectionEyeUv& uv, float min_x, float max_x) {
        return std::isfinite(uv.scale_x) && std::isfinite(uv.scale_y) &&
               std::isfinite(uv.offset_x) && std::isfinite(uv.offset_y) &&
               uv.scale_x > 0 && uv.scale_y > 0 && uv.offset_x > min_x &&
               uv.offset_x < max_x && uv.offset_y > 0 && uv.offset_y < 1;
    };
    const auto& left_tex = frame.eye_textures[0];
    const auto& right_tex = frame.eye_textures[1];
    if ((mode == "crop" || mode == "mask") &&
        Common::ElfInfo::Instance().GameSerial() == "CUSA05018" &&
        left_tex.Address() == right_tex.Address() && left_tex.width + 1 == 1920 &&
        left_tex.height + 1 == 1080 && right_tex.width == left_tex.width &&
        right_tex.height == left_tex.height && valid(l, 0, 0.5f) && valid(r, 0.5f, 1)) {
        frame.packed_stereo_mode = mode == "crop" ? 1 : 2;
        frame.eye_fov[0] = {l.offset_x / l.scale_x, (0.5f - l.offset_x) / l.scale_x,
                            l.offset_y / l.scale_y, (1.0f - l.offset_y) / l.scale_y};
        frame.eye_fov[1] = {(1.0f - r.offset_x) / r.scale_x, (r.offset_x - 0.5f) / r.scale_x,
                            r.offset_y / r.scale_y, (1.0f - r.offset_y) / r.scale_y};
        if (frame.packed_stereo_mode == 1) frame.fov = frame.eye_fov[0];
        static std::atomic<bool> logged{false};
        if (!logged.exchange(true)) {
            LOG_INFO(Lib_Hmd, "HTL packed stereo {} enabled; bounds [0,0.5] [0.5,1]", mode);
        }
    }
    if (Common::ElfInfo::Instance().GameSerial() == "CUSA05018") {
        static std::atomic<int> last_active{-1};
        const int active = static_cast<int>(frame.packed_stereo_mode);
        if (last_active.exchange(active) != active) {
            LOG_INFO(Lib_Hmd, "HTL stereo requested='{}' active={} (0=original, 1=crop, 2=mask)",
                     mode.empty() ? "original" : mode, active);
        }
    }
    frame.render_pose = {
        .position{tracker_state->position[0], tracker_state->position[1],
                  tracker_state->position[2]},
        .orientation{tracker_state->orientation[0], tracker_state->orientation[1],
                     tracker_state->orientation[2], tracker_state->orientation[3]},
    };
    if (frame.packed_stereo_mode == 1 && Core::Vr::HtlPoseTelemetry::Interval()) {
        frame.htl_trace.enabled = true;
        frame.htl_trace.latest_guest = Core::Vr::HtlPoseTelemetry::Latest();
        frame.htl_trace.guest_reprojection = frame.render_pose;
        frame.htl_trace.reprojection_timestamp = tracker_state->timestamp;
        frame.htl_trace.sensor_timestamp = tracker_state->sensor_read_system_timestamp;
        frame.htl_trace.user_frame = tracker_state->user_frame_number;
        frame.htl_trace.handed_over = std::chrono::steady_clock::now();
    }
    frame.flip_arg = flip_arg;

    s32 video_out_handle;
    u32 frame_number;
    {
        std::scoped_lock lock{g_reprojection.mutex};
        if (!g_reprojection.initialized || g_reprojection.video_out_handle < 0) {
            return ORBIS_HMD_ERROR_NOT_INITIALIZED;
        }
        video_out_handle = g_reprojection.video_out_handle;
        frame_number = g_reprojection.submitted_frames++;
        // The reprojection alternates between the two display buffers it was given.
        frame.display_index = g_reprojection.display_index[frame_number & 1];
    }

    if (frame.packed_stereo_mode == 1) {
        static const u32 trace_every = [] {
            const char* s = std::getenv("SHADPS4_HTL_XR_TRACE");
            return s ? static_cast<u32>(std::max(0, std::atoi(s))) : 0u;
        }();
        if (trace_every && frame_number % trace_every == 0) {
            LOG_INFO(Lib_Hmd, "HTL guest frame={} user_frame={} tracker_timestamp={} sensor_timestamp={} pose=({},{},{}) q=({},{},{},{}) ipd={}",
                     frame_number, tracker_state->user_frame_number, tracker_state->timestamp,
                     tracker_state->sensor_read_system_timestamp, frame.render_pose.position.x,
                     frame.render_pose.position.y, frame.render_pose.position.z,
                     frame.render_pose.orientation.x, frame.render_pose.orientation.y,
                     frame.render_pose.orientation.z, frame.render_pose.orientation.w,
                     Core::Vr::Runtime::Instance().GetConfig().ipd);
        }
    }

    if (frame_number < 4) {
        const auto& left = frame.eye_textures[0];
        LOG_INFO(Lib_Hmd,
                 "frame {}: flip_arg = {}, eye {}x{} at {:#x} / {:#x}, tan out/in/top/bottom = "
                 "{:.4f}/{:.4f}/{:.4f}/{:.4f}, unknown_40 = {:#x}, flags = {:#x}, option = {}",
                 frame_number, flip_arg, left.width + 1, left.height + 1, left.Address(),
                 frame.eye_textures[1].Address(), frame.fov.tan_out, frame.fov.tan_in,
                 frame.fov.tan_top, frame.fov.tan_bottom, param->unknown_40, param->flags, option);
        LOG_INFO(Lib_Hmd,
                 "eye UV: left scale {:.6f}/{:.6f}, offset {:.6f}/{:.6f}; "
                 "right scale {:.6f}/{:.6f}, offset {:.6f}/{:.6f}",
                 param->uv[0].scale_x, param->uv[0].scale_y, param->uv[0].offset_x,
                 param->uv[0].offset_y, param->uv[1].scale_x, param->uv[1].scale_y,
                 param->uv[1].offset_x, param->uv[1].offset_y);
    }

    Core::GuestCpu::NoteGuestProgress();

    // How fast the title delivers frames is the number that matters for comfort; report it now
    // and then.
    {
        using Clock = std::chrono::steady_clock;
        static constexpr auto ReportInterval = std::chrono::seconds{10};
        static Clock::time_point report_time = Clock::now();
        static u32 report_frame = 0;
        const auto now = Clock::now();
        if (now - report_time >= ReportInterval) {
            const float seconds = std::chrono::duration<float>(now - report_time).count();
            LOG_INFO(Lib_Hmd, "{} headset frames so far, {:.1f} per second", frame_number,
                     static_cast<float>(frame_number - report_frame) / seconds);
            report_time = now;
            report_frame = frame_number;
        }
    }

    const s32 result = Libraries::VideoOut::SubmitHmdFrame(video_out_handle, frame);
    if (result != ORBIS_OK) {
        LOG_ERROR(Lib_Hmd, "Could not queue headset frame: {:#x}", static_cast<u32>(result));
    }
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStart2dVr(const OrbisHmdReprojection2dParam* param,
                                             s64 flip_arg, s32 option) {
    if (!param) {
        return ORBIS_HMD_ERROR_PARAMETER_NULL;
    }
    // Battlefront (eboot 0x1765bc0) waits for this label as it does for the multilayer one.
    volatile u64* const label = param->frame_label;
    const auto release = [label] {
        if (label != nullptr) {
            *label = 0;
        }
    };
    if (!param->texture) {
        release();
        return ORBIS_HMD_ERROR_PARAMETER_NULL;
    }

    Libraries::VideoOut::HmdFrame frame{};
    std::memcpy(&frame.eye_textures[0], param->texture, sizeof(AmdGpu::Image));
    if (frame.eye_textures[0].Address() == 0) {
        release();
        return ORBIS_OK;
    }
    frame.eye_textures[1] = frame.eye_textures[0];
    frame.eye_uv[0] = {param->uv.scale_x, param->uv.scale_y, param->uv.offset_x,
                       param->uv.offset_y};
    frame.eye_uv[1] = frame.eye_uv[0];
    frame.is_2d = true;
    frame.flip_arg = flip_arg;
    frame.release_label = label;

    s32 video_out_handle;
    u32 frame_number;
    {
        std::scoped_lock lock{g_reprojection.mutex};
        if (!g_reprojection.initialized || g_reprojection.video_out_handle < 0) {
            release();
            return ORBIS_HMD_ERROR_NOT_INITIALIZED;
        }
        video_out_handle = g_reprojection.video_out_handle;
        frame_number = g_reprojection.submitted_frames++;
        frame.display_index = g_reprojection.display_index[frame_number & 1];
    }
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true)) {
        LOG_INFO(Lib_Hmd, "2D frame {}x{} uv={}/{}/{}/{} option={} unknown={:#x}",
                 frame.eye_textures[0].width + 1, frame.eye_textures[0].height + 1,
                 param->uv.scale_x, param->uv.scale_y, param->uv.offset_x, param->uv.offset_y,
                 option, param->unknown_28);
    }
    if (param->uv.scale_x != 1.0f || param->uv.scale_y != 1.0f ||
        param->uv.offset_x != 0.0f || param->uv.offset_y != 0.0f) {
        static std::atomic<bool> warned{false};
        if (!warned.exchange(true)) LOG_WARNING(Lib_Hmd, "2D non-identity UV is not applied");
    }
    Core::GuestCpu::NoteGuestProgress();
    FramePace60::pace();
    const s32 result = Libraries::VideoOut::SubmitHmdFrame(video_out_handle, frame);
    if (result != ORBIS_OK) {
        LOG_ERROR(Lib_Hmd, "Could not queue 2D headset frame: {:#x}", static_cast<u32>(result));
        release();
    }
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartLiveCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartMultilayer2() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartWideNear() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartWideNearWithOverlay() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStartWithOverlay() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStop() {
    LOG_INFO(Lib_Hmd, "called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStopCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionStopLiveCapture() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionUnsetCallback() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI sceHmdReprojectionUnsetDisplayBuffers() {
    LOG_INFO(Lib_Hmd, "called");
    std::scoped_lock lock{g_reprojection.mutex};
    g_reprojection.video_out_handle = -1;
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI Func_A31A0320D80EAD99() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI Func_B9A6FA0735EC7E49() {
    LOG_ERROR(Lib_Hmd, "(STUBBED) called");
    return ORBIS_OK;
}

void RegisterReprojection(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("8gH1aLgty5I", "libsceHmdReprojectionMultilayer", 1, "libSceHmd",
                 sceHmdReprojectionStartMultilayer);
    LIB_FUNCTION("NTIbBpSH9ik", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionAddDisplayBuffer);
    LIB_FUNCTION("94+Ggm38KCg", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionClearUserEventEnd);
    LIB_FUNCTION("mdyFbaJj66M", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionClearUserEventStart);
    LIB_FUNCTION("MdV0akauNow", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionDebugGetLastInfo);
    LIB_FUNCTION("ymiwVjPB5+k", "libSceHmd", 1, "libSceHmd",
                 sceHmdReprojectionDebugGetLastInfoMultilayer);
    LIB_FUNCTION("ZrV5YIqD09I", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionFinalize);
    LIB_FUNCTION("utHD2Ab-Ixo", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionFinalizeCapture);
    LIB_FUNCTION("OuygGEWkins", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionInitialize);
    LIB_FUNCTION("BTrQnC6fcAk", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionInitializeCapture);
    LIB_FUNCTION("TkcANcGM0s8", "libSceHmd", 1, "libSceHmd",
                 sceHmdReprojectionQueryGarlicBuffAlign);
    LIB_FUNCTION("z0KtN1vqF2E", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionQueryGarlicBuffSize);
    LIB_FUNCTION("IWybWbR-xvA", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionQueryOnionBuffAlign);
    LIB_FUNCTION("kLUAkN6a1e8", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionQueryOnionBuffSize);
    LIB_FUNCTION("6CRWGc-evO4", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionSetCallback);
    LIB_FUNCTION("E+dPfjeQLHI", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionSetDisplayBuffers);
    LIB_FUNCTION("LjdLRysHU6Y", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionSetOutputMinColor);
    LIB_FUNCTION("knyIhlkpLgE", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionSetUserEventEnd);
    LIB_FUNCTION("7as0CjXW1B8", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionSetUserEventStart);
    LIB_FUNCTION("dntZTJ7meIU", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStart);
    LIB_FUNCTION("q3e8+nEguyE", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStart2dVr);
    LIB_FUNCTION("RrvyU1pjb9A", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartCapture);
    LIB_FUNCTION("XZ5QUzb4ae0", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartLiveCapture);
    LIB_FUNCTION("8gH1aLgty5I", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartMultilayer);
    LIB_FUNCTION("gqAG7JYeE7A", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartMultilayer2);
    LIB_FUNCTION("3JyuejcNhC0", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartWideNear);
    LIB_FUNCTION("mKa8scOc4-k", "libSceHmd", 1, "libSceHmd",
                 sceHmdReprojectionStartWideNearWithOverlay);
    LIB_FUNCTION("kcldQ7zLYQQ", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStartWithOverlay);
    LIB_FUNCTION("vzMEkwBQciM", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStop);
    LIB_FUNCTION("F7Sndm5teWw", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStopCapture);
    LIB_FUNCTION("PAa6cUL5bR4", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionStopLiveCapture);
    LIB_FUNCTION("0wnZViigP9o", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionUnsetCallback);
    LIB_FUNCTION("iGNNpDDjcwo", "libSceHmd", 1, "libSceHmd", sceHmdReprojectionUnsetDisplayBuffers);
    LIB_FUNCTION("oxoDINgOrZk", "libSceHmd", 1, "libSceHmd", Func_A31A0320D80EAD99);
    LIB_FUNCTION("uab6BzXsfkk", "libSceHmd", 1, "libSceHmd", Func_B9A6FA0735EC7E49);
}
} // namespace Libraries::Hmd
