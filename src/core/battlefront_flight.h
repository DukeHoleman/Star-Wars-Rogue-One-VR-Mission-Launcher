// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Star Wars Battlefront (CUSA00640, 01.12) and a flight stick, for the X-wing mission.
//
// The X-wing's energy is a number from 20 to 100. The gamepad's stick only makes it rise or fall.
// Each time the title moves it, FloatStateActionEntity keeps it between the two ends that its
// data gives. There it is set to where the throttle stands. No file of the title is changed.
//
// The title also ignores the middle of its sticks. How much is noted, so that flight_stick.h can
// begin beyond it. For a gamepad it can be made smaller instead.

#pragma once

#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>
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

constexpr size_t RoomNeeded = 0x100;

/// What it needs from outside. Set only when something here is wanted: without them nothing of the
/// title is touched.
struct Hooks {
    /// Copies memory that may not be there. False if it is not.
    bool (*copy)(u64 from, void* to, u64 size){};
    void (*tell)(const char* what, u64 address){};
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

    u8* const second = room + RoomNeeded / 2;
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
    return true;
}

} // namespace Core::BattlefrontFlight
