// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "common/types.h"
#include "core/battlefront_flight.h"
#include "core/battlefront_options.h"

/// Star Wars Battlefront (CUSA00640, 01.12): options of this emulator in the pause menu of its
/// X-wing VR mission.
///
/// The title's menus are all data: what is on them, where, and what happens when it is pressed. Of
/// the buttons of the pause menu (XP_VR/UI/InGame/InGameMenu/InGameMenuChallengesScreen_VR) one is
/// never shown, the one that sets up the headset. It has a place below the others, which the menu
/// itself moves up if some of those are missing. That one becomes "PC OPTIONS". It opens what
/// "SETTINGS" opens, and each of the title's pages is made anew when it is opened: as long as the
/// player came through ours they are made with other headings and other lines. All of it only
/// changes what the title has in memory, and is put back when the player leaves.
namespace Core::BattlefrontMenu {
using BattlefrontFlight::hooks;

// ---- The button -------------------------------------------------------------------------------

// Where the title has read all of a file of data, and nothing has been made of it yet. r13 is its
// reader: mov rax, [r13+148]; mov [r13+150], rax
constexpr u64 ReadAt = 0xf0d6b;
constexpr std::array<u8, 14> ReadCode{0x49, 0x8b, 0x85, 0x48, 0x01, 0x00, 0x00,
                                      0x49, 0x89, 0x85, 0x50, 0x01, 0x00, 0x00};
constexpr u64 ReaderSize = 0x88;    // of what follows
constexpr u64 ReaderId = 0xa8;      // of the file, 16 bytes
constexpr u64 ReaderSwapped = 0xc0; // 1: the other way around, never here
constexpr u64 ReaderData = 0x148;   // its texts, objects and lists

constexpr std::array<u8, 16> PauseMenuId{0xa0, 0xaf, 0xf7, 0xca, 0xda, 0x8d, 0x8a, 0x41,
                                         0x92, 0x76, 0x7c, 0xc9, 0x99, 0x31, 0xd0, 0xde};
constexpr u32 PauseMenuSize = 10896;

struct Change {
    u32 at;
    u32 was;
    u32 becomes;
};
constexpr u32 Properties = 25380 - 18800; // a list of what goes from one object to another
constexpr u32 Events = 27084 - 18800;     // a list of what happens after what
constexpr u32 Entry = 20;                 // from, to, which, which there, how
constexpr u32 OpenSettings = 1201130215;
/// What the menu tells one of its objects that only remembers something, and here is only listened
/// to, see NoteChoice.
constexpr u32 ChoseOptions = 1;
constexpr u32 ChoseSettings = 2;
constexpr std::array<Change, 10> Changes{{
    // Whether it is shown is not asked any more. (Instead, it is given its text twice.)
    {Properties + 51 * Entry, 37, 71},
    {Properties + 51 * Entry + 8, 1490872173, 2354429860},
    {Properties + 51 * Entry + 12, 901540267, 227868805},
    {Properties + 51 * Entry + 16, 34, 18},
    // Pressed, it tells that it was, and then what "Settings" tells ...
    {Events + 30 * Entry + 12, 714915618, ChoseOptions},
    {Events + 31 * Entry + 4, 73, 37},
    {Events + 31 * Entry + 12, 263676844, OpenSettings},
    // ... but does not ask whether the player is sure. "Settings" tells that it was pressed
    // instead.
    {Events + 32 * Entry, 12, 11},
    {Events + 32 * Entry + 4, 2, 31},
    {Events + 32 * Entry + 12, 3735685596, ChoseSettings},
}};
constexpr u32 TextIdAt = 19518 - 18800;
constexpr std::string_view TextId{"ID_VR_RECALIBRATEHMD_BUTTON\0", 28};
constexpr std::string_view ButtonId = "ID_PC_OPTIONS";

/// Puts the button into the data of the pause menu. All of it has to be as it is known, or nothing
/// changes.
inline bool AddButton(std::span<u8> data) {
    if (data.size() != PauseMenuSize ||
        std::memcmp(data.data() + TextIdAt, TextId.data(), TextId.size()) != 0) {
        return false;
    }
    for (const Change& change : Changes) {
        if (std::memcmp(data.data() + change.at, &change.was, sizeof(u32)) != 0) {
            return false;
        }
    }
    for (const Change& change : Changes) {
        std::memcpy(data.data() + change.at, &change.becomes, sizeof(u32));
    }
    std::memset(data.data() + TextIdAt, 0, TextId.size());
    std::memcpy(data.data() + TextIdAt, ButtonId.data(), ButtonId.size());
    return true;
}

// ---- What is on the pages ---------------------------------------------------------------------

/// A value as the title keeps those of its settings: which of a line's choices it is
struct Value {
    u32 kind{2}; // a whole number
    u32 pad{};
    s64 number{};
    std::array<u64, 4> rest{};
};
namespace Options = BattlefrontOptions;
constexpr size_t LineCount = Options::Lines;
constexpr size_t MostChoices = 8;
inline std::array<Value, LineCount> values;
/// What it was when it was last looked at
inline std::array<s64, LineCount> known_values;

/// The title asks for words by an ID, and for a value by its name. Of those here, "?" is which line
/// it is, as in Letters, and "#" which of its choices.
constexpr std::string_view Letters =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static_assert(LineCount <= Letters.size());
struct Names {
    char value[8] = "PC_?";
    char name[12] = "ID_PC_N?";
    char about[12] = "ID_PC_A?";
    char choices[MostChoices][12]{};
};
inline const std::array<Names, LineCount> names = [] {
    std::array<Names, LineCount> all;
    for (size_t i = 0; i < all.size(); ++i) {
        const char which = Letters[i];
        all[i].value[3] = all[i].name[7] = all[i].about[7] = which;
        for (size_t k = 0; k < MostChoices; ++k) {
            std::memcpy(all[i].choices[k], "ID_PC_C?#", 10);
            all[i].choices[k][7] = which;
            all[i].choices[k][8] = static_cast<char>('0' + k);
        }
    }
    return all;
}();

/// Seven pages. All are made from the title's page for GAMEPLAY, which has two blocks of lines.
/// There is room for five in the first and nine in the second.
constexpr size_t MostLines = 9;
struct Block {
    std::string_view heading;
    std::array<size_t, MostLines> lines;
};
struct Tab {
    std::string_view title;
    std::array<Block, 2> blocks;
};
constexpr size_t None = LineCount;
/// The first ones, and the rest is empty
constexpr std::array<size_t, MostLines> These(auto... lines) {
    std::array<size_t, MostLines> all;
    all.fill(None);
    size_t i = 0;
    ((all[i++] = static_cast<size_t>(lines)), ...);
    return all;
}
/// Some of BattlefrontOptions::Binds that follow each other
constexpr std::array<size_t, MostLines> Following(size_t first, size_t count) {
    std::array<size_t, MostLines> all;
    all.fill(None);
    for (size_t i = 0; i < count; ++i) {
        all[i] = first + i;
    }
    return all;
}
enum : size_t { Controller, Gameplay, Video, Headset, Stick, Keyboard, Mouse, TabCount };
inline constexpr std::array<Tab, TabCount> Tabs{{
    {"CONTROLS / CONTROLLER",
     {{{"STICKS", These(Options::PadAimX, Options::PadAimY, Options::PadEnergy, Options::PadRoll,
                        Options::NoDeadZone)},
       {"BUTTONS", These(Options::PadLevel, Options::PadTarget)}}}},
    {"PC OPTIONS / GAMEPLAY",
     {{{"FLYING", These(Options::Roll, Options::RollSpeed, Options::ControlDelay)},
       {"DESKTOP", These(Options::HeadTilt)}}}},
    {"PC OPTIONS / VIDEO",
     {{{"PICTURE", These(Options::ScreenRate)},
       {"WINDOW", These(Options::WindowSize, Options::Fullscreen)}}}},
    {"VR OPTIONS",
     {{{"HEADSET", These(Options::HeadMoves, Options::EyeSize)},
       {"DESKTOP WINDOW", These(Options::BothEyes, Options::HeadsetWindow)}}}},
    {"CONTROLS / FLIGHT STICK",
     {{{"FLYING", Following(Options::StickLine, 5)},
       {"BUTTONS", Following(Options::StickLine + 5, 9)}}}},
    {"CONTROLS / KEYBINDS",
     {{{"FLYING", Following(Options::KeyLine, 5)},
       {"BUTTONS", Following(Options::KeyLine + 5, 9)}}}},
    {"CONTROLS / MOUSE AND MENU KEYS",
     {{{"MOUSE", These(Options::MouseSpeed, Options::MouseReversed)},
       {"MENU KEYS", Following(Options::KeyLine + 14, 5)}}}},
}};
static_assert(Options::KeyLine + 19 == LineCount);
/// Over a block that has nothing to choose from, because another launcher decides it at every start
constexpr std::string_view Elsewhere = "SET THIS IN YOUR LAUNCHER";
constexpr std::string_view NoStick = "CHOOSE YOUR FLIGHT STICK IN THE LAUNCHER FIRST";
constexpr std::string_view StickAway = "FLIGHT STICK (NOT CONNECTED)";
inline bool Empty(const Block& block) {
    return std::ranges::none_of(block.lines,
                                [](size_t one) { return one != None && Options::There(one); });
}

struct Word {
    std::string_view id;
    std::string_view text;
};
/// The page with the plates is there twice: for all, and for CONTROLS. It has four, and the last
/// one is the title's for its sound.
inline constexpr std::array<Word, 6> Plates{{
    {"ID_M_OPTIONS_CONTROLS_HINT", "Controller, flight stick, keyboard and mouse"},
    {"ID_M_OPTIONS_GAMEPLAY_HINT", "Roll, control delay and head tilt"},
    {"ID_M_OPTIONS_VIDEO_HINT", "Desktop frame rate and window"},
    {"ID_M_OPTIONS_AUDIO", "VR OPTIONS"},
    {"ID_M_OPTIONS_AUDIO_HINT", "Head movement, resolution and the desktop window"},
    {ButtonId, "PC OPTIONS"},
}};
inline constexpr std::array<Word, 9> ControlPlates{{
    {"ID_M_OPTIONS_CONTROLS", "CONTROLLER"},
    {"ID_M_OPTIONS_CONTROLS_HINT", "Sticks, dead zone and buttons of the gamepad"},
    {"ID_M_OPTIONS_GAMEPLAY", "FLIGHT STICK"},
    {"ID_M_OPTIONS_GAMEPLAY_HINT", "What each axis and button does"},
    {"ID_M_OPTIONS_VIDEO", "KEYBINDS"},
    {"ID_M_OPTIONS_VIDEO_HINT", "Keyboard and mouse buttons"},
    {"ID_M_OPTIONS_AUDIO", "MOUSE"},
    {"ID_M_OPTIONS_AUDIO_HINT", "Speed, invert and the keys for menus"},
    {"ID_PC_PLATES_2", "CONTROLS"},
}};
constexpr size_t MostWords = 1023;

// ---- Going in and out -------------------------------------------------------------------------

/// 1 as long as the player came through "PC OPTIONS". (A byte that code in the title looks at too.)
alignas(16) inline u8 inside = 0;
inline size_t tab = Gameplay;
/// Whether the player is past the plates for CONTROLS
inline bool in_controls = false;

/// What was changed in the title's data meanwhile
struct Changed {
    u64 at;
    u64 was;
    u64 is;
};
inline std::recursive_mutex guard;
inline std::vector<Changed> changed;

inline void Tell(const char* what, u64 address = 0) {
    if (hooks.tell != nullptr) {
        hooks.tell(what, address);
    }
}
template <typename T>
inline bool Read(u64 from, T& to) {
    return from != 0 && hooks.copy != nullptr && hooks.copy(from, &to, sizeof(T));
}
inline bool Is(u64 text, std::string_view known) {
    std::array<char, 96> there{};
    return known.size() < there.size() && text != 0 && hooks.copy != nullptr &&
           hooks.copy(text, there.data(), known.size() + 1) &&
           std::string_view{there.data(), known.size() + 1} ==
               std::string_view{known.data(), known.size() + 1};
}

/// Changes an address in the title's data until the player leaves.
inline void Put(u64 at, u64 becomes) {
    u64 was;
    if (!Read(at, was) || was == becomes) {
        return;
    }
    const auto known = std::ranges::find(changed, at, &Changed::at);
    if (known == changed.end()) {
        changed.push_back({at, was, becomes});
    } else {
        known->is = becomes;
    }
    std::memcpy(reinterpret_cast<void*>(at), &becomes, sizeof(becomes));
}

/// What shows the value of a line, as long as its page is there
inline std::array<u8*, LineCount> showing{};
/// What is still to be shown of it: first anything else, or the words would not be looked up again
inline std::array<std::array<s8, 2>, LineCount> to_show{};
inline void ShowAgain(size_t line, bool words_changed) {
    const auto wanted = static_cast<s8>(Options::IsNow(line));
    to_show[line] = {static_cast<s8>(words_changed ? (wanted == 0 ? 1 : 0) : -1), wanted};
    if (showing[line] == nullptr) {
        // It is on no page now.
        values[line].number = known_values[line] = wanted;
        to_show[line] = {-1, -1};
    }
}

/// The line that waits for something to be pressed
inline size_t waiting = None;
inline std::chrono::steady_clock::time_point waits_since;
constexpr std::chrono::seconds WaitsFor{12};

inline void StopWaiting() {
    if (waiting != None) {
        Options::StopBinding();
        ShowAgain(std::exchange(waiting, None), false);
    }
}

/// The player may have changed something, or pressed what he was asked for.
inline void Take() {
    for (size_t i = 0; i < LineCount; ++i) {
        const s64 number = values[i].number;
        if (number == known_values[i] || number < 0 ||
            number >= static_cast<s64>(Options::ChoicesOf(i)) || to_show[i][1] >= 0) {
            continue;
        }
        known_values[i] = number;
        const auto index = static_cast<size_t>(number);
        if (i >= Options::Count) {
            if (index == 0) {
                if (waiting == i) {
                    Options::StopBinding();
                    waiting = None;
                }
                continue;
            }
            StopWaiting();
            Options::StartBinding(i);
            waiting = i;
            waits_since = std::chrono::steady_clock::now();
            const std::string text = "PC OPTIONS: waits for " + std::string{Options::NameOf(i)};
            Tell(text.c_str());
            continue;
        }
        const bool kept = Options::Choose(i, index);
        const std::string text = "PC OPTIONS: " + std::string{Options::All[i].key} + " = " +
                                 Options::WordsOf(i, index) +
                                 (kept ? "" : ", but it could not be saved");
        Tell(text.c_str());
        // Something else may have changed places with it.
        for (size_t k = Options::PadAimX; i >= Options::PadAimX && k < Options::Count; ++k) {
            if (k != i && static_cast<s64>(Options::IsNow(k)) != known_values[k]) {
                ShowAgain(k, false);
            }
        }
    }
    if (waiting == None) {
        return;
    }
    std::array<std::string, LineCount> before;
    for (size_t i = Options::Count; i < LineCount; ++i) {
        before[i] = Options::WordsOf(i, 0);
    }
    const auto what = Options::TakeBinding(waiting);
    if (what == Options::Binding::Waits) {
        if (std::chrono::steady_clock::now() - waits_since > WaitsFor) {
            Tell("PC OPTIONS: nothing was pressed");
            StopWaiting();
        }
        return;
    }
    const size_t line = std::exchange(waiting, None);
    const std::string text =
        "PC OPTIONS: " + std::string{Options::NameOf(line)} +
        (what == Options::Binding::GivenUp ? " stays"
                                           : " is " + Options::WordsOf(line, 0) + " now") +
        (what == Options::Binding::NotKept ? ", but it could not be saved" : "") +
        (showing[line] != nullptr ? "" : " (nothing shows it)");
    Tell(text.c_str());
    for (size_t i = Options::Count; i < LineCount; ++i) {
        if (i == line || before[i] != Options::WordsOf(i, 0)) {
            ShowAgain(i, i != line);
        }
    }
}

inline void Leave() {
    std::scoped_lock lock{guard};
    if (inside == 0) {
        return;
    }
    Take();
    Options::StopBinding();
    waiting = None;
    to_show.fill({-1, -1});
    in_controls = false;
    for (const Changed& one : changed) {
        // (Only where it is still ours: another scene may have come.)
        if (u64 now; Read(one.at, now) && now == one.is) {
            std::memcpy(reinterpret_cast<void*>(one.at), &one.was, sizeof(one.was));
        }
    }
    changed.clear();
    inside = 0;
    Tell("PC OPTIONS: left");
}

/// The title writes what is chosen right into "values", and tells nobody. So somebody looks, on a
/// thread that has nothing to do with the title: it may save a file and ask for another window.
inline void Watch() {
    static bool begun = false;
    if (std::exchange(begun, true)) {
        return;
    }
    std::thread{[] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            if (inside != 0) {
                std::scoped_lock lock{guard};
                Take();
            }
        }
    }}.detach();
}

inline void Enter() {
    std::scoped_lock lock{guard};
    for (size_t i = 0; i < LineCount; ++i) {
        values[i].number = known_values[i] = static_cast<s64>(Options::IsNow(i));
    }
    to_show.fill({-1, -1});
    in_controls = false;
    inside = 1;
    Watch();
    Tell("PC OPTIONS: opened");
}

// What remembers something in the title's menus is told something: event(entity, what)
constexpr u64 RememberAt = 0xc33140;
constexpr std::array<u8, 10> RememberCode{0x55, 0x48, 0x89, 0xe5, 0x41,
                                          0x57, 0x41, 0x56, 0x53, 0x50};
/// "Yes" if it was for us
inline u64 BATTLEFRONT_ABI NoteChoice(const u8* entity, const u8* event) {
    u32 which;
    std::memcpy(&which, event + 8, sizeof(which));
    if (which == ChoseOptions) {
        Enter();
        return 1;
    }
    if (which == ChoseSettings) {
        Leave();
        return 1;
    }
    return 0;
}

// ---- The pages --------------------------------------------------------------------------------

constexpr u64 EntityData = 0x28;
// In the data of what shows a screen: the page that is made, and where else the marks may be
constexpr u64 ScreenBlueprint = 0x10;
constexpr u64 ScreenMarks = 0xa8;

/// The file that has what shows the pages (XP_VR/UI/InGame/PF_OptionsScreens_VR). Each is told
/// apart by a mark: the scale of all is 0.001, and the last bits of it are changed there, before
/// anything is made of it.
constexpr std::array<u8, 16> ScreensId{0x76, 0xf2, 0x3e, 0xd1, 0x24, 0x48, 0x36, 0x4b,
                                       0x93, 0xd3, 0x3b, 0x99, 0xea, 0x15, 0x07, 0x0b};
constexpr u32 ScreensSize = 6112;
constexpr u32 Scale = 0x3a83126f;
/// The title's pages for controls, gameplay, video and sound, the one with their plates, and one
/// for the keys of a keyboard, which it never shows here.
constexpr std::array<u32, 6> ScaleOf{2180, 1604, 1796, 1412, 1988, 2372};
constexpr int Root = 4;
/// In place of the page for the controls ours has plates again, which open the others from there.
/// That takes four entries in the list of what happens after what. All were for the page with the
/// keys, and nothing here opens that.
struct Link {
    u32 at;
    std::array<u32, 4> was; // from, to, which, which there
    std::array<u32, 4> becomes;
};
constexpr u32 OpenPage = 3199947617;
constexpr std::array<Link, 4> Links{{
    {5232, {13, 2, 2612212499, OpenPage}, {13, 2, 327109994, OpenPage}},
    {5132, {2, 21, 2876050367, 4222101422}, {13, 5, 548794932, OpenPage}},
    {5152, {2, 7, 2876050366, 2741559673}, {13, 6, 3742108143, OpenPage}},
    {5172, {2, 16, 2876050366, 668205626}, {13, 4, 3771043816, OpenPage}},
}};

inline bool MarkScreens(std::span<u8> data) {
    if (data.size() != ScreensSize ||
        std::ranges::any_of(
            ScaleOf,
            [&](u32 at) { return std::memcmp(data.data() + at, &Scale, sizeof(Scale)) != 0; }) ||
        std::ranges::any_of(Links, [&](const Link& link) {
            return std::memcmp(data.data() + link.at, &link.was, sizeof(link.was)) != 0;
        })) {
        return false;
    }
    for (const Link& link : Links) {
        std::memcpy(data.data() + link.at, &link.becomes, sizeof(link.becomes));
    }
    for (size_t i = 0; i < ScaleOf.size(); ++i) {
        const u32 marked = Scale + 1 + static_cast<u32>(i);
        std::memcpy(data.data() + ScaleOf[i], &marked, sizeof(marked));
    }
    return true;
}

/// Which of our tabs a page shows, from the plates for all and from those for CONTROLS
constexpr std::array<std::array<size_t, 6>, 2> TabOf{{
    {Controller, Gameplay, Video, Headset, Gameplay, Controller},
    {Controller, Stick, Keyboard, Mouse, Gameplay, Controller},
}};

/// Which page it shows, by its data: as in ScaleOf, or -1
inline int PageOf(u64 data) {
    std::array<u32, 0x30> there;
    if (!Read(data + ScreenMarks, there)) {
        return -1;
    }
    for (const u32 one : there) {
        if (one > Scale && one <= Scale + ScaleOf.size()) {
            return static_cast<int>(one - Scale - 1);
        }
    }
    return -1;
}

/// The blueprint that the title itself has there, also while ours is in its place
inline u64 OwnBlueprint(u64 data) {
    const auto known = std::ranges::find(changed, data + ScreenBlueprint, &Changed::at);
    u64 blueprint{};
    return known != changed.end()                    ? known->was
           : Read(data + ScreenBlueprint, blueprint) ? blueprint
                                                     : 0;
}

/// The title's page for GAMEPLAY, and the one with the plates
inline u64 gameplay = 0;
inline u64 plates = 0;
/// The plates are on a wider screen than the other pages.
constexpr u64 ScreenSurface = 0xa0;
inline u64 plates_surface = 0;
inline u64 page_surface = 0;
inline void Learn(u64 data, int page) {
    u64 surface{};
    Read(data + ScreenSurface, surface);
    if (page == 1) {
        gameplay = OwnBlueprint(data);
        page_surface = surface;
    } else if (page == Root) {
        plates = OwnBlueprint(data);
        plates_surface = surface;
    }
}
/// What shows a page that was made as ours. The title keeps a page for the next time.
inline std::vector<const u8*> ours_there;

// All that shows a screen gets ready once, when a scene is loaded: init(entity)
constexpr u64 ReadyAt = 0xc79700;
constexpr std::array<u8, 11> ReadyCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57,
                                       0x41, 0x56, 0x41, 0x54, 0x53};
inline u64 BATTLEFRONT_ABI NoteReady(const u8* entity) {
    std::scoped_lock lock{guard};
    u64 data;
    if (Read(reinterpret_cast<u64>(entity) + EntityData, data)) {
        if (const int page = PageOf(data); page == 1 || page == Root) {
            Learn(data, page);
            Tell(page == 1 ? "PC OPTIONS: the title's page for GAMEPLAY"
                           : "PC OPTIONS: the title's page with the plates",
                 page == 1 ? gameplay : plates);
        }
    }
    return 0;
}

// What shows a screen is told something, among it to open: event(entity, what). It then makes the
// page, now or a moment later, but only if there is none yet or if it was told that it is out of
// date (as for another language).
constexpr u64 OpenAt = 0xc79aa0;
constexpr std::array<u8, 13> OpenCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                      0x56, 0x41, 0x55, 0x41, 0x54, 0x53};
constexpr u32 Open = 0x8ba423e4;
constexpr u64 ScreenThere = 0x68;
constexpr u64 ScreenOutOfDate = 0x72;
inline u64 BATTLEFRONT_ABI NoteOpen(u8* entity, const u8* event) {
    u32 which;
    std::memcpy(&which, event + 8, sizeof(which));
    if (which != Open) {
        return 0;
    }
    std::scoped_lock lock{guard};
    u64 data;
    u64 there;
    if (!Read(reinterpret_cast<u64>(entity) + EntityData, data) ||
        !Read(reinterpret_cast<u64>(entity) + ScreenThere, there)) {
        return 0;
    }
    const int page = PageOf(data);
    if (page < 0) {
        return 0;
    }
    Learn(data, page);
    const auto known = std::ranges::find(ours_there, entity);
    const bool was_ours = known != ours_there.end();
    const bool ours = inside != 0;
    const bool nested = page == 0 && plates != 0 && plates_surface != 0 && page_surface != 0;
    if (ours) {
        StopWaiting();
        in_controls = page == 5 || (page == Root ? false : nested || in_controls);
        if (nested) {
            Put(data + ScreenBlueprint, plates);
        } else if (page != Root) {
            tab = TabOf[in_controls ? 1 : 0][static_cast<size_t>(page)];
            if (gameplay != 0) {
                Put(data + ScreenBlueprint, gameplay);
            }
        }
    }
    if (nested) {
        // (Not through Put: when it closes, the title still asks for what it was opened with.)
        const u64 surface = ours ? plates_surface : page_surface;
        std::memcpy(reinterpret_cast<void*>(data + ScreenSurface), &surface, sizeof(surface));
    }
    // (Ours are all made of the same page, so none of them is kept.)
    const bool again = ours != was_ours || (ours && page != Root);
    if (again && there != 0) {
        entity[ScreenOutOfDate] = 1;
    }
    if (ours != was_ours) {
        if (ours) {
            ours_there.push_back(entity);
        } else {
            ours_there.erase(known);
        }
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%s: page %d%s, %s%s", ours ? "PC OPTIONS" : "SETTINGS", page,
                  in_controls ? " of CONTROLS" : "",
                  there == 0 ? "new"
                  : again    ? "made again"
                             : "kept",
                  gameplay != 0 ? "" : ", GAMEPLAY is not known");
    Tell(text, data);
    return 0;
}

// The list of a page looks through its lines: lines(entity)
constexpr u64 LinesAt = 0x18ccfb0;
constexpr std::array<u8, 13> LinesCode = OpenCode;
constexpr u64 ElementNumber = 0xe0;
constexpr u64 ListLines = 0x100;   // in the data of a list. How many there are is before the first
constexpr u32 FirstList = 9335408; // "Camera" of the title: one with Off and On, one to choose
constexpr u32 SecondList = 1302803184; // "HUD": all with Off and On
// A line
constexpr u64 LineSize = 0x38;
constexpr u64 LineName = 0x18;
constexpr u64 LineAbout = 0x20;
constexpr u64 LineValue = 0x28;
// What a line sets
constexpr u64 ValueSize = 0x30;
constexpr u64 ValueName = 0x10;
constexpr u64 ValueId = 0x18;
constexpr u64 ValueItems = 0x28;

struct Item {
    const char* name{};
    u64 usual{};
};
/// Lists of the title have how many there are right before the first.
template <typename T, size_t N>
struct alignas(16) Listed {
    u64 pad{};
    u32 pad2{};
    u32 count{};
    std::array<T, N> all{};
};
inline std::array<Listed<Item, MostChoices>, LineCount> items;

struct alignas(16) Made {
    std::array<u8, 0x80> line{};
    std::array<u8, 0x80> value{};
};
inline std::array<Made, LineCount> made;
inline std::array<std::array<Listed<u64, MostLines>, 2>, Tabs.size()> lists;
/// The title's line that has several to choose from. Only the first block has one.
inline u64 like_choice = 0;

/// Makes a line of ours like one of the title's.
inline bool MakeLine(size_t which, u64 like) {
    const Names& own = names[which];
    Made& to = made[which];
    u64 value;
    std::array<u8, LineSize> line_like;
    std::array<u8, ValueSize> value_like;
    if (!Read(like, line_like) || !Read(like + LineValue, value) || !Read(value, value_like)) {
        return false;
    }
    const auto put = [](std::array<u8, 0x80>& where, u64 at, const void* address) {
        const u64 number = reinterpret_cast<u64>(address);
        std::memcpy(where.data() + at, &number, sizeof(number));
    };
    // The title counts who holds one, in 16 bits, and frees it after the last. That must never
    // happen with these: they are not from its memory. After the count are flags, one of which
    // says that there is an ID before it, which these do not have.
    constexpr u16 Held = 0x4000;
    constexpr u8 HasId = 0x01;
    std::ranges::copy(line_like, to.line.begin());
    std::memcpy(to.line.data() + 8, &Held, sizeof(Held));
    to.line[11] &= static_cast<u8>(~HasId);
    put(to.line, LineName, own.name);
    put(to.line, LineAbout, own.about);
    put(to.line, LineValue, to.value.data());
    std::ranges::copy(value_like, to.value.begin());
    std::memcpy(to.value.data() + 8, &Held, sizeof(Held));
    to.value[11] &= static_cast<u8>(~HasId);
    put(to.value, ValueName, own.value);
    put(to.value, ValueId, own.value);
    if (!Options::IsSwitch(which)) {
        auto& all = items[which];
        all.count = static_cast<u32>(Options::ChoicesOf(which));
        for (size_t i = 0; i < all.count; ++i) {
            all.all[i] = {own.choices[i], i == Options::UsualOf(which) ? u64{1} : u64{0}};
        }
        put(to.value, ValueItems, all.all.data());
    }
    return true;
}

inline u64 BATTLEFRONT_ABI NoteLines(const u8* entity) {
    if (inside == 0) {
        return 0;
    }
    std::scoped_lock lock{guard};
    u64 data;
    u32 number;
    if (!Read(reinterpret_cast<u64>(entity) + EntityData, data) ||
        !Read(data + ElementNumber, number) || (number != FirstList && number != SecondList)) {
        return 0;
    }
    const size_t block = number == FirstList ? 0 : 1;
    auto& list = lists[tab][block];
    const u64 ours = reinterpret_cast<u64>(list.all.data());
    u64 now;
    if (!Read(data + ListLines, now) || now == ours) {
        return 0;
    }
    // The title's own lines, also if there is another page of ours there
    const auto known = std::ranges::find(changed, data + ListLines, &Changed::at);
    const u64 own = known != changed.end() ? known->was : now;
    std::array<u64, 2> like{};
    std::array<u64, 2> name{};
    if (!Read(own, like) || !Read(like[0] + LineName, name[0]) ||
        !Read(like[1] + LineName, name[1]) ||
        !Is(name[0], block == 0 ? "ID_M_OPTIONS_VIBRATION" : "ID_VR_OPTIONS_HUDCOCKPIT") ||
        (block == 0 && !Is(name[1], "ID_VR_OPTIONS_COMFORT"))) {
        Tell("PC OPTIONS: the lines are others than known", own);
        return 0;
    }
    if (block == 0) {
        like_choice = like[1];
    }
    u32 count = 0;
    for (const size_t which : Tabs[tab].blocks[block].lines) {
        if (which == None || !Options::There(which)) {
            continue;
        }
        const u64 like_this = Options::IsSwitch(which) ? like[0] : like_choice;
        if (like_this != 0 && MakeLine(which, like_this)) {
            list.all[count++] = reinterpret_cast<u64>(made[which].line.data());
        }
    }
    list.count = count;
    Put(data + ListLines, ours);
    char text[64];
    std::snprintf(text, sizeof(text), "PC OPTIONS: page %zu, block %zu: %u lines", tab, block,
                  count);
    Tell(text, data);
    return 0;
}

/// By its letter
inline size_t LineOf(char letter) {
    const size_t which = letter != 0 ? Letters.find(letter) : LineCount;
    return std::min(which, LineCount);
}

// All of the title's settings are looked up by name: find(settings, name)
constexpr u64 FindAt = 0xc51eb0;
constexpr std::array<u8, 10> FindCode = RememberCode;
inline u64 BATTLEFRONT_ABI Find(void* settings, const char* name) {
    if (name == nullptr || name[0] != 'P' || name[1] != 'C' || name[2] != '_') {
        return 0;
    }
    const size_t which = LineOf(name[3]);
    return which < LineCount && name[4] == 0 ? reinterpret_cast<u64>(&values[which]) : 0;
}

// A line has something that shows its value. It reads it when the page is made, and again when the
// title says that the player's settings were changed: message(entity, what). There it is told so
// for one line, on the title's own thread: it can be asked to look each frame, which it only is
// for ours, and which is then used for that.
constexpr u64 ShowsAt = 0x1a50f20; // begin(entity, setting)
constexpr std::array<u8, 13> ShowsCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                       0x49, 0x89, 0xf6, 0x48, 0x89, 0xfb};
constexpr u64 EndsAt = 0x1a50d80; // end(entity)
constexpr std::array<u8, 10> EndsCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89, 0xfb};
constexpr u64 LooksAt = 0x1a50f10; // each frame(entity)
constexpr std::array<u8, 5> LooksCode{0xe9, 0xcb, 0xfc, 0xff, 0xff};
constexpr u64 LooksOn = 0x1a50be0;
constexpr u64 ToldAt = 0x1a50f80; // message(entity, message)
constexpr std::array<u8, 13> ToldCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                      0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
constexpr u64 TurnedAt = 0x1a50e30; // changed(entity, which property and where its value is)
constexpr std::array<u8, 11> TurnedCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57,
                                        0x41, 0x56, 0x53, 0x50, 0x48};
constexpr u32 EachFrame = 0xdf1c4c2c;
constexpr u32 SettingsChanged = 0x0f72b7a1;
constexpr u64 ShownUser = 0x40;
using Call = void(BATTLEFRONT_ABI*)(u8* entity, const void* what);
inline Call told{};
inline Call turned{};

inline u64 BATTLEFRONT_ABI NoteShows(u8* entity, const u8* setting) {
    u64 name;
    std::array<char, 8> text{};
    if (inside == 0 || !Read(reinterpret_cast<u64>(setting) + ValueId, name) || !Read(name, text) ||
        std::memcmp(text.data(), "PC_", 3) != 0 || text[4] != 0) {
        return 0;
    }
    if (const size_t which = LineOf(text[3]); which < LineCount) {
        {
            std::scoped_lock lock{guard};
            showing[which] = entity;
            if (which != waiting) {
                values[which].number = known_values[which] =
                    static_cast<s64>(Options::IsNow(which));
                to_show[which] = {-1, -1};
            }
        }
        static constexpr u8 Yes = 1;
        const struct {
            u32 which{EachFrame};
            u32 pad{};
            const u8* value{&Yes};
        } property;
        turned(entity, &property);
    }
    return 0;
}

inline u64 BATTLEFRONT_ABI NoteEnds(const u8* entity) {
    std::scoped_lock lock{guard};
    std::ranges::replace_if(showing, [entity](const u8* one) { return one == entity; }, nullptr);
    return 0;
}

/// Each frame, for each line that is there
inline u64 BATTLEFRONT_ABI NoteLooks(u8* entity) {
    size_t line;
    {
        std::scoped_lock lock{guard};
        const auto known = std::ranges::find(showing, entity);
        if (known == showing.end()) {
            return 0;
        }
        line = static_cast<size_t>(known - showing.begin());
        auto& steps = to_show[line];
        if (steps[1] < 0) {
            return 0;
        }
        s8& step = steps[0] >= 0 ? steps[0] : steps[1];
        values[line].number = known_values[line] = std::exchange(step, s8{-1});
    }
    alignas(16) std::array<u32, 0x20> message{};
    message[0xc / 4] = SettingsChanged;
    std::memcpy(&message[0x30 / 4], entity + ShownUser, sizeof(u32));
    told(entity, message.data());
    static std::atomic<u32> said{0};
    if (said.fetch_add(1) < 20) {
        Tell("PC OPTIONS: a line is shown again", line);
    }
    return 1;
}

// "Reset to default" of a page looks up what is usual, and does nothing where there is nothing. The
// title's own settings are not to be reset from our pages: call usual(settings, name)
constexpr u64 ResetAt = 0x1a6a8be;
constexpr std::array<u8, 5> ResetCode{0xe8, 0xad, 0x89, 0x1e, 0xff};
constexpr u64 UsualOf = 0xc53270;

// ---- Words and pictures -----------------------------------------------------------------------

constexpr u32 RootTitle = 330958334;
constexpr u32 PageTitle = static_cast<u32>(-2029557070);
constexpr u32 FirstHeading = 1329327371;
constexpr u32 SecondHeading = 311222843;

inline const char* TextOf(u32 number) {
    if (inside == 0) {
        return nullptr;
    }
    switch (number) {
    case RootTitle:
        return in_controls ? "ID_PC_PLATES_2" : "ID_PC_OPTIONS";
    case PageTitle:
        return "ID_PC_TITLE";
    case FirstHeading:
        return "ID_PC_HEADING_1";
    case SecondHeading:
        return "ID_PC_HEADING_2";
    default:
        return nullptr;
    }
}
/// The pictures on the plates. The title has others beside them that fit ours better.
struct Picture {
    u32 number;
    std::array<float, 2> at;
    const char* is;
    struct Other {
        const char* name; // none: as it is
        std::array<float, 2> size;
    };
    std::array<Other, 2> becomes; // on the plates for all, and on those for CONTROLS
};
constexpr std::array<float, 2> PictureSize{140.0f, 140.0f};
inline constexpr std::array<Picture, 3> Pictures{{
    {static_cast<u32>(-1075161908),
     {2228.0f, 575.0f},
     "settings_tile_audio",
     {{{"settings_icon_eye_normal", {140.0f, 84.0f}}, {"settings_icon_circle", {90.0f, 90.0f}}}}},
    {529950640,
     {1026.5f, 575.0f},
     "settings_tile_gameplay",
     {{{nullptr, {}}, {"settings_icon_vehicle", {130.0f, 130.0f}}}}},
    {1780842699,
     {1631.0f, 575.0f},
     "settings_tile_video",
     {{{nullptr, {}}, {"settings_icon_document", {100.0f, 100.0f}}}}},
}};

/// What the title itself has there
template <typename T>
inline bool ReadOwn(u64 at, T& to) {
    static_assert(sizeof(T) == sizeof(u64));
    const auto known = std::ranges::find(changed, at, &Changed::at);
    if (known == changed.end()) {
        return Read(at, to);
    }
    to = std::bit_cast<T>(known->was);
    return true;
}

inline bool OtherPicture(const Picture& picture, u64 data) {
    constexpr u64 SizeAt = 0xa4;
    constexpr u64 PlaceAt = 0xb0;
    std::array<float, 2> size;
    std::array<float, 2> place;
    if (!ReadOwn(data + SizeAt, size) || !ReadOwn(data + PlaceAt, place) || size != PictureSize ||
        place != picture.at) {
        return false;
    }
    // Which picture is one of the addresses that follow, of its name.
    for (u64 i = ElementNumber + 8; i < ElementNumber + 0x80; i += 8) {
        u64 name;
        if (!ReadOwn(data + i, name) || name <= 0x10000 || !Is(name, picture.is)) {
            continue;
        }
        const auto& other = picture.becomes[in_controls ? 1 : 0];
        if (other.name == nullptr) {
            Put(data + i, name);
            Put(data + SizeAt, std::bit_cast<u64>(size));
            Put(data + PlaceAt, std::bit_cast<u64>(place));
            return true;
        }
        Put(data + i, reinterpret_cast<u64>(other.name));
        Put(data + SizeAt, std::bit_cast<u64>(other.size));
        Put(data + PlaceAt,
            std::bit_cast<u64>(std::array{place[0] + (size[0] - other.size[0]) / 2,
                                          place[1] + (size[1] - other.size[1]) / 2}));
        return true;
    }
    return false;
}

/// Nothing if it is to be seen, or not one of these. The picture for sound is not to be seen where
/// it could not be changed.
inline const u8* ShowsOf(u32 number, u8* data) {
    static constexpr u8 No = 0;
    if (inside == 0) {
        return nullptr;
    }
    const auto picture = std::ranges::find(Pictures, number, &Picture::number);
    if (picture == Pictures.end()) {
        return nullptr;
    }
    std::scoped_lock lock{guard};
    return OtherPicture(*picture, reinterpret_cast<u64>(data)) || picture != Pictures.begin()
               ? nullptr
               : &No;
}

/// Before the title looks up the words for an ID, for which it has room of 1024 bytes. A "yes" if
/// they are ours.
inline u64 BATTLEFRONT_ABI OwnWords(const char* id, char* to) {
    if (id == nullptr || id[0] != 'I' || id[1] != 'D' || id[2] != '_') {
        return 0;
    }
    const std::string_view asked{id};
    std::string_view text;
    std::string own;
    if (const auto control = std::ranges::find(ControlPlates, asked, &Word::id);
        control != ControlPlates.end() && inside != 0 && in_controls) {
        text = control->text;
    } else if (const auto word = std::ranges::find(Plates, asked, &Word::id);
               word != Plates.end() && (inside != 0 || asked == ButtonId)) {
        text = word->text;
    } else if (!asked.starts_with("ID_PC_")) {
        return 0;
    } else if (asked == "ID_PC_TITLE") {
        text = Tabs[tab].title;
    } else if (asked == "ID_PC_HEADING_1" || asked == "ID_PC_HEADING_2") {
        const Block& block = Tabs[tab].blocks[asked.back() - '1'];
        text = !Empty(block)  ? block.heading
               : tab == Stick ? (asked.back() == '1' ? NoStick : std::string_view{" "})
                              : Elsewhere;
        if (tab == Stick && !Empty(block) && asked.back() == '1' && !Input::FlightStick::present) {
            text = StickAway;
        }
    } else {
        // One of Names
        const size_t which = asked.size() >= 8 ? LineOf(asked[7]) : LineCount;
        if (which >= LineCount) {
            return 0;
        }
        const size_t choice = asked.size() == 9 ? static_cast<size_t>(asked[8] - '0') : 0;
        if (asked[6] == 'C' && choice < Options::ChoicesOf(which)) {
            own = Options::WordsOf(which, choice);
        }
        text = asked[6] == 'N'   ? Options::NameOf(which)
               : asked[6] == 'A' ? Options::AboutOf(which)
                                 : std::string_view{own};
    }
    text = text.substr(0, MostWords);
    std::memcpy(to, text.data(), text.size());
    to[text.size()] = 0;
    return 1;
}

// ---- Putting it into the title ----------------------------------------------------------------

/// Each time the title has read a file of data
inline u64 BATTLEFRONT_ABI NoteRead(const u8* reader) {
    const auto is = [reader](const std::array<u8, 16>& id) {
        return reader[ReaderSwapped] == 0 &&
               std::memcmp(reader + ReaderId, id.data(), id.size()) == 0;
    };
    const bool pause_menu = is(PauseMenuId);
    if (!pause_menu && !is(ScreensId)) {
        return 0;
    }
    u32 size;
    u8* data;
    std::memcpy(&size, reader + ReaderSize, sizeof(size));
    std::memcpy(&data, reader + ReaderData, sizeof(data));
    if (!pause_menu) {
        const bool marked = data != nullptr && MarkScreens({data, size});
        Tell(marked ? "PC OPTIONS: the settings' pages are marked"
                    : "The settings' pages are others than known",
             reinterpret_cast<u64>(data));
        return 0;
    }
    {
        // A new scene: what was known of the last one may be gone.
        std::scoped_lock lock{guard};
        Leave();
        ours_there.clear();
        showing.fill(nullptr);
    }
    const bool added = data != nullptr && AddButton({data, size});
    Tell(added ? "PC OPTIONS is in the pause menu" : "The pause menu is another than known",
         reinterpret_cast<u64>(data));
    return 0;
}

/// "room" is the same as for BattlefrontFlight::Install. To be called after ButtonPage::Write,
/// which knows the title's words by how they begin, and before Install.
inline bool Install(u8* base, u8* room) {
    using namespace BattlefrontFlight;
    const auto is = [base](u64 at, const auto& code) {
        return std::memcmp(base + at, code.data(), code.size()) == 0;
    };
    if (hooks.copy == nullptr || !is(ReadAt, ReadCode) || !is(RememberAt, RememberCode) ||
        !is(ReadyAt, ReadyCode) || !is(OpenAt, OpenCode) || !is(LinesAt, LinesCode) ||
        !is(FindAt, FindCode) || !is(ResetAt, ResetCode) || !is(ShowsAt, ShowsCode) ||
        !is(EndsAt, EndsCode) || !is(LooksAt, LooksCode) || !is(ToldAt, ToldCode) ||
        !is(TurnedAt, TurnedCode) || !is(ButtonPage::WordsAt, ButtonPage::WordsCode)) {
        return false;
    }
    const auto detour = [](u8* from, const u8* to, size_t moved) {
        Writer jump{from};
        jump.Jump(to);
        std::memset(jump.at, 0x90, moved - 5);
    };

    Writer code{room + 0x900};
    const auto next = [&] {
        code.at = room + ((static_cast<size_t>(code.at - room) + 15) & ~size_t{15});
        return code.at;
    };

    // In the middle of the title's reader, where rcx, rdx, r8 and r9 are in use
    const u8* const note = next();
    code.Bytes(0x51, 0x52, 0x41, 0x50, 0x41, 0x51); // push rcx, rdx, r8, r9
    code.Bytes(0x4c, 0x89, 0xef);                   // mov rdi, r13
    code.Bytes(0x48, 0xb8);                         // mov rax, NoteRead
    code.Address(reinterpret_cast<u64>(&NoteRead));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x41, 0x59, 0x41, 0x58, 0x5a, 0x59); // pop r9, r8, rdx, rcx
    code.Copy(base + ReadAt, ReadCode.size());
    code.Jump(base + ReadAt + ReadCode.size());
    detour(base + ReadAt, note, ReadCode.size());

    // Before one of the title's functions begins. What is not 0 is the answer in its place.
    const auto before = [&](u64 at, size_t moved, auto function, u64 instead = 0) {
        const u8* const stub = next();
        code.Bytes(0x57, 0x56, 0x52, 0x51); // push rdi, rsi, rdx, rcx
        code.Bytes(0x41, 0x50, 0x41, 0x51); // push r8, r9
        code.Bytes(0x48, 0x83, 0xec, 0x08); // sub rsp, 8
        code.Bytes(0x48, 0xb8);             // mov rax, function
        code.Address(reinterpret_cast<u64>(function));
        code.Bytes(0xff, 0xd0);                   // call rax
        code.Bytes(0x48, 0x83, 0xc4, 0x08);       // add rsp, 8
        code.Bytes(0x41, 0x59, 0x41, 0x58);       // pop r9, r8
        code.Bytes(0x59, 0x5a, 0x5e, 0x5f);       // pop rcx, rdx, rsi, rdi
        code.Bytes(0x48, 0x85, 0xc0, 0x74, 0x01); // test rax, rax; je +1
        code.Bytes(0xc3);                         // ret
        if (instead == 0) {
            code.Copy(base + at, moved);
            code.Jump(base + at + moved);
        } else {
            code.Jump(base + instead); // all that was there was a jump
        }
        detour(base + at, stub, moved);
    };
    told = reinterpret_cast<Call>(base + ToldAt);
    turned = reinterpret_cast<Call>(base + TurnedAt);
    before(ShowsAt, ShowsCode.size(), &NoteShows);
    before(EndsAt, EndsCode.size(), &NoteEnds);
    before(LooksAt, LooksCode.size(), &NoteLooks, LooksOn);
    before(RememberAt, RememberCode.size(), &NoteChoice);
    before(ReadyAt, ReadyCode.size(), &NoteReady);
    before(OpenAt, OpenCode.size(), &NoteOpen);
    before(LinesAt, LinesCode.size(), &NoteLines);
    before(FindAt, FindCode.size(), &Find);
    before(ButtonPage::WordsAt, ButtonPage::WordsCode.size(), &OwnWords);

    const u8* const reset = next();
    code.Bytes(0x48, 0xb8); // mov rax, &inside
    code.Address(reinterpret_cast<u64>(&inside));
    code.Bytes(0x80, 0x38, 0x00, 0x74, 0x03); // cmp byte [rax], 0; je +3
    code.Bytes(0x31, 0xc0, 0xc3);             // xor eax, eax; ret
    code.Jump(base + UsualOf);
    Writer call{base + ResetAt};
    call.Jump(reset);
    base[ResetAt] = 0xe8;

    ButtonPage::own_text = &TextOf;
    ButtonPage::own_shows = &ShowsOf;
    pause_changes = [](bool there) {
        if (!there) {
            Leave();
        }
    };
    hooks.may_roll = true;
    return static_cast<size_t>(code.at - room) <= 0x1000;
}

} // namespace Core::BattlefrontMenu
