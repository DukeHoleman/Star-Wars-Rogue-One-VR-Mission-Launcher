// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "common/types.h"
#include "core/file_sys/ifile.h"

namespace Core::FileSys {

/// A file that reads as something else than what is stored. That is in memory only: the file itself
/// stays as it is, and nothing can be written to it this way.
class ReplacedFile final : public IFile {
public:
    using Contents = std::shared_ptr<const std::vector<u8>>;

    ReplacedFile(std::unique_ptr<IFile> stored, Contents contents)
        : m_stored(std::move(stored)), m_contents(std::move(contents)) {}

    s64 Read(void* dst, u64 size) override {
        if (!IsOpen()) {
            return -1;
        }
        const u64 count = m_at < Size() ? std::min(size, Size() - m_at) : 0;
        if (count != 0) {
            std::memcpy(dst, m_contents->data() + m_at, count);
        }
        m_at += count;
        return static_cast<s64>(count);
    }

    s64 Write(const void*, u64) override {
        return -1;
    }

    bool Seek(s64 offset, Common::FS::SeekOrigin origin) override {
        s64 from = 0;
        if (origin == Common::FS::SeekOrigin::CurrentPosition) {
            from = static_cast<s64>(m_at);
        } else if (origin == Common::FS::SeekOrigin::End) {
            from = static_cast<s64>(Size());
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
        return m_contents->size();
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
        out.size = Size();
    }

private:
    std::unique_ptr<IFile> m_stored;
    Contents m_contents;
    u64 m_at{};
};

} // namespace Core::FileSys
