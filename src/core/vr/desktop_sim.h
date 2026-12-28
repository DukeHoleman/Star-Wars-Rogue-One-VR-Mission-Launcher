#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <chrono>
#include <cmath>
#include <utility>
namespace DesktopSim01 {
struct Pose { float yaw{}, pitch{}, x{}, y{}, z{}; };
inline std::mutex guard;
inline Pose current;
using Clock04 = std::chrono::steady_clock;
inline bool returning04=false;
inline Clock04::time_point release04;
inline float yaw04{}, pitch04{}, takes04{.65f};
// On the monitor the sticks turn the head while there is no ship to fly, and it stays where it was
// turned: menus for a headset are used by looking at things.
inline std::atomic_bool sticks_look{false};
inline std::atomic_bool flying{false};
// The title's pause menu is a place of its own. In the hangar and in the middle of a flight it is
// the same one, and there the player looks around as in the hangar.
inline std::atomic_bool in_menu{false};
// Whether keyboard and mouse were used last. Only then is something chosen by looking at it, and is
// the view held between two places; with a controller or a flight stick the menus are the title's own.
inline std::atomic_bool by_mouse{false};
// The same in a headset. There the player's own head does it, in the pause menu as in the hangar.
inline std::atomic_bool headset_mouse{false};
inline bool looking() { return sticks_look && (!flying || in_menu); }
inline bool steering() { return flying && !in_menu; }
// Between two places the title lets the picture go dark. In the middle of that the player is turned
// to the front, and until there is something to see again nothing he does moves his head.
constexpr auto DarkAtMost = std::chrono::seconds(6);
constexpr auto LightAgain = std::chrono::milliseconds(800); // of the 2.8 seconds that it takes
constexpr auto DarkSoon = std::chrono::milliseconds(500);   // after a pause menu, until it is dark
constexpr auto BlackSoon = std::chrono::milliseconds(80);   // before one: black at once, for some 400
inline std::atomic_bool dark{false}, turn_due{false};
inline std::atomic<Clock04::rep> dark_from{0}, light_from{0}, due_from{0};
inline bool within(const std::atomic<Clock04::rep>& from, Clock04::duration time) {
    const auto then = Clock04::duration(from.load());
    return then.count() != 0 && Clock04::now().time_since_epoch() - then < time;
}
inline Clock04::rep rightNow() { return Clock04::now().time_since_epoch().count(); }
inline bool turnWaits() {
    return turn_due && within(due_from, in_menu ? Clock04::duration(BlackSoon) : DarkSoon);
}
/// Whether the player's head is not his own at the moment.
inline bool locked() {
    return sticks_look && by_mouse && ((dark && within(dark_from, DarkAtMost)) || within(light_from, LightAgain) ||
                           turnWaits());
}
inline Clock04::time_point view_moved{};
inline float to_yaw04 = 0.f, to_pitch04 = 0.f; // where it goes: the front, or something to choose
inline void ease04(Clock04::time_point now) {
    if (!returning04) return;
    float t = std::chrono::duration<float>(now-release04).count();
    if (t <= 0.25f) return;
    t = std::clamp((t-0.25f)/takes04,0.f,1.f);
    const float weight = 1.f-t*t*(3.f-2.f*t);
    current.yaw = to_yaw04 + (yaw04-to_yaw04)*weight;
    current.pitch = to_pitch04 + (pitch04-to_pitch04)*weight;
    if(t>=1.f) returning04=false;
}
// In flight the head turns a little to the side the player steers to, and looks up a little when he
// pulls the nose up. Small moves to the side hardly turn it; with the stick nearly all the way over
// it goes furthest. It comes back when he lets go. What counts is where he has steered for a while: quick moves to one side and
// the other, or up and down, are no reason to throw the head about.
constexpr float LeanYaw = .314f, LeanPitch = .186f;     // 18 and 11 degrees, if it went on evenly
constexpr float LeanMore = 1.5f;                        // and all the way over: 27 and 16
constexpr float LeanFrom = .75f, LeanTo = .95f;         // where it gets there
constexpr float LeanSteady = .45f;                      // seconds, over which the stick is evened out
constexpr float LeanTime = .3f;                         // seconds more: starts and ends softly
constexpr float LeanFastest = .66f;                     // 38 degrees a second, whatever happens
constexpr float LeanSmall = .75f;                       // to the side, less than this turns it less
// The title tilts the view by itself, some 12 degrees against the way the nose goes: that is enough
// to look up when it goes down.
inline std::atomic<float> lean_share{0.f};              // 1: as above, 0: not at all
inline std::atomic_bool lean_wanted{true};              // the player can switch it off
struct Lean { float yaw{}, pitch{}; };
struct Stick { float x{}, y{}; };
inline Stick stick_now, stick_steady;
inline Lean lean;
inline Clock04::time_point lean_moved{};
inline float back_is_up = 1.f; // below 0: the player has turned up and down around
/// How fast the ship really turns up, 1: as fast as it can. Tells which way is up on the stick.
inline void shipTurns(float up) {
    std::lock_guard lock(guard);
    if (std::isfinite(up) && std::abs(stick_now.y) > .4f && std::abs(up) > .03f)
        back_is_up += ((stick_now.y * up > 0.f ? 1.f : -1.f) - back_is_up) * .04f;
}
/// The stick that steers, x to the right and y back, -1 to 1.
inline void steer(float x, float y) {
    const auto much = [](float v) {
        constexpr float Middle = .06f;
        const float size = std::min(std::abs(v), 1.f);
        return size <= Middle ? 0.f : std::copysign((size - Middle) / (1.f - Middle), v);
    };
    std::lock_guard lock(guard);
    stick_now = {much(x), much(y)};
}
inline Lean leanFor(Stick stick) {
    // (Both together: a stick all the way over to a corner is not all the way over in either.)
    const float t = std::clamp((std::hypot(stick.x, stick.y) - LeanFrom) / (LeanTo - LeanFrom), 0.f, 1.f);
    const float more = 1.f + (LeanMore - 1.f) * t * t * (3.f - 2.f * t);
    const bool nose_down = stick.y * back_is_up < 0.f;
    const float side = std::min(std::abs(stick.x) / LeanSmall, 1.f);
    return {-stick.x * LeanYaw * more * side * side,
            nose_down ? 0.f : std::abs(stick.y) * LeanPitch * more};
}
inline void leanOn(Clock04::time_point now) {
    const float dt = std::clamp(std::chrono::duration<float>(now - lean_moved).count(), 0.f, .1f);
    lean_moved = now;
    const Stick stick = steering() && !locked() ? stick_now : Stick{};
    const float even = -std::expm1(-dt / LeanSteady);
    stick_steady.x += (stick.x - stick_steady.x) * even;
    stick_steady.y += (stick.y - stick_steady.y) * even;
    const Lean wanted = leanFor(stick_steady);
    const float share = flying && lean_wanted ? lean_share.load() : 0.f;
    const float part = -std::expm1(-dt / LeanTime);
    const float most = LeanFastest * std::max(share, 1.f) * dt;
    lean.yaw += std::clamp((wanted.yaw * share - lean.yaw) * part, -most, most);
    lean.pitch += std::clamp((wanted.pitch * share - lean.pitch) * part, -most, most);
}
/// Straight ahead, in the pause menu as everywhere
inline void faceFront() {
    current = {};
    returning04 = false;
    lean = {};
    stick_steady = {};
    turn_due = false;
}
inline Pose read() {
    std::lock_guard lock(guard);
    const auto now = Clock04::now();
    if (turn_due && !turnWaits() && (in_menu || !dark)) {
        faceFront();
        if (in_menu) light_from = rightNow();
    }
    ease04(now);
    leanOn(now);
    static Pose last{};
    if (current.yaw != last.yaw || current.pitch != last.pitch) view_moved = now;
    last = current;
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
        takes04=.65f;
        returning04=true;
    }
    swipe = {};
}
inline void touch(bool down, bool up, float x, float y) {
    if (up) { stopSwipe(); return; }
    if (locked()) return;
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
inline void returnToFront(float wait, float takes = .65f) {
    takes04 = takes;
    release04 = Clock04::now() + std::chrono::microseconds(static_cast<int>((wait - .25f) * 1e6f));
    yaw04 = std::remainder(current.yaw, 6.283185307f);
    pitch04 = current.pitch;
    to_yaw04 = to_pitch04 = 0.f;
    returning04 = true;
}
// What there is to choose in the hangar: at each of its places two or three things, which are looked
// at. The title says which of them count (option) and how far to the side of what the player looks at
// they are (optionAt).
struct Option {
    bool on{}, known{};
    float yaw{}, pitch{}, within{5.f};
    float right{}, up{}, front{1.f}, distance{2.f}; // from the head that the title knows
    std::atomic<Clock04::rep> seen{0};
};
inline std::array<Option, 8> options{};
inline void option(size_t which, bool on) {
    std::lock_guard lock(guard);
    options[which].on = on;
}
/// By radians to the left and up. True if it was not known where it is.
inline bool optionAt(size_t which, float left, float up, float within_degrees, const std::array<float, 3>& there,
                     float distance) {
    std::lock_guard lock(guard);
    auto& o = options[which];
    o.right = there[0];
    o.up = there[1];
    o.front = there[2];
    o.distance = distance;
    o.within = within_degrees;
    o.seen = rightNow();
    if (!sticks_look || flying || in_menu || turn_due || dark) return false;
    // What the title sees is a little behind: it counts once the head has been still for a moment.
    const bool still = Clock04::now() - view_moved > std::chrono::milliseconds(200);
    if (!o.on || (!still && (o.known || within(light_from, std::chrono::milliseconds(400))))) return false;
    o.yaw = std::remainder(current.yaw + left, 6.283185307f);
    o.pitch = std::clamp(current.pitch + up, -1.48f, 1.48f);
    return !std::exchange(o.known, true);
}
/// To the next thing on the right (1) or left (-1), with a controller or a flight stick. It ends at
/// the last one, and the sticks look around as before.
inline bool turnTo(int side) {
    if (!sticks_look || by_mouse || flying || in_menu || turn_due ||
        (dark && within(dark_from, DarkAtMost))) return false;
    std::lock_guard lock(guard);
    ease04(Clock04::now());
    const float from = returning04 ? to_yaw04 : std::remainder(current.yaw, 6.283185307f);
    const Option* next = nullptr;
    for (const auto& o : options) {
        const float away = (from - o.yaw) * side;
        if (o.on && o.known && away > .035f && (!next || away < (from - next->yaw) * side)) next = &o;
    }
    if (!next) return false;
    current.yaw = std::remainder(current.yaw, 6.283185307f);
    yaw04 = current.yaw;
    pitch04 = current.pitch;
    to_yaw04 = next->yaw;
    to_pitch04 = next->pitch;
    takes04 = std::clamp(.3f + .2f * std::hypot(to_yaw04 - yaw04, to_pitch04 - pitch04), .35f, .8f);
    release04 = Clock04::now() - std::chrono::milliseconds(250);
    returning04 = true;
    swipe = {};
    return true;
}
/// The mouse turns the head, by radians to the right and down.
inline void turnBy(float right, float down) {
    ease04(Clock04::now());
    returning04 = false;
    current.yaw = std::remainder(current.yaw - right, 6.283185307f);
    current.pitch = std::clamp(current.pitch - down, -1.48f, 1.48f);
}
inline void lookBy(float right, float down) {
    if (!looking() || locked() || (right == 0.f && down == 0.f)) return;
    std::lock_guard lock(guard);
    turnBy(right, down);
}
/// The same in flight, for as long as a key is held. Once it is let go of, the head is soon back.
inline void lookAround(bool held, float right, float down) {
    static bool before = false;
    const bool was = std::exchange(before, held);
    if (!steering() || locked() || (!held && !was)) return;
    std::lock_guard lock(guard);
    if (!held) { returnToFront(0.f, .3f); return; }
    if (!was) { ease04(Clock04::now()); returning04 = false; }
    if (right == 0.f && down == 0.f) return;
    turnBy(right, down);
    current.yaw = std::clamp(current.yaw, -2.6f, 2.6f); // no owl
}
/// The ship moves: from now on the sticks are for flying, and the head faces the front.
inline void startFlying() {
    if (flying.exchange(true) || !sticks_look) return;
    in_menu = false;
    std::lock_guard lock(guard);
    swipe = {};
    returnToFront(0.f);
}
struct Place { float x{}, y{}, z{}; };
// Where the title's pause menu is looked at from, and its panel: a piece of an upright cylinder that
// is hollow on the player's side. This is its middle, half of its size, and its height in units of
// the title's screens. The way to the settings has one that is further away and wider.
constexpr Place MenuEye{24.040052f, -14.f, 3571.435547f};
constexpr Place MenuPanel{23.978886f, -13.897532f, 3567.46582f};
constexpr float PlatesZ = 3567.334473f, PlatesWide = 1.25f;
constexpr float PanelUnits = 1080.f;
constexpr float PanelRound = 5.571f, PanelAngle = .637f, PanelHigh = 1.931f;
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
/// The title puts up its pause menu, or takes it away.
inline void pauseMenu(bool there) {
    if (!sticks_look || in_menu.exchange(there) == there) return;
    std::lock_guard lock(guard);
    swipe = {};
    if (!dark && within(light_from, std::chrono::milliseconds(300))) {
        faceFront(); // just now it was
        return;
    }
    // He looks where he looks until it is dark.
    ease04(Clock04::now());
    current.yaw += lean.yaw;
    current.pitch = std::clamp(current.pitch + lean.pitch, -1.48f, 1.48f);
    returning04 = false;
    lean = {};
    stick_now = stick_steady = {};
    due_from = rightNow();
    turn_due = true;
}
/// The title begins to make the picture dark, or to show it again.
inline void fade(bool out) {
    std::lock_guard lock(guard);
    if (dark.exchange(out) == out) return;
    if (out) {
        dark_from = rightNow();
        return;
    }
    light_from = rightNow();
    if (!sticks_look) return;
    // Darkest now
    faceFront();
    swipe = {};
    for (auto& o : options) o.known = false; // from another place, or another way in
}
/// Back in the menu, or in another one.
inline void stopFlying() {
    flying = false;
    in_menu = false;
    if (!sticks_look) return;
    std::lock_guard lock(guard);
    current = {};
    swipe = {};
    returning04 = false;
    lean = {};
    stick_now = stick_steady = {};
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
    if (!looking() || locked()) return;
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
/// In a headset, where the title's camera is and which way it looks, once for each frame.
inline Place gaze_from{}, gaze_way{0.f, 0.f, -1.f};
inline Clock04::time_point gaze_seen{};
inline void gaze(const Place& from, const Place& way) {
    std::lock_guard lock(guard);
    gaze_from = from;
    gaze_way = way;
    gaze_seen = Clock04::now();
}
inline std::pair<Place, Place> gazeNow() {
    std::lock_guard lock(guard);
    return {gaze_from, gaze_way};
}
inline Place lookWay() { // (held by who calls it)
    if (!sticks_look) return gaze_way;
    const float level = std::cos(current.pitch);
    return {-std::sin(current.yaw) * level, std::sin(current.pitch), -std::cos(current.yaw) * level};
}
// The wheel of the mouse, and in a headset the keys, go from one button of the menu to the next. What
// the player looks at is left alone then, until he looks somewhere else.
inline Place wheel_way{};
inline bool wheel_turned = false;
inline void wheelTurns(bool turns) {
    std::lock_guard lock(guard);
    wheel_turned = turns;
    if (turns) wheel_way = lookWay();
}
inline bool wheelHolds() {
    // 2 degrees with the mouse, 3.5 with a head, which is never quite still
    const float elsewhere = sticks_look ? .99939f : .99813f;
    std::lock_guard lock(guard);
    if (!wheel_turned) return false;
    const Place now = lookWay();
    if (now.x*wheel_way.x + now.y*wheel_way.y + now.z*wheel_way.z < elsewhere) wheel_turned = false;
    return wheel_turned;
}
/// Where on the pause menu's screen the player looks, in units from its left and top. False if there
/// is no menu, or it is not in front of him.
inline float menu_far = MenuEye.z - MenuPanel.z; // how far away that is, in metres
inline bool menuPoint(bool plates, float& x, float& y) {
    x = y = 0.f;
    const bool headset = headset_mouse;
    if (headset ? sticks_look || (dark && within(dark_from, DarkAtMost))
                : !in_menu || !sticks_look || locked()) return false;
    std::lock_guard lock(guard);
    if (headset && Clock04::now() - gaze_seen > std::chrono::milliseconds(200)) return false;
    const Place eye = headset ? gaze_from : MenuEye;
    const Place way = lookWay();
    const float wide = plates ? PlatesWide : 1.f;
    const float panel_z = plates ? PlatesZ : MenuPanel.z;
    // (The wider one is round as well once it is squeezed.)
    const float dx = way.x / wide, dy = way.y, dz = way.z;
    const float ex = (eye.x - MenuPanel.x) / wide, ez = eye.z - (panel_z + PanelRound);
    const float a = dx*dx + dz*dz, b = ex*dx + ez*dz, c = ex*ex + ez*ez - PanelRound*PanelRound;
    if (a < 1e-4f || c >= 0.f) return false;
    const float t = (-b + std::sqrt(b*b - a*c)) / a;
    const float right = std::atan2(ex + dx*t, -(ez + dz*t)) / PanelAngle;
    const float up = (eye.y + dy*t - MenuPanel.y) / PanelHigh;
    if (!(std::abs(right) < 1.3f && std::abs(up) < 1.5f)) return false;
    if (headset) menu_far = t;
    x = (right + 1.f) * 960.f * wide;
    y = (1.f - up) * PanelUnits * .5f;
    return true;
}
/// What the player looks at in the menu, or what is closest to that: whether he looks right at it,
/// where its middle is from there (in units, to the right and up) and how many degrees that is.
/// `wide`: the one thing in the hangar that is seen from further away.
struct Aim { bool beside{}, on{}; float x{}, y{}, degrees{}; bool wide{}; float distance{2.f}, alpha{1.f}; };
inline Aim aim_shown, aim_found;
inline float aim_away{};
inline Clock04::time_point aim_from{}, aim_seen{};
/// Each button of the menu, once a frame. `away`: how far its edge is, 0 if he looks at it.
inline void buttonAt(float x, float y, float away) {
    std::lock_guard lock(guard);
    const auto now = Clock04::now();
    // (They come one after the other, all of them within a frame, of which there may be 144.)
    if (now - aim_from > std::chrono::milliseconds(4)) {
        const bool just_now = now - aim_seen < std::chrono::milliseconds(50);
        aim_shown = just_now ? aim_found : Aim{};
        aim_found = {};
        aim_from = now;
    }
    aim_seen = now;
    if (aim_found.beside && away >= aim_away) return;
    aim_away = away;
    const float metres = std::hypot(x, y) * (PanelHigh * 2.f / PanelUnits);
    const float far_away = headset_mouse ? menu_far : MenuEye.z - MenuPanel.z;
    aim_found = {true, away <= 0.f, x, y,
                 std::atan2(metres, far_away) * 57.29578f, false, far_away};
    if (away <= 0.f || !aim_shown.beside) aim_shown = aim_found;
}
// The title's own reticle in the hangar is put where the player looked one or two pictures ago, and
// trembles in the middle of one that moves. So it is hidden and shown here, where nothing moves it.
inline std::atomic_bool title_aims{false}; // it would show its own now
inline Aim hangarAim() {
    if (!title_aims || flying || turn_due || (dark && within(dark_from, DarkAtMost)) ||
        within(light_from, LightAgain)) return {};
    std::lock_guard lock(guard);
    Aim aim{};
    for (const auto& o : options) {
        if (!o.on || !within(o.seen, std::chrono::milliseconds(300)) || (sticks_look && !o.known)) continue;
        float right = o.right, up = o.up, front = o.front; // in a headset, as the title has it
        if (sticks_look) {
            // Its direction as the player sees it now
            const float side = current.yaw - o.yaw, level = std::cos(o.pitch), high = std::sin(o.pitch);
            const float ahead = std::cos(side) * level;
            right = std::sin(side) * level;
            up = high * std::cos(current.pitch) - ahead * std::sin(current.pitch);
            front = ahead * std::cos(current.pitch) + high * std::sin(current.pitch);
        }
        const float degrees = std::atan2(std::hypot(right, up), front) * 57.29578f;
        if (aim.beside && degrees >= aim.degrees) continue;
        aim = {true, degrees <= o.within, right, up, degrees, o.within > 15.f, o.distance};
    }
    // It comes with the light.
    const auto light = Clock04::duration(light_from.load());
    if (light.count() != 0) {
        const float since = std::chrono::duration<float>(Clock04::now().time_since_epoch() - light - LightAgain).count();
        aim.alpha = std::clamp(since / 1.2f, 0.f, 1.f);
    }
    return aim;
}
inline Aim aimShown() {
    if (!in_menu) return hangarAim();
    std::lock_guard lock(guard);
    return in_menu && by_mouse && Clock04::now() - aim_seen < std::chrono::milliseconds(120) ? aim_shown : Aim{};
}
/// The same in a headset
inline Aim headsetAim() {
    if (headset_mouse) {
        std::lock_guard lock(guard);
        if (Clock04::now() - aim_seen < std::chrono::milliseconds(120)) return aim_shown;
    }
    return hangarAim();
}
}
