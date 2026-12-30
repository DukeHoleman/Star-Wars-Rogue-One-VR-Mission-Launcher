// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "common/types.h"
#include "core/battlefront_flight.h"
#include "core/battlefront_switches.h"
#include "core/vr/desktop_sim.h"
#include "core/vr/display_grid.h"
#include "core/vr/flat_view.h"
#include "input/flight_stick.h"
#include "input/keyboard_mouse.h"
#include "video_core/renderer_vulkan/monitor_view.h"

/// The launcher's options, as they are on the pages of BattlefrontMenu. They are the same ones:
/// what is chosen here is written where the launcher keeps it. Some take effect at once, the others
/// the next time the title is started.
namespace Core::BattlefrontOptions {
namespace MonitorView = Vulkan::MonitorView;

struct Choice {
    std::string_view words;
    std::string_view saved;
};
enum class File : u8 {
    Launcher, // launcher.ini. Another launcher has none of these.
    Controls, // flightstick.ini in the user folder
};
struct Option {
    std::string_view name;
    std::string_view about;
    File file;
    std::string_view key;
    /// At most 8. Two that begin with "Off" are a switch.
    std::array<Choice, 8> choices;
    size_t usual;
    /// Takes effect at once
    bool now;
    /// Another launcher has a box to tick for it, which decides at every start.
    bool ticked;

    size_t Count() const {
        return std::ranges::count_if(choices, [](const Choice& one) { return !one.words.empty(); });
    }
    bool Switch() const {
        return choices[0].words == "Off" && Count() == 2;
    }
};

enum : size_t {
    NoDeadZone,
    MouseSpeed,
    MouseReversed,
    Roll,
    RollSpeed,
    ControlDelay,
    HeadTilt,
    ScreenRate,
    WindowSize,
    Fullscreen,
    HeadMoves,
    EyeSize,
    BothEyes,
    HeadsetWindow,
    // The gamepad. These four are for the title's right x, right y, left y and left x.
    PadAimX,
    PadAimY,
    PadEnergy,
    PadRoll,
    PadLevel,
    PadTarget,
    Count,
};

inline constexpr std::array<Choice, 8> OffOn{{{"Off", "0"}, {"On", "1"}}};
/// The gamepad's stick axes: SDL's number of each times two, and one more if it is turned around
inline constexpr std::array<Choice, 8> PadAxes{{{"Left Stick X", "LX+"},
                                                {"Left Stick X Reversed", "LX-"},
                                                {"Left Stick Y", "LY+"},
                                                {"Left Stick Y Reversed", "LY-"},
                                                {"Right Stick X", "RX+"},
                                                {"Right Stick X Reversed", "RX-"},
                                                {"Right Stick Y", "RY+"},
                                                {"Right Stick Y Reversed", "RY-"}}};
inline constexpr std::string_view PadAbout =
    "Which stick of the controller does this. What it did before changes places with it. To invert "
    "up and down it is better to use the game's own setting: the cockpit's stick moves right then.";

// (The same as in launcher/Launcher.cs and launcher/Stick.cs.)
inline constexpr std::array<Option, Count> All{{
    {"No Dead Zone",
     "The controller's sticks work right from the middle. Turn this off if the ship turns by "
     "itself.",
     File::Controls, "gamepad_no_dead_zone", OffOn, 0, true, true},
    {"Mouse Speed",
     "How far the ship turns when you move the mouse.",
     File::Controls,
     "mouse_speed",
     {{{"25%", "25"},
       {"50%", "50"},
       {"75%", "75"},
       {"100%", "100"},
       {"125%", "125"},
       {"150%", "150"},
       {"200%", "200"},
       {"300%", "300"}}},
     3,
     true,
     false},
    {"Invert Mouse", "Turns up and down around when you steer with the mouse.", File::Controls,
     "mouse_reverse", OffOn, 0, true, false},
    {"Roll",
     "Roll the X-wing with the left stick, by twisting a flight stick, or with A and D. In VR it "
     "can make you feel sick.",
     File::Controls, "roll", OffOn, 0, true, true},
    {"Roll Speed",
     "How fast the X-wing rolls when Roll is on. How you aim stays the same.",
     File::Launcher,
     "roll_speed",
     {{{"Normal", "100"},
       {"+5%", "105"},
       {"+10%", "110"},
       {"+15%", "115"},
       {"+20%", "120"},
       {"+25%", "125"}}},
     0,
     true,
     true},
    {"Control Delay",
     "The original shows the world 0.1 seconds late. If ships jump or stutter, go back a step. "
     "Used "
     "the next time you start the game.",
     File::Launcher,
     "delay",
     {{{"Original", "10"}, {"Short", "5"}, {"Shortest", "3"}}},
     1,
     false,
     true},
    {"Head Tilt",
     "On the desktop, your head turns and tips a little to where you steer. Does nothing in a "
     "headset.",
     File::Controls, "head_tilt", OffOn, 0, true, true},
    {"Frame Rate",
     "When you play on the desktop. Your monitor has to refresh at least that often. If the game "
     "does not keep up, a lower one looks better.",
     File::Launcher,
     "fps_monitor",
     {{{"60 FPS", ""},
       {"90 FPS", "90"},
       {"120 FPS", "120"},
       {"144 FPS", "144"},
       {"165 FPS", "165"}}},
     0,
     true,
     true},
    {"Window Size",
     "How large the window is when you play on the desktop without fullscreen. One that is too "
     "large "
     "for your monitor is made to fit. The resolution of the game itself is set in the launcher.",
     File::Launcher,
     "window_size",
     {{{"1280x720", "1280x720"},
       {"1600x900", "1600x900"},
       {"1920x1080", "1920x1080"},
       {"2560x1440", "2560x1440"},
       {"3200x1800", "3200x1800"},
       {"3840x2160", "3840x2160"}}},
     0,
     true,
     false},
    {"Fullscreen",
     "When you play on the desktop. The same as F11.",
     File::Launcher,
     "fullscreen",
     {{{"Off", "off"}, {"On", "on"}}},
     0,
     true,
     false},
    {"Head Movement",
     "The original pushes your head around in the cockpit as the ship turns. Turn this off and "
     "your "
     "head stays where it is.",
     File::Launcher,
     "head",
     {{{"Off", "0"}, {"On", "100"}}},
     0,
     true,
     true},
    {"VR Resolution",
     "The size of the picture for each eye. 960x1080 is as on the PS4. Used the next time you "
     "start "
     "the game.",
     File::Launcher,
     "resolution",
     {{{"960x1080", "1.0"},
       {"1152x1296", "1.2"},
       {"1344x1512", "1.4"},
       {"1440x1620", "1.5"},
       {"1632x1836", "1.7"},
       {"1920x2160", "2.0"},
       {"2400x2700", "2.5"},
       {"2880x3240", "3.0"}}},
     0,
     false,
     true},
    {"Desktop Window Render",
     "What the window on your desktop shows while you play in the headset: one ordinary picture, "
     "or "
     "both eyes. The same as F8.",
     File::Launcher,
     "vr_window_eyes",
     {{{"One Eye", "1"}, {"Both Eyes", "2"}}},
     0,
     true,
     false},
    {"Window",
     "The window on your desktop while you play in the headset. The same as F11.",
     File::Launcher,
     "vr_window",
     {{{"Windowed", "window"}, {"Fullscreen", "full"}}},
     0,
     true,
     false},
    {"Aim Left/Right", PadAbout, File::Controls, "pad_right_x", PadAxes, 4, true, false},
    {"Aim Up/Down", PadAbout, File::Controls, "pad_right_y", PadAxes, 6, true, false},
    {"Energy", PadAbout, File::Controls, "pad_left_y", PadAxes, 2, true, false},
    {"Roll", PadAbout, File::Controls, "pad_left_x", PadAxes, 0, true, false},
    {"Auto Level",
     "The button that keeps the X-wing level when Roll is on. Hold it for a second to turn it on, "
     "press it to turn it off.",
     File::Controls,
     "pad_level",
     {{{"R3", "r3"},
       {"L3", "l3"},
       {"Square", "square"},
       {"D-Pad Up", "up"},
       {"D-Pad Down", "down"},
       {"D-Pad Left", "left"},
       {"D-Pad Right", "right"}}},
     0,
     true,
     false},
    {"Targeting",
     "The button for the targeting computer in the cockpit.",
     File::Controls,
     "pad_target",
     {{{"D-Pad Up", "up"},
       {"D-Pad Down", "down"},
       {"D-Pad Left", "left"},
       {"D-Pad Right", "right"},
       {"L3", "l3"},
       {"R3", "r3"},
       {"Square", "square"},
       {"None", "none"}}},
     0,
     true,
     false},
}};

// ---- What the player presses to choose ---------------------------------------------------------

namespace Fs = Input::FlightStick;
namespace Km = Input::KeyboardMouse;

/// A button or axis of the flight stick, or a key, for something. On a page these come after the
/// options, and have two choices: what it is now, and to wait for another.
struct Bind {
    enum class Of : u8 { Axis, Button, Key };
    std::string_view name;
    std::string_view about;
    Of of;
    size_t which; // Fs::Pad or Km::Do
    bool up{};    // for an axis: the player is asked to move it where the title's stick is lowest
};
inline constexpr std::string_view ButtonAbout =
    "Press right, let go, then press the button on your flight stick. What had it before gets the "
    "one this has now.";
inline constexpr std::string_view KeyAbout = "Press right, then press the key or mouse button you "
                                             "want. What had it before gets the one this "
                                             "has now. ESC leaves it as it is.";

inline constexpr std::array<Bind, 33> Binds{{
    {"Aim Left/Right",
     "Press right, let go, then push the stick all the way to the RIGHT. Push it the other way to "
     "reverse it.",
     Bind::Of::Axis, static_cast<size_t>(Fs::Pad::RightX)},
    {"Aim Up/Down",
     "Press right, let go, then PULL the stick all the way toward you. To invert it, use the "
     "game's "
     "own setting: the cockpit's stick moves right then.",
     Bind::Of::Axis, static_cast<size_t>(Fs::Pad::RightY)},
    {"Energy", "Put the throttle in its middle and press right. Then push it all the way FORWARD.",
     Bind::Of::Axis, static_cast<size_t>(Fs::Pad::LeftY), true},
    {"Roll",
     "Press right, let go, then twist the stick or push the rocker all the way to the RIGHT. Roll "
     "has to be on under GAMEPLAY.",
     Bind::Of::Axis, static_cast<size_t>(Fs::Pad::LeftX)},
    {"Fire", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::R2)},
    {"Soft Lock (Hold)", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::L2)},
    {"Shield", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::L1)},
    {"Missile", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::R1)},
    {"Boost", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::Triangle)},
    {"Auto Level (Hold)", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::R3)},
    {"Targeting", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::Up)},
    {"Select", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::Cross)},
    {"Back", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::Circle)},
    {"Options Menu", ButtonAbout, Bind::Of::Button, static_cast<size_t>(Fs::Pad::Options)},
    {"Energy: Faster", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Faster)},
    {"Energy: Slower", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Slower)},
    {"Roll Left", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::RollLeft)},
    {"Roll Right", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::RollRight)},
    {"Free Look (Hold)", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Look)},
    {"Fire", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Fire)},
    {"Soft Lock (Hold)", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Lock)},
    {"Shield", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Shield)},
    {"Missile", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Missile)},
    {"Boost", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Boost)},
    {"Auto Level (Hold)", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Level)},
    {"Targeting", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Targeting)},
    {"Select", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Select)},
    {"Back", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Back)},
    {"Options Menu", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Options)},
    {"Up", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Up)},
    {"Down", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Down)},
    {"Left", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Left)},
    {"Right", KeyAbout, Bind::Of::Key, static_cast<size_t>(Km::Do::Right)},
}};
/// Both together: the options first
inline constexpr size_t Lines = Count + Binds.size();
inline constexpr size_t StickLine = Count;    // the first of the flight stick's
inline constexpr size_t KeyLine = Count + 14; // and of the keyboard's
static_assert(Binds[KeyLine - Count - 1].of == Bind::Of::Button &&
              Binds[KeyLine - Count].of == Bind::Of::Key);

// ---- Where they are kept ----------------------------------------------------------------------

/// Empty if the title was started by another launcher
inline std::filesystem::path launcher_file;
inline std::filesystem::path controls_file;

inline const std::filesystem::path& PathOf(File file) {
    return file == File::Launcher ? launcher_file : controls_file;
}

/// The title is shown on the monitor alone, without a headset.
inline bool desktop{};

/// Whether it does something now: some are for the headset, or for the monitor.
inline bool Live(size_t which) {
    return which == HeadMoves || which == BothEyes || which == HeadsetWindow   ? !desktop
           : which == Fullscreen || which == WindowSize || which == ScreenRate ? desktop
                                                                               : All[which].now;
}

/// Whether there is something to choose: not if it only counts at the next start and nobody would
/// know of it then.
inline bool There(size_t which) {
    if (which >= Count) {
        return Binds[which - Count].of == Bind::Of::Key || Fs::bound.chosen;
    }
    return Live(which) || !PathOf(All[which].file).empty();
}

/// Whether what is chosen counts the next time too
inline bool Keeps(size_t which) {
    const Option& option = All[which];
    return !PathOf(option.file).empty() && !(option.ticked && BattlefrontSwitches::ticked.found);
}

inline std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, {}};
}

/// Where the value of a key is in such a file, and how long. Not found: npos
inline std::pair<size_t, size_t> FindKey(std::string_view text, std::string_view key) {
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string_view line = text.substr(at, end - at);
        if (line.size() > key.size() && line.starts_with(key) && line[key.size()] == '=') {
            size_t size = line.size() - key.size() - 1;
            while (size > 0 && line[key.size() + size] == '\r') {
                --size;
            }
            return {at + key.size() + 1, size};
        }
        at = end + 1;
    }
    return {std::string_view::npos, 0};
}

/// Changes one line of such a file. Everything else in it stays as it is.
inline bool Save(const std::filesystem::path& path, std::string_view key, std::string_view value) {
    std::error_code error;
    const bool existed = std::filesystem::exists(path, error);
    std::string text = ReadAll(path);
    if (existed && text.empty() && std::filesystem::file_size(path, error) != 0) {
        return false; // it could not be read: better not to lose what is in it
    }
    if (const auto [at, size] = FindKey(text, key); at != std::string_view::npos) {
        text.replace(at, size, value);
    } else {
        if (!text.empty() && text.back() != '\n') {
            text += "\r\n";
        }
        text.append(key).append("=").append(value).append("\r\n");
    }
    // The new file takes the old one's place only when it is complete.
    std::filesystem::path fresh = path;
    fresh += ".new";
    {
        std::ofstream out{fresh, std::ios::binary | std::ios::trunc};
        out << text;
        out.flush();
        if (!out) {
            return false;
        }
    }
    std::filesystem::rename(fresh, path, error);
    if (error) {
        std::filesystem::remove(fresh, error);
        return false;
    }
    return true;
}

// ---- What is chosen ---------------------------------------------------------------------------

inline size_t IndexOf(size_t which, std::string_view saved) {
    const Option& option = All[which];
    for (size_t i = 0; i < option.Count(); ++i) {
        if (option.choices[i].saved == saved) {
            return i;
        }
    }
    return option.usual;
}

/// For a number that may lie between those that can be chosen
inline size_t Nearest(size_t which, float value) {
    const Option& option = All[which];
    size_t best = 0;
    float least = 1.0e9f;
    for (size_t i = 0; i < option.Count(); ++i) {
        const std::string_view saved = option.choices[i].saved;
        const int number = saved.empty() ? 60 : std::atoi(saved.data()); // (only for frame rates)
        const float off = std::abs(static_cast<float>(number) - value);
        if (off < least) {
            least = off;
            best = i;
        }
    }
    return best;
}

/// How far the cockpit tips instead when the ship no longer moves the head, in times the original
inline constexpr float TipsInstead = 1.25f;

/// What the file for it has
inline size_t Kept(size_t which) {
    const std::string text = ReadAll(PathOf(All[which].file));
    const auto [at, size] = FindKey(text, All[which].key);
    return at == std::string_view::npos ? All[which].usual
                                        : IndexOf(which, std::string_view{text}.substr(at, size));
}

/// Which of the gamepad's axes the title gets for each of ours
inline constexpr std::array<u8, 4> PadWanted{2, 3, 1, 0};
/// The gamepad's buttons in the file, as SDL counts them
inline constexpr std::array<std::pair<std::string_view, u8>, 8> PadButtons{{{"square", 2},
                                                                            {"l3", 7},
                                                                            {"r3", 8},
                                                                            {"up", 11},
                                                                            {"down", 12},
                                                                            {"left", 13},
                                                                            {"right", 14},
                                                                            {"none", 255}}};

/// What there is now
inline size_t Now(size_t which) {
    using namespace BattlefrontFlight;
    if (!Live(which)) {
        return Kept(which);
    }
    switch (which) {
    case NoDeadZone:
        return Input::FlightStick::gamepad_exact ? 1 : 0;
    case MouseSpeed:
        return Nearest(which, Input::KeyboardMouse::player.Chosen().speed * 100.0f);
    case MouseReversed:
        return Input::KeyboardMouse::player.Chosen().reversed ? 1 : 0;
    case Roll:
        return hooks.roll ? 1 : 0;
    case RollSpeed:
        return Nearest(which, roll_faster * 100.0f);
    case HeadTilt:
        return DesktopSim01::lean_wanted ? 1 : 0;
    case HeadMoves:
        return head_moves > 0.5f ? 1 : 0;
    case WindowSize:
        // (The player may have dragged it to any size.)
        return Nearest(which, static_cast<float>(MonitorView::window_width));
    case ScreenRate:
        return Nearest(which, static_cast<float>(DisplayGrid::FrameRate()));
    case BothEyes:
        return MonitorView::both_eyes ? 1 : 0;
    case HeadsetWindow:
    case Fullscreen:
        return MonitorView::fullscreen ? 1 : 0;
    case PadAimX:
    case PadAimY:
    case PadEnergy:
    case PadRoll:
        for (size_t i = 0; i < Fs::gamepad_axes.size(); ++i) {
            if (const u8 gets = Fs::gamepad_axes[i]; (gets & 3) == PadWanted[which - PadAimX]) {
                return i * 2 + ((gets & Fs::TurnedAround) != 0 ? 1 : 0);
            }
        }
        return All[which].usual;
    case PadLevel:
    case PadTarget: {
        const u8 number = which == PadLevel ? Fs::gamepad_level : Fs::gamepad_targeting;
        const auto button =
            std::ranges::find(PadButtons, number, &std::pair<std::string_view, u8>::second);
        return button != PadButtons.end() ? IndexOf(which, button->first) : All[which].usual;
    }
    default:
        return Kept(which);
    }
}

/// Has it do what it does at once
inline void Apply(size_t which, size_t index) {
    using namespace BattlefrontFlight;
    if (!Live(which)) {
        return;
    }
    const auto number = static_cast<float>(std::atoi(All[which].choices[index].saved.data()));
    auto mouse = Input::KeyboardMouse::player.Chosen();
    switch (which) {
    case NoDeadZone:
        Input::FlightStick::ChooseGamepadExact(index != 0);
        break;
    case MouseSpeed:
        mouse.speed = number / 100.0f;
        Input::KeyboardMouse::player.Choose(mouse);
        break;
    case MouseReversed:
        mouse.reversed = index != 0;
        Input::KeyboardMouse::player.Choose(mouse);
        break;
    case Roll:
        hooks.roll = index != 0;
        break;
    case RollSpeed:
        roll_faster = number / 100.0f;
        break;
    case HeadTilt:
        DesktopSim01::lean_wanted = index != 0;
        break;
    case HeadMoves:
        head_moves = number / 100.0f;
        HeadTips(index != 0 ? 1.0f : TipsInstead);
        break;
    case WindowSize:
        if (unsigned width = 0, height = 0;
            Vr::ParseSize(All[which].choices[index].saved.data(), width, height) &&
            MonitorView::choose_window_size != nullptr) {
            MonitorView::choose_window_size(static_cast<int>(width), static_cast<int>(height));
        }
        break;
    case ScreenRate:
        DisplayGrid::ChooseFrameRate(number == 0.0f ? 60 : static_cast<int>(number));
        break;
    case BothEyes:
        MonitorView::both_eyes = index != 0;
        break;
    case HeadsetWindow:
    case Fullscreen:
        if (MonitorView::choose_fullscreen != nullptr) {
            MonitorView::choose_fullscreen(index != 0);
        }
        break;
    case PadAimX:
    case PadAimY:
    case PadEnergy:
    case PadRoll: {
        // The one that had this axis gets the other, and stays turned around or not.
        const u8 gets = PadWanted[which - PadAimX];
        const size_t to = index / 2;
        const size_t from = Now(which) / 2;
        Fs::gamepad_axes[from] = Fs::gamepad_axes[to].load();
        Fs::gamepad_axes[to] = gets | (index % 2 != 0 ? Fs::TurnedAround : 0);
        break;
    }
    case PadLevel:
    case PadTarget: {
        constexpr u8 None = 255;
        const u8 number = std::ranges::find(PadButtons, All[which].choices[index].saved,
                                            &std::pair<std::string_view, u8>::first)
                              ->second;
        auto& mine = which == PadLevel ? Fs::gamepad_level : Fs::gamepad_targeting;
        auto& other = which == PadLevel ? Fs::gamepad_targeting : Fs::gamepad_level;
        if (other == number) {
            // (Auto Level always has one.)
            const u8 was = mine;
            other = was != None ? was : number == 8 ? u8{7} : u8{8};
        }
        mine = number;
        break;
    }
    default:
        break;
    }
}

/// The player has chosen. False if it could not be kept for the next time.
inline bool Choose(size_t which, size_t index) {
    const Option& option = All[which];
    Apply(which, index);
    if (which >= PadAimX) {
        // Others may have changed as well, and the four sticks only count together.
        bool kept = !controls_file.empty();
        for (size_t i = PadAimX; kept && i < Count; ++i) {
            kept = Save(controls_file, All[i].key, All[i].choices[Now(i)].saved);
        }
        return kept;
    }
    return !Keeps(which) || Save(PathOf(option.file), option.key, option.choices[index].saved);
}

/// The launcher knows nothing of these.
inline void Begin() {
    if (desktop && !launcher_file.empty() &&
        FindKey(ReadAll(launcher_file), All[WindowSize].key).first != std::string_view::npos) {
        Apply(WindowSize, Kept(WindowSize));
    }
    if (!desktop && !launcher_file.empty()) {
        Apply(BothEyes, Kept(BothEyes));
        Apply(HeadsetWindow, Kept(HeadsetWindow));
    }
}

// ---- Pressing something else --------------------------------------------------------------------

inline void StopBinding() {
    Fs::catcher.Stop();
    Km::catcher.Stop();
}

/// The player is to press what he wants for this line now.
inline void StartBinding(size_t line) {
    const Bind& bind = Binds[line - Count];
    StopBinding();
    if (bind.of == Bind::Of::Key) {
        Km::catcher.Begin();
    } else {
        Fs::catcher.Begin(bind.of == Bind::Of::Axis, bind.up);
    }
}

enum class Binding : u8 { Waits, Done, NotKept, GivenUp };

/// Whether he has. Then it already does what it is for, and what had it before has the old one.
inline Binding TakeBinding(size_t line) {
    const Bind& bind = Binds[line - Count];
    bool kept = !controls_file.empty();
    const auto save = [&](std::string_view key, std::string_view value) {
        kept = kept && Save(controls_file, key, value);
    };
    if (bind.of == Bind::Of::Key) {
        const Km::Key key = Km::catcher.Take();
        if (key == 0) {
            return Binding::Waits;
        }
        if (key == Km::Catcher::Escape) {
            return Binding::GivenUp;
        }
        const Km::Bindings before = Km::Bound();
        Km::Bindings all = before;
        for (Km::Key& one : all) {
            if (one == key) {
                one = before[bind.which];
            }
        }
        all[bind.which] = key;
        Km::Bind(all);
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i] != before[i]) {
                std::array<char, 8> hex{};
                std::snprintf(hex.data(), hex.size(), "%02x", static_cast<unsigned>(all[i]));
                save("key_" + std::string{Km::Keys[i].first}, hex.data());
            }
        }
        return kept ? Binding::Done : Binding::NotKept;
    }
    const Fs::Source source = Fs::catcher.Take();
    if (source.kind == Fs::Source::Kind::None) {
        return Binding::Waits;
    }
    const auto same = [&](const Fs::Source& one) {
        return one.kind == source.kind && one.number == source.number;
    };
    const auto before = Fs::bound.All();
    auto all = before;
    for (size_t i = 0; i < all.size(); ++i) {
        // (An axis may also press a button. That stays.)
        if (same(all[i]) && (bind.of == Bind::Of::Button || i < Fs::PadAxes)) {
            all[i] = before[bind.which];
        }
    }
    all[bind.which] = source;
    Fs::bound.Set(all);
    for (size_t i = 0; i < all.size(); ++i) {
        if (Fs::TextOf(all[i]) != Fs::TextOf(before[i])) {
            save(Fs::PadNames[i], Fs::TextOf(all[i]));
        }
    }
    return kept ? Binding::Done : Binding::NotKept;
}

// ---- The lines ----------------------------------------------------------------------------------

inline std::string_view NameOf(size_t line) {
    return line < Count ? All[line].name : Binds[line - Count].name;
}
inline std::string_view AboutOf(size_t line) {
    return line < Count ? All[line].about : Binds[line - Count].about;
}
inline size_t ChoicesOf(size_t line) {
    return line < Count ? All[line].Count() : 2;
}
inline bool IsSwitch(size_t line) {
    return line < Count && All[line].Switch();
}
inline size_t UsualOf(size_t line) {
    return line < Count ? All[line].usual : 0;
}
inline size_t IsNow(size_t line) {
    return line < Count ? Now(line) : 0;
}
inline std::string WordsOf(size_t line, size_t choice) {
    if (line < Count) {
        return std::string{All[line].choices[choice].words};
    }
    const Bind& bind = Binds[line - Count];
    if (choice != 0) {
        return bind.of == Bind::Of::Key    ? "PRESS A KEY"
               : bind.of == Bind::Of::Axis ? "MOVE IT NOW"
                                           : "PRESS IT NOW";
    }
    if (bind.of != Bind::Of::Key) {
        return Fs::WordsOf(Fs::bound.All()[bind.which]);
    }
    const std::string words = Km::WordsOf(Km::Bound()[bind.which]);
    return words.empty() ? "Nothing" : words;
}

} // namespace Core::BattlefrontOptions
