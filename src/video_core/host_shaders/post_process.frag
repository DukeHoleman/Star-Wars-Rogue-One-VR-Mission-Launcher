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
} pp;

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
    if (pp.linear_out && !pp.hdr) color.rgb = degamma(color.rgb);
}
