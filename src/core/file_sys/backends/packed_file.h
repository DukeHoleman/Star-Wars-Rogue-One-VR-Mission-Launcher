// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Large files of a title of which only some parts were kept, one after the other. The title finds
// them at their old places and at their old length; what was left out reads as zeros.
//
// "vr-parts.txt" in the title's folder tells what was kept, in blocks of 65536 bytes:
//   cas|<file>|<full length>|<blocks left out>+<blocks kept>,<left out>+<kept>,...

#pragma once

#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common/io_file.h"
#include "common/string_util.h"
#include "common/types.h"
#include "core/file_sys/ifile.h"

namespace Core::FileSys {

struct PackedParts {
    static constexpr u64 Block = 65536;
    struct Part {
        u64 begin;  // in the full file
        u64 end;
        u64 stored; // where it is in the kept file
    };
    std::vector<Part> parts;
    u64 full_size{};
    u64 kept_size{};
};

using PackedList = std::unordered_map<std::string, std::shared_ptr<const PackedParts>>;

inline PackedList LoadPackedList(const std::filesystem::path& path) {
    PackedList list;
    std::ifstream in{path, std::ios::binary};
    const auto number = [](std::string_view text, u64& out) {
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
        return error == std::errc{} && end == text.data() + text.size();
    };
    for (std::string line; std::getline(in, line);) {
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        std::string_view rest{line};
        if (!rest.starts_with("cas|")) {
            continue;
        }
        rest.remove_prefix(4);
        const size_t name_end = rest.find('|');
        const size_t size_end = rest.find('|', name_end + 1);
        if (name_end == rest.npos || size_end == rest.npos) {
            continue;
        }
        auto file = std::make_shared<PackedParts>();
        if (!number(rest.substr(name_end + 1, size_end - name_end - 1), file->full_size)) {
            continue;
        }
        const std::string name = Common::ToLower(std::string{rest.substr(0, name_end)});
        rest.remove_prefix(size_end + 1);
        u64 at = 0;
        bool good = true;
        while (good && !rest.empty()) {
            const size_t comma = std::min(rest.find(','), rest.size());
            const std::string_view item = rest.substr(0, comma);
            rest.remove_prefix(std::min(comma + 1, rest.size()));
            const size_t plus = item.find('+');
            u64 skip{}, count{};
            good = plus != item.npos && number(item.substr(0, plus), skip) &&
                   number(item.substr(plus + 1), count) && count != 0;
            const u64 begin = (at + skip) * PackedParts::Block;
            const u64 end = std::min((at + skip + count) * PackedParts::Block, file->full_size);
            good = good && begin < end;
            if (good) {
                file->parts.push_back({begin, end, file->kept_size});
                file->kept_size += end - begin;
                at += skip + count;
            }
        }
        if (good) {
            list.insert_or_assign(name, std::move(file));
        }
    }
    return list;
}

class PackedFile final : public IFile {
public:
    PackedFile(std::unique_ptr<IFile> stored, std::shared_ptr<const PackedParts> layout)
        : m_stored(std::move(stored)), m_layout(std::move(layout)) {}

    s64 Read(void* dst, u64 size) override {
        if (!IsOpen()) {
            return -1;
        }
        const u64 total = m_at < m_layout->full_size
                              ? std::min(size, m_layout->full_size - m_at)
                              : 0;
        u8* out = static_cast<u8*>(dst);
        const auto& parts = m_layout->parts;
        auto part = std::ranges::upper_bound(parts, m_at, {}, &PackedParts::Part::end);
        for (u64 left = total; left > 0;) {
            u64 count = left;
            if (part == parts.end() || m_at < part->begin) {
                if (part != parts.end()) {
                    count = std::min(count, part->begin - m_at);
                }
                std::memset(out, 0, count);
            } else {
                count = std::min(count, part->end - m_at);
                if (!m_stored->Seek(static_cast<s64>(part->stored + m_at - part->begin),
                                    Common::FS::SeekOrigin::SetOrigin) ||
                    m_stored->Read(out, count) != static_cast<s64>(count)) {
                    return -1;
                }
            }
            out += count;
            m_at += count;
            left -= count;
            if (part != parts.end() && m_at == part->end) {
                ++part;
            }
        }
        return static_cast<s64>(total);
    }

    s64 Write(const void*, u64) override {
        return -1;
    }

    bool Seek(s64 offset, Common::FS::SeekOrigin origin) override {
        s64 from = 0;
        if (origin == Common::FS::SeekOrigin::CurrentPosition) {
            from = static_cast<s64>(m_at);
        } else if (origin == Common::FS::SeekOrigin::End) {
            from = static_cast<s64>(m_layout->full_size);
        }
        if (from + offset < 0) {
            return false;
        }
        m_at = static_cast<u64>(from + offset);
        return true;
    }

    u64 Tell() const override {
        return m_at;
    }

    u64 Size() const override {
        return m_layout->full_size;
    }

    bool Flush() override {
        return true;
    }

    bool IsOpen() const override {
        return m_stored->IsOpen();
    }

    std::optional<std::filesystem::path> GetMetadataHostPath() const override {
        return m_stored->GetHostPath();
    }

    void Stat(FileStat& out) override {
        m_stored->Stat(out);
        out.size = m_layout->full_size;
    }

private:
    std::unique_ptr<IFile> m_stored;
    std::shared_ptr<const PackedParts> m_layout;
    u64 m_at{};
};

} // namespace Core::FileSys
