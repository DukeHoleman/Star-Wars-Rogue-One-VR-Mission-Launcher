// SPDX-FileCopyrightText: Copyright 2024-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <utility>
#include <vector>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <cmrc/cmrc.hpp>
#include <stb_image.h>

#include "common/assert.h"
#include "common/elf_info.h"
#include "common/io_file.h"
#include "common/logging/formatter.h"
#include "common/scope_exit.h"
#include "core/battlefront_flight.h"
#include "core/debug_state.h"
#include "core/devtools/layer.h"
#include "core/emulator_settings.h"
#include "core/vr/desktop_sim.h"
#include "core/vr/vr_runtime.h"
#include "input/flight_stick.h"
#include "input/keyboard_mouse.h"
#include "input/pad_send.h"
#include "input/pad_source.h"
#include "input/scripted_input.h"
#include "core/libraries/kernel/time.h"
#include "core/libraries/pad/pad.h"
#include "core/libraries/system/userservice.h"
#include "core/user_settings.h"
#include "imgui/friends_layer.h"
#include "imgui/renderer/imgui_core.h"
#include "input/controller.h"
#include "input/input_handler.h"
#include "input/input_mouse.h"
#include "sdl_window.h"
#include "video_core/renderdoc.h"
#include "video_core/renderer_vulkan/monitor_view.h"

#ifdef __APPLE__
#include <SDL3/SDL_metal.h>
#endif
#include <core/emulator_settings.h>
#include "core/libraries/keyboard/keyboard.h"
#include "core/libraries/mouse/sdl_mouse.h"

CMRC_DECLARE(res);

namespace Frontend {

using namespace Libraries::Pad;

static OrbisPadButtonDataOffset SDLGamepadToOrbisButton(u8 button) {
    using OPBDO = OrbisPadButtonDataOffset;

    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        return OPBDO::Down;
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
        return OPBDO::Up;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        return OPBDO::Left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        return OPBDO::Right;
    case SDL_GAMEPAD_BUTTON_SOUTH:
        return OPBDO::Cross;
    case SDL_GAMEPAD_BUTTON_NORTH:
        return OPBDO::Triangle;
    case SDL_GAMEPAD_BUTTON_WEST:
        return OPBDO::Square;
    case SDL_GAMEPAD_BUTTON_EAST:
        return OPBDO::Circle;
    case SDL_GAMEPAD_BUTTON_START:
        return OPBDO::Options;
    case SDL_GAMEPAD_BUTTON_TOUCHPAD:
        return OPBDO::TouchPad;
    case SDL_GAMEPAD_BUTTON_BACK:
        return OPBDO::TouchPad;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        return OPBDO::L1;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        return OPBDO::R1;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
        return OPBDO::L3;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
        return OPBDO::R3;
    default:
        return OPBDO::None;
    }
}

static Uint32 SDLCALL PollController(void* userdata, SDL_TimerID timer_id, Uint32 interval) {
    auto* controller = reinterpret_cast<Input::GameController*>(userdata);
    controller->PollState();
    return interval;
}

namespace {
namespace Km = Input::KeyboardMouse;

double SteadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

bool ShownFlat() {
    return Core::Vr::Runtime::Instance().GetConfig().flat;
}

/// Keyboard and mouse play what is shown flat on the monitor. In a headset nobody sees them: there
/// they only do if the player chose them.
bool KeyboardMayPlay() {
    return ShownFlat() || Input::FlightStick::keyboard_chosen;
}

/// Whether there is a ship to steer, and not a menu
bool Steering() {
    return ShownFlat() ? DesktopSim01::steering()
                       : DesktopSim01::flying && !Core::BattlefrontFlight::paused;
}

/// Another size for the window, see MonitorView. (input_handler.h has the other events of ours.)
constexpr Uint32 WindowSizeEvent = SDL_EVENT_USER + 40;

/// The place of a key, whatever is printed on it, as KeyboardMouse has it
Km::Key KeyOf(SDL_Scancode key) {
    constexpr std::array<SDL_Scancode, 0x54> plain{
        SDL_SCANCODE_UNKNOWN,      SDL_SCANCODE_ESCAPE,       SDL_SCANCODE_1,
        SDL_SCANCODE_2,            SDL_SCANCODE_3,            SDL_SCANCODE_4,
        SDL_SCANCODE_5,            SDL_SCANCODE_6,            SDL_SCANCODE_7,
        SDL_SCANCODE_8,            SDL_SCANCODE_9,            SDL_SCANCODE_0,
        SDL_SCANCODE_MINUS,        SDL_SCANCODE_EQUALS,       SDL_SCANCODE_BACKSPACE,
        SDL_SCANCODE_TAB,          SDL_SCANCODE_Q,            SDL_SCANCODE_W,
        SDL_SCANCODE_E,            SDL_SCANCODE_R,            SDL_SCANCODE_T,
        SDL_SCANCODE_Y,            SDL_SCANCODE_U,            SDL_SCANCODE_I,
        SDL_SCANCODE_O,            SDL_SCANCODE_P,            SDL_SCANCODE_LEFTBRACKET,
        SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_RETURN,       SDL_SCANCODE_LCTRL,
        SDL_SCANCODE_A,            SDL_SCANCODE_S,            SDL_SCANCODE_D,
        SDL_SCANCODE_F,            SDL_SCANCODE_G,            SDL_SCANCODE_H,
        SDL_SCANCODE_J,            SDL_SCANCODE_K,            SDL_SCANCODE_L,
        SDL_SCANCODE_SEMICOLON,    SDL_SCANCODE_APOSTROPHE,   SDL_SCANCODE_GRAVE,
        SDL_SCANCODE_LSHIFT,       SDL_SCANCODE_BACKSLASH,    SDL_SCANCODE_Z,
        SDL_SCANCODE_X,            SDL_SCANCODE_C,            SDL_SCANCODE_V,
        SDL_SCANCODE_B,            SDL_SCANCODE_N,            SDL_SCANCODE_M,
        SDL_SCANCODE_COMMA,        SDL_SCANCODE_PERIOD,       SDL_SCANCODE_SLASH,
        SDL_SCANCODE_RSHIFT,       SDL_SCANCODE_KP_MULTIPLY,  SDL_SCANCODE_LALT,
        SDL_SCANCODE_SPACE,        SDL_SCANCODE_CAPSLOCK,     SDL_SCANCODE_F1,
        SDL_SCANCODE_F2,           SDL_SCANCODE_F3,           SDL_SCANCODE_F4,
        SDL_SCANCODE_F5,           SDL_SCANCODE_F6,           SDL_SCANCODE_F7,
        SDL_SCANCODE_F8,           SDL_SCANCODE_F9,           SDL_SCANCODE_F10,
        SDL_SCANCODE_NUMLOCKCLEAR, SDL_SCANCODE_SCROLLLOCK,   SDL_SCANCODE_KP_7,
        SDL_SCANCODE_KP_8,         SDL_SCANCODE_KP_9,         SDL_SCANCODE_KP_MINUS,
        SDL_SCANCODE_KP_4,         SDL_SCANCODE_KP_5,         SDL_SCANCODE_KP_6,
        SDL_SCANCODE_KP_PLUS,      SDL_SCANCODE_KP_1,         SDL_SCANCODE_KP_2,
        SDL_SCANCODE_KP_3,         SDL_SCANCODE_KP_0,         SDL_SCANCODE_KP_PERIOD};
    static_assert(plain[0x39] == SDL_SCANCODE_SPACE && plain[0x53] == SDL_SCANCODE_KP_PERIOD);
    for (size_t i = 1; i < plain.size(); ++i) {
        if (plain[i] == key) {
            return static_cast<Km::Key>(i);
        }
    }
    switch (key) {
    case SDL_SCANCODE_NONUSBACKSLASH:
        return 0x56;
    case SDL_SCANCODE_KP_ENTER:
        return 0xe01c;
    case SDL_SCANCODE_RCTRL:
        return 0xe01d;
    case SDL_SCANCODE_KP_DIVIDE:
        return 0xe035;
    case SDL_SCANCODE_RALT:
        return 0xe038;
    case SDL_SCANCODE_UP:
        return 0xe048;
    case SDL_SCANCODE_PAGEUP:
        return 0xe049;
    case SDL_SCANCODE_LEFT:
        return 0xe04b;
    case SDL_SCANCODE_RIGHT:
        return 0xe04d;
    case SDL_SCANCODE_DOWN:
        return 0xe050;
    case SDL_SCANCODE_PAGEDOWN:
        return 0xe051;
    case SDL_SCANCODE_DELETE:
        return 0xe053;
    default:
        return 0;
    }
}

std::optional<Km::Do> KeyDoes(SDL_Scancode key) {
    return Km::WhatDoes(KeyOf(key));
}

Km::Key KeyOfButton(u8 button) {
    // (SDL counts the middle one before the right one.)
    const int number = button == SDL_BUTTON_MIDDLE ? 3 : button == SDL_BUTTON_RIGHT ? 2 : button;
    return static_cast<Km::Key>(Km::MouseKey | number);
}

std::optional<Km::Do> ButtonDoes(u8 button) {
    // In a menu, whatever they do in flight, one selects and the other goes back.
    if (!Steering()) {
        if (button == SDL_BUTTON_LEFT) {
            return Km::Do::Select;
        }
        if (button == SDL_BUTTON_RIGHT) {
            return Km::Do::Back;
        }
    }
    return Km::WhatDoes(KeyOfButton(button));
}

/// What is let go of is what was pressed, even if it means something else by now.
void PlayerDoes(std::optional<Km::Do> what, Km::Key key, bool down) {
    static std::vector<std::pair<Km::Key, Km::Do>> held;
    std::erase_if(held, [&](const auto& one) {
        if (one.first == key) {
            Km::player.Press(one.second, false);
        }
        return one.first == key;
    });
    if (down && what) {
        if (*what == Km::Do::Targeting) {
            Input::FlightStick::targeting_key.Press();
            LOG_INFO(Input, "The key for the targeting computer");
        }
        held.emplace_back(key, *what);
        Km::player.Press(*what, true);
    }
}

/// Every few milliseconds, on a thread of SDL's own
Uint32 SDLCALL PlayKeyboardMouse(void* userdata, SDL_TimerID, Uint32 interval) {
    using namespace Input::FlightStick;
    auto* const controller = static_cast<Input::GameController*>(userdata);
    static PadState sent = AtRest();
    static double before = SteadySeconds();
    const double now = SteadySeconds();
    const float dt = static_cast<float>(now - std::exchange(before, now));
    if (Km::plays && stick_plays) {
        Km::plays = false; // the flight stick was used
    }
    const bool flat = ShownFlat();
    DesktopSim01::by_mouse = flat && Km::plays;
    DesktopSim01::headset_mouse = !flat && Km::plays;
    if (!Km::plays) {
        if (sent != AtRest()) {
            Km::player.LetGo();
            DesktopSim01::lookAround(false, 0.0f, 0.0f);
            auto_level.Button(AutoLevel::Source::Keyboard, false, now);
            Send(*controller, AtRest(), sent, false);
            sent = AtRest();
        }
        return interval;
    }
    if (controller->user_id == Libraries::UserService::ORBIS_USER_SERVICE_USER_ID_INVALID) {
        return interval; // nobody plays yet
    }
    const float ignored =
        std::min(static_cast<float>(dead_zone[0]), static_cast<float>(dead_zone[2]));
    const auto wheel = !Core::BattlefrontFlight::paused        ? Km::Wheeled::Nowhere
                       : Core::BattlefrontFlight::SideBySide() ? Km::Wheeled::Across
                                                               : Km::Wheeled::Down;
    Km::Played played = Km::player.Play(dt, Steering(), ignored, flat, wheel);
    if (DesktopSim01::locked() && !DesktopSim01::steering()) {
        played = {}; // the title goes from one place to another: nothing to choose
    }
    if (!played.look_around) {
        DesktopSim01::lookBy(played.look_x, played.look_y);
    }
    DesktopSim01::lookAround(played.look_around, played.look_x, played.look_y);
    if (!controller->ReadState().connected) {
        controller->ConnectController(nullptr);
    }
    Send(*controller, played.state, sent, false);
    sent = played.state;
    auto_level.Button(AutoLevel::Source::Keyboard, played.level, now);
    return interval;
}
} // namespace

static Uint32 SDLCALL PollControllerLightColour(void* userdata, SDL_TimerID timer_id,
                                                Uint32 interval) {
    auto* controller = reinterpret_cast<Input::GameController*>(userdata);
    controller->PollLightColour();
    return interval;
}

WindowSDL::WindowSDL(s32 width_, s32 height_, Input::GameControllers* controllers_,
                     std::string_view window_title)
    : width{width_}, height{height_}, controllers{*controllers_} {
    if (!SDL_SetHint(SDL_HINT_APP_NAME, "shadPS4")) {
        UNREACHABLE_MSG("Failed to set SDL window hint: {}", SDL_GetError());
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        UNREACHABLE_MSG("Failed to initialize SDL video subsystem: {}", SDL_GetError());
    }
    // On macOS, the future Intel compatibility environment does not include camera frameworks.
    // Just skip initializing it entirely, no point in splitting old vs new OS versions here.
#ifndef __APPLE__
    if (!SDL_Init(SDL_INIT_CAMERA)) {
        LOG_ERROR(Input, "Failed to initialize SDL camera subsystem: {}", SDL_GetError());
    }
#endif
    SDL_InitSubSystem(SDL_INIT_AUDIO);

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING,
                          std::string(window_title).c_str());
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height);
    SDL_SetNumberProperty(props, "flags", SDL_WINDOW_VULKAN);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    // Creating the window directly in fullscreen avoids a visible windowed -> fullscreen
    // transition on startup. SDL sizes the window to the display and keeps the requested
    // width/height as the windowed size to restore when leaving fullscreen.
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN,
                           EmulatorSettings.IsFullScreen());
    window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (window == nullptr) {
        UNREACHABLE_MSG("Failed to create window handle: {}", SDL_GetError());
    }

    SDL_SetWindowMinimumSize(window, 640, 360);

    bool error = false;
    const SDL_DisplayID displayIndex = SDL_GetDisplayForWindow(window);
    if (displayIndex == 0) {
        LOG_ERROR(Frontend, "Error getting display index: {}", SDL_GetError());
        error = true;
    }
    const SDL_DisplayMode* displayMode;
    if ((displayMode = SDL_GetCurrentDisplayMode(displayIndex)) == 0) {
        LOG_ERROR(Frontend, "Error getting display mode: {}", SDL_GetError());
        error = true;
    }
    if (!error) {
        SDL_SetWindowFullscreenMode(
            window, EmulatorSettings.GetFullScreenMode() == "Fullscreen" ? displayMode : NULL);
    }
    SDL_SetWindowFullscreen(window, EmulatorSettings.IsFullScreen());
    SDL_SyncWindow(window);
    // The window geometry is only final once the fullscreen transition has settled; refresh
    // the cached size so the first swapchain and the splashscreen use the real drawable size.
    SDL_GetWindowSizeInPixels(window, &width, &height);
    Vulkan::MonitorView::fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    // (A window belongs to the thread that made it, so that one is asked to do it.)
    Vulkan::MonitorView::choose_fullscreen = [](bool wanted) {
        if (Vulkan::MonitorView::fullscreen != wanted) {
            SDL_Event event{};
            event.type = SDL_EVENT_TOGGLE_FULLSCREEN;
            SDL_PushEvent(&event);
        }
    };

    Vulkan::MonitorView::choose_window_size = [](int wanted_width, int wanted_height) {
        SDL_Event event{};
        event.type = WindowSizeEvent;
        event.user.code = wanted_width << 16 | wanted_height;
        SDL_PushEvent(&event);
    };

    SDL_InitSubSystem(SDL_INIT_GAMEPAD);

#if defined(SDL_PLATFORM_WIN32)
    window_info.type = WindowSystemType::Windows;
    window_info.render_surface = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                        SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
#elif defined(SDL_PLATFORM_LINUX) || defined(__FreeBSD__)
    // SDL doesn't have a platform define for FreeBSD AAAAAAAAAA
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0) {
        window_info.type = WindowSystemType::X11;
        window_info.display_connection = SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
        window_info.render_surface = (void*)SDL_GetNumberProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    } else if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0) {
        window_info.type = WindowSystemType::Wayland;
        window_info.display_connection = SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
        window_info.render_surface = SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
    }
#elif defined(SDL_PLATFORM_MACOS)
    window_info.type = WindowSystemType::Metal;
    window_info.render_surface = SDL_Metal_GetLayer(SDL_Metal_CreateView(window));
#endif
    // input handler init-s
    Input::ControllerOutput::LinkJoystickAxes();
    Input::ParseInputConfig(std::string(Common::ElfInfo::Instance().GameSerial()));

    if (EmulatorSettings.IsBackgroundControllerInput()) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    }
}

WindowSDL::~WindowSDL() = default;

void WindowSDL::SetIcon(std::span<const u8> png_data) {
    if (png_data.empty()) {
        LOG_WARNING(Core, "No window icon data available, using default icon.");
        SetDefaultWindowIcon(window);
        return;
    }
    SetWindowIcon(window, std::vector<u8>(png_data.begin(), png_data.end()));
}

void WindowSDL::WaitEvent() {
    // Called on main thread
    SDL_Event event;

    if (!SDL_WaitEvent(&event)) {
        return;
    }

    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        event.key.scancode == SDL_SCANCODE_HOME && SDL_GetKeyboardFocus() == window) {
        auto& vr_runtime = Core::Vr::Runtime::Instance();
        vr_runtime.RequestRecenter();
        vr_runtime.ResetPadYaw();
    }
    if (Libraries::Mouse::PushSDLEvent(event) || Libraries::Keyboard::PushSDLEvent(event)) {
        return;
    }

    if (event.type == SDL_EVENT_GAMEPAD_REMOVED ||
        event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
        (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP && event.gtouchpad.finger == 0 &&
         event.gtouchpad.touchpad == 0 && controllers[0]->m_sdl_gamepad &&
         SDL_GetGamepadFromID(event.gtouchpad.which) == controllers[0]->m_sdl_gamepad)) {
        DesktopSim01::stopSwipe();
    }
    // The player chooses a key in the title's menu, see BattlefrontMenu.
    if (((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) &&
         Km::catcher.Pressed(event.key.scancode == SDL_SCANCODE_ESCAPE
                                 ? Km::Catcher::Escape
                                 : KeyOf(event.key.scancode))) ||
        (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
         Km::catcher.Pressed(KeyOfButton(event.button.button)))) {
        return;
    }
    if (OnKeyboardMousePlay(event)) {
        return;
    }
    if (ImGui::Core::ProcessEvent(&event)) {
        return;
    }
    if (KeyboardMayPlay() && !Km::plays && SDL_GetKeyboardFocus() == window) {
        // The first click or key takes over. (A click does nothing else: it may be a window that
        // was only brought to the front.)
        const auto key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                                 (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) == 0
                             ? KeyDoes(event.key.scancode)
                             : std::nullopt;
        if (key || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            TakeKeyboardMouse();
            if (key) {
                PlayerDoes(key, KeyOf(event.key.scancode), true);
            }
            return;
        }
    }

    switch (event.type) {
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        OnResize();
        break;
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_EXPOSED:
        is_shown = event.type == SDL_EVENT_WINDOW_EXPOSED;
        OnResize();
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_MOUSE_WHEEL_OFF:
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        OnKeyboardMouseInput(&event);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMOVED:
        controllers.TryOpenSDLControllers();
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        OnGamepadEvent(&event);
        break;
    case SDL_EVENT_QUIT:
        is_open = false;
        break;
    case SDL_EVENT_QUIT_DIALOG:
        Overlay::ToggleQuitWindow();
        break;
    case WindowSizeEvent: {
        // As large as wanted, or as fits on the monitor with the bar on top. If it fills the monitor
        // now, this is for when it no longer does.
        const float wanted_width = static_cast<float>(event.user.code >> 16);
        const float wanted_height = static_cast<float>(event.user.code & 0xffff);
        const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
        SDL_Rect room{};
        int top = 0, left = 0, bottom = 0, right = 0;
        SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
        float share = 1.0f;
        if (SDL_GetDisplayUsableBounds(display, &room) && room.w > 640 && room.h > 360) {
            share = std::min({1.0f, static_cast<float>(room.w - left - right) / wanted_width,
                              static_cast<float>(room.h - top - bottom) / wanted_height});
        }
        const int new_width = static_cast<int>(wanted_width * share);
        const int new_height = static_cast<int>(wanted_height * share);
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0) {
            SDL_RestoreWindow(window);
        }
        const bool done = SDL_SetWindowSize(window, new_width, new_height);
        const int middle = static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(display));
        SDL_SetWindowPosition(window, middle, middle);
        LOG_INFO(Frontend, "The window is to be {}x{}: {}", new_width, new_height,
                 done ? "done" : SDL_GetError());
        break;
    }
    case SDL_EVENT_TOGGLE_FULLSCREEN: {
        const bool fills = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
        const bool done = SDL_SetWindowFullscreen(window, !fills);
        LOG_INFO(Frontend, "The window is to be {}: {}", fills ? "a window" : "fullscreen",
                 done ? "done" : SDL_GetError());
        break;
    }
    case SDL_EVENT_TOGGLE_PAUSE:
        if (DebugState.IsGuestThreadsPaused()) {
            LOG_INFO(Frontend, "Game Resumed");
            DebugState.ResumeGuestThreads();
        } else {
            LOG_INFO(Frontend, "Game Paused");
            DebugState.PauseGuestThreads();
        }
        break;
    case SDL_EVENT_CHANGE_CONTROLLER:
        UNREACHABLE_MSG("todo");
        break;
    case SDL_EVENT_TOGGLE_SIMPLE_FPS:
        Overlay::ToggleSimpleFps();
        break;
    case SDL_EVENT_TOGGLE_FRIENDS:
        ImGui::Friends::Toggle();
        break;
    case SDL_EVENT_RELOAD_INPUTS:
        Input::ParseInputConfig(std::string(Common::ElfInfo::Instance().GameSerial()));
        break;
    case SDL_EVENT_MOUSE_TO_JOYSTICK:
        SDL_SetWindowRelativeMouseMode(this->GetSDLWindow(),
                                       Input::ToggleMouseModeTo(Input::MouseMode::Joystick));
        break;
    case SDL_EVENT_MOUSE_TO_GYRO:
        SDL_SetWindowRelativeMouseMode(this->GetSDLWindow(),
                                       Input::ToggleMouseModeTo(Input::MouseMode::Gyro));
        break;
    case SDL_EVENT_MOUSE_TO_TOUCHPAD:
        SDL_SetWindowRelativeMouseMode(this->GetSDLWindow(),
                                       Input::ToggleMouseModeTo(Input::MouseMode::Touchpad));
        SDL_SetWindowRelativeMouseMode(this->GetSDLWindow(), false);
        break;
    case SDL_EVENT_ADD_VIRTUAL_USER:
        for (int i = 0; i < 4; i++) {
            if (controllers[i]->user_id == -1) {
                auto u = UserManagement.GetUserByPlayerIndex(i + 1);
                if (!u) {
                    break;
                }
                controllers[i]->user_id = u->user_id;
                controllers[i]->ConnectController(controllers[i]->m_sdl_gamepad);
                UserManagement.LoginUser(u, i + 1);
                break;
            }
        }
        break;
    case SDL_EVENT_REMOVE_VIRTUAL_USER:
        LOG_INFO(Input, "Remove user");
        for (int i = 3; i >= 0; i--) {
            if (controllers[i]->user_id != -1) {
                UserManagement.LogoutUser(UserManagement.GetUserByID(controllers[i]->user_id));
                controllers[i]->DisconnectController();
                controllers[i]->user_id = -1;
                break;
            }
        }
        break;
    case SDL_EVENT_RDOC_CAPTURE:
        if (VideoCore::IsRenderDocLoaded()) {
            VideoCore::TriggerCapture();
        } else {
            VideoCore::RequestScreenshot(VideoCore::ScreenshotRequest::GameOnly);
        }
        break;
    case SDL_EVENT_SCREENSHOT_WITH_OVERLAYS:
        VideoCore::RequestScreenshot(VideoCore::ScreenshotRequest::WithOverlays);
        break;
    default:
        break;
    }
}

void WindowSDL::TakeKeyboardMouse() {
    if (const auto stick = Input::FlightStick::gamepad_used.load(); stick != nullptr) {
        stick(); // it waits until it is used again
    }
    Input::FirstPadSource().GamepadUsed(SteadySeconds());
    controllers[0]->SetHeadsetPlays(false);
    Km::player.LetGo();
    Km::plays = true;
    SDL_SetWindowRelativeMouseMode(window, true);
    LOG_INFO(Input, "Keyboard and mouse play");
}

/// Whether the event was for the game and is done with.
bool WindowSDL::OnKeyboardMousePlay(const SDL_Event& event) {
    if (!KeyboardMayPlay()) {
        return false;
    }
    if (Input::FlightStick::keyboard_begins && SDL_GetKeyboardFocus() == window) {
        Input::FlightStick::keyboard_begins = false;
        TakeKeyboardMouse();
    }
    static bool taken = false; // the mouse, as this thread last left it
    if (taken && !Km::plays) {
        SDL_SetWindowRelativeMouseMode(window, false);
    }
    taken = Km::plays;
    if (!taken) {
        return false;
    }
    switch (event.type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        Km::player.LetGo();
        return false;
    case SDL_EVENT_MOUSE_MOTION:
        Km::player.Move(event.motion.xrel, event.motion.yrel);
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        if (Core::BattlefrontFlight::paused && event.wheel.y != 0.0f) {
            DesktopSim01::wheelTurns(true);
            Km::player.Wheel(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y
                                                                             : event.wheel.y);
        }
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        PlayerDoes(ButtonDoes(event.button.button),
                   static_cast<Km::Key>(Km::MouseKey | event.button.button), event.button.down);
        return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        const auto key = event.key.scancode;
        if (event.key.down && (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_F3 ||
                               key == SDL_SCANCODE_END)) {
            // The mouse is wanted elsewhere. (F3 and End are for the emulator's own windows.)
            Km::plays = false;
            return key == SDL_SCANCODE_ESCAPE;
        }
        const auto what = KeyDoes(key);
        if (!event.key.down) {
            PlayerDoes(std::nullopt, KeyOf(key), false);
        }
        if (!what) {
            // The rest is the emulator's, but no letter is a button of the gamepad's now.
            return key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_0;
        }
        // With Alt it is not for the game, unless Alt itself is.
        if (event.key.down && (event.key.mod & SDL_KMOD_ALT) != 0 &&
            !KeyDoes(SDL_SCANCODE_LALT) && !KeyDoes(SDL_SCANCODE_RALT)) {
            return false;
        }
        if (event.key.down && !event.key.repeat) {
            if (DesktopSim01::headset_mouse && Core::BattlefrontFlight::paused &&
                Km::IsWay(*what)) {
                DesktopSim01::wheelTurns(true);
            }
            PlayerDoes(what, KeyOf(key), true);
        }
        return true;
    }
    default:
        return false;
    }
}

void WindowSDL::InitTimers() {
    for (int i = 0; i < 4; ++i) {
        SDL_AddTimer(4, &PollController, controllers[i]);
    }
    SDL_AddTimer(4, &PlayKeyboardMouse, controllers[0]);
    SDL_AddTimer(33, Input::MousePolling, (void*)controllers[0]);
}

void WindowSDL::RequestKeyboard() {
    if (keyboard_grab == 0) {
        SDL_RunOnMainThread(
            [](void* userdata) { SDL_StartTextInput(static_cast<SDL_Window*>(userdata)); }, window,
            true);
    }
    keyboard_grab++;
}

void WindowSDL::ReleaseKeyboard() {
    ASSERT(keyboard_grab > 0);
    keyboard_grab--;
    if (keyboard_grab == 0) {
        SDL_RunOnMainThread(
            [](void* userdata) { SDL_StopTextInput(static_cast<SDL_Window*>(userdata)); }, window,
            true);
    }
}

void WindowSDL::OnResize() {
    Vulkan::MonitorView::fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (int window_width = 0; !Vulkan::MonitorView::fullscreen &&
                              SDL_GetWindowSize(window, &window_width, nullptr) &&
                              window_width > 0) {
        Vulkan::MonitorView::window_width = window_width;
    }
    SDL_GetWindowSizeInPixels(window, &width, &height);
    ImGui::Core::OnResize();
}

Uint32 wheelOffCallback(void* og_event, Uint32 timer_id, Uint32 interval) {
    SDL_Event off_event = *(SDL_Event*)og_event;
    off_event.type = SDL_EVENT_MOUSE_WHEEL_OFF;
    SDL_PushEvent(&off_event);
    delete (SDL_Event*)og_event;
    return 0;
}

void WindowSDL::OnKeyboardMouseInput(const SDL_Event* event) {
    using Libraries::Pad::OrbisPadButtonDataOffset;

    // get the event's id, if it's keyup or keydown
    const bool input_down = event->type == SDL_EVENT_KEY_DOWN ||
                            event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                            event->type == SDL_EVENT_MOUSE_WHEEL;
    Input::InputEvent input_event = Input::InputBinding::GetInputEventFromSDLEvent(*event);

    // if it's a wheel event, make a timer that turns it off after a set time
    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        const SDL_Event* copy = new SDL_Event(*event);
        SDL_AddTimer(33, wheelOffCallback, (void*)copy);
    }

    // add/remove it from the list
    bool inputs_changed = Input::UpdatePressedKeys(input_event);

    // update bindings
    if (inputs_changed) {
        Input::ActivateOutputsFromInputs();
    }
}

void WindowSDL::OnGamepadEvent(const SDL_Event* event) {
    // The player may want the sticks to do each other's work. (A flight stick that passes for a
    // gamepad has a mapping of its own.)
    SDL_Event changed;
    if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const u32 flight_stick = Input::FlightStick::device_id.load();
        const auto which = event->gaxis.which;
        if (flight_stick == 0 || (static_cast<u32>(SDL_GetJoystickVendorForID(which)) << 16 |
                                  SDL_GetJoystickProductForID(which)) != flight_stick) {
            changed = *event;
            Input::FlightStick::GamepadAxis(changed.gaxis.axis, changed.gaxis.value);
            event = &changed;
        }
    }
    if ((event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
         event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) &&
        event->gbutton.button == Input::FlightStick::gamepad_level.load()) {
        Input::FlightStick::auto_level.Button(
            Input::FlightStick::AutoLevel::Source::Gamepad,
            event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN,
            std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
        event->gbutton.button == Input::FlightStick::gamepad_targeting.load()) {
        Input::FlightStick::targeting_key.Press();
        LOG_INFO(Input, "The key for the targeting computer");
    }
    bool input_down = event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
                      event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    Input::InputEvent input_event = Input::InputBinding::GetInputEventFromSDLEvent(*event);

    // In a headset, the first player's gamepad and the headset's own controllers take turns:
    // whichever was used last plays (see Input::PadSource). A button pressed, a stick or a
    // trigger pushed, the touchpad touched is the gamepad being used.
    {
        SDL_JoystickID which = 0;
        bool used = false;
        bool moved = false; // less will do to take over from a flight stick
        switch (event->type) {
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            which = event->gbutton.which;
            used = true;
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            which = event->gaxis.which;
            used = std::abs(static_cast<int>(event->gaxis.value)) > 16000;
            moved = std::abs(static_cast<int>(event->gaxis.value)) > 8000;
            break;
        case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
            which = event->gtouchpad.which;
            used = true;
            break;
        default:
            break;
        }
        auto* const first = controllers[0];
        if (const auto stick = Input::FlightStick::gamepad_used.load();
            stick != nullptr && (used || moved) && first->m_sdl_gamepad != nullptr &&
            SDL_GetGamepadFromID(which) == first->m_sdl_gamepad &&
            (static_cast<u32>(SDL_GetGamepadVendor(first->m_sdl_gamepad)) << 16 |
             SDL_GetGamepadProduct(first->m_sdl_gamepad)) !=
                Input::FlightStick::device_id.load()) {
            stick();
        }
        if (Km::plays && first->m_sdl_gamepad != nullptr &&
            SDL_GetGamepadFromID(which) == first->m_sdl_gamepad) {
            if (used) {
                Km::plays = false;
                LOG_INFO(Input, "The gamepad was used: it plays, and no longer the keyboard");
            } else if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
                return; // a stick at rest is never quite still
            }
        }
        if (used && first->m_sdl_gamepad != nullptr &&
            SDL_GetGamepadFromID(which) == first->m_sdl_gamepad) {
            const double now = std::chrono::duration<double>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count();
            if (Input::FirstPadSource().GamepadUsed(now)) {
                first->SetHeadsetPlays(false);
                LOG_INFO(Input, "Controller 1 was used: it plays again, and the headset's "
                                "controllers are left aside until they are used");
            }
        }
    }

    // The PS button is nothing a title ever sees. In a headset, pressed and let go, it resets
    // the view. Held, it has the D-pad move the place a controller that nothing locates is
    // held to be at (up, down, left, right; L1 nearer, R1 farther; two centimetres a press),
    // triangle switch between that place and the standard one, and square blow into the
    // microphone for as long as it is held. None of that reaches the title.
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        static bool held = false;
        static bool used = false;
        static u32 kept_back = 0;
        const bool down = event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const u8 button = event->gbutton.button;
        auto& runtime = Core::Vr::Runtime::Instance();
        if (button == SDL_GAMEPAD_BUTTON_GUIDE) {
            if (down) {
                held = true;
                used = false;
            } else {
                if (held && !used) {
                    if (controllers[0]->m_sdl_gamepad &&
                        SDL_GetGamepadFromID(event->gbutton.which) ==
                            controllers[0]->m_sdl_gamepad) {
                        DesktopSim01::stopSwipe(true);
                    }
                    runtime.NotePadButton(Core::Vr::Runtime::PadButton::Home, true);
                    runtime.NotePadButton(Core::Vr::Runtime::PadButton::Home, false);
                }
                held = false;
            }
        } else if (button < 32 && !down && (kept_back & (1u << button)) != 0) {
            // Let go of after it did something else than the title would have seen.
            kept_back &= ~(1u << button);
            if (button == SDL_GAMEPAD_BUTTON_WEST) {
                Input::SetBlowing(false);
            }
            return;
        } else if (held && down && button < 32) {
            static constexpr float Step = 0.02f;
            bool taken = true;
            switch (button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP:
                runtime.MoveOwnPadPlace({0.0f, Step, 0.0f});
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                runtime.MoveOwnPadPlace({0.0f, -Step, 0.0f});
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                runtime.MoveOwnPadPlace({-Step, 0.0f, 0.0f});
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                runtime.MoveOwnPadPlace({Step, 0.0f, 0.0f});
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                runtime.MoveOwnPadPlace({0.0f, 0.0f, Step});
                break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                runtime.MoveOwnPadPlace({0.0f, 0.0f, -Step});
                break;
            case SDL_GAMEPAD_BUTTON_NORTH:
                runtime.SwitchPadPlace();
                break;
            case SDL_GAMEPAD_BUTTON_WEST:
                Input::SetBlowing(true);
                break;
            default:
                taken = false;
                break;
            }
            if (taken) {
                used = true;
                kept_back |= 1u << button;
                return;
            }
        }
    }

    // the touchpad button shouldn't be rebound to anything else,
    // as it would break the entire touchpad handling
    // You can still bind other things to it though
    if (event->gbutton.button == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
        controllers[controllers.GetGamepadIndexFromJoystickId(event->gbutton.which)]->Button(
            OrbisPadButtonDataOffset::TouchPad, input_down);
        return;
    }

    u8 gamepad;

    switch (event->type) {
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        switch ((SDL_SensorType)event->gsensor.sensor) {
        case SDL_SENSOR_GYRO:
            gamepad = controllers.GetGamepadIndexFromJoystickId(event->gsensor.which);
            if (gamepad < 5) {
                controllers[gamepad]->UpdateGyro(event->gsensor.data);
            }
            if (gamepad == 0) {
                const float* gyro = event->gsensor.data;
                Core::Vr::Runtime::Instance().UpdatePadGyro({gyro[0], gyro[1], gyro[2]});
            }
            break;
        case SDL_SENSOR_ACCEL:
            gamepad = controllers.GetGamepadIndexFromJoystickId(event->gsensor.which);
            if (gamepad < 5) {
                controllers[gamepad]->UpdateAcceleration(event->gsensor.data);
            }
            if (gamepad == 0) {
                const float* accel = event->gsensor.data;
                Core::Vr::Runtime::Instance().UpdatePadAcceleration({accel[0], accel[1], accel[2]});
            }
            break;
        default:
            break;
        }
        return;
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
        if (event->gtouchpad.touchpad == 0 && event->gtouchpad.finger == 0 &&
            controllers[0]->m_sdl_gamepad &&
            SDL_GetGamepadFromID(event->gtouchpad.which) == controllers[0]->m_sdl_gamepad &&
            SDL_GetKeyboardFocus() == window) {
            DesktopSim01::touch(event->type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN,
                                event->type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP, event->gtouchpad.x,
                                event->gtouchpad.y);
        }
        controllers[controllers.GetGamepadIndexFromJoystickId(event->gtouchpad.which)]
            ->SetTouchpadState(event->gtouchpad.finger,
                               event->type != SDL_EVENT_GAMEPAD_TOUCHPAD_UP, event->gtouchpad.x,
                               event->gtouchpad.y);
        return;
    default:
        break;
    }

    // add/remove it from the list
    bool inputs_changed = Input::UpdatePressedKeys(input_event);

    if (inputs_changed) {
        // update bindings
        Input::ActivateOutputsFromInputs();
    }
}

#ifndef __APPLE__
void SetWindowIcon(SDL_Window* window, const std::vector<u8>& png) {
    int imageWidth = 0;
    int imageHeight = 0;
    constexpr int numChannels = 4;
    unsigned char* imageData = stbi_load_from_memory(png.data(), png.size(), &imageWidth,
                                                     &imageHeight, nullptr, numChannels);
    if (imageData == nullptr) {
        LOG_ERROR(Core, "Failed to load window icon image: {}", stbi_failure_reason());
        return;
    }
    SCOPE_EXIT {
        stbi_image_free(imageData);
    };

    SDL_Surface* surface = SDL_CreateSurfaceFrom(imageWidth, imageHeight, SDL_PIXELFORMAT_RGBA32,
                                                 imageData, imageWidth * numChannels);
    if (surface == nullptr) {
        LOG_ERROR(Core, "Failed to create SDL surface for window icon: {}", SDL_GetError());
    }
    if (!SDL_SetWindowIcon(window, surface)) {
        LOG_ERROR(Core, "Failed to set SDL window icon: {}", SDL_GetError());
    }
    SDL_DestroySurface(surface);
}
#endif

void SetDefaultWindowIcon(SDL_Window* window) {
    const auto resource = cmrc::res::get_filesystem();
    const auto file = resource.open("src/resources/shadps4.png");
    const std::vector<u8> texData = std::vector<u8>(file.begin(), file.end());
    SetWindowIcon(window, texData);
}

} // namespace Frontend
