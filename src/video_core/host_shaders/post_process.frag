// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#version 450

layout (location = 0) in vec2 uv;
layout (location = 0) out vec4 color;

layout (binding = 0) uniform sampler2D texSampler;
layout (binding = 1) uniform sampler2D insetSampler;

layout (push_constant) uniform settings {
    float gamma;
    bool hdr;
    bool srgb_input;
    float u_min;
    float u_max;
    uint stereo_mode;
    bool linear_out;
    uint padding;
    vec4 inset_map;  // inset uv = uv * xy + zw; x 0: no middle picture
    vec4 inset_oval; // centre xy, inner half sizes zw, in uv
    vec4 inset_ring; // x: (outer / inner radius) squared
    vec4 reticle_place; // centre xy and size zw of a unit, in uv; z 0: none
    vec4 reticle_sizes; // how much of the hollow and the full circle, size of the latter and its frame
    vec4 reticle_looks; // turn of the frame, black to gold, how much of the arrow, and where to
} pp;

// See reticle.h. Lengths are in units, and y points down.
vec3 over(vec3 below, vec3 above, float alpha, float outside, float pixel) {
    return mix(below, above, alpha * clamp(0.5 - outside / pixel, 0.0, 1.0));
}
vec3 reticle(vec3 rgb, vec2 p, float pixel) {
    float r = length(p);
    if (r > 26.0) return rgb;
    float hollow = pp.reticle_sizes.x, full = pp.reticle_sizes.y;
    if (hollow > 0.0) {
        rgb = over(rgb, vec3(1.0), hollow * 0.8, r - 4.2, pixel);
        rgb = over(rgb, vec3(0.094), hollow, abs(r - 4.3) - 0.85, pixel);
    }
    if (full > 0.0) {
        float circle = pp.reticle_sizes.z, frame = pp.reticle_sizes.w;
        for (int i = 0; i < 12; ++i) {
            rgb = over(rgb, vec3(0.078, 0.063, 0.047), full * 0.14,
                       r - (4.0 + 0.55 * float(i)) * frame, pixel);
        }
        vec3 gold = vec3(1.0, 0.796, 0.204) * pp.reticle_looks.y;
        // Three arcs of 100 degrees, the first of them at the top
        const float third = 2.0943951;
        float from = mod((r > 0.0 ? atan(p.y, p.x) : 0.0) - pp.reticle_looks.x + 0.5 * third * 1.5, third);
        float past = (min(from, third - from) - 0.8726646) * r;
        rgb = over(rgb, gold, full, max(abs(r - 7.05 * frame) - 0.875 * frame, past), pixel);
        rgb = over(rgb, gold, full, r - 5.0 * circle, pixel);
    }
    if (pp.reticle_looks.z > 0.0) {
        float c = cos(pp.reticle_looks.w), s = sin(pp.reticle_looks.w);
        vec2 q = vec2(c * p.x + s * p.y, abs(c * p.y - s * p.x));
        float outside = max(dot(q - vec2(23.0, 0.0), vec2(0.4447, 0.8957)),
                            dot(q - vec2(11.2, 0.0), vec2(-0.9872, -0.1596)));
        rgb = over(rgb, vec3(1.0, 0.78, 0.184), pp.reticle_looks.z, outside, pixel);
    }
    return rgb;
}

const float cutoff = 0.0031308, a = 1.055, b = 0.055, d = 12.92;
vec3 gamma(vec3 rgb) {
    return mix(
        a * pow(rgb, vec3(1.0 / (2.4 + 1.0 - pp.gamma))) - b,
        d * rgb / pp.gamma,
        lessThan(rgb, vec3(cutoff))
    );
}

// Exact inverse of gamma() at unit gamma, for buffers that are sRGB encoded but must be sampled
// through a UNORM view because Vulkan has no sRGB variant of the 10-bit format.
vec3 degamma(vec3 rgb) {
    return mix(
        pow(max(rgb + b, 0.0) / a, vec3(2.4)),
        rgb / d,
        lessThan(rgb, vec3(d * cutoff))
    );
}

void main() {
    vec2 sample_uv = uv;
    float reticle_pixel = fwidth(uv.y);
    if (pp.stereo_mode == 1) sample_uv.x = mix(pp.u_min, pp.u_max, uv.x);
    if (pp.stereo_mode == 2 && (uv.x < pp.u_min || uv.x >= pp.u_max)) {
        color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    if (pp.stereo_mode != 0) {
        float half_texel = 0.5 / float(textureSize(texSampler, 0).x);
        sample_uv.x = clamp(sample_uv.x, pp.u_min + half_texel, pp.u_max - half_texel);
    }
    vec4 color_linear = texture(texSampler, sample_uv);
    if (pp.inset_map.x > 0.0) {
        vec2 d = (uv - pp.inset_oval.xy) / pp.inset_oval.zw;
        float r2 = dot(d, d);
        float outer = max(pp.inset_ring.x, 1.0001);
        if (r2 < outer) {
            vec4 middle = textureLod(insetSampler, uv * pp.inset_map.xy + pp.inset_map.zw, 0.0);
            color_linear = mix(middle, color_linear, clamp((r2 - 1.0) / (outer - 1.0), 0.0, 1.0));
        }
    }
    if (pp.hdr) {
        color = color_linear;
    } else {
        if (pp.srgb_input) color_linear.rgb = degamma(color_linear.rgb);
        color = vec4(gamma(color_linear.rgb), color_linear.a);
    }
    if (pp.reticle_place.z > 0.0 && !pp.hdr) {
        color.rgb = reticle(color.rgb, (uv - pp.reticle_place.xy) / pp.reticle_place.zw,
                            reticle_pixel / pp.reticle_place.w);
    }
    if (pp.linear_out && !pp.hdr) color.rgb = degamma(color.rgb);
}
