// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "common/types.h"

/// Star Wars Battlefront (CUSA00640, 01.12) starts at the menu of its X-wing VR mission if a few of
/// its settings say so. The same edits are in launcher/Builder.cs and in
/// tools/Patch-GameFile-to-Boot-to-VR-Mission.ps1, which make them in a copy of the file.
namespace Core::BattlefrontStart {

inline constexpr std::string_view SettingsFile = "/Patch/initfs_Gen4b";

/// FNV-1a, to know the file by. (It does not have to withstand anybody.)
constexpr u64 Fingerprint(std::span<const u8> data) {
    u64 hash = 0xcbf29ce484222325;
    for (const u8 byte : data) {
        hash = (hash ^ byte) * 0x100000001b3;
    }
    return hash;
}
inline constexpr u64 Stock = 0x7dc32a1a3a793cfa;
inline constexpr u64 Ready = 0x78bae1f127b71a1c;

/// Where, how many bytes go, and what comes there
struct Edit {
    size_t at;
    size_t old_size;
    std::string_view fresh;
};
using namespace std::string_view_literals;
inline constexpr std::array<Edit, 5> Edits{{
    // The length of it all
    {1, 2, "\xae\x89"sv},
    // Render.ResolutionScaleDynamicEnabled
    {180874, 5, "false"sv},
    // The lengths around Scripts/Game.cfg
    {186849, 47,
     "\x94\x9b\x02\x02$file\0\x89\x9b\x02\x07name\0\x11Scripts/Game.cfg\0\x13payload\0\xe4"sv},
    // Game.Level
    {187707, 24,
     "XP_VR/Levels/Space/Space_VR/Space_VR\r\n\tGame.StartPoint FrontEndFlow\r\n"
     "\tGame.DefaultLayerInclusion GameMode=Coop1p"sv},
    // The difficulty that the mission's own menu would set
    {203944, 1, "7"sv},
}};

/// The settings with which it starts there, or nothing if this is not the file of update 01.12.
inline std::optional<std::vector<u8>> AtMissionMenu(std::span<const u8> settings) {
    if (Fingerprint(settings) != Stock) {
        return std::nullopt;
    }
    std::vector<u8> done;
    done.reserve(settings.size() + 128);
    size_t at = 0;
    for (const Edit& edit : Edits) {
        done.insert(done.end(), settings.begin() + at, settings.begin() + edit.at);
        done.insert(done.end(), edit.fresh.begin(), edit.fresh.end());
        at = edit.at + edit.old_size;
    }
    done.insert(done.end(), settings.begin() + at, settings.end());
    if (Fingerprint(done) != Ready) {
        return std::nullopt;
    }
    return done;
}

/// Settings that start at the mission's menu start in its asteroids instead. The name takes the
/// same room, so nothing moves. False if they start elsewhere.
inline bool AtAsteroids(std::vector<u8>& settings) {
    constexpr std::string_view Menu = "Game.StartPoint FrontEndFlow\r\n"sv;
    constexpr std::string_view Asteroids = "Game.StartPoint    Asteroids\r\n"sv;
    static_assert(Menu.size() == Asteroids.size());
    const auto found = std::search(settings.begin(), settings.end(), Menu.begin(), Menu.end());
    if (found == settings.end()) {
        return false;
    }
    std::ranges::copy(Asteroids, found);
    return true;
}

/// The world is shown this many hundredths of a second late (10 as made): the line for it is
/// changed, whatever else is in the file. A letter of the note above it makes room for the second
/// digit, so nothing moves. False if the line is not there as made.
inline bool ShowLate(std::vector<u8>& settings, int hundredths) {
    constexpr std::string_view AsMade =
        "# Interpolation Networking Fix\r\n\tNetwork.SinglePlayerTimeNudge 0.1\r\n"sv;
    std::array<char, AsMade.size() + 1> line{};
    if (hundredths < 0 || hundredths > 99) {
        return false;
    }
    constexpr std::string_view Before =
        "# Interpolation Networking Fi\r\n\tNetwork.SinglePlayerTimeNudge 0."sv;
    static_assert(Before.size() + 4 == AsMade.size());
    auto end = std::ranges::copy(Before, line.begin()).out;
    *end++ = static_cast<char>('0' + hundredths / 10);
    *end++ = static_cast<char>('0' + hundredths % 10);
    *end++ = '\r';
    *end++ = '\n';
    const auto found = std::search(settings.begin(), settings.end(), AsMade.begin(), AsMade.end());
    if (found == settings.end()) {
        return false;
    }
    std::copy_n(line.begin(), AsMade.size(), found);
    return true;
}

} // namespace Core::BattlefrontStart
