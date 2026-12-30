// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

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
    RollStick,
    RollInvert,
    RollSpeed,
    AimSpeed,
    ControlDelay,
    HeadTilt,
    ScreenRate,
    WindowSize,
    Fullscreen,
    HeadMoves,
    EyeSize,
    BothEyes,
    HeadsetWindow,
    Count,
};

inline constexpr std::array<Choice, 8> OffOn{{{"Off", "0"}, {"On", "1"}}};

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
    {"Roll Stick",
     "Which stick of the controller rolls when you move it left and right. The other one aims left "
     "and right.",
     File::Controls,
     "pad_left_x",
     {{{"Left", "LX+"}, {"Right", "RX+"}}},
     0,
     true,
     false},
    {"Invert Roll",
     "Rolls the other way around, with a controller, a flight stick or the keyboard. If you also "
     "reversed Roll in the launcher's controls, the two cancel each other out.",
     File::Controls, "roll_invert", OffOn, 0, true, false},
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
    {"Aim Speed",
     "How fast the X-wing turns to where you aim. How it rolls stays the same. In a headset, "
     "turning "
     "faster can make you feel sick.",
     File::Launcher,
     "aim_speed",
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
}};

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

/// Which of the gamepad's stick axes does something for the title: both by SDL's number
inline size_t AxisFor(u8 does) {
    const auto& axes = Input::FlightStick::gamepad_axes;
    for (size_t i = 0; i < axes.size(); ++i) {
        if ((axes[i] & 3) == does) {
            return i;
        }
    }
    return does;
}
constexpr u8 LeftX = 0;
constexpr u8 RightX = 2;

/// They only count in the file if all four are there.
inline bool SaveAxes() {
    constexpr std::array<std::string_view, 4> keys{"pad_left_x", "pad_left_y", "pad_right_x",
                                                   "pad_right_y"};
    constexpr std::array<std::string_view, 4> names{"LX", "LY", "RX", "RY"};
    bool kept = !controls_file.empty();
    for (u8 does = 0; kept && does < keys.size(); ++does) {
        const size_t axis = AxisFor(does);
        const bool turned =
            (Input::FlightStick::gamepad_axes[axis] & Input::FlightStick::TurnedAround) != 0;
        kept = Save(controls_file, keys[does], std::string{names[axis]} + (turned ? "-" : "+"));
    }
    return kept;
}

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
    case RollStick:
        return AxisFor(LeftX) == RightX ? 1 : 0;
    case RollInvert:
        return roll_inverted ? 1 : 0;
    case RollSpeed:
        return Nearest(which, roll_faster * 100.0f);
    case AimSpeed:
        return Nearest(which, aim_faster * 100.0f);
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
    case RollStick: {
        // What the other stick did sideways changes places with it, turned around or not as it was.
        auto& axes = Input::FlightStick::gamepad_axes;
        const size_t from = AxisFor(LeftX);
        const size_t to = index != 0 ? RightX : LeftX;
        const u8 rolls = axes[from];
        axes[from] = axes[to].load();
        axes[to] = rolls;
        break;
    }
    case RollInvert:
        roll_inverted = index != 0;
        break;
    case RollSpeed:
        roll_faster = number / 100.0f;
        break;
    case AimSpeed:
        aim_faster = number / 100.0f;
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
    default:
        break;
    }
}

/// The player has chosen. False if it could not be kept for the next time.
inline bool Choose(size_t which, size_t index) {
    const Option& option = All[which];
    Apply(which, index);
    if (which == RollStick) {
        return SaveAxes();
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

} // namespace Core::BattlefrontOptions
