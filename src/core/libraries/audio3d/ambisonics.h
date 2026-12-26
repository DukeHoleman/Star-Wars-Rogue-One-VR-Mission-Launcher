// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Sound of which the parts belong to directions instead of speakers (B-format), as titles hand it
// to objects with the "ambisonics" attribute: one for how loud it is whatever the direction, one
// for ahead less behind, one for left less right and so on. None of them is a sound of its own.
// Added up as if they were, a sound is twice too loud ahead on the left and gone behind on the
// right.
//
// What is made of them here is what two ears hear: a round head with the ears at the sides, flat
// straight ahead and duller behind. Height is not told apart. Sounds that have a place are split into
// such parts here too.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "common/types.h"

namespace Libraries::Audio3d {

class AmbisonicsToEars {
public:
    static constexpr u32 NumChannels = 16; // W X Y Z R S T U V K L M N O P Q
    static constexpr u32 Taps = 64;

    /// Where to add "frames" samples of a channel for the next Finish. Starts out silent.
    float* Channel(u32 channel, u32 frames) {
        const u32 part = PartOf[channel];
        if (part == None) {
            return nullptr;
        }
        Prepare(frames);
        left_over = Taps + frames;
        return lines[part].data() + Taps - 1;
    }

    static constexpr u32 Parts = 7;
    using Shares = std::array<float, Parts>;

    /// How much of a sound at one place goes to each part. x is right, y up, z ahead; "spread" is
    /// the angle over which it seems to come from, all around for 2 pi.
    static Shares From(float x, float y, float z, float spread) {
        const float flat = std::sqrt(x * x + z * z);
        const float away = std::sqrt(flat * flat + y * y);
        Shares shares{0.70710678f};
        if (flat < 1e-6f) {
            return shares;
        }
        const float ahead = z / flat;
        const float left = -x / flat;
        const float level = flat / away;
        const float half = std::clamp(spread, 0.0f, 6.2831853f) * 0.5f;
        const auto narrow = [half](float order) {
            const float at = half * order;
            return at < 1e-3f ? 1.0f : std::sin(at) / at;
        };
        const float one = narrow(1.0f) * level;
        const float two = narrow(2.0f) * level * level;
        const float three = narrow(3.0f) * level * level * level;
        const float ahead2 = ahead * ahead - left * left;
        const float left2 = 2.0f * ahead * left;
        shares[1] = one * ahead;
        shares[2] = one * left;
        shares[3] = two * ahead2;
        shares[4] = two * left2;
        shares[5] = three * (ahead2 * ahead - left2 * left);
        shares[6] = three * (left2 * ahead + ahead2 * left);
        return shares;
    }

    /// Adds a sound that moves from one place to another meanwhile.
    template <class Sample>
    void Add(const Sample& sample, u32 count, u32 frames, const Shares& from, const Shares& to) {
        Prepare(frames);
        left_over = Taps + frames;
        for (u32 part = 0; part < Parts; ++part) {
            float* const out = lines[part].data() + Taps - 1;
            const float step = (to[part] - from[part]) / static_cast<float>(count);
            for (u32 i = 0; i < count; ++i) {
                out[i] += sample(i) * (from[part] + step * static_cast<float>(i + 1));
            }
        }
    }

    /// Adds what the ears hear to left and right, after each other in "stereo".
    void Finish(float* stereo, u32 frames) {
        if (left_over == 0) {
            return;
        }
        Prepare(frames);
        for (u32 i = 0; i < frames; ++i) {
            // The ears are the same but for left and right.
            float both = 0.0f;
            float sides = 0.0f;
            for (u32 part = 0; part < Parts; ++part) {
                const float* const line = lines[part].data() + i;
                const auto& filter = Filters[part];
                float sum = 0.0f;
                for (u32 tap = 0; tap < Taps; ++tap) {
                    sum += filter[Taps - 1 - tap] * line[tap];
                }
                (IsSide[part] ? sides : both) += sum;
            }
            stereo[i * 2] += both + sides;
            stereo[i * 2 + 1] += both - sides;
        }
        for (auto& line : lines) {
            std::memmove(line.data(), line.data() + frames, (Taps - 1) * sizeof(float));
            std::fill_n(line.begin() + Taps - 1, frames, 0.0f);
        }
        left_over -= std::min(left_over, frames);
    }

private:
    static constexpr u32 None = Parts;
    static constexpr std::array<u32, NumChannels> PartOf = {
        0, 1, 2, None, None, None, None, 3, 4, None, None, None, None, None, 5, 6};
    static constexpr std::array<bool, Parts> IsSide = {false, false, true, false,
                                                       true,  false, true};
    static const float Filters[Parts][Taps];

    void Prepare(u32 frames) {
        if (lines[0].size() != Taps - 1 + frames) {
            for (auto& line : lines) {
                line.assign(Taps - 1 + frames, 0.0f);
            }
        }
    }

    std::array<std::vector<float>, Parts> lines; // the end of what went before, then the new
    u32 left_over{0};                            // frames until it has died away
};

/// For the left ear; the right one hears the sides the other way round.
inline const float AmbisonicsToEars::Filters[Parts][Taps] = {
    // W: from everywhere
    {
        0.0000000f,  -0.0014061f, 0.0039946f,  -0.0090946f, 0.0091423f,  -0.0122309f, 0.0100661f,
        -0.0148327f, 0.0111771f,  -0.0182596f, 0.0116331f,  -0.0244104f, 0.0115089f,  -0.0342110f,
        0.0095206f,  -0.0568005f, -0.0029501f, -0.1181288f, -0.0325056f, -0.3787735f, -1.0442702f,
        0.2493862f,  -0.0372799f, 0.0923798f,  -0.0133602f, 0.0572706f,  -0.0091635f, 0.0386202f,
        -0.0089470f, 0.0279418f,  -0.0080871f, 0.0215488f,  -0.0079047f, 0.0163760f,  -0.0085232f,
        0.0126367f,  -0.0089697f, 0.0097431f,  -0.0093660f, 0.0075825f,  -0.0095550f, 0.0058787f,
        -0.0096613f, 0.0045850f,  -0.0095221f, 0.0036808f,  -0.0092078f, 0.0030711f,  -0.0086193f,
        0.0027116f,  -0.0072616f, 0.0025255f,  -0.0052663f, 0.0025438f,  -0.0027223f, 0.0025852f,
        -0.0026296f, 0.0002681f,  -0.0019220f, -0.0000891f, -0.0007604f, -0.0000390f, -0.0000845f,
        -0.0000000f,
    },
    // X: ahead
    {
        0.0000000f,  -0.0003789f, 0.0047217f,  -0.0025007f, 0.0109312f,  -0.0033129f, 0.0127963f,
        -0.0040632f, 0.0148783f,  -0.0040926f, 0.0183549f,  -0.0043513f, 0.0229532f,  -0.0032358f,
        0.0347289f,  0.0008424f,  0.0516212f,  -0.0182989f, 0.0597093f,  -0.2124431f, 0.0075459f,
        0.1927559f,  -0.0655111f, 0.0236052f,  -0.0490958f, 0.0077415f,  -0.0292399f, 0.0081473f,
        -0.0211808f, 0.0051317f,  -0.0182778f, 0.0037991f,  -0.0152879f, 0.0030084f,  -0.0136233f,
        0.0025500f,  -0.0116135f, 0.0023019f,  -0.0101615f, 0.0020381f,  -0.0089952f, 0.0018380f,
        -0.0081188f, 0.0018020f,  -0.0072868f, 0.0018528f,  -0.0066274f, 0.0018879f,  -0.0060070f,
        0.0018609f,  -0.0050516f, 0.0017483f,  -0.0037628f, 0.0016563f,  -0.0022855f, 0.0011773f,
        -0.0017058f, 0.0006973f,  -0.0007730f, 0.0003714f,  -0.0002543f, 0.0000980f,  -0.0000264f,
        0.0000000f,
    },
    // Y: left
    {
        -0.0000000f, -0.0037499f, -0.0046194f, -0.0243374f, -0.0103507f, -0.0318184f, -0.0110800f,
        -0.0355982f, -0.0119937f, -0.0413496f, -0.0127745f, -0.0487876f, -0.0131464f, -0.0600723f,
        -0.0121798f, -0.0758380f, -0.0028247f, -0.1015957f, 0.0209598f,  -0.2313181f, -0.5079409f,
        0.3969235f,  0.0404222f,  0.1446096f,  0.0383646f,  0.1008535f,  0.0345671f,  0.0779813f,
        0.0296950f,  0.0631145f,  0.0245145f,  0.0520653f,  0.0203351f,  0.0445412f,  0.0179457f,
        0.0387823f,  0.0156215f,  0.0339786f,  0.0136419f,  0.0299108f,  0.0118287f,  0.0264948f,
        0.0102824f,  0.0235248f,  0.0087157f,  0.0208286f,  0.0072446f,  0.0184622f,  0.0058294f,
        0.0156892f,  0.0042078f,  0.0122417f,  0.0026590f,  0.0086924f,  0.0016399f,  0.0055502f,
        -0.0002208f, 0.0021900f,  -0.0005296f, 0.0008060f,  -0.0002650f, 0.0001715f,  -0.0000346f,
        0.0000000f,
    },
    // U
    {
        0.0000000f,  0.0001877f,  0.0005774f,  0.0002714f,  -0.0001621f, -0.0011016f, -0.0014990f,
        -0.0029074f, -0.0027453f, -0.0056671f, -0.0038444f, -0.0081866f, -0.0052152f, -0.0114562f,
        -0.0099059f, -0.0167128f, -0.0178579f, -0.0200600f, -0.0278164f, -0.0160363f, -0.0683939f,
        0.0680012f,  0.0180882f,  0.0085530f,  0.0052870f,  0.0023459f,  -0.0012401f, -0.0007214f,
        -0.0032878f, -0.0002054f, -0.0030481f, -0.0002755f, -0.0032752f, -0.0008197f, -0.0027742f,
        -0.0009593f, -0.0023855f, -0.0009172f, -0.0017491f, -0.0006431f, -0.0011951f, -0.0001788f,
        -0.0004898f, 0.0003852f,  0.0000502f,  0.0008877f,  0.0005841f,  0.0014045f,  0.0010709f,
        0.0017645f,  0.0013833f,  0.0018616f,  0.0014334f,  0.0016477f,  0.0012369f,  0.0012706f,
        0.0008198f,  0.0007745f,  0.0005006f,  0.0003907f,  0.0001988f,  0.0001030f,  0.0000227f,
        0.0000000f,
    },
    // V
    {
        0.0000000f,  -0.0006069f, 0.0026154f,  -0.0041848f, 0.0052626f,  -0.0058408f, 0.0054744f,
        -0.0072689f, 0.0061179f,  -0.0100387f, 0.0073746f,  -0.0128599f, 0.0099836f,  -0.0146286f,
        0.0145633f,  -0.0174851f, 0.0201656f,  -0.0338722f, 0.0231014f,  -0.1397805f, -0.0083932f,
        0.1484933f,  -0.0377478f, 0.0257326f,  -0.0261399f, 0.0149020f,  -0.0160629f, 0.0125281f,
        -0.0115541f, 0.0104734f,  -0.0095900f, 0.0081187f,  -0.0085623f, 0.0062397f,  -0.0071961f,
        0.0054158f,  -0.0062730f, 0.0048309f,  -0.0054773f, 0.0044233f,  -0.0048452f, 0.0041119f,
        -0.0041422f, 0.0039376f,  -0.0035723f, 0.0037694f,  -0.0030672f, 0.0036653f,  -0.0026099f,
        0.0034587f,  -0.0020729f, 0.0030432f,  -0.0015095f, 0.0024461f,  -0.0009921f, 0.0016081f,
        -0.0007201f, 0.0009948f,  -0.0003206f, 0.0004649f,  -0.0001101f, 0.0001161f,  -0.0000116f,
        0.0000000f,
    },
    // P
    {
        0.0000000f,  0.0000894f,  0.0003340f,  0.0005255f,  0.0002676f,  0.0006725f,  -0.0002772f,
        0.0005669f,  -0.0007887f, -0.0003115f, -0.0011609f, -0.0020200f, -0.0024649f, -0.0046705f,
        -0.0047717f, -0.0064355f, -0.0060830f, -0.0055722f, -0.0080562f, 0.0030356f,  0.0154016f,
        0.0093972f,  0.0080878f,  0.0052917f,  0.0055186f,  0.0038201f,  0.0033776f,  0.0013449f,
        0.0008852f,  -0.0004196f, -0.0004686f, -0.0012797f, -0.0011867f, -0.0016168f, -0.0015645f,
        -0.0016323f, -0.0018290f, -0.0016790f, -0.0018007f, -0.0016524f, -0.0015881f, -0.0014325f,
        -0.0012691f, -0.0011661f, -0.0010093f, -0.0008967f, -0.0007466f, -0.0006621f, -0.0005453f,
        -0.0004390f, -0.0003296f, -0.0002434f, -0.0001791f, -0.0001280f, -0.0000969f, -0.0001419f,
        -0.0000924f, -0.0000345f, 0.0000102f,  0.0000169f,  0.0000191f,  0.0000091f,  0.0000031f,
        0.0000000f,
    },
    // Q
    {
        -0.0000000f, -0.0001732f, -0.0004744f, -0.0009484f, -0.0005666f, -0.0009157f, 0.0000218f,
        -0.0004586f, 0.0010372f,  0.0014716f,  0.0023797f,  0.0039776f,  0.0037774f,  0.0069858f,
        0.0064399f,  0.0090639f,  0.0088528f,  0.0078680f,  0.0145479f,  0.0071853f,  -0.0382183f,
        -0.0110807f, -0.0219075f, -0.0021277f, -0.0101389f, -0.0023190f, -0.0048080f, -0.0023454f,
        -0.0017460f, -0.0010494f, 0.0005465f,  0.0014223f,  0.0020903f,  0.0028635f,  0.0023475f,
        0.0032879f,  0.0025548f,  0.0033136f,  0.0025540f,  0.0030841f,  0.0023458f,  0.0025636f,
        0.0019629f,  0.0020228f,  0.0016102f,  0.0015048f,  0.0012172f,  0.0011055f,  0.0008562f,
        0.0007602f,  0.0004971f,  0.0004925f,  0.0002694f,  0.0003217f,  0.0001830f,  0.0002509f,
        0.0000539f,  0.0000471f,  -0.0000353f, -0.0000174f, -0.0000315f, -0.0000121f, -0.0000051f,
        -0.0000000f,
    },
};

} // namespace Libraries::Audio3d
