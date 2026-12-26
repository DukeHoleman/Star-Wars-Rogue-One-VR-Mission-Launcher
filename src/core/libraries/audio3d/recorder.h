// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Writes down every sound that a title plays through 3D objects, each on its own, to find out where
// one breaks off. Only if there is a file "record-sound" in the user folder; then "sound.rec" next
// to it gets up to 1.5 GB.
//
// Little endian, one after the other: <entry:32> <object:32> <kind:32> <gain, x, y, z: 4 floats>
// and for kind 0 (a sound) and 1 (what is heard, left and right) 256 frames of 16 bits.
// Kind 2: the object was taken, 3: it was given back.

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "common/path_util.h"
#include "common/types.h"

namespace Libraries::Audio3d {

class Recorder {
public:
    enum class Kind : u32 { Sound, Heard, Taken, GivenBack };

    static Recorder& Instance() {
        static Recorder recorder;
        return recorder;
    }

    bool on{false};
    u32 entry{0};

    void Write(Kind kind, u32 object, const float (&values)[4], const s16* samples, u32 count) {
        if (!on) {
            return;
        }
        std::scoped_lock lock{mutex};
        const u32 head[3] = {entry, object, static_cast<u32>(kind)};
        Put(head, sizeof(head));
        Put(values, sizeof(values));
        Put(samples, count * sizeof(s16));
        written += sizeof(head) + sizeof(values) + count * sizeof(s16);
        if (written > 1'500'000'000) {
            on = false;
        }
        if (waiting.size() > 1'000'000 || !on) {
            wake.notify_one();
        }
    }

private:
    Recorder() {
        const auto& folder = Common::FS::GetUserPath(Common::FS::PathType::UserDir);
        std::error_code ec;
        if (!std::filesystem::exists(folder / "record-sound", ec)) {
            return;
        }
        file.open(folder / "sound.rec", std::ios::binary | std::ios::trunc);
        on = file.good();
        if (on) {
            writer = std::jthread([this](std::stop_token stop) {
                std::vector<u8> now;
                while (!stop.stop_requested()) {
                    {
                        std::unique_lock lock{mutex};
                        wake.wait_for(lock, std::chrono::milliseconds(500));
                        std::swap(now, waiting);
                    }
                    file.write(reinterpret_cast<const char*>(now.data()),
                               static_cast<std::streamsize>(now.size()));
                    file.flush();
                    now.clear();
                }
            });
        }
    }

    void Put(const void* data, size_t size) {
        const auto* const bytes = static_cast<const u8*>(data);
        waiting.insert(waiting.end(), bytes, bytes + size);
    }

    std::mutex mutex;
    std::condition_variable wake;
    std::vector<u8> waiting;
    std::ofstream file;
    u64 written{0};
    std::jthread writer;
};

} // namespace Libraries::Audio3d
