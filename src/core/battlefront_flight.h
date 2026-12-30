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
#include <cstdio>
#include <cstring>
#include <mutex>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "common/types.h"
#include "core/vr/desktop_sim.h"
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

// Before that, where the two forces of the stick are applied, up and down and to the sides. What
// slows the turning grows with its speed, so a force that is larger turns it faster by as much.
constexpr std::array<u64, 2> SteerAt{0x577cc0, 0x577d4f};
constexpr std::array<std::array<u8, 5>, 2> SteerCode{
    {{0xe8, 0x0b, 0x03, 0xa9, 0x00}, {0xe8, 0x7c, 0x02, 0xa9, 0x00}}};

// float valueOf(input, action)
constexpr u64 InputValueAt = 0x514cd0;
constexpr std::array<u8, 12> InputValueCode{0x48, 0x8d, 0x05, 0xd1, 0xe4, 0x35,
                                            0x03, 0x31, 0xd2, 0x48, 0x8b, 0x08};

// In the same update. How fast it may turn at all is read twice: once to see whether it is faster,
// once to slow it down. Then, further on, what slows its turning like air is applied.
constexpr std::array<u64, 2> LimitAt{0x5770b4, 0x577173};
constexpr std::array<std::array<u8, 5>, 2> LimitCode{
    {{0xe8, 0xb7, 0x38, 0xb4, 0xff}, {0xe8, 0xf8, 0x37, 0xb4, 0xff}}};
constexpr u64 ValueAt = 0xba970;
constexpr u64 DampingAt = 0x5794f6;
constexpr std::array<u8, 5> DampingCode{0xe8, 0xd5, 0xea, 0xa8, 0x00};

// What the update itself uses to learn how fast the ship turns, and to set it
constexpr u64 BodiesAt = 0x514e00;   // bodies of [entity+30]
constexpr u64 ReadAt = 0xfda220;     // (bodies, &number)
constexpr u64 BodyAt = 0x1002460;    // (that, &number)
constexpr u64 TurningAt = 0x1019380; // two halves of a vector, in the world, radians a second
constexpr u64 MovingAt = 0x1019200;  // the same for metres a second
constexpr u64 TurnAt = 0x1007870;    // (what applyTorque takes, &number, &vector)
struct CodeAt {
    u64 at;
    std::array<u8, 8> code;
};
constexpr std::array<CodeAt, 6> TurningCode{{
    {BodiesAt, {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89}},
    {ReadAt, {0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec}},
    {BodyAt, {0x0f, 0xb7, 0x06, 0x48, 0x8b, 0x8f, 0xb0, 0x00}},
    {TurningAt, {0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec}},
    {MovingAt, {0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0xf8, 0x48}},
    {TurnAt, {0x0f, 0xb7, 0x06, 0x48, 0x8b, 0x8f, 0xb0, 0x00}},
}};

constexpr size_t RoomNeeded = 0x300;

/// What it needs from outside. Set only when something here is wanted: without them nothing of the
/// title is touched.
struct Hooks {
    /// Copies memory that may not be there. False if it is not.
    bool (*copy)(u64 from, void* to, u64 size){};
    void (*tell)(const char* what, u64 address){};
    bool roll{};
    bool flight{true};
    /// Tell DesktopSim01 when the ship flies.
    bool watch{};
    /// "roll" may change while the title runs, see BattlefrontMenu.
    bool may_roll{};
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
        hooks.tell(entry->owner == Owner::Player ? "The X-wing's energy follows the throttle"
                   : entry->owner == Owner::Other
                       ? "Another ship's throttle, left alone"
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
inline void
Adjust(u8* entity) {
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

#ifdef _WIN32
#define BATTLEFRONT_ABI __attribute__((sysv_abi))
#else
#define BATTLEFRONT_ABI
#endif

/// SHADPS4_VR_ROLL_SPEED=<100 to 300>: how fast the X-wing rolls at most, in percent of RollSpeed.
inline float roll_faster = 1.0f;
/// The player wants it to roll the other way, whatever he plays with.
inline bool roll_inverted = false;
/// SHADPS4_VR_AIM_SPEED=<100 to 300>: and how fast it turns to where the player aims
alignas(16) inline float aim_faster = 1.0f;

using InputValue = float BATTLEFRONT_ABI (*)(const void* input, u32 action);
inline InputValue input_value;

struct Halves {
    double first;
    double second;
};
/// The title's own functions, see TurningCode.
struct Turning {
    void* BATTLEFRONT_ABI (*bodies)(void* component);
    void* BATTLEFRONT_ABI (*read)(void* bodies, const u32* number);
    void* BATTLEFRONT_ABI (*body)(void* read, const u32* number);
    Halves BATTLEFRONT_ABI (*turning)(void* body);
    Halves BATTLEFRONT_ABI (*moving)(void* body);
    void BATTLEFRONT_ABI (*turn)(void* write, const u32* number, const float* turning);
};
inline Turning turning;

/// How fast the X-wing rolls with the stick all the way over, compared with how fast the title
/// lets it turn (60 degrees a second)
constexpr float RollSpeed = 1.12f;
/// Seconds until it has most of the speed that is asked for
constexpr float RollDelay = 0.1f;

/// How fast the player wants to roll, -1 to 1, to the right.
inline float RollOf(float value) {
    const float size = std::min(std::abs(value), 1.0f);
    if (Input::FlightStick::stick_plays) {
        // A grip that is twisted does nothing else, and flight_stick.h has seen to its middle.
        return std::copysign(size, value);
    }
    // A thumb that pushes the energy up or down is never quite straight: slow near the middle.
    // (The title has taken its own dead zone away before.)
    constexpr float Middle = 0.06f;
    return size <= Middle ? 0.0f
                          : std::copysign(std::pow((size - Middle) / (1.0f - Middle), 1.3f), value);
}

inline float RollAsked(const u8* entity, const u8* input) {
    if (!hooks.roll) {
        return 0.0f;
    }
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    u32 action;
    std::memcpy(&action, data + 0x154, sizeof(action));
    const float roll = RollOf(input_value(input, action));
    return !std::isfinite(roll) ? 0.0f : roll_inverted ? -roll : roll;
}

/// The most the title lets the ship turn, about all axes together. While the player rolls it is
/// out of the way: Roll keeps to it then, for the other two.
inline const float* BATTLEFRONT_ABI Limit(const float* degrees, const u8* entity, const u8* input) {
    static constexpr float Away = 1000.0f;
    static thread_local float most;
    most = *degrees * aim_faster;
    return RollAsked(entity, input) == 0.0f ? &most : &Away;
}

/// The ship that this thread is updating, if the player rolls it
inline thread_local const u8* rolling = nullptr;

struct Ship {
    void* body;
    u32 number;
};
inline Ship ShipOf(const u8* entity) {
    void* component;
    std::memcpy(&component, entity + 0x30, sizeof(component));
    u8* const bodies = static_cast<u8*>(turning.bodies(component));
    const u32* numbers;
    std::memcpy(&numbers, bodies + 0x30, sizeof(numbers));
    const u32 number = numbers[0];
    return {turning.body(turning.read(bodies, &number), &number), number};
}

/// The same X-wing stands in the hangar, where it does not move.
inline void NoteFlight(const u8* entity, const float* forward) {
    if (!hooks.watch) {
        return;
    }
    void* const body = ShipOf(entity).body;
    const Halves halves = turning.moving(body);
    std::array<float, 4> speed;
    std::memcpy(speed.data(), &halves, sizeof(speed));
    if (DesktopSim01::flying) {
        // Which way the nose goes: the player may have turned up and down around.
        const Halves turn_halves = turning.turning(body);
        std::array<float, 4> turn;
        std::memcpy(turn.data(), &turn_halves, sizeof(turn));
        const float* const up = forward - 4;
        const float ahead = speed[0] * forward[0] + speed[1] * forward[1] + speed[2] * forward[2];
        // How the front moves, turn x forward, upwards
        const float rise = (turn[1] * forward[2] - turn[2] * forward[1]) * up[0] +
                           (turn[2] * forward[0] - turn[0] * forward[2]) * up[1] +
                           (turn[0] * forward[1] - turn[1] * forward[0]) * up[2];
        if (std::abs(ahead) > 1.0f) {
            DesktopSim01::shipTurns(std::copysign(1.0f, ahead) * rise);
        }
        return;
    }
    if (std::hypot(speed[0], speed[1], speed[2]) > 5.0f) {
        DesktopSim01::startFlying();
        hooks.tell("The X-wing flies: the sticks no longer turn the head",
                   reinterpret_cast<u64>(entity));
    }
}

/// Before one of the forces that level the X-wing is applied. They are gone, so that it stays as
/// the player leaves it, unless he has turned them on (see AutoLevel): then they only give way
/// while he rolls. The first is there each time. There, while he rolls, the ship is given the
/// speed that he asks for; a force would end at the same speed however far the stick is over.
/// (The title keeps two of the ship, a client's and a server's. Nothing here may depend on which
/// one it is or on what came before: where they differ, the cockpit shakes.)
inline void BATTLEFRONT_ABI Roll(const u8* entity, const u8* input, float* torque,
                                 const float* forward, u64 second, void* write, float seconds) {
    if (second == 0) {
        NoteFlight(entity, forward);
    }
    if (!hooks.roll) {
        rolling = nullptr;
        return;
    }
    const float roll = RollAsked(entity, input);
    static std::atomic_bool told{false};
    if (roll != 0.0f && !told.exchange(true)) {
        hooks.tell("The X-wing rolls", reinterpret_cast<u64>(entity));
    }
    static std::atomic_bool told_between{false};
    if (std::abs(roll) > 0.2f && std::abs(roll) < 0.8f && !told_between.exchange(true)) {
        hooks.tell("The X-wing rolls at a speed in between", reinterpret_cast<u64>(entity));
    }
    auto& auto_level = Input::FlightStick::auto_level;
    const double now =
        std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const bool on = auto_level.IsOn(now);
    // The ship's axes lie one after the other: to the side, up, forward. When it flies straight up
    // or down there is no telling.
    if (on && std::abs(forward[1]) < 0.9f) {
        const float* const side = forward - 8;
        const float* const up = forward - 4;
        auto_level.At(std::atan2(std::abs(side[1]), up[1]) * (180.0f / std::numbers::pi_v<float>),
                      roll != 0.0f);
    }
    if (!on || roll != 0.0f) {
        torque[0] = torque[1] = torque[2] = 0.0f;
    }
    if (second != 0) {
        return;
    }
    rolling = roll != 0.0f ? entity : nullptr;
    if (rolling == nullptr) {
        return;
    }

    const Ship ship = ShipOf(entity);
    const Halves halves = turning.turning(ship.body);
    alignas(16) std::array<float, 4> speed;
    std::memcpy(speed.data(), &halves, sizeof(speed));

    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    float most;
    std::memcpy(&most, data + 0x170, sizeof(most));
    most *= std::numbers::pi_v<float> / 180.0f;
    const float now_rolling = speed[0] * forward[0] + speed[1] * forward[1] + speed[2] * forward[2];
    float others = 0.0f;
    for (int i = 0; i < 3; ++i) {
        speed[i] -= forward[i] * now_rolling;
        others += speed[i] * speed[i];
    }
    others = std::sqrt(others);
    const float most_aimed = most * aim_faster;
    // (To the right is the other way around the axis that points forward.)
    const float wanted = -roll * most * RollSpeed * roll_faster;
    const float next =
        now_rolling +
        (wanted - now_rolling) * (1.0f - std::exp(-std::clamp(seconds, 0.0f, 0.1f) / RollDelay));
    if (!std::isfinite(next) || !std::isfinite(others)) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        speed[i] =
            speed[i] * (others > most_aimed ? most_aimed / others : 1.0f) + forward[i] * next;
    }
    turning.turn(write, &ship.number, speed.data());
}

/// Before the force that slows the ship's turning is applied: while the player rolls, his speed
/// stays as it was set.
inline void BATTLEFRONT_ABI Damping(const u8* entity, float* torque, const float* forward) {
    if (rolling != entity) {
        return;
    }
    const float along = torque[0] * forward[0] + torque[1] * forward[1] + torque[2] * forward[2];
    for (int i = 0; i < 3; ++i) {
        torque[i] -= forward[i] * along;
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

/// Where the title makes the mask that leaves out what the lenses of a headset would not show. It
/// has a way for views without one, which is always taken from then on.
inline bool RemoveLensMask(u8* base) {
    constexpr u64 MaskAt = 0x1364ba8;
    constexpr std::array<u8, 14> MaskCode{0x41, 0x83, 0xbe, 0x18, 0x0d, 0x00,
                                          0x00, 0x00, // cmp dword [r14+d18], 0
                                          0x0f, 0x84, 0x2f, 0x01, 0x00, 0x00}; // je  without a mask
    if (std::memcmp(base + MaskAt, MaskCode.data(), MaskCode.size()) != 0) {
        return false;
    }
    constexpr std::array<u8, 6> Always{0xe9, 0x30, 0x01, 0x00, 0x00, 0x90}; // jmp; nop
    std::memcpy(base + MaskAt + 8, Always.data(), Always.size());
    return true;
}

/// Before the title makes the mask for a view, once for each eye and frame
inline void BATTLEFRONT_ABI NoteView(const u8* view) {
    u32 eyes;
    u32 eye;
    u32 part;
    std::memcpy(&eyes, view + 0xd18, sizeof(eyes));
    std::memcpy(&part, view + 0xd1c, sizeof(part));
    std::memcpy(&eye, view + 0xd20, sizeof(eye));
    if (eyes == 0 || eye != 0 || part != 0) {
        return;
    }
    std::array<float, 3> camera;
    std::memcpy(camera.data(), view + 0xdf0, sizeof(camera));
    static std::atomic<u32> told{0};
    if (DesktopSim01::camera(camera[0], camera[1], camera[2]) && hooks.tell != nullptr &&
        told.fetch_add(1) < 20) {
        hooks.tell("A new place in the menu: facing the front", reinterpret_cast<u64>(view));
    }
}

// In a headset that mask is made once, and the player looks around himself. Each frame, when the
// title has brought its views up to date:
constexpr u64 ViewsAt = 0x134114e; // lea r14, [r12 + 8aa38]
constexpr std::array<u8, 11> ViewsCode{0x4d, 0x8d, 0xb4, 0x24, 0x38, 0xaa,
                                       0x08, 0x00, 0x45, 0x31, 0xed};

inline void BATTLEFRONT_ABI NoteViews(const u8* renderer) {
    constexpr u64 First = 0x480;
    constexpr u64 Next = 0x8b080;
    u32 views;
    std::memcpy(&views, renderer + 0x414, sizeof(views));
    for (u32 i = 0; i < std::min(views, 8u); ++i) {
        const u8* view = renderer + First + i * Next;
        std::array<u32, 3> which; // how many eyes there are, a part of the picture, and whose
        std::memcpy(which.data(), view + 0xd18, sizeof(which));
        if (which[0] == 0 || which[1] != 0 || which[2] != 0) {
            continue;
        }
        // To his right, up, back (which follows from the others), and where he is
        std::array<float, 16> rows;
        std::memcpy(rows.data(), view + 0xdc0, sizeof(rows));
        const float* right = &rows[0];
        const float* up = &rows[4];
        const float* eye = &rows[12];
        const auto dot = [](const float* a, const float* b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        };
        if (!(std::abs(dot(right, right) - 1.0f) < 0.02f && std::abs(dot(up, up) - 1.0f) < 0.02f &&
              std::abs(dot(right, up)) < 0.02f)) {
            continue;
        }
        // (This is the left eye's place. The head is half of the way to the other.)
        constexpr float Aside = 0.0315f;
        DesktopSim01::gaze(
            {eye[0] + right[0] * Aside, eye[1] + right[1] * Aside, eye[2] + right[2] * Aside},
            {right[2] * up[1] - right[1] * up[2], right[0] * up[2] - right[2] * up[0],
             right[1] * up[0] - right[0] * up[1]});
        return;
    }
}

// The title's menus know a mouse: a button that may be pressed with one takes the focus when it
// comes over it. Without a mouse on a PS4 that is never asked for. Once a frame, for each button
// there is:
constexpr u64 ButtonAt = 0x1895df3; // call placeOf(menus, button, where it is)
constexpr std::array<u8, 5> ButtonCode{0xe8, 0x28, 0x00, 0x00, 0x00};
constexpr u64 PlaceOf = 0x1895e20;
constexpr u64 FocusAt = 0x1896a00; // (menus, button, true)
constexpr std::array<u8, 12> FocusCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57,
                                       0x41, 0x56, 0x41, 0x54, 0x53, 0x48};
constexpr u64 ButtonKind = 0x328fac8; // NavigatableElementZoneEntity
struct Menus {
    void(BATTLEFRONT_ABI* place)(void* menus, u8* button, const float* where){};
    void(BATTLEFRONT_ABI* focus)(void* menus, u8* button, u32 always){};
    const u8* kind{};
};
inline Menus menus;

/// Whether one of the title's pause menus is there.
inline std::atomic_bool paused{false};

/// The button that the player looks at
inline std::atomic<const u8*> looked_at{nullptr};
/// and where that is. A line of the settings has smaller ones in it: those come first.
struct Looked {
    std::array<float, 4> where{};
    double seen{-1.0e9};
};
inline std::mutex looked_guard;
inline Looked looked;
inline bool InsideHasIt(const float* where, float x, float y, double now) {
    std::scoped_lock lock{looked_guard};
    const auto& in = looked.where;
    return now - looked.seen < 0.05 && in[2] - in[0] < where[2] - where[0] && in[0] >= where[0] &&
           in[2] <= where[2] && in[1] >= where[1] - 1.0f && in[3] <= where[3] + 1.0f &&
           x >= in[0] && x <= in[2] && y >= in[1] && y <= in[3];
}

inline double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
/// When the four plates that lead to the settings were last in front. They are side by side, where
/// everything else is one below the other.
inline std::atomic<double> plates_seen{-1.0e9};
inline bool SideBySide() {
    return paused && Now() - plates_seen < 0.1;
}

/// Which of the title's screens the player has in front of him. When one opens another, the first
/// is still there for a while, with its buttons at the same places. To give one of those the focus
/// would bring the first one back, so only the one that came last counts.
class Screens {
public:
    enum class Is : u8 { Behind, Coming, Front };

    /// Each time one of its buttons is there. Times are in seconds of any one steady clock.
    Is See(const void* screen, double now) {
        std::scoped_lock lock{mutex};
        Screen* found = nullptr;
        double newest = -1.0e9;
        for (Screen& one : screens) {
            if (now - one.last > Gone) {
                one = {};
            }
            if (one.id == screen) {
                found = &one;
            }
        }
        if (found == nullptr) {
            // (Among so many places there is one: the oldest of all, if need be.)
            found = &*std::ranges::min_element(screens, {}, &Screen::last);
            *found = {screen, now, now};
        }
        found->last = now;
        for (const Screen& one : screens) {
            if (one.id != nullptr) {
                newest = std::max(newest, one.first);
            }
        }
        if (found->first < newest - Together) {
            return Is::Behind;
        }
        return now - found->first < Settled ? Is::Coming : Is::Front;
    }

private:
    static constexpr double Gone = 0.1;      // not seen for so long
    static constexpr double Together = 0.03; // parts of one that come at the same time
    static constexpr double Settled = 0.12;  // before the player's look does something
    struct Screen {
        const void* id{};
        double first{-1.0e9};
        double last{-1.0e9};
    };
    std::mutex mutex;
    std::array<Screen, 12> screens{};
};
inline Screens screens;

/// Each button once, for the log
inline bool FirstSeen(const u8* button) {
    static std::mutex mutex;
    static std::vector<const u8*> known;
    std::scoped_lock lock{mutex};
    if (known.size() >= 200 || std::ranges::find(known, button) != known.end()) {
        return false;
    }
    known.push_back(button);
    return true;
}

/// In the pause menu, what the player looks at is what the mouse is over, as in the hangar. "where"
/// is the button's left, top, right and bottom in units of its screen: 1920 by 1080, or 2400 wide
/// for the four plates that lead to the settings.
inline void BATTLEFRONT_ABI NoteButton(void* all, u8* button, const float* where) {
    menus.place(all, button, where);
    if (DesktopSim01::headset_mouse ? !paused : !DesktopSim01::in_menu || !DesktopSim01::by_mouse) {
        looked_at = nullptr;
        return;
    }
    const u8* kind;
    std::memcpy(&kind, button, sizeof(kind));
    if (kind != menus.kind || button[0xf8] == 0) {
        return; // something else, or not to be pressed now
    }
    const float width = where[2] - where[0];
    const float height = where[3] - where[1];
    if (!(width > 1.0f && height > 1.0f && width < 1200.0f && height < 1000.0f)) {
        return;
    }
    const void* screen;
    std::memcpy(&screen, button + 0xc8, sizeof(screen));
    const double now = Now();
    const Screens::Is is = screens.See(screen, now);

    // (The plates are made 550 by 340 and shown somewhat smaller.)
    const bool plate = height > 250.0f && std::abs(width / height - 550.0f / 340.0f) < 0.02f;
    if (plate && is == Screens::Is::Front) {
        plates_seen = now;
    }
    float x;
    float y;
    const bool looks = DesktopSim01::menuPoint(plate, x, y);
    if (hooks.tell != nullptr && FirstSeen(button)) {
        char text[160];
        std::snprintf(text, sizeof(text),
                      "A button of the pause menu: %.0f %.0f to %.0f %.0f, looked at %.0f %.0f, "
                      "screen %llx",
                      where[0], where[1], where[2], where[3], x, y,
                      static_cast<unsigned long long>(reinterpret_cast<u64>(screen)));
        hooks.tell(text, reinterpret_cast<u64>(button));
    }
    if (hooks.tell != nullptr && DesktopSim01::headset_mouse) {
        // Now and then, where the player looks
        static std::atomic<double> next{0.0};
        static std::atomic<u32> told{0};
        double due = next;
        if (now >= due && told < 60 && next.compare_exchange_strong(due, now + 1.0)) {
            told.fetch_add(1);
            const auto [from, way] = DesktopSim01::gazeNow();
            char text[160];
            std::snprintf(text, sizeof(text),
                          "In the pause menu: the head at %.2f %.2f %.2f, looks %.2f %.2f %.2f, "
                          "at %.0f %.0f of the menu",
                          from.x, from.y, from.z, way.x, way.y, way.z, x, y);
            hooks.tell(text, reinterpret_cast<u64>(button));
        }
    }
    if (!looks || is != Screens::Is::Front) {
        return;
    }
    if (DesktopSim01::wheelHolds()) {
        DesktopSim01::buttonAt(0.0f, 0.0f, 1.0f); // it is there, and on nothing
        looked_at = nullptr;
        return;
    }

    const float right = std::max({where[0] - x, x - where[2], 0.0f});
    const float down = std::max({where[1] - y, y - where[3], 0.0f});
    const float away = std::hypot(right, down);
    DesktopSim01::buttonAt((where[0] + where[2]) * 0.5f - x, y - (where[1] + where[3]) * 0.5f,
                           away);
    const u8* expected = button;
    if (away > 0.0f) {
        looked_at.compare_exchange_strong(expected, nullptr);
        return;
    }
    if (looked_at != button && InsideHasIt(where, x, y, now)) {
        return;
    }
    {
        std::scoped_lock lock{looked_guard};
        std::copy_n(where, 4, looked.where.begin());
        looked.seen = now;
    }
    // Only when it comes to it: from then on the D-pad may go elsewhere.
    if (looked_at.exchange(button) != button) {
        menus.focus(all, button, 1);
    }
}

// Its menus, in the hangar and in the mission, stop the game a moment after they come up and let it
// go on when they are gone: PauseEntity::event, "Pause" and "Unpause".
constexpr u64 PauseAt = 0x1b989a0;
constexpr std::array<u8, 12> PauseCode{0x4c, 0x89, 0xf6,       // mov rsi, r14     the entity
                                       0x5b, 0x41, 0x5e, 0x5d, // pop rbx, r14, rbp
                                       0xe9, 0x34, 0x8b, 0xd0,
                                       0xff}; // jmp pause(game, entity, whether)
constexpr u64 PauseOf = 0x18a14e0;
inline void(BATTLEFRONT_ABI* pause)(void* game, void* entity, u32 whether){};
/// Is told as well, see BattlefrontMenu.
inline void (*pause_changes)(bool there){};

inline void BATTLEFRONT_ABI NotePause(void* game, void* entity, u32 whether) {
    pause(game, entity, whether);
    looked_at = nullptr;
    paused = (whether & 0xff) != 0;
    if (pause_changes != nullptr) {
        pause_changes(paused);
    }
    DesktopSim01::wheelTurns(false);
    DesktopSim01::pauseMenu((whether & 0xff) != 0);
    static std::atomic<u32> told{0};
    if (hooks.tell != nullptr && told.fetch_add(1) < 40) {
        hooks.tell((whether & 0xff) == 0  ? "The pause menu is gone"
                   : DesktopSim01::flying ? "The pause menu, in flight"
                                          : "The pause menu, in the hangar",
                   reinterpret_cast<u64>(entity));
    }
}

/// Has NotePause told of it. "room" is the same as for Install.
inline bool WatchPause(u8* base, u8* room) {
    if (std::memcmp(base + PauseAt, PauseCode.data(), PauseCode.size()) != 0) {
        return false;
    }
    pause = reinterpret_cast<decltype(pause)>(base + PauseOf);
    Writer code{room + 0x2f0};
    code.Bytes(0x48, 0xb8); // mov rax, NotePause
    code.Address(reinterpret_cast<u64>(&NotePause));
    code.Bytes(0xff, 0xe0); // jmp rax
    Writer jump{base + PauseAt + 7};
    jump.Jump(room + 0x2f0);
    return true;
}

// Between two places it lets the picture go dark: in the hangar, before and after the pause menu,
// and on the way to a flight. One BoolEntity says whether it does: it is told so by "SetTrue" when
// that begins and by "SetFalse" when the picture comes back
// (XP_VR/Levels/Space/Space_VR/VRWhiteSpace).
constexpr u64 SwitchAt = 0xb21b20; // BoolEntity::event(this, event)
constexpr std::array<u8, 9> SwitchCode{0x55, 0x48, 0x89, 0xe5,
                                       0x53,                    // push rbp; mov rbp, rsp; push rbx
                                       0x48, 0x83, 0xec, 0x18}; // sub rsp, 18
constexpr u32 DarkSwitch = 104230425; // the number its data has, and no other
constexpr u32 SetTrue = 0xa4253151;
constexpr u32 SetFalse = 0x27d4023a;

// What there is to choose in the hangar (Frontend_Hangar): a BoolEntity says whether each one
// counts at the place the player is at, and two LookingAtEntities, one for close to it and one for
// right at it, whether he looks there.
struct OptionData {
    u32 on;
    std::array<u32, 2> looks;
    float within{5.0f}; // degrees, for the latter
};
constexpr std::array<OptionData, 8> Options{{
    {108016971, {162885650, 148470384}},
    {105125652, {160153119, 142072521}},
    {109000851, {148607066, 143635159}},
    {110894302, {146658148, 141673525}},
    {104878083, {143247226, 156095341}},
    {106034810, {148219330, 152793954}},
    {103822188, {144143386, 158296075}, 20.0f},
    {132651754, {149095315, 138487693}, 10.0f},
}};
constexpr u32 NumberBits = 0x1ffffff; // above that is how it is connected
inline u32 NumberOf(const u8* data) {
    u32 number;
    std::memcpy(&number, data + 0xc, sizeof(number)); // DataBusPeer.Flags
    return number & NumberBits;
}

// The targeting computer of the cockpit comes up when its button is looked at and pressed. All that
// this does is to turn a BoolEntity of the button over (PF_ToggleCockpitButton): the title does the
// rest, with the sound and the light. So a key does the same. There are many of these buttons.
// Which one it is can be told by the bus an entity is on, or one above it: that has the data of the
// place where the button is put in, one in the X-wing that flies and another in the hangar's.
// Should it not be found, the switch of the computer itself is turned (PF_XWing_TargetingComputer):
// there is only one of it, but then the button does not know.
constexpr u32 ButtonLooks = 1747786509; // its LookingAtEntity, which asks in every frame
constexpr u32 ButtonState = 66020935;   // the BoolEntity
constexpr u32 ComputerState = 53398462; // the BoolEntity of the computer
constexpr std::array<u32, 2> TargetingButton{1762941160, 1752468701};
constexpr u32 TurnOver = 0xc0e8c897;   // "Toggle"
constexpr u64 SwitchMadeAt = 0xb21a40; // BoolEntity::init(this, info)
constexpr std::array<u8, 9> SwitchMadeCode{
    0x55, 0x48, 0x89, 0xe5, 0x41,
    0x57, 0x41, 0x56, 0x53}; // push rbp; mov rbp, rsp; push r15, r14, rbx

class Targeting {
public:
    /// A BoolEntity is there.
    static void BATTLEFRONT_ABI Made(const u8* entity) {
        const u8* const data = At(entity, 0x28);
        if (data == nullptr) {
            return;
        }
        const u32 number = NumberOf(data);
        const bool computer = number == (ComputerState & NumberBits);
        if (!computer && number != (ButtonState & NumberBits)) {
            return;
        }
        const u8* const bus = At(entity, 0x20);
        const bool button = !computer && IsTargeting(bus);
        if (computer || button) {
            std::scoped_lock lock{mutex};
            (computer ? computers : buttons)
                .Add({bus, entity, bus != nullptr ? At(bus, 0x8) : nullptr});
        }
        static std::atomic<u32> told{0};
        if (hooks.tell != nullptr && (computer || button || told.fetch_add(1) < 40)) {
            char text[160];
            const auto above = Numbers(bus);
            std::snprintf(text, sizeof(text), "%s, put in at %u, %u, %u",
                          computer ? "The targeting computer"
                          : button ? "The button of the targeting computer"
                                   : "Another button of the cockpit",
                          above[0], above[1], above[2]);
            hooks.tell(text, reinterpret_cast<u64>(entity));
        }
    }

    /// One of the buttons asks whether it is looked at. It is there as long as it does, and so are
    /// what is on the same bus and the computer of the same X-wing.
    static void Look(const u8* looking) {
        auto& key = Input::FlightStick::targeting_key;
        if (!key.Waits() || paused) {
            return;
        }
        const u8* const bus = At(looking, 0x20);
        if (bus == nullptr) {
            return;
        }
        const u8* state = nullptr;
        u32 number = ButtonState;
        const bool button = IsTargeting(bus);
        {
            std::scoped_lock lock{mutex};
            if (button) {
                state = buttons.Find([&](const Switch& one) { return one.bus == bus; });
            } else if (key.WaitsLong()) {
                // (All buttons ask in every frame: this one's was not among them.)
                const u8* const ship = At(bus, 0x8);
                number = ComputerState;
                state = computers.Find(
                    [&](const Switch& one) { return ship != nullptr && one.ship == ship; });
            }
        }
        if (state == nullptr) {
            return;
        }
        const u8* const data = At(state, 0x28);
        if (data == nullptr || NumberOf(data) != (number & NumberBits) || !key.Take()) {
            return;
        }
        alignas(16) std::array<u8, 0x40> event{};
        std::memcpy(event.data() + 8, &TurnOver, sizeof(TurnOver));
        turn(state, event.data());
        if (hooks.tell != nullptr) {
            hooks.tell(button ? "The targeting computer, by its button"
                              : "The targeting computer, without its button",
                       reinterpret_cast<u64>(state));
        }
    }

    /// "room" is the same as for Install. Together with WatchOptions.
    static bool Watch(u8* base, u8* room) {
        if (std::memcmp(base + SwitchMadeAt, SwitchMadeCode.data(), SwitchMadeCode.size()) != 0) {
            return false;
        }
        turn = reinterpret_cast<decltype(turn)>(base + 0xb21b20); // BoolEntity::event
        Writer code{room + 0x380};
        code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08); // push rdi, rsi; sub rsp, 8
        code.Bytes(0x48, 0xb8);                         // mov rax, Made
        code.Address(reinterpret_cast<u64>(&Made));
        code.Bytes(0xff, 0xd0);                         // call rax
        code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi, rdi
        code.Copy(base + SwitchMadeAt, SwitchMadeCode.size());
        code.Jump(base + SwitchMadeAt + SwitchMadeCode.size());
        Writer jump{base + SwitchMadeAt};
        jump.Jump(room + 0x380);
        std::memset(jump.at, 0x90, SwitchMadeCode.size() - 5);
        return true;
    }

private:
    struct Switch {
        const u8* bus;
        const u8* entity;
        const u8* ship; // the bus above
    };
    struct Switches {
        void Add(const Switch& one) {
            all[next++ % all.size()] = one;
        }
        /// The newest first: an old one's place may have been taken.
        const u8* Find(auto&& fits) const {
            for (size_t i = 0; i < std::min(next, all.size()); ++i) {
                const auto& one = all[(next - 1 - i) % all.size()];
                if (fits(one)) {
                    return one.entity;
                }
            }
            return nullptr;
        }
        std::array<Switch, 4> all; // (Nothing to begin with, like all that is static.)
        size_t next;
    };

    static const u8* At(const u8* from, size_t offset) {
        const u8* value;
        std::memcpy(&value, from + offset, sizeof(value));
        return value;
    }

    /// What a bus and those above it are put in for. There are two kinds, which have it in another
    /// place: those of things in the world, and those that are only logic.
    static std::array<u32, 4> Numbers(const u8* bus) {
        std::array<u32, 4> numbers{};
        for (size_t i = 0; bus != nullptr && i < numbers.size(); ++i, bus = At(bus, 0x8)) {
            u32 kind;
            std::memcpy(&kind, bus + 0x34, sizeof(kind));
            const u8* const data = At(bus, (kind & 0x8000000) != 0 ? 0x38 : 0x58);
            numbers[i] = data != nullptr ? NumberOf(data) : 0;
        }
        return numbers;
    }

    static bool IsTargeting(const u8* bus) {
        return std::ranges::any_of(Numbers(bus), [](u32 number) {
            return std::ranges::any_of(TargetingButton,
                                       [&](u32 one) { return number == (one & NumberBits); });
        });
    }

    static inline std::mutex mutex;
    static inline Switches buttons;
    static inline Switches computers;
    static inline void(BATTLEFRONT_ABI* turn)(const u8* entity, const u8* event){};
};

constexpr u64 LookAt = 0x1a88f07; // in LookingAtEntity::update, once it knows both places
constexpr std::array<u8, 10> LookCode{0xc4, 0xc1, 0x78, 0x28, 0x84,
                                      0x24, 0x80, 0x00, 0x00, 0x00}; // vmovaps xmm0, [r12+80]

inline void BATTLEFRONT_ABI NoteLook(const u8* entity) {
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    if (data == nullptr) {
        return;
    }
    const u32 number = NumberOf(data);
    if (number == (ButtonLooks & NumberBits)) {
        Targeting::Look(entity);
        return;
    }
    const auto found = std::ranges::find_if(Options, [number](const OptionData& option) {
        return number == (option.looks[0] & NumberBits) || number == (option.looks[1] & NumberBits);
    });
    if (found == Options.end()) {
        return;
    }
    // Right, up, back and place of the player's head, and the place of what he may look at
    std::array<float, 3> back;
    std::array<float, 3> head;
    std::array<float, 3> thing;
    std::memcpy(back.data(), entity + 0xf0, sizeof(back));
    std::memcpy(head.data(), entity + 0x100, sizeof(head));
    std::memcpy(thing.data(), entity + 0x80, sizeof(thing));
    const float x = thing[0] - head[0];
    const float y = thing[1] - head[1];
    const float z = thing[2] - head[2];
    const float level = std::hypot(x, z);
    const float looks_level = std::hypot(back[0], back[2]);
    if (!(level > 0.01f && looks_level > 0.01f && level < 1000.0f)) {
        return;
    }
    const float left =
        std::remainder(std::atan2(-x, -z) - std::atan2(back[0], back[2]), 6.2831853f);
    const float up = std::atan2(y, level) - std::atan2(-back[1], looks_level);
    const auto which = static_cast<size_t>(found - Options.begin());
    std::array<std::array<float, 4>, 2> axes; // right and up
    std::memcpy(axes.data(), entity + 0xd0, sizeof(axes));
    const auto along = [&](const auto& axis) { return x * axis[0] + y * axis[1] + z * axis[2]; };
    if (DesktopSim01::optionAt(which, left, up, found->within,
                               {along(axes[0]), along(axes[1]), -along(back)},
                               std::hypot(level, y)) &&
        hooks.tell != nullptr) {
        static std::atomic<u32> told{0};
        if (told.fetch_add(1) < 60) {
            char text[120];
            std::snprintf(text, sizeof(text), "To choose in the hangar: %zu, %.1f left, %.1f up",
                          which, left * 57.29578f, up * 57.29578f);
            hooks.tell(text, reinterpret_cast<u64>(entity));
        }
    }
}

/// Has NoteLook told of them. "room" is the same as for Install.
inline bool WatchOptions(u8* base, u8* room) {
    if (std::memcmp(base + LookAt, LookCode.data(), LookCode.size()) != 0) {
        return false;
    }
    Writer code{room + 0x300};
    code.Bytes(0x4c, 0x89, 0xe7); // mov rdi, r12
    code.Bytes(0x48, 0xb8);       // mov rax, NoteLook
    code.Address(reinterpret_cast<u64>(&NoteLook));
    code.Bytes(0xff, 0xd0); // call rax
    code.Copy(base + LookAt, LookCode.size());
    code.Jump(base + LookAt + LookCode.size());
    Writer jump{base + LookAt};
    jump.Jump(room + 0x300);
    std::memset(jump.at, 0x90, LookCode.size() - 5);
    return true;
}

inline void BATTLEFRONT_ABI NoteSwitch(const u8* entity, const u8* event) {
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    if (data == nullptr) {
        return;
    }
    u32 what;
    std::memcpy(&what, event + 8, sizeof(what));
    if (what != SetTrue && what != SetFalse) {
        return;
    }
    const u32 number = NumberOf(data);
    for (size_t i = 0; i < Options.size(); ++i) {
        if (number == (Options[i].on & NumberBits)) {
            DesktopSim01::option(i, what == SetTrue);
            return;
        }
    }
    if (number != (DarkSwitch & NumberBits)) {
        return;
    }
    DesktopSim01::fade(what == SetTrue);
    static std::atomic<u32> told{0};
    if (hooks.tell != nullptr && told.fetch_add(1) < 120) {
        hooks.tell(what == SetTrue ? "The picture goes dark" : "The picture comes back",
                   reinterpret_cast<u64>(entity));
    }
}

/// Has NoteSwitch told of it. "room" is the same as for Install.
inline bool WatchDark(u8* base, u8* room) {
    if (std::memcmp(base + SwitchAt, SwitchCode.data(), SwitchCode.size()) != 0) {
        return false;
    }
    Writer code{room + 0x40};
    code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08); // push rdi, rsi; sub rsp, 8
    code.Bytes(0x48, 0xb8);                         // mov rax, NoteSwitch
    code.Address(reinterpret_cast<u64>(&NoteSwitch));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi, rdi
    code.Copy(base + SwitchAt, SwitchCode.size());
    code.Jump(base + SwitchAt + SwitchCode.size());
    Writer jump{base + SwitchAt};
    jump.Jump(room + 0x40);
    std::memset(jump.at, 0x90, SwitchCode.size() - 5);
    return true;
}

// The reticle of the hangar (XP_VR/UI/FrontEnd/PF_HangarGazeFeedback) is a VRBlueprintSpawnerEntity
// that is shown and hidden from two places.
constexpr std::array<u64, 2> ShowAt{0x1a77f72,
                                    0x1a78124};         // call hide(model, whether), entity in r14
constexpr std::array<u8, 13> ShowCode{0x80, 0x38, 0x00, // cmp [rax], 0
                                      0x49, 0x8b, 0x7e, 0x30, // mov rdi, [r14+30]
                                      0x0f, 0x94, 0xc0,       // sete al
                                      0x0f, 0xb6, 0xf0};      // movzx esi, al
constexpr u64 HideOf = 0xceb850;
constexpr u32 Reticle = 193326153; // the number its data has
inline void(BATTLEFRONT_ABI* hide)(void* model, u32 whether){};

inline void BATTLEFRONT_ABI NoteShow(void* model, u32 whether, const u8* entity) {
    const u8* data;
    std::memcpy(&data, entity + 0x28, sizeof(data));
    if (data != nullptr && NumberOf(data) == (Reticle & NumberBits)) {
        DesktopSim01::title_aims = (whether & 0xff) == 0;
        whether = 1; // see hangarAim
    }
    hide(model, whether);
}

/// Has NoteShow told of it. "room" is the same as for Install.
inline bool WatchReticle(u8* base, u8* room) {
    for (const u64 at : ShowAt) {
        s32 to;
        std::memcpy(&to, base + at + 1, sizeof(to));
        if (std::memcmp(base + at - ShowCode.size(), ShowCode.data(), ShowCode.size()) != 0 ||
            base[at] != 0xe8 || at + 5 + static_cast<s64>(to) != HideOf) {
            return false;
        }
    }
    hide = reinterpret_cast<decltype(hide)>(base + HideOf);
    Writer code{room + 0x340};
    code.Bytes(0x4c, 0x89, 0xf2); // mov rdx, r14
    code.Bytes(0x48, 0xb8);       // mov rax, NoteShow
    code.Address(reinterpret_cast<u64>(&NoteShow));
    code.Bytes(0xff, 0xe0); // jmp rax
    for (const u64 at : ShowAt) {
        Writer call{base + at};
        call.Jump(room + 0x340);
        base[at] = 0xe8; // a call as before
    }
    return true;
}

/// Has NoteViews told of the views. "room" is the same as for Install.
inline bool WatchViews(u8* base, u8* room) {
    if (std::memcmp(base + ViewsAt, ViewsCode.data(), ViewsCode.size()) != 0) {
        return false;
    }
    Writer code{room + 0x3c0};
    code.Bytes(0x48, 0x83, 0xec, 0x08); // sub rsp, 8
    code.Bytes(0x4c, 0x89, 0xe7);       // mov rdi, r12
    code.Bytes(0x48, 0xb8);             // mov rax, NoteViews
    code.Address(reinterpret_cast<u64>(&NoteViews));
    code.Bytes(0xff, 0xd0);                                           // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08);                               // add rsp, 8
    code.Bytes(0x4d, 0x8d, 0xb4, 0x24, 0x38, 0xaa, 0x08, 0x00, 0xc3); // what was there; ret
    Writer call{base + ViewsAt};
    call.Jump(room + 0x3c0);
    base[ViewsAt] = 0xe8;         // a call
    call.Bytes(0x0f, 0x1f, 0x00); // and nothing for the rest
    return true;
}

/// Has NoteButton told of the buttons. "room" is the same as for Install.
inline bool WatchButtons(u8* base, u8* room) {
    if (std::memcmp(base + ButtonAt, ButtonCode.data(), ButtonCode.size()) != 0 ||
        std::memcmp(base + FocusAt, FocusCode.data(), FocusCode.size()) != 0) {
        return false;
    }
    menus = {reinterpret_cast<decltype(Menus::place)>(base + PlaceOf),
             reinterpret_cast<decltype(Menus::focus)>(base + FocusAt), base + ButtonKind};
    Writer code{room + 0x2e0};
    code.Bytes(0x48, 0xb8); // mov rax, NoteButton
    code.Address(reinterpret_cast<u64>(&NoteButton));
    code.Bytes(0xff, 0xe0); // jmp rax
    Writer call{base + ButtonAt};
    call.Jump(room + 0x2e0);
    base[ButtonAt] = 0xe8; // a call as before
    return true;
}

/// Has NoteView told of the views. "room" is the same as for Install.
inline bool WatchView(u8* base, u8* room) {
    constexpr u64 MakesMaskAt = 0x133dbc8;
    constexpr u64 MaskOf = 0x1364b90;
    constexpr std::array<u8, 5> CallCode{0xe8, 0xc3, 0x6f, 0x02, 0x00};
    if (std::memcmp(base + MakesMaskAt, CallCode.data(), CallCode.size()) != 0) {
        return false;
    }
    Writer code{room + 0x2c0};
    code.Bytes(0x57, 0x56, 0x52); // push rdi, rsi, rdx
    code.Bytes(0x48, 0x89, 0xd7); // mov rdi, rdx
    code.Bytes(0x48, 0xb8);       // mov rax, NoteView
    code.Address(reinterpret_cast<u64>(&NoteView));
    code.Bytes(0xff, 0xd0);       // call rax
    code.Bytes(0x5a, 0x5e, 0x5f); // pop rdx, rsi, rdi
    code.Jump(base + MaskOf);
    Writer call{base + MakesMaskAt};
    call.Jump(room + 0x2c0);
    base[MakesMaskAt] = 0xe8; // a call as before
    return true;
}

/// The title also turns the view in the cockpit later than the ship: each time, a tenth of the way.
/// So the cockpit tips up around the player while he pulls up, and down while he pushes. Here the
/// view has just been turned that tenth, and is about to be noted for the next time:
/// xmm0 = xmm0 + xmm1; xmm2 = xmm0 * xmm0. [rbp-2a0] is how the ship is turned.
constexpr u64 HeadTurnAt = 0x5499e6;
constexpr std::array<u8, 8> HeadTurnCode{0xc5, 0xf8, 0x58, 0xc1, 0xc5, 0xf8, 0x59, 0xd0};
/// SHADPS4_VR_HEAD_TIPS=<100 to 200>: how far it stays behind up and down, in percent of the
/// original. This is what that takes of each step.
inline float head_tips = 1.0f;
inline void HeadTips(float times) {
    constexpr float Kept = 0.9f; // the title's own
    const float behind = times * Kept / (1.0f - Kept);
    head_tips = behind / (1.0f + behind) / Kept;
}

inline void BATTLEFRONT_ABI HeadTurn(float* view, const float* ship) {
    // x, y, z, w. How the view is turned as seen from the ship: back(ship) * view
    const float sx = -ship[0], sy = -ship[1], sz = -ship[2], sw = ship[3];
    float x = sw * view[0] + sx * view[3] + sy * view[2] - sz * view[1];
    float y = sw * view[1] - sx * view[2] + sy * view[3] + sz * view[0];
    float z = sw * view[2] + sx * view[1] - sy * view[0] + sz * view[3];
    float w = sw * view[3] - sx * view[0] - sy * view[1] - sz * view[2];
    if (w < 0.0f) {
        x = -x, y = -y, z = -z, w = -w;
    }
    const float sine = std::hypot(x, y, z);
    if (!(sine > 1.0e-5f) || !std::isfinite(sine + w)) {
        return;
    }
    // As an angle around each of the ship's axes: the first is the one to its side.
    const float half = std::atan2(sine, w) / sine;
    x *= half * head_tips, y *= half, z *= half;
    const float angle = std::hypot(x, y, z);
    const float share = std::sin(angle) / angle;
    x *= share, y *= share, z *= share, w = std::cos(angle);
    view[0] = ship[3] * x + ship[0] * w + ship[1] * z - ship[2] * y;
    view[1] = ship[3] * y - ship[0] * z + ship[1] * w + ship[2] * x;
    view[2] = ship[3] * z + ship[0] * y - ship[1] * x + ship[2] * w;
    view[3] = ship[3] * w - ship[0] * x - ship[1] * y - ship[2] * z;
}

/// Has HeadTurn change it. "room" is the same as for Install.
inline bool TipHead(u8* base, u8* room) {
    u8* const from = base + HeadTurnAt;
    if (std::memcmp(from, HeadTurnCode.data(), HeadTurnCode.size()) != 0) {
        return false;
    }
    Writer code{room + 0x600};
    const auto keep = [&](u8 what) {
        for (u8 i = 1; i < 16; ++i) { // vmovups [rsp+i*10], xmm or back
            code.Bytes(0xc5, i < 8 ? 0xf8 : 0x78, what, 0x84 | (i & 7) << 3, 0x24, i * 0x10, 0x00,
                       0x00, 0x00);
        }
    };
    code.Copy(from, 4);
    code.Bytes(0x50, 0x51, 0x52, 0x56, 0x57);                   // push rax, rcx, rdx, rsi, rdi
    code.Bytes(0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53); // push r8, r9, r10, r11
    code.Bytes(0x48, 0x81, 0xec, 0x18, 0x01, 0x00, 0x00);       // sub rsp, 118
    keep(0x11);
    code.Bytes(0xc5, 0xf8, 0x11, 0x04, 0x24);             // vmovups [rsp], xmm0
    code.Bytes(0x48, 0x89, 0xe7);                         // mov rdi, rsp
    code.Bytes(0x48, 0x8d, 0xb5, 0x60, 0xfd, 0xff, 0xff); // lea rsi, [rbp-2a0]
    code.Bytes(0x48, 0xb8);                               // mov rax, HeadTurn
    code.Address(reinterpret_cast<u64>(&HeadTurn));
    code.Bytes(0xff, 0xd0);                   // call rax
    code.Bytes(0xc5, 0xf8, 0x10, 0x04, 0x24); // vmovups xmm0, [rsp]
    keep(0x10);
    code.Bytes(0x48, 0x81, 0xc4, 0x18, 0x01, 0x00, 0x00);       // add rsp, 118
    code.Bytes(0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58); // pop r11, r10, r9, r8
    code.Bytes(0x5f, 0x5e, 0x5a, 0x59, 0x58);                   // pop rdi, rsi, rdx, rcx, rax
    code.Copy(from + 4, 4);
    code.Jump(from + HeadTurnCode.size());

    Writer jump{from};
    jump.Jump(room + 0x600);
    std::memset(jump.at, 0x90, HeadTurnCode.size() - 5);
    return true;
}

// The page of the pause menu that shows what each button of the gamepad does
// (XP_VR/UI/Ingame/SpawnScreen/ControllerWidget_VR) knows neither the targeting computer nor
// rolling. It has a text, a line and a dot for the touch pad, and a line and a dot for the circle,
// which are never shown: those go to the D-pad. There is no picture of a D-pad, so the last three
// become a small one, with the arm that counts in black. What is below the sticks says what the
// player has put there.
namespace ButtonPage {
// In the data of an element. Those of this page are known by their numbers for telemetry.
constexpr u64 Size = 0xa4;
constexpr u64 Alpha = 0xd8;
constexpr u64 Part = 0xf0; // of a picture: from x and y, 0 to 1
constexpr u64 RowPitch = 0x118;
constexpr u64 Offset = 0xb0;
constexpr u64 Number = 0xe0;
constexpr u64 Translated = 0xf4; // 1: the text is not looked up any more
constexpr u64 Side = 0x10c;      // 1: to the right
constexpr u32 PadText = static_cast<u32>(-703149622);
constexpr u32 PadLine = static_cast<u32>(-1949136175);
constexpr u32 PadArm = 839751846;  // a line
constexpr u32 PadBar = 1110963934; // two dots
constexpr u32 PadOther = 605424420;
constexpr u32 LeftStickText = 2095342119;
constexpr u32 RightStickText = static_cast<u32>(-668972772);
constexpr u32 LeftCardText = static_cast<u32>(-1386141263);
constexpr u32 RightCardText = static_cast<u32>(-1386140177);
constexpr u32 R2Text = static_cast<u32>(-1386140180);

constexpr std::array<u64, 2> VisibleAt{0xc75888, 0xc75a4c}; // call visibleOf(data)
constexpr std::array<std::array<u8, 5>, 2> VisibleCode{
    {{0xe8, 0x03, 0xab, 0x28, 0x00}, {0xe8, 0x3f, 0xa9, 0x28, 0x00}}};
constexpr u64 VisibleOf = 0xf00390;
// The start of what is told when a property of an element changes: (element, &{which, &value})
constexpr u64 ChangedAt = 0xc75bd0;
constexpr std::array<u8, 13> ChangedCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                         0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
// Where a text element takes its text: mov r15, [rax]; mov rdi, r15
constexpr u64 TextAt = 0x18eb9a6;
constexpr std::array<u8, 6> TextCode{0x4c, 0x8b, 0x38, 0x4c, 0x89, 0xff};

/// Which arm of the D-pad is for the targeting computer: 0 up, 1 down, 2 left, 3 right. -1: none
inline int TargetingArm() {
    const int button = Input::FlightStick::gamepad_targeting;
    return button >= 11 && button <= 14 ? button - 11 : -1;
}

/// The title's: the words for an ID in the language of the console, at most 1024 bytes. There is a
/// "yes" if it knows them.
constexpr u64 WordsAt = 0x18945b0;
constexpr std::array<u8, 13> WordsCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                       0x48, 0x89, 0xfb, 0x49, 0x89, 0xf6};
inline bool(BATTLEFRONT_ABI* words)(const char* id, char* to){};

inline bool Says(const char* text, const char* id) {
    std::array<char, 1024> known{};
    return words != nullptr && words(id, known.data()) && std::string_view{known.data()} == text;
}

/// What the player does with one of his sticks. "text" is what the title says, which has an option
/// that makes the sticks change places too.
inline std::string StickDoes(bool right_stick, const char* text) {
    namespace Fs = Input::FlightStick;
    const bool energy = Says(text, "ID_CONCEPT_ENERGY_DISTRIBUTION");
    if (!energy && !Says(text, "ID_CONCEPT_LOOK")) {
        return text; // two things on one stick, in another way than here
    }
    const bool changed = energy == right_stick;
    // By the title's axes: left stick sideways, up and down, right stick sideways, up and down
    constexpr std::array<const char*, 4> Names{"Roll", "Energy Distribution", "Yaw", "Pitch"};
    std::string all;
    for (const int does : {1, 0, 2, 3}) {
        if (does == 0 && !hooks.roll) {
            continue;
        }
        for (int way = 0; way < 2; ++way) {
            const int axis = Fs::gamepad_axes[(right_stick ? 2 : 0) + way] & 3;
            if ((changed ? axis ^ 2 : axis) == does) {
                all += all.empty() ? "" : "\n";
                all += Names[does];
                all += way == 0 ? " (Left / Right)" : " (Up / Down)";
            }
        }
    }
    if (hooks.roll && Fs::gamepad_level == (right_stick ? 8 : 7)) { // R3 or L3
        all += all.empty() ? "" : "\n";
        all += "Level X-Wing (Hold 1 sec, Press to switch off)";
    }
    return all;
}

/// What BattlefrontMenu wants of an element, by its number: the address of a "yes" or "no", and the
/// ID of its text. Nothing if it is none of its.
inline const u8* (*own_shows)(u32 number, u8* data){};
inline const char* (*own_text)(u32 number){};

/// Before the title looks whether an element is to be seen. One of those for the D-pad is, at its
/// new place: then this gives the address of a "yes".
inline const u8* BATTLEFRONT_ABI Shows(u8* data) {
    static constexpr u8 Yes = 1;
    u32 number;
    std::memcpy(&number, data + Number, sizeof(number));
    if (own_shows != nullptr) {
        if (const u8* own = own_shows(number, data); own != nullptr) {
            return own;
        }
    }
    const auto put = [data](u64 at, auto... values) {
        const std::array all{values...};
        std::memcpy(data + at, all.data(), sizeof(all));
    };
    if (number == LeftStickText || number == RightStickText) {
        put(RowPitch, 36.0f);
        return nullptr;
    }
    if (number == R2Text) {
        put(Translated, 1u); // what comes from Text is
        return nullptr;
    }
    const int arm = TargetingArm();
    if (arm < 0) {
        return nullptr;
    }
    // The small D-pad has its middle at 255, 242, below the picture of L1. Its arms are 12 wide.
    const bool upright = arm < 2;
    const bool first = arm == 0 || arm == 2;
    const auto place = [&](float along, float length, float opacity) {
        if (upright) {
            put(Offset, 249.0f, 242.0f + along);
            put(Size, 12.0f, length);
        } else {
            put(Offset, 255.0f + along, 236.0f);
            put(Size, length, 12.0f);
        }
        put(Alpha, opacity);
    };
    constexpr float Pale = 0.35f;
    // The middle of a dot, where it is black all over
    const auto fill = [&] { put(Part, 0.3f, 0.3f, 0.4f, 0.4f); };
    switch (number) {
    case PadText:
        put(Offset, -412.0f, -308.0f); // from near the middle and from the bottom of the page
        put(Translated, 1u);
        put(Side, 1u);
        return &Yes;
    case PadLine:
        put(Offset, 278.0f, 241.0f);
        put(Size, 77.0f, 2.0f);
        return &Yes;
    case PadArm: // a little away from the others
        place(first ? -18.0f : 7.0f, 11.0f, 1.0f);
        return &Yes;
    case PadOther:
        place(first ? 6.0f : -17.0f, 11.0f, Pale);
        fill();
        return &Yes;
    case PadBar: // across
        put(Offset, upright ? 238.0f : 249.0f, upright ? 236.0f : 225.0f);
        put(Size, upright ? 34.0f : 12.0f, upright ? 12.0f : 34.0f);
        put(Alpha, Pale);
        fill();
        return &Yes;
    default:
        return nullptr;
    }
}

/// The text of an element
inline const char* BATTLEFRONT_ABI Text(const u8* data, const char* text) {
    u32 number;
    std::memcpy(&number, data + Number, sizeof(number));
    if (own_text != nullptr) {
        if (const char* own = own_text(number); own != nullptr) {
            return own;
        }
    }
    if (number == PadText && TargetingArm() >= 0) {
        return "Targeting Computer";
    }
    if (text == nullptr || text[0] == 0) {
        return text;
    }
    if (number == LeftCardText) {
        return "Shield";
    }
    if (number == RightCardText) {
        return "Fire Proton Missile";
    }
    if (number == R2Text) {
        // This one is given an ID, which it would look up itself, but see Shows. (R2 and L2 can
        // change places in the title's options: then it is another one.)
        if (std::string_view{text} == "ID_CONCEPT_FIRE_WEAPON") {
            return "Fire Laser Cannons";
        }
        static thread_local std::array<char, 1024> known;
        return words != nullptr && words(text, known.data()) ? known.data() : text;
    }
    if (number == LeftStickText || number == RightStickText) {
        static thread_local std::string does;
        does = StickDoes(number == RightStickText, text);
        return does.c_str();
    }
    return text;
}

/// Puts them into the title. "room" is the same as for Install.
inline bool Write(u8* base, u8* room) {
    if (std::memcmp(base + VisibleAt[0], VisibleCode[0].data(), VisibleCode[0].size()) != 0 ||
        std::memcmp(base + VisibleAt[1], VisibleCode[1].data(), VisibleCode[1].size()) != 0 ||
        std::memcmp(base + ChangedAt, ChangedCode.data(), ChangedCode.size()) != 0 ||
        std::memcmp(base + TextAt, TextCode.data(), TextCode.size()) != 0 ||
        std::memcmp(base + WordsAt, WordsCode.data(), WordsCode.size()) != 0) {
        return false;
    }
    words = reinterpret_cast<decltype(words)>(base + WordsAt);
    u8* const visible = room + 0x780;
    Writer code{visible};
    code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08); // push rdi, rsi; sub rsp, 8
    code.Bytes(0x48, 0xb8);                         // mov rax, Shows
    code.Address(reinterpret_cast<u64>(&Shows));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi, rdi
    code.Bytes(0x48, 0x85, 0xc0, 0x75, 0x05);       // test rax, rax; jne +5
    code.Jump(base + VisibleOf);
    code.Bytes(0x48, 0x89, 0xc2, 0x31, 0xc0, 0xc3); // mov rdx, rax; xor eax, eax; ret

    u8* const changed = room + 0x7c0;
    code.at = changed;
    code.Bytes(0x81, 0x3e, 0xab, 0x69, 0xbc, 0x35, 0x75, 0x22); // cmp [rsi], visible; jne +22
    code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08);             // push rdi, rsi; sub rsp, 8
    code.Bytes(0x48, 0x8b, 0x7f, 0x28);                         // mov rdi, [rdi+28]
    code.Bytes(0x48, 0xb8);                                     // mov rax, Shows
    code.Address(reinterpret_cast<u64>(&Shows));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi, rdi
    code.Bytes(0x48, 0x85, 0xc0, 0x74, 0x01, 0xc3); // test rax, rax; je +1; ret
    code.Copy(base + ChangedAt, ChangedCode.size());
    code.Jump(base + ChangedAt + ChangedCode.size());

    u8* const text = room + 0x820;
    code.at = text;
    code.Bytes(0x48, 0x83, 0xec, 0x08); // sub rsp, 8
    code.Bytes(0x48, 0x8b, 0x7b, 0x28); // mov rdi, [rbx+28]
    code.Bytes(0x48, 0x8b, 0x30);       // mov rsi, [rax]
    code.Bytes(0x48, 0xb8);             // mov rax, Text
    code.Address(reinterpret_cast<u64>(&Text));
    code.Bytes(0xff, 0xd0);                                                 // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x49, 0x89, 0xc7, 0x48, 0x89, 0xc7); // add rsp, 8;
    code.Bytes(0xc3);                                                       // r15, rdi = rax

    for (const u64 from : VisibleAt) {
        Writer call{base + from};
        call.Jump(visible);
        base[from] = 0xe8; // a call as before
    }
    Writer jump{base + ChangedAt};
    jump.Jump(changed);
    std::memset(jump.at, 0x90, ChangedCode.size() - 5);
    Writer call{base + TextAt};
    call.Jump(text);
    base[TextAt] = 0xe8;
    *call.at = 0x90;
    return true;
}
} // namespace ButtonPage

/// When the player's head leaves the cockpit, or a corner of it that he looks at from close by, the
/// title asks him to hold OPTIONS for a new middle (HeadOutOfBoundsDetectionEntity). Here it notes
/// that he has: mov byte [rbp-81], 1. SHADPS4_VR_RECENTER_HINT=0 has it note that he has not.
constexpr u64 OutsideAt = 0x1a7cc8b;
constexpr std::array<u8, 7> OutsideCode{0xc6, 0x85, 0x7f, 0xff, 0xff, 0xff, 0x01};
inline bool HideRecenterHint(u8* base) {
    u8* const at = base + OutsideAt;
    if (std::memcmp(at, OutsideCode.data(), OutsideCode.size()) != 0) {
        return false;
    }
    at[6] = 0;
    return true;
}

/// Without a headset only one picture is shown, but the title draws one for each eye. It makes its
/// list of views here: the left one, the right one, and says that there are two. Everything after
/// that goes by the number.
constexpr u64 ViewsMadeAt = 0x176d8ec;
constexpr std::array<u8, 18> ViewsMadeCode{0xc7, 0x44, 0x24, 0x10, 0x00, 0x00, 0x00, 0x00, 0xe8,
                                           0x37, 0xeb, 0xff, 0xff, 0xb8, 0x02, 0x00, 0x00, 0x00};
/// SHADPS4_VR_ONE_EYE=0 draws both, as in a headset
inline bool one_eye = false;
inline bool DrawOneEye(u8* base) {
    u8* const at = base + ViewsMadeAt;
    if (std::memcmp(at, ViewsMadeCode.data(), ViewsMadeCode.size()) != 0) {
        return false;
    }
    constexpr std::array<u8, 5> Nothing{0x0f, 0x1f, 0x44, 0x00, 0x00}; // instead of the call
    std::memcpy(at + 8, Nothing.data(), Nothing.size());
    at[14] = 1;
    one_eye = true;
    return true;
}

/// While the ship speeds up, brakes or turns, the title moves the player's head in the cockpit, the
/// way the ship is pushed and further the longer it lasts (XWingVRCameraTransformerEntity). Pulling
/// up lifts it, now and then through the roof. Here that offset is known in the ship's own axes, x
/// to the side, y up and z along it, before the title turns it into the world's and limits how long
/// it is: xmm7 = xmm0 * [r12+e0].
constexpr u64 HeadOffsetAt = 0x5489b3;
constexpr std::array<u8, 10> HeadOffsetCode{0xc4, 0xc1, 0x78, 0x59, 0xbc,
                                            0x24, 0xe0, 0x00, 0x00, 0x00};
/// SHADPS4_VR_HEAD_MOVES=<0 to 100>: how much of it is left, in percent
inline float head_moves = 1.0f;

/// "limit" is the title's, for how long it may be
inline void BATTLEFRONT_ABI HeadOffset(float* offset, const float* limit) {
    float share = head_moves;
    // The limit comes first: half of what is far beyond it would still be all of it.
    const float size = std::hypot(offset[0], offset[1], offset[2]);
    if (*limit >= 0.0f && size > *limit) {
        share *= *limit / size;
    }
    for (int i = 0; i < 3; ++i) {
        offset[i] *= share;
    }
}

/// Has HeadOffset change it. "room" is the same as for Install.
inline bool HoldHead(u8* base, u8* room) {
    u8* const from = base + HeadOffsetAt;
    if (std::memcmp(from, HeadOffsetCode.data(), HeadOffsetCode.size()) != 0) {
        return false;
    }
    // What the title still needs of the registers that a call may change
    constexpr std::array<u8, 8> Kept{1, 2, 6, 9, 10, 11, 12, 13};
    Writer code{room + 0x500};
    const auto keep = [&](u8 what) {
        for (size_t i = 0; i < Kept.size(); ++i) { // vmovups [rsp+10+i*10], xmm or back
            code.Bytes(0xc5, Kept[i] < 8 ? 0xf8 : 0x78, what, 0x84 | (Kept[i] & 7) << 3, 0x24,
                       0x10 + i * 0x10, 0x00, 0x00, 0x00);
        }
    };
    code.Bytes(0x48, 0x81, 0xec, 0xa0, 0x00, 0x00, 0x00); // sub rsp, a0
    keep(0x11);
    code.Copy(from, HeadOffsetCode.size());
    code.Bytes(0xc5, 0xf8, 0x11, 0x3c, 0x24);             // vmovups [rsp], xmm7
    code.Bytes(0x48, 0x89, 0xe7);                         // mov rdi, rsp
    code.Bytes(0x48, 0x8d, 0xb5, 0x30, 0xfd, 0xff, 0xff); // lea rsi, [rbp-2d0]
    code.Bytes(0x48, 0xb8);                               // mov rax, HeadOffset
    code.Address(reinterpret_cast<u64>(&HeadOffset));
    code.Bytes(0xff, 0xd0);                   // call rax
    code.Bytes(0xc5, 0xf8, 0x10, 0x3c, 0x24); // vmovups xmm7, [rsp]
    keep(0x10);
    code.Bytes(0x48, 0x81, 0xc4, 0xa0, 0x00, 0x00, 0x00); // add rsp, a0
    code.Jump(from + HeadOffsetCode.size());

    Writer jump{from};
    jump.Jump(room + 0x500);
    std::memset(jump.at, 0x90, HeadOffsetCode.size() - 5);
    return true;
}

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

    if (!hooks.roll && !hooks.watch && !hooks.may_roll && aim_faster <= 1.0f) {
        return true;
    }
    if (std::memcmp(base + LevelAt[0], LevelCode[0].data(), LevelCode[0].size()) != 0 ||
        std::memcmp(base + LevelAt[1], LevelCode[1].data(), LevelCode[1].size()) != 0 ||
        std::memcmp(base + LimitAt[0], LimitCode[0].data(), LimitCode[0].size()) != 0 ||
        std::memcmp(base + LimitAt[1], LimitCode[1].data(), LimitCode[1].size()) != 0 ||
        std::memcmp(base + DampingAt, DampingCode.data(), DampingCode.size()) != 0 ||
        !std::ranges::all_of(TurningCode,
                             [&](const CodeAt& known) {
                                 return std::memcmp(base + known.at, known.code.data(),
                                                    known.code.size()) == 0;
                             }) ||
        std::memcmp(base + InputValueAt, InputValueCode.data(), InputValueCode.size()) != 0) {
        hooks.tell("The X-wing cannot roll in this version", LevelAt[0]);
        return true;
    }
    input_value = reinterpret_cast<InputValue>(base + InputValueAt);
    turning = {
        reinterpret_cast<decltype(Turning::bodies)>(base + BodiesAt),
        reinterpret_cast<decltype(Turning::read)>(base + ReadAt),
        reinterpret_cast<decltype(Turning::body)>(base + BodyAt),
        reinterpret_cast<decltype(Turning::turning)>(base + TurningAt),
        reinterpret_cast<decltype(Turning::moving)>(base + MovingAt),
        reinterpret_cast<decltype(Turning::turn)>(base + TurnAt),
    };
    const auto call_instead = [base](u64 from, const u8* to) {
        Writer call{base + from};
        call.Jump(to);
        base[from] = 0xe8; // a call as before
    };
    for (size_t i = 0; i < LevelAt.size(); ++i) {
        u8* const at = room + 0x100 + i * 0x80;
        code.at = at;
        code.Bytes(0x57, 0x56, 0x52, 0x48, 0x83, 0xec, 0x10); // push rdi, rsi, rdx; sub rsp, 16
        code.Bytes(0xc5, 0xfa, 0x11, 0x04, 0x24);             // vmovss [rsp], xmm0
        code.Bytes(0x49, 0x89, 0xf9);                         // mov r9, rdi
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
        call_instead(LevelAt[i], at);
    }

    u8* const damping = room + 0x200;
    code.at = damping;
    code.Bytes(0x57, 0x56, 0x52, 0x48, 0x83, 0xec, 0x10); // push rdi, rsi, rdx; sub rsp, 16
    code.Bytes(0xc5, 0xfa, 0x11, 0x04, 0x24);             // vmovss [rsp], xmm0
    code.Bytes(0x4c, 0x89, 0xe7);                         // mov rdi, r12
    code.Bytes(0x48, 0x89, 0xd6);                         // mov rsi, rdx
    code.Bytes(0x48, 0x8d, 0x95, 0x10, 0xff, 0xff, 0xff); // lea rdx, [rbp-f0]
    code.Bytes(0x48, 0xb8);                               // mov rax, Damping
    code.Address(reinterpret_cast<u64>(&Damping));
    code.Bytes(0xff, 0xd0);                               // call rax
    code.Bytes(0xc5, 0xfa, 0x10, 0x04, 0x24);             // vmovss xmm0, [rsp]
    code.Bytes(0x48, 0x83, 0xc4, 0x10, 0x5a, 0x5e, 0x5f); // add rsp, 16; pop rdx, rsi, rdi
    code.Jump(base + ApplyTorqueAt);
    call_instead(DampingAt, damping);

    u8* const limit = room + 0x280;
    code.at = limit;
    code.Bytes(0x48, 0x83, 0xec, 0x08); // sub rsp, 8
    code.Jump(base + ValueAt);
    code.at[-5] = 0xe8;                 // call valueOf
    code.Bytes(0x48, 0x89, 0xc7);       // mov rdi, rax
    code.Bytes(0x4c, 0x89, 0xe6);       // mov rsi, r12
    code.Bytes(0x49, 0x8d, 0x56, 0x08); // lea rdx, [r14+8]
    code.Bytes(0x48, 0xb8);             // mov rax, Limit
    code.Address(reinterpret_cast<u64>(&Limit));
    code.Bytes(0xff, 0xd0);                   // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0xc3); // add rsp, 8; ret
    for (const u64 from : LimitAt) {
        call_instead(from, limit);
    }

    if (std::memcmp(base + SteerAt[0], SteerCode[0].data(), SteerCode[0].size()) != 0 ||
        std::memcmp(base + SteerAt[1], SteerCode[1].data(), SteerCode[1].size()) != 0) {
        hooks.tell("The X-wing cannot aim faster in this version", SteerAt[0]);
        aim_faster = 1.0f;
        return true;
    }
    u8* const steer = room + 0x480;
    code.at = steer;
    code.Bytes(0x50, 0x48, 0xb8); // push rax; mov rax, aim_faster
    code.Address(reinterpret_cast<u64>(&aim_faster));
    code.Bytes(0xc4, 0xe2, 0x79, 0x18, 0x08); // vbroadcastss xmm1, [rax]
    code.Bytes(0xc5, 0xf0, 0x59, 0x0a);       // vmulps xmm1, xmm1, [rdx]
    code.Bytes(0xc5, 0xf8, 0x11, 0x0a);       // vmovups [rdx], xmm1
    code.Bytes(0x58);                         // pop rax
    code.Jump(base + ApplyTorqueAt);
    for (const u64 from : SteerAt) {
        call_instead(from, steer);
    }
    return true;
}

} // namespace Core::BattlefrontFlight
