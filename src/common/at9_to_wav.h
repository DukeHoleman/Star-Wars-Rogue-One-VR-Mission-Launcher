// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// "--at9-to-wav <in> <out>": turns the theme of a title (sce_sys/snd0.at9) into a file that any
// player can use, for launchers. The ends are faded, so that it can be repeated.

#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "common/types.h"

extern "C" {
#include <libatrac9.h>
}

namespace Common {

inline bool At9ToWav(const std::filesystem::path& from, const std::filesystem::path& to) {
    std::ifstream in{from, std::ios::binary};
    const std::vector<u8> file{std::istreambuf_iterator<char>{in}, {}};
    const auto word = [&file](size_t at) {
        u32 value;
        std::memcpy(&value, file.data() + at, sizeof(value));
        return value;
    };
    if (file.size() < 12 || std::memcmp(file.data(), "RIFF", 4) != 0 ||
        std::memcmp(file.data() + 8, "WAVE", 4) != 0) {
        return false;
    }
    unsigned char config[ATRAC9_CONFIG_DATA_SIZE]{};
    u32 length = 0;
    u32 delay = 0;
    size_t data = 0;
    size_t data_size = 0;
    for (size_t at = 12; at + 8 <= file.size();) {
        const u32 size = word(at + 4);
        const size_t body = at + 8;
        const size_t left = file.size() - body;
        if (std::memcmp(file.data() + at, "data", 4) == 0) {
            data = body;
            data_size = std::min<size_t>(size, left);
            break;
        }
        if (size > left) {
            return false;
        }
        if (std::memcmp(file.data() + at, "fmt ", 4) == 0 && size >= 52) {
            std::memcpy(config, file.data() + body + 44, sizeof(config));
        } else if (std::memcmp(file.data() + at, "fact", 4) == 0 && size >= 8) {
            length = word(body);
            delay = word(body + 4);
        }
        at = body + size + (size & 1);
    }
    void* const decoder = data != 0 && config[0] == 0xFE ? Atrac9GetHandle() : nullptr;
    if (decoder == nullptr) {
        return false;
    }
    Atrac9CodecInfo info{};
    std::vector<s16> sound;
    if (Atrac9InitDecoder(decoder, config) == 0 && Atrac9GetCodecInfo(decoder, &info) == 0 &&
        info.superframeSize > 0) {
        std::vector<s16> frame(static_cast<size_t>(info.frameSamples) * info.channels);
        const size_t block = static_cast<size_t>(info.superframeSize);
        bool good = true;
        for (size_t at = 0; good && at + block <= data_size; at += block) {
            // Some frames, and room left over at the end.
            size_t inside = 0;
            for (int i = 0; good && i < info.framesInSuperframe && inside < block; ++i) {
                int used = 0;
                good = Atrac9Decode(decoder, file.data() + data + at + inside,
                                    static_cast<int>(block - inside), frame.data(), &used,
                                    0) == 0 &&
                       used > 0;
                if (good) {
                    sound.insert(sound.end(), frame.begin(), frame.end());
                    inside += static_cast<size_t>(used);
                }
            }
        }
    }
    Atrac9ReleaseHandle(decoder);
    const size_t channels = info.channels > 0 ? static_cast<size_t>(info.channels) : 1;
    sound.erase(sound.begin(),
                sound.begin() + static_cast<s64>(std::min(sound.size(), delay * channels)));
    if (length != 0 && sound.size() > length * channels) {
        sound.resize(length * channels);
    }
    if (sound.empty()) {
        return false;
    }
    const size_t samples = sound.size() / channels;
    const size_t fade = std::min<size_t>(samples / 2, static_cast<size_t>(info.samplingRate));
    for (size_t i = 0; i < fade; ++i) {
        const float level = static_cast<float>(i) / static_cast<float>(fade);
        for (size_t c = 0; c < channels; ++c) {
            s16& first = sound[i * channels + c];
            s16& last = sound[(samples - 1 - i) * channels + c];
            first = static_cast<s16>(static_cast<float>(first) * level);
            last = static_cast<s16>(static_cast<float>(last) * level);
        }
    }

    const u32 bytes = static_cast<u32>(sound.size() * sizeof(s16));
    std::ofstream out{to, std::ios::binary | std::ios::trunc};
    const auto put = [&out](auto value) {
        out.write(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    out.write("RIFF", 4);
    put(u32{36 + bytes});
    out.write("WAVEfmt ", 8);
    put(u32{16});
    put(u16{1});
    put(static_cast<u16>(channels));
    put(static_cast<u32>(info.samplingRate));
    put(static_cast<u32>(info.samplingRate * channels * sizeof(s16)));
    put(static_cast<u16>(channels * sizeof(s16)));
    put(u16{16});
    out.write("data", 4);
    put(bytes);
    out.write(reinterpret_cast<const char*>(sound.data()), bytes);
    out.close();
    return out.good();
}

} // namespace Common
