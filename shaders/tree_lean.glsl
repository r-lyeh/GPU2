// tree_lean.glsl: the corners of what grows and has branches: trees, bushes, ferns, near and light mesh. The same places and the same rows as tree_vs.glsl gives, without all that only a deer, a wheel, a boat or a wall needs.
// A tree has thousands of corners and most of its triangles are a pixel or two: at this size of picture its corners cost far more than its pixels. So: nothing here that is the same for the whole plant (plant.comp), no look
// into a texture, no true sine
#include "cloud.glsl"
layout(set = 0, binding = 0) uniform sampler2D s_hm;
layout(set = 0, binding = 1) uniform sampler2DArray s_vt;
layout(set = 0, binding = 2) uniform sampler2DArray s_sky;
layout(set = 0, binding = 3) uniform sampler2D s_base;
layout(set = 0, binding = 4) uniform sampler2D s_base2;
layout(set = 1, binding = 0) uniform V {
#include "veg_block.glsl"
} v;

// (few and packed: the card fetches 60 million vertices a second, and each attribute was a hundredth of the frame)
layout(location = 0) in uvec4 a_v;                      // the vertex (Vert in library/scene/flora.c2): its place (1/32 of a unit is a metre) and the wind's share, its normal and how much of the sky it sees, its place in the tile
layout(location = 1) in uint a_vc;                      // its colour (square root), a: the tile, + 128 for leaves
layout(location = 2) in vec4 a_d0;                      // the plant, as plant.comp has worked it out: x, y, z of its foot (-1e6: nothing grows here), its size
layout(location = 3) in uvec4 a_d1;                     // how it is turned (cos, sin), the gust it is in and the one a frame ago, how far it has faded and what it is and how high, and what its kind needs besides
#ifndef DEPTH_ONLY
layout(location = 4) in uvec4 a_d2;                     // its crown's radius and half height, its crown's middle and the sky that the ground sees, the land's shadow and 1 + the ground's own when that changes over the plant (then each vertex looks for itself), the clouds' shadow and the height of the ground's mesh
#endif
// (drawn twice: its depth, then its light; treez.vert is this with DEPTH_ONLY: the same places, none of what only the light needs. `precise`: both have to come out the same to the last bit)
invariant precise gl_Position;
// (what goes on to the pixels, in as few rows as it fits: each row is written for every vertex and set up for every triangle, and most triangles are a pixel or two)
layout(location = 0) out vec4 o0;                       // the place at rest (rgb), the fog
layout(location = 1) out vec4 o1;                       // the place in the tile, z: the tile or the picture; a: 0 bark, 1 leaf, 2 picture
layout(location = 2) flat out vec4 o2;                  // v_fade: x: the level's fade (0 to 1 leaving, 1 to 2 coming), y: the frame's shift of the pattern, z: the colour it turns, w: how early
layout(location = 3) flat out vec4 o3;                  // v_pic: a picture: the one from the next side, how far the eye is on the way there (0..1), a mesh: the height of its foot; v_ir: 1 / its crown's radius and half height
#ifndef DEPTH_ONLY
layout(location = 4) out vec4 o4;                       // the normal, how much of the sky it sees in its crown
layout(location = 5) out vec4 o5;                       // the colour, the land's shadow
layout(location = 6) out vec4 o6;                       // how far it moved since the last frame (motion.glsl), the sky the ground sees, the clouds' shadow
layout(location = 7) flat out vec3 o7;                  // its crown's middle
#endif
vec3 v_wp, v_n, v_uv, v_cr; vec4 v_col, v_misc, v_fade; vec2 v_ir, v_mo, v_pic; float v_fog;

#include "plant.glsl"

// about sin(6.2831853 x): two parabolas
vec3 wave(vec3 x) { x = fract(x) * 2.0 - 1.0; return 4.0 * x * (abs(x) - 1.0); }
vec4 wave(vec4 x) { x = fract(x) * 2.0 - 1.0; return 4.0 * x * (abs(x) - 1.0); }
// branch_sway (wind.glsl), t: the time, as shares of whole turns; the slowest of its swings are one
vec3 swing(vec3 p, float phase, float t, float k) {
    float r = length(p.xz), up = smoothstep(0.2, 2.5, p.y), a = 0.15915 * (phase + dot(p, vec3(0.62, 0.40, 0.55))), b = 0.15915 * (phase * 1.7 + dot(p, vec3(-1.7, 1.3, 1.9)));
    vec4 s = wave(vec4(t * 0.3342 + a, t * 0.5411 + a * 1.6 + 0.16, t * 0.8276 + b, t * 0.2706 + a * 1.3)); float s1 = s.x + 0.5 * s.y, s2 = s.z;
    float big = 0.020 * r * min(r * 0.35, 1.0), small = 0.012 * min(r, 3.0); vec2 d = v.wind.xy;
    return up * k * (vec3(d.x, 0.0, d.y) * (big * (0.9 + s1) + small * s2) + vec3(-d.y, 0.0, d.x) * (big * 0.45 * s.w + small * 0.5 * s2) + vec3(0.0, big * 0.8 * s.w + small * 0.7 * s2, 0.0));
}
// a palm in the wind (code 7): its trunk gives a little, its fronds are blown out to one side like flags, those on the lee side stretched, those to windward folded over the crown; each beats at its own moment
vec3 palm(vec3 p, float share, float phase, float t, float w, float gust) {
    float a = 0.15915 * (phase + 3.0 * atan(p.z, p.x)), k = w * (0.25 + 0.75 * gust), t_ = sqrt(share * 1.25), s_ = t_ * (0.35 + 0.65 * t_) * min(k, 1.5); vec3 s = wave(vec3(t * 0.62 + a, t * 1.35 + a * 2.0, t * 0.27 + 0.15915 * phase)); vec2 d = v.wind.xy;
    float lee = dot(p.xz, d) / max(length(p.xz), 0.5);      // (a frond does not get longer: what already points that way moves least)
    return vec3(d.x, 0.0, d.y) * (s_ * (2.10 - 1.35 * lee + 0.50 * s.x + 0.26 * s.y)) + vec3(-d.y, 0.0, d.x) * (s_ * 0.32 * s.y) + vec3(0.0, s_ * (0.24 * s.x - 0.10 - 0.30 * max(lee, 0.0)), 0.0);
}
void main() {
    if (a_d0.y < -1e5) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); o0 = o1 = o2 = o3 = vec4(0.0);
#ifndef DEPTH_ONLY
        o4 = o5 = o6 = vec4(0.0); o7 = vec3(0.0);
#endif
        return; }
    vec2 at = a_d0.xz, turn = unpackSnorm2x16(a_d1.x), gusts = unpackUnorm2x16(a_d1.y); vec4 a_p = vec4(unpackSnorm2x16(a_v.x), unpackSnorm2x16(a_v.y)); float share = max(a_p.w, 0.0), tile = floor(float(a_vc >> 24)), leaf = tile > 127.5 ? 1.0 : 0.0;
    vec2 own = ((a_d1.z >> 8) & 128u) != 0u ? vary(at) : vec2(1.0); float code = float((a_d1.z >> 8) & 127u), high = unpackHalf2x16(a_d1.z >> 16).x, s = a_d0.w, over = unpackHalf2x16(a_d1.w).x; vec2 slope = unpackSnorm4x8(a_d1.w).zw * 4.0;
    float phase = fract(dot(at, vec2(0.129898, 0.78233)) * 43.7) * 6.2831853, t = v.wd.x, w = v.wind.z; const float palm_ = code > 6.5 && code < 7.5 ? 1.0 : 0.0; if (palm_ > 0.5) code = 0.0;
    precise vec3 lp = a_p.xyz * (32.0 * s) * vec3(own.x, 1.0, own.x * own.y), P = a_d0.xyz + vec3(lp.x * turn.x - lp.z * turn.y, lp.y, lp.x * turn.y + lp.z * turn.x);
    if (leaf < 0.5 && lp.y < 0.9) { float up_ = dot(slope, P.xz - at) + over, r_ = 0.35 * length(lp.xz); if (high * s < 0.6 && abs(over) > 0.02) up_ = clamp(up_, -r_, r_); P.y += up_ * (1.0 - smoothstep(0.10, 0.90, lp.y)); }      // (the roots follow the ground)
    vec3 rest = P, rp = P - a_d0.xyz; float hf = clamp(lp.y / (high * s), 0.0, 1.0), bend = hf * hf * high * s * (code > 5.5 && code < 6.5 ? 0.17 : 0.012 + 0.038 * palm_) * w, soft = code < 0.5 ? 0.6 : 1.0;
    vec3 n = unpackSnorm4x8(a_v.z).xyz; n.xz /= own.x; n.z *= own.y; n = vec3(n.x * turn.x - n.z * turn.y, n.y, n.x * turn.y + n.z * turn.x);
    float fl = 0.15915 * (phase + dot(lp, vec3(2.1, 1.3, 1.7))), fk = leaf * 0.030 * w * (0.35 + 0.65 * share); vec3 sw = wave(vec3(t * 0.2706 + 0.15915 * phase, t * 0.8435 + fl, 0.0));
    precise vec3 moved = vec3(v.wind.xy * (bend * (0.25 + 0.85 * gusts.x + 0.5 * sw.x * (0.45 + 0.55 * gusts.x))), 0.0).xzy + swing(rp, phase, t, w * soft * (0.18 + 0.95 * gusts.x)) + n * (sw.y * fk * (0.25 + 1.1 * gusts.x)); if (palm_ * leaf > 0.5) moved += palm(rp, share, phase, t, w, gusts.x); P += moved;
    gl_Position = v.view_proj * vec4(P, 1.0);
    o2 = vec4(float(a_d1.z & 255u) / 100.0, fract(v.wd.x * 37.0) * v.wd.w * 7.99, code, fract(dot(at, vec2(0.7548, 0.5698)))); o1 = vec4(unpackSnorm2x16(a_v.w) * 16.0, tile - 128.0 * leaf + v.hp.w, leaf);
#ifdef DEPTH_ONLY
    o0 = vec4(rest, 0.0); o3 = vec4(0.0);
#else
    float dt = distance(at, v.cam.xz) < 26.0 ? v.ring_dt.x : 0.0; vec2 mo = vec2(0.0);
    if (dt > 0.0) {
        float t0 = t - dt; vec3 s0 = wave(vec3(t0 * 0.2706 + 0.15915 * phase, t0 * 0.8435 + fl, 0.0)); vec3 was = vec3(v.wind.xy * (bend * (0.25 + 0.85 * gusts.y + 0.5 * s0.x * (0.45 + 0.55 * gusts.y))), 0.0).xzy + swing(rp, phase, t0, w * soft * (0.18 + 0.95 * gusts.y)) + n * (s0.y * fk * (0.25 + 1.1 * gusts.y)); if (palm_ * leaf > 0.5) was += palm(rp, share, phase, t0, w, gusts.y);
        vec4 q = v.view_proj * vec4(rest + was, 1.0); if (min(q.w, gl_Position.w) > 0.1) mo = gl_Position.xy / gl_Position.w - q.xy / q.w;
    }
    vec4 cr = vec4(unpackHalf2x16(a_d2.x), unpackHalf2x16(a_d2.y)), light = vec4(unpackUnorm4x8(a_d2.z).xy, unpackHalf2x16(a_d2.w)); vec3 col = unpackUnorm4x8(a_vc).rgb; col *= col; float tint = fract(phase * 7.13), g = gusts.x;
    if (leaf > 0.5) {
        vec3 st = wave(vec3(at.x * 0.01003 + 0.27 * at.y * 0.00653, at.y * 0.00907 + 0.21 * at.x * 0.00589 + 0.25, 0.0)); float stand = 0.5 + 0.5 * st.x * st.y, hue = mix(tint, stand, 0.45); if (code < 0.5) hue = 0.30 + 0.40 * hue;      // (see tree_vs.glsl)
        col *= mix(vec3(0.76, 0.91, 1.06), vec3(1.22, 1.08, 0.88), hue) * (0.80 + 0.40 * fract(phase * 3.71)) * (1.07 - 0.14 * stand);
        if (code > 0.5) col *= 1.0 + 0.16 * min(w, 1.5) * (g - 0.4) * vec3(0.9, 1.0, 1.3) * (0.3 + (v.hp.w < 0.1 ? 0.7 * share : 0.0));
    } else col *= mix(vec3(0.82, 0.88, 0.85), vec3(1.13, 1.06, 1.0), tint);
    float sun = light.x; if (light.y > 0.0) sun = land_sun(rest, a_d0.y, (light.y * 255.0 - 1.0) / 254.0);
    o0 = vec4(rest, light.w); o3 = vec4(a_d0.y, float(a_d2.z >> 16), 1.0 / vec2(max(cr.x * s * own.x, 0.1), max(cr.y * s, 0.1)));
    o4 = vec4(n, unpackSnorm4x8(a_v.z).w); o5 = vec4(col, sun); o6 = vec4(mo, cr.w, light.z); o7 = a_d0.xyz + vec3(0.0, cr.z * s, 0.0);
#endif
}
