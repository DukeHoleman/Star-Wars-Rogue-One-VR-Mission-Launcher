// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// "--ea-sound-to-wav <in> <out>": turns a short sound of a Frostbite title (EALayer3, one channel)
// into a file that any player can use, for launchers.
//
// The numbers of the blocks have their highest byte first:
//   48 <size:24> <codec, channels, rate> <flags, samples>
//   44 <size:24> <samples> frames...
//   45 the end
// A frame is <length and mark:16> [<samples kept as they are, twice:32>] <MP3 frame> [<samples>].

#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>
#include <vector>

#include <minimp3.h>

#include "common/types.h"

namespace Common {

inline bool EaSoundToWav(const std::filesystem::path& from, const std::filesystem::path& to) {
    std::ifstream in{from, std::ios::binary};
    const std::vector<u8> file{std::istreambuf_iterator<char>{in}, {}};
    const auto word = [&file](size_t at) {
        return u32{file[at]} << 24 | u32{file[at + 1]} << 16 | u32{file[at + 2]} << 8 |
               u32{file[at + 3]};
    };
    if (file.size() < 12 || file[0] != 0x48) {
        return false;
    }
    const u32 kind = word(4);
    const u32 codec = kind >> 24 & 15;
    const u32 rate = kind & 0x3FFFF;
    const size_t samples = word(8) & 0x1FFFFFFF;
    if (codec != 11 || (kind >> 18 & 63) != 0 || rate == 0 || samples == 0 ||
        samples > size_t{rate} * 60) {
        return false;
    }
    std::vector<s16> sound;
    mp3dec_t decoder;
    mp3dec_init(&decoder);
    for (size_t at = word(0) & 0xFFFFFF; at + 8 <= file.size() && file[at] == 0x44;) {
        const size_t size = word(at) & 0xFFFFFF;
        if (size < 8 || size > file.size() - at) {
            return false;
        }
        const u8* data = file.data() + at + 8;
        const u8* const end = file.data() + at + size;
        while (end - data >= 2) {
            u16 mark;
            std::memcpy(&mark, data, sizeof(mark));
            const size_t length = mark & 0x1FFF;
            if (length == 0) {
                break;
            }
            const bool has_plain = (mark & 0x8000) != 0;
            const size_t head = has_plain ? 6 : 2;
            if (length < head || length > static_cast<size_t>(end - data)) {
                return false;
            }
            u32 plain = 0;
            if (has_plain) {
                std::memcpy(&plain, data + 2, sizeof(plain));
                if (plain > MINIMP3_MAX_SAMPLES_PER_FRAME ||
                    plain * sizeof(s16) > length - head) {
                    return false;
                }
            }
            const size_t plain_size = plain * sizeof(s16);
            mp3d_sample_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME]{};
            mp3dec_frame_info_t info{};
            const int got = mp3dec_decode_frame(
                &decoder, data + head, static_cast<int>(length - head - plain_size), frame, &info);
            if (info.frame_bytes == 0 || (got > 0 && info.channels != 1)) {
                return false;
            }
            // Those kept as they are take the place of as many decoded ones.
            if (plain != 0) {
                const size_t before = sound.size();
                sound.resize(before + plain);
                std::memcpy(sound.data() + before, data + length - plain_size, plain_size);
            }
            for (int i = static_cast<int>(plain); i < 1152; ++i) {
                if constexpr (std::is_same_v<mp3d_sample_t, float>) {
                    sound.push_back(static_cast<s16>(
                        std::clamp(static_cast<float>(frame[i]) * 32768.0f, -32768.0f, 32767.0f)));
                } else {
                    sound.push_back(static_cast<s16>(frame[i]));
                }
            }
            data += length;
        }
        at += size;
    }
    if (sound.size() < samples) {
        return false;
    }
    sound.resize(samples);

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
    put(u16{1});
    put(rate);
    put(static_cast<u32>(rate * sizeof(s16)));
    put(static_cast<u16>(sizeof(s16)));
    put(u16{16});
    out.write("data", 4);
    put(bytes);
    out.write(reinterpret_cast<const char*>(sound.data()), bytes);
    out.close();
    return out.good();
}

} // namespace Common
