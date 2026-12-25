#pragma once
#include <algorithm>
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
inline Pose read() {
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    return current;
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
    else if (swipe.active) {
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
