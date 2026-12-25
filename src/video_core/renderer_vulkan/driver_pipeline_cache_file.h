// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace Vulkan::DriverCacheFile {
constexpr std::uint64_t MaxBytes = 64ull * 1024 * 1024;
struct Identity {
    std::uint32_t vendor{}, device{}, driver{};
    std::array<std::uint8_t, 16> uuid{};
};
struct Header {
    std::array<char, 8> magic{};
    Identity identity{};
    std::uint64_t size{}, checksum{};
};
inline std::uint64_t Checksum(std::span<const std::uint8_t> data) {
    std::uint64_t h = 14695981039346656037ull;
    for (auto byte : data) { h ^= byte; h *= 1099511628211ull; }
    return h;
}
inline std::vector<std::uint8_t> Load(const std::filesystem::path& path, const Identity& id) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto length = in.tellg();
    if (length < static_cast<std::streamoff>(sizeof(Header)) ||
        length > static_cast<std::streamoff>(MaxBytes + sizeof(Header))) return {};
    in.seekg(0);
    Header header{};
    in.read(reinterpret_cast<char*>(&header), sizeof header);
    const std::array<char,8> magic{'H','T','L','V','K','C','0','1'};
    if (!in || header.magic != magic || header.identity.vendor != id.vendor ||
        header.identity.device != id.device || header.identity.driver != id.driver ||
        header.identity.uuid != id.uuid || header.size < 32 || header.size > MaxBytes ||
        header.size != static_cast<std::uint64_t>(length) - sizeof(Header)) return {};
    std::vector<std::uint8_t> data(static_cast<size_t>(header.size));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!in || Checksum(data) != header.checksum) return {};
    return data;
}
inline bool Save(const std::filesystem::path& path, const Identity& id,
                 std::span<const std::uint8_t> data) {
    if (data.size() < 32 || data.size() > MaxBytes) return false;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    Header header{};
    header.magic = {'H','T','L','V','K','C','0','1'};
    header.identity = id; header.size = data.size(); header.checksum = Checksum(data);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(&header), sizeof header);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.flush();
    return bool(out);
}
}
