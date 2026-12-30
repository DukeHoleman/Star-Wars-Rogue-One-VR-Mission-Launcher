// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <span>
#include <string_view>
#include <vector>

#include "common/types.h"
#include "core/battlefront_flight.h"

/// Star Wars Battlefront (CUSA00640, 01.12): options of this emulator in the pause menu of its X-wing
/// VR mission.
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
    // ... but does not ask whether the player is sure. "Settings" tells that it was pressed instead.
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

/// A value as the title keeps those of its settings
struct Value {
    u32 kind{2}; // a whole number
    u32 pad{};
    s64 number{};
    std::array<u64, 4> rest{};
};

/// One line of a page. Its words are IDs of our own, see Words.
struct Line {
    const char* id{};     // the value's name in the title
    const char* name{};   // an ID, as for the others
    const char* about{};  // what is said beside the page
    bool list{};          // several things to choose from, and not Off and On
};
enum : size_t { TestSwitch1, TestList1, TestSwitch2, Roll, TestList2, TestSwitch3, TestList3,
                TestSwitch4, LineCount };
inline constexpr std::array<Line, LineCount> Lines{{
    {"PC_TEST_SWITCH_1", "ID_PC_TEST_SWITCH_1", "ID_PC_TEST_ABOUT", false},
    {"PC_TEST_LIST_1", "ID_PC_TEST_LIST_1", "ID_PC_TEST_ABOUT", true},
    {"PC_TEST_SWITCH_2", "ID_PC_TEST_SWITCH_2", "ID_PC_TEST_ABOUT", false},
    {"PC_ROLL", "ID_PC_ROLL", "ID_PC_ROLL_ABOUT", false},
    {"PC_TEST_LIST_2", "ID_PC_TEST_LIST_2", "ID_PC_TEST_ABOUT", true},
    {"PC_TEST_SWITCH_3", "ID_PC_TEST_SWITCH_3", "ID_PC_TEST_ABOUT", false},
    {"PC_TEST_LIST_3", "ID_PC_TEST_LIST_3", "ID_PC_TEST_ABOUT", true},
    {"PC_TEST_SWITCH_4", "ID_PC_TEST_SWITCH_4", "ID_PC_TEST_ABOUT", false},
}};
inline std::array<Value, LineCount> values;

/// Three pages. All are made from the title's page for GAMEPLAY, which has two blocks of lines.
struct Tab {
    const char* title;
    std::array<const char*, 2> headings;
    std::array<std::array<size_t, 2>, 2> lines; // LineCount: none
};
inline constexpr std::array<Tab, 3> Tabs{{
    {"PC OPTIONS / CONTROLS",
     {"TEST CONTROLS", "MORE TEST CONTROLS"},
     {{{TestSwitch1, TestList1}, {TestSwitch2, LineCount}}}},
    {"PC OPTIONS / GAMEPLAY",
     {"FLYING", "TEST GAMEPLAY"},
     {{{Roll, TestList2}, {TestSwitch3, LineCount}}}},
    {"PC OPTIONS / VIDEO",
     {"TEST VIDEO", "MORE TEST VIDEO"},
     {{{TestList3, LineCount}, {TestSwitch4, LineCount}}}},
}};

struct Word {
    std::string_view id;
    std::string_view text;
};
inline constexpr std::array<Word, 14> Words{{
    {ButtonId, "PC OPTIONS"},
    {"ID_PC_ROLL", "Roll"},
    {"ID_PC_ROLL_ABOUT", "Roll the X-wing with the left stick, by twisting a flight stick, or with "
                         "A and D. In VR it can make you feel sick."},
    {"ID_PC_TEST_SWITCH_1", "Test Switch 1"},
    {"ID_PC_TEST_SWITCH_2", "Test Switch 2"},
    {"ID_PC_TEST_SWITCH_3", "Test Switch 3"},
    {"ID_PC_TEST_SWITCH_4", "Test Switch 4"},
    {"ID_PC_TEST_LIST_1", "Test List 1"},
    {"ID_PC_TEST_LIST_2", "Test List 2"},
    {"ID_PC_TEST_LIST_3", "Test List 3"},
    {"ID_PC_TEST_ABOUT", "Only a test: this does nothing yet."},
    {"ID_PC_LOW", "Low"},
    {"ID_PC_MEDIUM", "Medium"},
    {"ID_PC_HIGH", "High"},
}};
constexpr size_t MostWords = 1023;

// ---- Going in and out -------------------------------------------------------------------------

/// 1 as long as the player came through "PC OPTIONS". (A byte that code in the title looks at too.)
alignas(16) inline u8 inside = 0;
inline size_t tab = 1;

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

/// The player may have changed something.
inline void Take() {
    const bool roll = values[Roll].number != 0;
    if (roll != hooks.roll) {
        hooks.roll = roll;
        Tell(roll ? "PC OPTIONS: roll is on" : "PC OPTIONS: roll is off");
    }
}

inline void Leave() {
    std::scoped_lock lock{guard};
    if (inside == 0) {
        return;
    }
    Take();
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

inline void Enter() {
    std::scoped_lock lock{guard};
    values[Roll].number = hooks.roll ? 1 : 0;
    inside = 1;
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
constexpr u64 ScreenBlueprint = 0xa0; // in the data of what shows a screen
constexpr u64 BlueprintName = 0x10;

/// Which of the title's pages it is: 0 to 2 as our tabs, 3 the one with their plates, or -1. It is
/// told by the end of its name.
inline int PageOf(u64 blueprint) {
    constexpr std::array<std::string_view, 4> Ends{
        "options/screens/optionscontrolsscreen_vr", "options/screens/optionsgameplayscreen_vr",
        "options/screens/optionsvideoscreen_vr", "options/screens/optionsrootscreen_vr"};
    u64 at;
    std::array<char, 96> text{};
    if (!Read(blueprint + BlueprintName, at) || !Read(at, text)) {
        return -1;
    }
    text.back() = 0;
    for (char& one : text) {
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    }
    const auto end = std::ranges::find_if(
        Ends, [&](std::string_view one) { return std::string_view{text.data()}.ends_with(one); });
    return end != Ends.end() ? static_cast<int>(end - Ends.begin()) : -1;
}

/// The blueprint that the title itself has there, also while ours is in its place
inline u64 OwnBlueprint(u64 data) {
    const auto known = std::ranges::find(changed, data + ScreenBlueprint, &Changed::at);
    u64 blueprint{};
    return known != changed.end()                     ? known->was
           : Read(data + ScreenBlueprint, blueprint) ? blueprint
                                                      : 0;
}

/// The title's page for GAMEPLAY
inline u64 gameplay = 0;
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
        if (const u64 blueprint = OwnBlueprint(data); PageOf(blueprint) == 1) {
            gameplay = blueprint;
            Tell("PC OPTIONS: the title's page for GAMEPLAY", blueprint);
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
    const u64 blueprint = OwnBlueprint(data);
    const int page = PageOf(blueprint);
    if (page < 0) {
        return 0;
    }
    if (page == 1) {
        gameplay = blueprint;
    }
    const auto known = std::ranges::find(ours_there, entity);
    const bool was_ours = known != ours_there.end();
    const bool ours = inside != 0;
    if (ours && page < 3) {
        tab = static_cast<size_t>(page);
        if (gameplay != 0) {
            Put(data + ScreenBlueprint, gameplay);
        }
    }
    if (ours != was_ours) {
        entity[ScreenOutOfDate] = there != 0 ? 1 : entity[ScreenOutOfDate];
        if (ours) {
            ours_there.push_back(entity);
        } else {
            ours_there.erase(known);
        }
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%s: page %d, %s%s", ours ? "PC OPTIONS" : "SETTINGS", page,
                  there == 0         ? "new"
                  : ours != was_ours ? "made again"
                                     : "kept",
                  gameplay != 0 ? "" : ", GAMEPLAY is not known");
    Tell(text, data);
    return 0;
}

// The list of a page looks through its lines: lines(entity)
constexpr u64 LinesAt = 0x18ccfb0;
constexpr std::array<u8, 13> LinesCode = OpenCode;
constexpr u64 ElementNumber = 0xe0;
constexpr u64 ListLines = 0x100; // in the data of a list. How many there are is before the first
constexpr u32 FirstList = 9335408;     // "Camera" of the title: one with Off and On, one to choose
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
inline Listed<Item, 3> items{0, 0, 3, {{{"ID_PC_LOW", 0}, {"ID_PC_MEDIUM", 1}, {"ID_PC_HIGH", 0}}}};

struct alignas(16) Made {
    std::array<u8, 0x80> line{};
    std::array<u8, 0x80> value{};
};
inline std::array<Made, LineCount> made;
inline std::array<std::array<Listed<u64, 2>, 2>, 3> lists;

/// Makes a line of ours like one of the title's.
inline bool MakeLine(size_t which, u64 like) {
    const Line& line = Lines[which];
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
    put(to.line, LineName, line.name);
    put(to.line, LineAbout, line.about);
    put(to.line, LineValue, to.value.data());
    std::ranges::copy(value_like, to.value.begin());
    std::memcpy(to.value.data() + 8, &Held, sizeof(Held));
    to.value[11] &= static_cast<u8>(~HasId);
    put(to.value, ValueName, line.id);
    put(to.value, ValueId, line.id);
    if (line.list) {
        put(to.value, ValueItems, items.all.data());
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
    u32 count = 0;
    for (const size_t which : Tabs[tab].lines[block]) {
        if (which < LineCount && (block == 0 || !Lines[which].list) &&
            MakeLine(which, like[Lines[which].list ? 1 : 0])) {
            list.all[count++] = reinterpret_cast<u64>(made[which].line.data());
        }
    }
    list.count = count;
    if (count != 0) {
        Put(data + ListLines, ours);
    }
    char text[64];
    std::snprintf(text, sizeof(text), "PC OPTIONS: page %zu, block %zu: %u lines", tab, block, count);
    Tell(text, data);
    return 0;
}

// All of the title's settings are looked up by name: find(settings, name)
constexpr u64 FindAt = 0xc51eb0;
constexpr std::array<u8, 10> FindCode = RememberCode;
inline u64 BATTLEFRONT_ABI Find(void* settings, const char* name) {
    if (name == nullptr || name[0] != 'P' || name[1] != 'C' || name[2] != '_') {
        return 0;
    }
    const auto line = std::ranges::find(Lines, std::string_view{name},
                                        [](const Line& one) { return std::string_view{one.id}; });
    if (line == Lines.end()) {
        return 0;
    }
    Take();
    return reinterpret_cast<u64>(&values[static_cast<size_t>(line - Lines.begin())]);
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
constexpr u32 AudioIcon = static_cast<u32>(-1075161908);

inline const char* TextOf(u32 number) {
    if (inside == 0) {
        return nullptr;
    }
    switch (number) {
    case RootTitle:
        return "ID_PC_OPTIONS";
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
inline const u8* ShowsOf(u32 number) {
    static constexpr u8 No = 0;
    return inside != 0 && number == AudioIcon ? &No : nullptr;
}

/// Before the title looks up the words for an ID, for which it has room of 1024 bytes. A "yes" if
/// they are ours.
inline u64 BATTLEFRONT_ABI OwnWords(const char* id, char* to) {
    if (id == nullptr || std::strncmp(id, "ID_PC_", 6) != 0) {
        return 0;
    }
    const std::string_view asked{id};
    std::string_view text;
    if (asked == "ID_PC_TITLE") {
        text = Tabs[tab].title;
    } else if (asked == "ID_PC_HEADING_1" || asked == "ID_PC_HEADING_2") {
        text = Tabs[tab].headings[asked.back() - '1'];
    } else if (const auto word = std::ranges::find(Words, asked, &Word::id); word != Words.end()) {
        text = word->text;
    } else {
        return 0;
    }
    text = text.substr(0, MostWords);
    std::memcpy(to, text.data(), text.size());
    to[text.size()] = 0;
    return 1;
}

// There is no page of ours for AUDIO: its plate is not shown. A plate is a screen in a screen, and
// both get ready one after the other: init(plate) and init(what is on it)
constexpr u64 PlateAt = 0xc75df0;
constexpr std::array<u8, 13> PlateCode = OpenCode;
constexpr u64 OnPlateAt = 0xc784e0;
constexpr std::array<u8, 7> OnPlateCode{0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53};
constexpr u64 OnPlateParent = 0xf8;
constexpr u64 EntityShown = 0x4c;
inline void BATTLEFRONT_ABI NotePlate(u8* entity) {
    u64 data;
    if (inside == 0 || !Read(reinterpret_cast<u64>(entity) + EntityData, data)) {
        return;
    }
    // Its name is one of the addresses in its data.
    std::array<u64, 0x24> there;
    if (!Read(data + 0x18, there)) {
        return;
    }
    if (std::ranges::any_of(there, [](u64 one) {
            return one > 0x10000 && one < 0x800000000000 && Is(one, "AudioPlate");
        })) {
        entity[EntityShown] = 0;
    }
}
inline void BATTLEFRONT_ABI NoteOnPlate(u8* entity) {
    u64 parent;
    if (inside != 0 && Read(reinterpret_cast<u64>(entity) + OnPlateParent, parent) && parent != 0) {
        NotePlate(reinterpret_cast<u8*>(parent));
    }
}

// ---- Putting it into the title ----------------------------------------------------------------

/// Each time the title has read a file of data
inline u64 BATTLEFRONT_ABI NoteRead(const u8* reader) {
    if (std::memcmp(reader + ReaderId, PauseMenuId.data(), PauseMenuId.size()) != 0 ||
        reader[ReaderSwapped] != 0) {
        return 0;
    }
    {
        // A new scene: what was known of the last one may be gone.
        std::scoped_lock lock{guard};
        Leave();
        ours_there.clear();
    }
    u32 size;
    u8* data;
    std::memcpy(&size, reader + ReaderSize, sizeof(size));
    std::memcpy(&data, reader + ReaderData, sizeof(data));
    const bool added = data != nullptr && AddButton({data, size});
    Tell(added ? "PC OPTIONS is in the pause menu" : "The pause menu is another than known",
         reinterpret_cast<u64>(data));
    return 0;
}

/// "room" is the same as for BattlefrontFlight::Install. To be called after ButtonPage::Write, which
/// knows the title's words by how they begin, and before Install.
inline bool Install(u8* base, u8* room) {
    using namespace BattlefrontFlight;
    using After = void(BATTLEFRONT_ABI*)(u8*);
    const auto is = [base](u64 at, const auto& code) {
        return std::memcmp(base + at, code.data(), code.size()) == 0;
    };
    if (hooks.copy == nullptr || !is(ReadAt, ReadCode) || !is(RememberAt, RememberCode) ||
        !is(ReadyAt, ReadyCode) || !is(OpenAt, OpenCode) || !is(LinesAt, LinesCode) ||
        !is(FindAt, FindCode) || !is(ResetAt, ResetCode) || !is(PlateAt, PlateCode) ||
        !is(OnPlateAt, OnPlateCode) || !is(ButtonPage::WordsAt, ButtonPage::WordsCode)) {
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
    const auto before = [&](u64 at, size_t moved, auto function) {
        const u8* const stub = next();
        code.Bytes(0x57, 0x56, 0x52, 0x51);       // push rdi, rsi, rdx, rcx
        code.Bytes(0x41, 0x50, 0x41, 0x51);       // push r8, r9
        code.Bytes(0x48, 0x83, 0xec, 0x08);       // sub rsp, 8
        code.Bytes(0x48, 0xb8);                   // mov rax, function
        code.Address(reinterpret_cast<u64>(function));
        code.Bytes(0xff, 0xd0);                   // call rax
        code.Bytes(0x48, 0x83, 0xc4, 0x08);       // add rsp, 8
        code.Bytes(0x41, 0x59, 0x41, 0x58);       // pop r9, r8
        code.Bytes(0x59, 0x5a, 0x5e, 0x5f);       // pop rcx, rdx, rsi, rdi
        code.Bytes(0x48, 0x85, 0xc0, 0x74, 0x01); // test rax, rax; je +1
        code.Bytes(0xc3);                         // ret
        code.Copy(base + at, moved);
        code.Jump(base + at + moved);
        detour(base + at, stub, moved);
    };
    before(RememberAt, RememberCode.size(), &NoteChoice);
    before(ReadyAt, ReadyCode.size(), &NoteReady);
    before(OpenAt, OpenCode.size(), &NoteOpen);
    before(LinesAt, LinesCode.size(), &NoteLines);
    before(FindAt, FindCode.size(), &Find);
    before(ButtonPage::WordsAt, ButtonPage::WordsCode.size(), &OwnWords);

    // After one of them has done its work
    const auto after = [&](u64 at, size_t moved, After function) {
        const u8* const whole = next();
        code.Copy(base + at, moved);
        code.Jump(base + at + moved);
        const u8* const stub = next();
        code.Bytes(0x53, 0x48, 0x89, 0xfb); // push rbx; mov rbx, rdi
        code.Jump(whole);
        code.at[-5] = 0xe8;                 // call whole
        code.Bytes(0x48, 0x89, 0xdf);       // mov rdi, rbx
        code.Bytes(0x48, 0xb8);             // mov rax, function
        code.Address(reinterpret_cast<u64>(function));
        code.Bytes(0xff, 0xd0, 0x5b, 0xc3); // call rax; pop rbx; ret
        detour(base + at, stub, moved);
    };
    after(PlateAt, PlateCode.size(), &NotePlate);
    after(OnPlateAt, OnPlateCode.size(), &NoteOnPlate);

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
