#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "screen.glsl"
// what the grade needs of a pixel's surroundings, made small (it is smooth): rgb: the light that the lens spreads, a: how bright it is around here. In two steps: what is brighter than white, each 4 x 4 pixels as one, then spread from there.
// (it was three rings of single looks into the picture: whatever was as small as a far fire came out as the rings' own dots, red confetti all round it)
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_c;
layout(set = 2, binding = 0) uniform sampler2D s_img;           // the picture; then what the first step made
layout(set = 3, binding = 0) uniform G { vec4 p; } g;           // xy: a pixel of the picture that is read, z: 1 for the bloom, w: 0 the first step, 1 the second
#define LK(s, uv) SCR(s, uv, 1.0 / g.p.xy)
const vec3 Y = vec3(0.2126, 0.7152, 0.0722);
void main() {
    vec4 c = vec4(0.0);
    if (g.p.w < 0.5) {
        for (int i = 0; i < 4; i++) {
            vec3 s = hdr_dec(LK(s_img, v_uv + (vec2(i & 1, i >> 1) * 2.0 - 1.0) * g.p.xy).rgb); float l = dot(s, Y);
            c += vec4(s * (max(min(l, 12.0) - 1.2, 0.0) / max(l, 1e-3)) * g.p.z, l) * 0.25;
        }
        o_c = c; return;
    }
    for (int i = 0; i < 4; i++) c += LK(s_img, v_uv + (vec2(i & 1, i >> 1) - 0.5) * g.p.xy) * vec4(vec3(0.150), 0.25);
    if (g.p.z > 0.0) {                                          // (0.6 of it close by, 0.28 around, 0.12 further out; in pixels of a fourth of the picture)
        for (int i = 0; i < 6; i++) { float a = 1.0471976 * float(i) + 0.4; c.rgb += LK(s_img, v_uv + vec2(cos(a), sin(a)) * g.p.xy * 1.25).rgb * 0.0467; }
        for (int i = 0; i < 8; i++) { float a = 0.7853982 * float(i) + 0.2; c.rgb += LK(s_img, v_uv + vec2(cos(a), sin(a)) * g.p.xy * 2.3).rgb * 0.0150; }
    }
    o_c = c;
}
