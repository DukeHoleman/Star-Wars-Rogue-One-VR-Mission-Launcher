// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstring>
#include <span>
#include <string_view>

#include "common/types.h"
#include "core/battlefront_flight.h"

/// Star Wars Battlefront (CUSA00640, 01.12): a button of our own in the pause menu of its X-wing VR
/// mission. The menu (XP_VR/UI/InGame/InGameMenu/InGameMenuChallengesScreen_VR) is all data: what is
/// on it, where, and what happens when it is pressed. One of its buttons is never shown, the one
/// that sets up the headset. It has a place below the others, which the menu itself moves up if
/// some of those are missing. That one is taken: it is shown, under another name, and does what
/// "Settings" does. Only what the title has read into memory changes.
namespace Core::BattlefrontMenu {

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

/// The words of ours, by the IDs that stand for them in the title's data.
constexpr std::string_view OptionsId = "ID_PC_OPTIONS";
constexpr std::string_view OptionsWords = "PC Options";

struct Change {
    u32 at;
    u32 was;
    u32 becomes;
};
constexpr u32 Properties = 25380 - 18800; // a list of what goes from one object to another
constexpr u32 Events = 27084 - 18800;     // a list of what happens after what
constexpr u32 Entry = 20;                 // from, to, which, which there, how
constexpr u32 Pressed = 1975570652;
constexpr std::array<Change, 9> Changes{{
    // Whether it is shown is not asked any more. (Instead, it is given its text twice.)
    {Properties + 51 * Entry, 37, 71},
    {Properties + 51 * Entry + 8, 1490872173, 2354429860},
    {Properties + 51 * Entry + 12, 901540267, 227868805},
    {Properties + 51 * Entry + 16, 34, 18},
    // Pressed, it no longer notes that it was, but tells what "Settings" tells ...
    {Events + 30 * Entry + 4, 31, 37},
    {Events + 30 * Entry + 12, 714915618, 1201130215},
    // ... and does not ask whether the player is sure: this waits for what never happens.
    {Events + 31 * Entry + 8, Pressed, 1},
    {Events + 32 * Entry + 8, Pressed, 1},
    // (To know the button by: that these two are its.)
    {Events + 32 * Entry, 12, 12},
}};
constexpr u32 TextIdAt = 19518 - 18800;
constexpr std::string_view TextId{"ID_VR_RECALIBRATEHMD_BUTTON\0", 28};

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
    std::memcpy(data.data() + TextIdAt, OptionsId.data(), OptionsId.size());
    return true;
}

/// Each time the title has read a file of data
inline void BATTLEFRONT_ABI NoteRead(const u8* reader) {
    if (std::memcmp(reader + ReaderId, PauseMenuId.data(), PauseMenuId.size()) != 0 ||
        reader[ReaderSwapped] != 0) {
        return;
    }
    u32 size;
    u8* data;
    std::memcpy(&size, reader + ReaderSize, sizeof(size));
    std::memcpy(&data, reader + ReaderData, sizeof(data));
    const bool added = data != nullptr && AddButton({data, size});
    if (BattlefrontFlight::hooks.tell != nullptr) {
        BattlefrontFlight::hooks.tell(added ? "PC Options is in the pause menu"
                                            : "The pause menu is another than known",
                                      reinterpret_cast<u64>(data));
    }
}

/// Before the title looks up the words for an ID, for which it has room of 1024 bytes. A "yes" if
/// they are ours.
inline bool BATTLEFRONT_ABI OwnWords(const char* id, char* to) {
    if (id == nullptr || id[0] != 'I' || std::string_view{id} != OptionsId) {
        return false;
    }
    std::memcpy(to, OptionsWords.data(), OptionsWords.size());
    to[OptionsWords.size()] = 0;
    return true;
}

/// "room" is the same as for BattlefrontFlight::Install. To be called after ButtonPage::Write, which
/// knows the title's words by how they begin.
inline bool Install(u8* base, u8* room) {
    using namespace BattlefrontFlight;
    u8* const read = base + ReadAt;
    u8* const words = base + ButtonPage::WordsAt;
    if (std::memcmp(read, ReadCode.data(), ReadCode.size()) != 0 ||
        std::memcmp(words, ButtonPage::WordsCode.data(), ButtonPage::WordsCode.size()) != 0) {
        return false;
    }
    u8* const note = room + 0x900;
    Writer code{note};
    code.Bytes(0x51, 0x52, 0x41, 0x50, 0x41, 0x51); // push rcx, rdx, r8, r9
    code.Bytes(0x4c, 0x89, 0xef);                   // mov rdi, r13
    code.Bytes(0x48, 0xb8);                         // mov rax, NoteRead
    code.Address(reinterpret_cast<u64>(&NoteRead));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x41, 0x59, 0x41, 0x58, 0x5a, 0x59); // pop r9, r8, rdx, rcx
    code.Copy(read, ReadCode.size());
    code.Jump(read + ReadCode.size());

    u8* const own = room + 0x940;
    code.at = own;
    code.Bytes(0x57, 0x56, 0x48, 0x83, 0xec, 0x08); // push rdi, rsi; sub rsp, 8
    code.Bytes(0x48, 0xb8);                         // mov rax, OwnWords
    code.Address(reinterpret_cast<u64>(&OwnWords));
    code.Bytes(0xff, 0xd0);                         // call rax
    code.Bytes(0x48, 0x83, 0xc4, 0x08, 0x5e, 0x5f); // add rsp, 8; pop rsi, rdi
    code.Bytes(0x84, 0xc0, 0x74, 0x01, 0xc3);       // test al, al; je +1; ret
    code.Copy(words, ButtonPage::WordsCode.size());
    code.Jump(words + ButtonPage::WordsCode.size());

    const auto detour = [](u8* from, const u8* to, size_t moved) {
        Writer jump{from};
        jump.Jump(to);
        std::memset(jump.at, 0x90, moved - 5);
    };
    detour(read, note, ReadCode.size());
    detour(words, own, ButtonPage::WordsCode.size());
    return true;
}

} // namespace Core::BattlefrontMenu
