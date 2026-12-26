// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Star Wars Battlefront (CUSA00640, 01.12) and a flight stick, for the X-wing mission.
//
// The X-wing's energy is a number from 20 to 100. The gamepad's stick only makes it rise or fall.
// Each time the title moves it, FloatStateActionEntity keeps it between the two ends that its
// data gives. There it is set to where the throttle stands. No file of the title is changed.
//
// The X-wing of that mission has an input for rolling, which the left stick gives when it is moved
// sideways, and no code that looks at it: it is steered by forces around its other two axes, and
// one around the third only brings it back to level. There the missing one is added.
//
// The title also ignores the middle of its sticks. How much is noted, so that flight_stick.h can
// begin beyond it. For a gamepad it can be made smaller instead.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numbers>
#include <string_view>
#include <vector>

#include "common/types.h"
#include "input/flight_stick.h"

namespace Core::BattlefrontFlight {

// void FloatStateActionEntity::update(this, context)
constexpr u64 EnergyAt = 0x55f440;
constexpr std::array<u8, 23> EnergyCode{
    0x48, 0x8b, 0x4f, 0x28,       // mov    rcx, [rdi+28]    its data
    0xc5, 0xfa, 0x10, 0x41, 0x44, // vmovss xmm0, [rcx+44]   the lowest value
    0xc5, 0xfa, 0x10, 0x49, 0x48, // vmovss xmm1, [rcx+48]   the highest value
    0xc5, 0xfa, 0x5f, 0x47, 0x40, // vmaxss xmm0, [rdi+40]   the value
    0xc5, 0xf2, 0x5d, 0xc0};      // vminss xmm0, xmm1, xmm0
constexpr size_t EnergyMoved = 9;

// In the function that shapes both sticks: the three sizes, before they are used
constexpr u64 DeadZoneAt = 0xc2c424;
constexpr std::array<u8, 15> DeadZoneCode{
    0xc5, 0xfa, 0x11, 0x55, 0xcc,  // vmovss [rbp-34], xmm2
    0xc5, 0xfa, 0x11, 0x4d, 0xd0,  // vmovss [rbp-30], xmm1
    0xc5, 0xfa, 0x11, 0x45, 0xd4}; // vmovss [rbp-2c], xmm0   the round middle
constexpr size_t DeadZoneMoved = DeadZoneCode.size();

// In XWingVRHandlingPhysicsActionEntity::update, where the two forces that level it are applied:
// call applyTorque(body, &unused, &torque, seconds)
constexpr std::array<u64, 2> LevelAt{0x577ec5, 0x578049};
constexpr std::array<std::array<u8, 5>, 2> LevelCode{
    {{0xe8, 0x06, 0x01, 0xa9, 0x00}, {0xe8, 0x82, 0xff, 0xa8, 0x00}}};
constexpr u64 ApplyTorqueAt = 0x1007fd0;

// float valueOf(input, action)
constexpr u64 InputValueAt = 0x514cd0;
constexpr std::array<u8, 12> InputValueCode{0x48, 0x8d, 0x05, 0xd1, 0xe4, 0x35,
                                            0x03, 0x31, 0xd2, 0x48, 0x8b, 0x08};

// The title stops sounds that are playing, voices too, once its own mixing seems to take more than
// 70% of the time there is for it. That is measured by the clock, with all the waiting an emulator
// adds, and has little to do with what a PC can do. From a limit of 100 on it never does.
// vminss xmm5, xmm1 (100), [r11+28] (AudioCoreCpuLoadLimit)
constexpr u64 SoundLimitAt = 0x8d425d;
constexpr std::array<u8, 12> SoundLimitCode{0xc4, 0xc1, 0x72, 0x5d, 0x6b, 0x28,
                                            0xc5, 0xea, 0x5e, 0xd1, 0xc5, 0xf8};
constexpr size_t SoundLimitMoved = 6;

/// What it measured last: ticks for a block of sound, blocks a second, ticks a second, and the
/// limit it would have kept to. For the log.
struct SoundLoad {
    volatile u32 ticks;
    volatile float blocks;
    volatile float ticks_a_second;
    volatile float limit;

    float Percent() const {
        return ticks_a_second > 0.0f
                   ? static_cast<float>(ticks) * blocks / ticks_a_second * 100.0f
                   : 0.0f;
    }
};
alignas(16) inline SoundLoad sound_load{};

constexpr size_t RoomNeeded = 0x300;

/// What it needs from outside. Set only when something here is wanted: without them nothing of the
/// title is touched.
struct Hooks {
    /// Copies memory that may not be there. False if it is not.
    bool (*copy)(u64 from, void* to, u64 size){};
    void (*tell)(const char* what, u64 address){};
    bool roll{};
    bool flight{true};
};
inline Hooks hooks;

enum class Owner : u8 { Unknown, Player, Other };

/// Computer-flown ships have a throttle just like it. What sets them apart is the name of the
/// prefab they come from, which was loaded together with the data.
inline Owner OwnerOf(u64 data) {
    constexpr std::string_view Player{"XP_VR/Gameplay/Vehicles/Xwing/PF_VehicleThrottle_VR"};
    constexpr std::string_view Any{"PF_VehicleThrottle"};
    constexpr u64 Page = 0x1000;
    constexpr u64 Around = 0x8000;
    const u64 middle = data & ~(Page - 1);
    std::vector<char> pages(Around * 2 + Page);
    // Only what is in one piece with the data.
    u64 begin = middle;
    u64 end = middle;
    const auto page_at = [&](u64 address) {
        return pages.data() + static_cast<std::ptrdiff_t>(address + Around - middle);
    };
    while (end - middle <= Around && hooks.copy(end, page_at(end), Page)) {
        end += Page;
    }
    while (end != middle && middle - begin < Around && begin >= Page &&
           hooks.copy(begin - Page, page_at(begin - Page), Page)) {
        begin -= Page;
    }
    const std::string_view text{page_at(begin), end - begin};
    Owner owner = Owner::Unknown;
    u64 nearest = ~u64{0};
    for (size_t at = text.find(Any); at != text.npos; at = text.find(Any, at + 1)) {
        const u64 address = begin + at;
        const u64 away = address > data ? address - data : data - address;
        if (away >= nearest) {
            continue;
        }
        nearest = away;
        const size_t before = Player.size() - Any.size() - 3; // what comes before "PF_"
        owner = at >= before && text.substr(at - before).starts_with(Player) ? Owner::Player
                                                                             : Owner::Other;
    }
    return owner;
}

inline Owner KnownOwner(u64 data) {
    struct Known {
        u64 data{};
        u32 uses{};
        Owner owner{};
    };
    static std::mutex mutex;
    static std::array<Known, 8> all;
    static size_t next = 0;
    std::scoped_lock lock{mutex};
    auto entry = std::ranges::find(all, data, &Known::data);
    if (entry == all.end()) {
        entry = all.begin() + static_cast<std::ptrdiff_t>(next++ % all.size());
        *entry = {data, 0, OwnerOf(data)};
        hooks.tell(entry->owner == Owner::Player  ? "The X-wing's energy follows the throttle"
                   : entry->owner == Owner::Other ? "Another ship's throttle, left alone"
                                                  : "The energy follows the throttle (its name was not found)",
                   data);
    } else if (++entry->uses % 512 == 0) {
        // Another scene may have put something else in the same place.
        entry->owner = OwnerOf(data);
    }
    return entry->owner;
}

/// Before the title keeps a value between its ends.
#ifdef _WIN32
__attribute__((sysv_abi))
#endif
inline void Adjust(u8* entity) {
    const float energy = Input::FlightStick::energy;
    if (energy < 0.0f) {
        return;
    }
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    struct {
        float lowest;
        float highest;
        u32 bits;
        float first;
    } range;
    std::memcpy(&range, data + 0x44, sizeof(range));
    if (range.lowest != 20.0f || range.highest != 100.0f || range.bits != 16 ||
        range.first != 100.0f || KnownOwner(reinterpret_cast<u64>(data)) == Owner::Other) {
        return;
    }
    const float value = range.lowest + (range.highest - range.lowest) * std::min(energy, 1.0f);
    std::memcpy(entity + 0x40, &value, sizeof(value));
}

using InputValue = float
#ifdef _WIN32
    __attribute__((sysv_abi))
#endif
    (*)(const void* input, u32 action);
inline InputValue input_value;

/// How far the player wants to roll, -1 to 1, to the right.
inline float RollOf(float value) {
    // A thumb that pushes the energy up or down is never quite straight. A grip that is twisted
    // does nothing else, and flight_stick.h has seen to its middle.
    const float middle = Input::FlightStick::stick_plays ? 0.0f : 0.35f;
    const float size = std::min(std::abs(value), 1.0f);
    return size <= middle ? 0.0f : std::copysign((size - middle) / (1.0f - middle), value);
}

/// Before one of the forces that level the X-wing is applied. They are gone, so that it stays as
/// the player leaves it, unless he has turned them on (see AutoLevel): then they only give way
/// while he rolls. The first is there each time, and takes the player's along.
/// (The title keeps two of the ship, a client's and a server's. Nothing here may depend on which
/// one it is or on what came before: where they differ, the cockpit shakes.)
#ifdef _WIN32
__attribute__((sysv_abi))
#endif
inline void Roll(const u8* entity, const u8* input, float* torque, const float* forward,
                 u64 second) {
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    u32 action;
    float strength;
    std::memcpy(&action, data + 0x154, sizeof(action));
    std::memcpy(&strength, data + 0x158, sizeof(strength)); // of turning left and right
    strength *= 1.4f;
    const float roll = RollOf(input_value(input, action));
    if (!std::isfinite(roll)) {
        return;
    }
    static std::atomic_bool told{false};
    if (roll != 0.0f && !told.exchange(true)) {
        hooks.tell("The X-wing rolls", reinterpret_cast<u64>(entity));
    }
    auto& auto_level = Input::FlightStick::auto_level;
    const double now =
        std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    float level = 0.0f;
    if (auto_level.IsOn(now)) {
        level = 1.0f - std::abs(roll);
        // The ship's axes lie one after the other: to the side, up, forward. When it flies
        // straight up or down there is no telling.
        const float* const side = forward - 8;
        const float* const up = forward - 4;
        if (std::abs(forward[1]) < 0.9f) {
            auto_level.At(std::atan2(std::abs(side[1]), up[1]) *
                              (180.0f / std::numbers::pi_v<float>),
                          roll != 0.0f);
        }
    }
    for (int i = 0; i < 3; ++i) {
        // (To the right is the other way around the axis that points forward.)
        torque[i] = torque[i] * level - (second == 0 ? forward[i] * roll * strength : 0.0f);
    }
}

class Writer {
public:
    explicit Writer(u8* at_) : at{at_} {}
    template <typename... T>
    void Bytes(T... bytes) {
        ((*at++ = static_cast<u8>(bytes)), ...);
    }
    void Copy(const u8* from, size_t size) {
        std::memcpy(at, from, size);
        at += size;
    }
    void Address(u64 value) {
        std::memcpy(at, &value, sizeof(value));
        at += sizeof(value);
    }
    void Jump(const u8* to) {
        const s32 away = static_cast<s32>(to - (at + 5));
        *at++ = 0xe9;
        std::memcpy(at, &away, sizeof(away));
        at += sizeof(away);
    }
    u8* at;
};

/// Puts both detours into the loaded title, if it is the version that is known. "room" has to be
/// executable and within reach of a near jump.
/// Keeps the title from dropping sounds. False if its code is not the known one.
inline bool InstallSound(u8* base, u8* room) {
    u8* const at = base + SoundLimitAt;
    if (std::memcmp(at, SoundLimitCode.data(), SoundLimitCode.size()) != 0) {
        return false;
    }
    u8* const to = room + 0x200;
    Writer code{to};
    code.Bytes(0x48, 0xb8); // mov rax, sound_load (rax is done with)
    code.Address(reinterpret_cast<u64>(&sound_load));
    code.Bytes(0x44, 0x89, 0x10);             // mov [rax], r10d
    code.Bytes(0xc5, 0xfa, 0x11, 0x60, 0x04); // vmovss [rax+4], xmm4
    code.Bytes(0xc5, 0xfa, 0x11, 0x50, 0x08); // vmovss [rax+8], xmm2
    code.Copy(at, SoundLimitMoved);
    code.Bytes(0xc5, 0xfa, 0x11, 0x68, 0x0c); // vmovss [rax+c], xmm5
    code.Bytes(0xc5, 0xf8, 0x28, 0xe9);       // vmovaps xmm5, xmm1: 100
    code.Jump(at + SoundLimitMoved);
    Writer jump{at};
    jump.Jump(to);
    *jump.at = 0x90;
    return true;
}

inline bool Install(u8* base, u8* room) {
    u8* const energy = base + EnergyAt;
    u8* const dead_zone = base + DeadZoneAt;
    if (std::memcmp(energy, EnergyCode.data(), EnergyCode.size()) != 0 ||
        std::memcmp(dead_zone, DeadZoneCode.data(), DeadZoneCode.size()) != 0) {
        return false;
    }
    Writer code{room};
    code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08); // push rdi; push rsi; sub rsp, 8
    code.Bytes(0x48, 0xb8);                         // mov rax, Adjust
    code.Address(reinterpret_cast<u64>(&Adjust));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi; pop rdi
    code.Copy(energy, EnergyMoved);
    code.Jump(energy + EnergyMoved);

    u8* const second = room + 0x80;
    code.at = second;
    code.Bytes(0x50, 0x48, 0xb8); // push rax; mov rax, dead_zone
    code.Address(reinterpret_cast<u64>(Input::FlightStick::dead_zone));
    code.Bytes(0xc5, 0xfa, 0x11, 0x00);       // vmovss [rax], xmm0
    code.Bytes(0xc5, 0xfa, 0x11, 0x48, 0x04); // vmovss [rax+4], xmm1
    code.Bytes(0xc5, 0xfa, 0x5d, 0x40, 0x08); // vminss xmm0, xmm0, [rax+8]
    code.Bytes(0x58);                         // pop rax
    code.Copy(dead_zone, DeadZoneMoved);
    code.Jump(dead_zone + DeadZoneMoved);

    const auto detour = [](u8* from, const u8* to, size_t moved) {
        Writer jump{from};
        jump.Jump(to);
        std::memset(jump.at, 0x90, moved - 5);
    };
    detour(energy, room, EnergyMoved);
    detour(dead_zone, second, DeadZoneMoved);

    if (!hooks.roll) {
        return true;
    }
    if (std::memcmp(base + LevelAt[0], LevelCode[0].data(), LevelCode[0].size()) != 0 ||
        std::memcmp(base + LevelAt[1], LevelCode[1].data(), LevelCode[1].size()) != 0 ||
        std::memcmp(base + InputValueAt, InputValueCode.data(), InputValueCode.size()) != 0) {
        hooks.tell("The X-wing cannot roll in this version", LevelAt[0]);
        return true;
    }
    input_value = reinterpret_cast<InputValue>(base + InputValueAt);
    for (size_t i = 0; i < LevelAt.size(); ++i) {
        u8* const at = room + 0x100 + i * 0x80;
        code.at = at;
        code.Bytes(0x57, 0x56, 0x52, 0x48, 0x83, 0xec, 0x10); // push rdi, rsi, rdx; sub rsp, 16
        code.Bytes(0xc5, 0xfa, 0x11, 0x04, 0x24);             // vmovss [rsp], xmm0
        code.Bytes(0x4c, 0x89, 0xe7);                         // mov rdi, r12
        code.Bytes(0x49, 0x8d, 0x76, 0x08);                   // lea rsi, [r14+8]
        code.Bytes(0x48, 0x8d, 0x8d, 0x10, 0xff, 0xff, 0xff); // lea rcx, [rbp-f0]
        code.Bytes(0x41, 0xb8, i, 0x00, 0x00, 0x00);          // mov r8d, i
        code.Bytes(0x48, 0xb8);                               // mov rax, Roll
        code.Address(reinterpret_cast<u64>(&Roll));
        code.Bytes(0xff, 0xd0);                               // call rax
        code.Bytes(0xc5, 0xfa, 0x10, 0x04, 0x24);             // vmovss xmm0, [rsp]
        code.Bytes(0x48, 0x83, 0xc4, 0x10, 0x5a, 0x5e, 0x5f); // add rsp, 16; pop rdx, rsi, rdi
        code.Jump(base + ApplyTorqueAt);
        Writer call{base + LevelAt[i]};
        call.Jump(at);
        base[LevelAt[i]] = 0xe8; // a call as before
    }
    return true;
}

} // namespace Core::BattlefrontFlight
