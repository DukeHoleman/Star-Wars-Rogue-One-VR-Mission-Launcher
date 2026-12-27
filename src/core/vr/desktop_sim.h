#pragma once
#include <algorithm>
#include <atomic>
#include <mutex>
#include <chrono>
#include <cmath>
namespace DesktopSim01 {
struct Pose { float yaw{}, pitch{}, x{}, y{}, z{}; };
inline std::mutex guard;
inline Pose current;
using Clock04 = std::chrono::steady_clock;
inline bool returning04=false;
inline Clock04::time_point release04;
inline float yaw04{}, pitch04{};
// On the monitor the sticks turn the head while there is no ship to fly, and it stays where it was
// turned: menus for a headset are used by looking at things.
inline std::atomic_bool sticks_look{false};
inline std::atomic_bool flying{false};
inline bool looking() { return sticks_look && !flying; }
inline void ease04(Clock04::time_point now) {
    if (!returning04) return;
    float t = std::chrono::duration<float>(now-release04).count();
    if (t <= 0.25f) return;
    t = std::clamp((t-0.25f)/.65f,0.f,1.f);
    const float weight = 1.f-t*t*(3.f-2.f*t);
    current.yaw = yaw04*weight;
    current.pitch = pitch04*weight;
    if(t>=1.f) returning04=false;
}
// In flight the head turns a little to the side the player steers to, and looks up a little when he
// steers up or down. With the stick nearly all the way over it goes about twice as far. It comes
// back when he lets go.
constexpr float LeanYaw = .314f, LeanPitch = .477f;     // 18 and 27 degrees, if it went on evenly
constexpr float LeanMore = 1.5f;                        // and all the way over: 27 and 41
constexpr float LeanFrom = .75f, LeanTo = .95f;         // where it gets there
constexpr float LeanTime = .3f;                         // seconds, twice over: starts and ends softly
// The title tilts the view by itself, some 12 degrees against the way the nose goes: less of ours is
// needed to look up as far when it goes down, or the cockpit is out of sight.
constexpr float LeanNoseDown = .368f;
inline std::atomic<float> lean_share{0.f};              // 1: as above, 0: not at all
struct Lean { float yaw{}, pitch{}; };
inline Lean lean_wanted, lean_half, lean;
inline Clock04::time_point lean_moved{};
inline float stick_y{};
inline float back_is_up = 1.f; // below 0: the player has turned up and down around
/// How fast the ship really turns up, 1: as fast as it can. Tells which way is up on the stick.
inline void shipTurns(float up) {
    std::lock_guard lock(guard);
    if (std::isfinite(up) && std::abs(stick_y) > .4f && std::abs(up) > .03f)
        back_is_up += ((stick_y * up > 0.f ? 1.f : -1.f) - back_is_up) * .04f;
}
/// The stick that steers, x to the right and y back, -1 to 1.
inline void steer(float x, float y) {
    const auto much = [](float v) {
        constexpr float Middle = .06f;
        const float size = std::min(std::abs(v), 1.f);
        return size <= Middle ? 0.f : std::copysign((size - Middle) / (1.f - Middle), v);
    };
    // (Both together: a stick all the way over to a corner is not all the way over in either.)
    const float t = std::clamp((std::hypot(x, y) - LeanFrom) / (LeanTo - LeanFrom), 0.f, 1.f);
    const float more = 1.f + (LeanMore - 1.f) * t * t * (3.f - 2.f * t);
    std::lock_guard lock(guard);
    stick_y = much(y);
    const bool nose_down = stick_y * back_is_up < 0.f;
    lean_wanted = {-much(x) * LeanYaw * more,
                   std::abs(stick_y) * LeanPitch * more * (nose_down ? LeanNoseDown : 1.f)};
}
inline void leanOn(Clock04::time_point now) {
    const float dt = std::clamp(std::chrono::duration<float>(now - lean_moved).count(), 0.f, .1f);
    lean_moved = now;
    const float share = flying ? lean_share.load() : 0.f;
    const float part = -std::expm1(-dt / LeanTime);
    lean_half.yaw += (lean_wanted.yaw * share - lean_half.yaw) * part;
    lean_half.pitch += (lean_wanted.pitch * share - lean_half.pitch) * part;
    lean.yaw += (lean_half.yaw - lean.yaw) * part;
    lean.pitch += (lean_half.pitch - lean.pitch) * part;
}
inline Pose read() {
    std::lock_guard lock(guard);
    const auto now = Clock04::now();
    ease04(now);
    leanOn(now);
    Pose pose = current;
    pose.yaw += lean.yaw;
    pose.pitch = std::clamp(pose.pitch + lean.pitch, -1.48f, 1.48f);
    return pose;
}
inline void update(bool reset, float dx, float dy, float dt, int turn, int tilt,
                   int side, int rise, int depth) {
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    if (reset || dx || dy || turn || tilt) returning04=false;
    auto& p = current;
    if (reset) { p = {}; return; }
    dt = std::clamp(dt, 0.f, .05f);
    p.yaw += dt * 1.6f * turn - dx * .004f;
    p.pitch = std::clamp(p.pitch + dt * 1.4f * tilt - dy * .004f, -1.48f, 1.48f);
    auto move = [dt](float v, int dir) { return std::clamp(v + dt*.35f*dir, -.45f, .45f); };
    p.x = move(p.x,side);
    p.y = move(p.y,rise);
    p.z = move(p.z,depth);
}
}

namespace DesktopSim01 {
struct Swipe { bool active{}; float x{},y{}; };
inline Swipe swipe;
inline void stopSwipe(bool reset = false) {
    std::lock_guard lock(guard);
    if (reset) { current = {}; returning04=false; }
    else if (swipe.active && !looking()) {
        release04=Clock04::now();
        yaw04=std::remainder(current.yaw,6.283185307f);
        pitch04=current.pitch;
        returning04=true;
    }
    swipe = {};
}
inline void touch(bool down, bool up, float x, float y) {
    if (up) { stopSwipe(); return; }
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    returning04=false;
    if (down || !swipe.active) { swipe = {true,x,y}; return; }
    // SDL normalizes the two axes separately. A DS4 surface is about 2:1.
    const float dx = x - swipe.x, dy = y - swipe.y;
    swipe = {true,x,y};
    current.yaw -= dx * 3.14159265f;
    current.pitch = std::clamp(current.pitch - dy * 1.57079633f,-1.48f,1.48f);
}
}

namespace DesktopSim01 {
inline void returnToFront(float wait) {
    release04 = Clock04::now() + std::chrono::microseconds(static_cast<int>((wait - .25f) * 1e6f));
    yaw04 = std::remainder(current.yaw, 6.283185307f);
    pitch04 = current.pitch;
    returning04 = true;
}
/// The mouse turns the head, by radians to the right and down.
inline void lookBy(float right, float down) {
    if (!looking() || (right == 0.f && down == 0.f)) return;
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    returning04 = false;
    current.yaw = std::remainder(current.yaw - right, 6.283185307f);
    current.pitch = std::clamp(current.pitch - down, -1.48f, 1.48f);
}
/// The ship moves: from now on the sticks are for flying, and the head faces the front.
inline void startFlying() {
    if (flying.exchange(true) || !sticks_look) return;
    std::lock_guard lock(guard);
    swipe = {};
    returnToFront(0.f);
}
struct Place { float x{}, y{}, z{}; };
inline Place last_place, settled_place;
inline bool place_known = false;
inline int still_frames = 0;
/// Where the title's camera is, once for each frame. A choice in the menu takes it to another place,
/// made to be seen facing the front there. (Returns whether it did.)
inline bool camera(float x, float y, float z) {
    if (!looking()) return false;
    std::lock_guard lock(guard);
    const auto away = [](const Place& a, const Place& b) {
        return std::sqrt((a.x-b.x)*(a.x-b.x) + (a.y-b.y)*(a.y-b.y) + (a.z-b.z)*(a.z-b.z));
    };
    const Place now{x, y, z};
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    if (!place_known) {
        place_known = true;
        last_place = settled_place = now;
        return false;
    }
    const float step = away(now, last_place);
    last_place = now;
    still_frames = step < .002f ? still_frames + 1 : 0;
    // There at once, or after a ride. (The keys move the head too, but not as far.)
    const bool there = step > .3f || (still_frames >= 5 && away(now, settled_place) > 1.f);
    if (!there) return false;
    settled_place = now;
    current.yaw = current.pitch = 0.f;
    swipe = {};
    returning04 = false;
    return true;
}
/// Back in the menu, or in another one.
inline void stopFlying() {
    flying = false;
    if (!sticks_look) return;
    std::lock_guard lock(guard);
    current = {};
    swipe = {};
    returning04 = false;
    lean_half = lean = lean_wanted = {};
    place_known = false;
}
/// How far a stick is over, -1 to 1, to what it does: nothing around the middle, slow beside it.
inline float shaped(float x) {
    constexpr float Middle = .12f;
    const float size = std::min(std::abs(x), 1.f);
    if (size <= Middle) return 0.f;
    return std::copysign(std::pow((size - Middle) / (1.f - Middle), 1.6f), x);
}
/// x to the right, y down. "front" is a button that faces the front again.
inline void look(float x, float y, bool front, float dt) {
    static bool held = false;
    const bool pressed = front && !held;
    held = front;
    if (!looking()) return;
    x = shaped(x);
    y = shaped(y);
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    if (pressed) { returnToFront(0.f); return; }
    if (x == 0.f && y == 0.f) return;
    returning04 = false;
    dt = std::clamp(dt, 0.f, .05f);
    current.yaw = std::remainder(current.yaw - x * 2.f * dt, 6.283185307f);
    current.pitch = std::clamp(current.pitch - y * 1.4f * dt, -1.48f, 1.48f);
}
}
