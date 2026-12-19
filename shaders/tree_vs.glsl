// tree_vs.glsl: 
#include "cloud.glsl"
#include "wind.glsl"
// the terrain's trees and bushes: the plants of assets/flora.bin (library/scene/flora.c2) where src/flora.c puts them, each near mesh, light mesh or picture an instance. The ground's height, its
// greenness (does it grow here?) and its shadow are read here, as in veg.vert.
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
float fog_amount(vec3 eye, vec3 p, float dens, float k) {
    float len = length(p - eye), a = k * (p.y - eye.y);
    float f = abs(a) < 1e-3 ? exp(-k * eye.y) : exp(-k * eye.y) * (1.0 - exp(-a)) / a;
    return 1.0 - exp(-len * dens * f);
}
// a deer: its mesh stands and looks (library/life/deer.c2, facing +x). Its legs swing from hip and shoulder, one after the other when it walks, crosswise when it trots; its neck bends down to the grass.
// ph: where in its stride it is, q: whole: how low the head is (0..60), rest: how fast it goes (0..0.9)
// part: 0: the place says what is a leg; the farm's animals say it themselves (over .1: a leg), for their bellies hang lower
void deer(inout vec3 p, inout vec3 n, float s, float ph, float q, float part) {
    float low = clamp(floor(q + 0.001) / 60.0, 0.0, 1.0), go = clamp(fract(q + 0.001) / 0.9, 0.0, 1.0), amp = smoothstep(0.0, 0.10, go) * (0.26 + 0.34 * go);
    vec3 o = p / s;
    if (o.y < 0.66 && (part > 0.0 ? part > 0.1 : o.x < 0.52)) {                     // a leg
        bool fore = o.x > -0.05, left = o.z > 0.0; float hy = 0.62, hx = fore ? 0.30 : -0.38, t = smoothstep(0.60, 0.40, o.y);
        float walk = (left ? 0.0 : 0.5) + (fore ? 0.25 : 0.0), trot = left == fore ? 0.0 : 0.5, a = ph + 6.2831853 * (go > 0.35 ? trot : walk), sw = sin(a) * amp, up = max(cos(a), 0.0);
        vec2 d = vec2(o.x - hx, o.y - hy); float c = cos(sw * t), z = sin(sw * t); d = vec2(d.x * c - d.y * z, d.x * z + d.y * c);
        float shin = smoothstep(0.34, 0.12, o.y); d.x -= (fore ? 1.0 : 0.6) * up * amp * 0.20 * shin; d.y += up * amp * 0.22 * shin;      // (the foot comes forward off the ground, the joint bent)
        o.xy = vec2(hx, hy) + d;
    }
    float neck = smoothstep(0.0, 0.24, dot(o.xy - vec2(0.38, 0.72), vec2(0.50, 0.87))) * step(0.36, o.x);
    if (neck > 0.0) {
        float head = smoothstep(1.02, 1.08, o.y), a = -2.05 * low * neck, b = -0.95 * low; vec2 k = vec2(0.38, 0.72), top = vec2(0.565, 1.07), d = o.xy - k;
        vec2 r1 = k + vec2(d.x * cos(a) - d.y * sin(a), d.x * sin(a) + d.y * cos(a)), e = top - k; float A = -2.05 * low; vec2 tp = k + vec2(e.x * cos(A) - e.y * sin(A), e.x * sin(A) + e.y * cos(A)), f = o.xy - top, r2 = tp + vec2(f.x * cos(b) - f.y * sin(b), f.x * sin(b) + f.y * cos(b));
        o.xy = mix(r1, r2, head); float g = mix(a, b, head); n.xy = vec2(n.x * cos(g) - n.y * sin(g), n.x * sin(g) + n.y * cos(g));
    }
    o.y += amp * 0.05 * sin(2.0 * ph + 1.0);
    p = o * s;
}
void send() {
    o0 = vec4(v_wp, v_fog); o1 = vec4(v_uv, v_col.a); o2 = v_fade; o3 = vec4(v_pic, v_ir);
#ifndef DEPTH_ONLY
    o4 = vec4(v_n, v_misc.x); o5 = vec4(v_col.rgb, v_misc.y); o6 = vec4(v_mo, v_misc.zw); o7 = v_cr;
#endif
}
void main() {
    vec2 at = a_d0.xz;
    v_pic = vec2(0.0); v_wp = v_n = v_uv = v_cr = vec3(0.0); v_col = v_misc = vec4(0.0); v_fog = 0.0; v_ir = vec2(1.0); v_fade = vec4(0.0);
    if (a_d0.y < -1e5) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); send(); return; }
    vec4 a_p = vec4(unpackSnorm2x16(a_v.x), unpackSnorm2x16(a_v.y)), a_n = unpackSnorm4x8(a_v.z), a_c = unpackUnorm4x8(a_vc); float shine_ = a_p.w < 0.0 ? floor(-a_p.w * 16.0 + 0.5) : 0.0; a_p.w = max(a_p.w, 0.0); vec2 a_uv = unpackSnorm2x16(a_v.w), turn = unpackSnorm2x16(a_d1.x), gusts = unpackUnorm2x16(a_d1.y), ex = unpackHalf2x16(a_d1.w);
    const vec2 own = ((a_d1.z >> 8) & 128u) != 0u ? vary(at) : vec2(1.0); float code = float((a_d1.z >> 8) & 127u), high = unpackHalf2x16(a_d1.z >> 16).x, s = a_d0.w, cy = turn.x, sy = turn.y; const float kind = code; if (code > 6.5 && code < 7.5) code = 0.0;      // (7, a palm: tree_lean.glsl)
    v_fade = vec4(float(a_d1.z & 255u) / 100.0, fract(v.wd.x * 37.0) * v.wd.w * 7.99 + 8.0 * shine_, min(code, code > 14.5 ? ex.y < 5.5 ? 14.0 : ex.y > 6.5 ? 13.0 : 9.0 : 13.0), fract(dot(at, vec2(0.7548, 0.5698))));      // z: the colour it turns in autumn (0: none), w: how early
#ifndef DEPTH_ONLY
    vec4 crown = vec4(unpackHalf2x16(a_d2.x), unpackHalf2x16(a_d2.y)), light = vec4(unpackUnorm4x8(a_d2.z).xy, unpackHalf2x16(a_d2.w)); light.y = light.y > 0.0 ? 1.0 + (light.y * 255.0 - 1.0) / 254.0 : 0.0;      // radius, half height, middle, the sky over the ground; the land's shadow, its flag, the clouds', the mesh
#endif
    precise vec3 base = a_d0.xyz, P, n;
    float hf, phase = kind > 14.5 && ex.y > 2.5 && ex.y < 5.5 ? 1.0 : fract(dot(at, vec2(0.129898, 0.78233)) * 43.7) * 6.2831853;      // (a boat stays the same boat wherever it is)
#ifdef DEPTH_ONLY
    const float dt = 0.0; float t = v.wd.x;
#else
    float t = v.wd.x, dt = kind > 13.5 || distance(at, v.cam.xz) < 26.0 ? v.ring_dt.x : 0.0;      // (further off its sway from one frame to the next is a thirtieth of a pixel: it is not worked out twice)
#endif
    vec3 was = vec3(0.0); v_mo = vec2(0.0);
    float gust = gusts.x, sway = 0.4 * sin(t * 1.7 + phase) + 0.2 * sin(t * 2.9 + phase * 2.0);
    vec2 push = v.wind.xy * v.wind.z * (0.25 + 0.85 * gust + sway * (0.45 + 0.55 * gust)), push0 = push; float gust0 = gust;
    if (dt > 0.0 && v.wind.z > 0.0) { float t0 = t - dt; gust0 = gusts.y; float sw = 0.4 * sin(t0 * 1.7 + phase) + 0.2 * sin(t0 * 2.9 + phase * 2.0); push0 = v.wind.xy * v.wind.z * (0.25 + 0.85 * gust0 + sw * (0.45 + 0.55 * gust0)); }
    vec3 rest = vec3(0.0); bool moved = false;      // (rest: where it is when no wind blows: its shade and its moss are looked up there)
    if (v.hp.w > 0.5) {                                 // a picture: one square that faces the eye, from the side the eye is on
        vec2 e = normalize(v.cam.xz - at), el = vec2(e.x * cy + e.y * sy, -e.x * sy + e.y * cy);      // (to the eye, in the world and in the plant's own frame)
        el.y *= own.y; float ang = atan(-el.x, el.y);
        float turn_ = ang / 6.2831853 * 8.0; int view = int(floor(turn_)) & 7, q = gl_VertexIndex % 6;
        vec2 c = vec2((q == 1 || q == 2 || q == 4) ? 1.0 : 0.0, (q == 2 || q == 4 || q == 5) ? 1.0 : 0.0);
        vec2 rt = vec2(e.y, -e.x) * own.x;
        float mid = 0.5 * high * s, rise = (v.cam.y - base.y - mid) / max(length(v.cam.xz - at), 1.0);
        bool over = rise > 0.38 + 0.10 * fract(phase * 3.7);      // looked down on from more than some 22 degrees: the pictures taken from 45 (each tree changes at its own angle)
        hf = c.y;
        P = base + vec3(rt.x, 0.0, rt.y) * ((c.x * 2.0 - 1.0) * ex.x * s) + vec3(0.0, c.y * high * s, 0.0);
        if (over) P = base + vec3(0.0, mid, 0.0) + vec3(rt.x, 0.0, rt.y) * ((c.x * 2.0 - 1.0) * ex.x * s) + vec3(-e.x, 1.0, -e.y) * (0.70710678 * (c.y * 2.0 - 1.0) * 0.70710678 * (mid + ex.x * s));
        was = vec3(push0.x - push.x, 0.0, push0.y - push.y) * (hf * hf * high * s * 0.012); P.xz += push * hf * hf * high * s * 0.012;
        n = vec3(e.x, 0.0, e.y);                        // (the picture's own normals are turned by this one, in the pixel stage)
        v_uv = vec3(own.y < 0.0 ? 1.0 - c.x : c.x, 1.0 - c.y, float(int(ex.y) * 16 + view + (over ? 8 : 0)));
        v_pic = vec2(float(int(ex.y) * 16 + ((view + 1) & 7) + (over ? 8 : 0)), fract(turn_) + (own.y < 0.0 ? 2.0 : 0.0));      // (+ 2: mirrored)
        v_col = vec4(1.0, 1.0, 1.0, 2.0);
        v_misc.x = 1.0;
    } else {
        vec3 lp = a_p.xyz * 32.0 * s;                   // (snorm16 at 1/1024 m)
        vec3 ln = a_n.xyz, lp0; lp.xz *= own.x; lp.z *= own.y; ln.xz /= own.x; ln.z *= own.y; ln = own.x != 1.0 ? normalize(ln) : ln; lp0 = lp;
        const bool hang = kind > 14.5 && ex.y > 5.5 && ex.y < 6.5, afloat = kind > 14.5 && ex.y > 2.5 && ex.y < 5.5; if (hang) { float c_ = cos(ex.x), s_ = sin(ex.x); lp.yz = vec2(lp.y * c_ + lp.z * s_, lp.z * c_ - lp.y * s_); ln.yz = vec2(ln.y * c_ + ln.z * s_, ln.z * c_ - ln.y * s_); }      // (on a wall of rock: it leans back as that does)
        bool wheel = code > 14.5 && ex.y > 0.5 && ex.y < 2.5; if (afloat) v_fade.w = 4.0; if (code > 14.5 && !wheel && !hang) lp.y += lp.x * ex.x;                 // (a piece of a wall or a fence: as the slope is)
        else if (code > 13.5 && code < 14.5) { deer(lp, ln, s, float(a_d1.w & 65535u) / 65535.0 * 6.2831853, float((a_d1.w >> 16) & 255u) + float(a_d1.w >> 24) / 256.0, a_p.w); code = 13.0; }
        vec2 whw = vec2(0.0);      // the mill's wheel, about its axle; 6 turns a minute. The sign of ex.x says on which side the brook comes (src/ways.c)
        if (wheel) { const bool sail = ex.y > 1.5; float w_ = sail ? clamp(v.wind.z - 0.16, 0.0, 2.5) * (0.45 + 0.09 * clamp(v.wind.z - 0.16, 0.0, 2.5)) : 0.62, w = sail || ex.x < -0.0005 ? -w_ : w_, g = sail ? ex.x : -w * t, c = cos(g), z = sin(g), g0 = g + w * dt, c0 = cos(g0), z0 = sin(g0); whw = vec2(lp.x * c0 - lp.y * z0, lp.x * z0 + lp.y * c0); lp.xy = vec2(lp.x * c - lp.y * z, lp.x * z + lp.y * c); ln.xy = vec2(ln.x * c - ln.y * z, ln.x * z + ln.y * c); whw -= lp.xy; }
        if ((kind > 13.5 && kind < 14.5) || (kind > 14.5 && ex.y > 6.5)) v_fade.w = 3.0;         // (no moss on an animal)
        if (ex.x < -0.5 && kind > 12.5 && kind < 13.5) {      // (kind, not code: a beast's code is 13 by now and ex holds its stride: horses rose into the sky with every step)
                 // pads on the water: they ride on its ripples, each a little later than its neighbour, and on the ring that somebody makes (-1 - how high it stands there: src/flora.c)
            vec2 w_ = at + lp.xz; float h_ = -1.0 - ex.x, a_ = dot(w_, vec2(2.3, 1.7)), b_ = dot(w_, vec2(-1.9, 3.1)), k_ = 0.004 + 0.004 * min(v.wind.z, 1.5); lp.y += h_ + k_ * (sin(a_ - t * 2.6) + 0.6 * sin(b_ - t * 3.7)); lp.xz += k_ * 4.0 * vec2(cos(a_ - t * 2.6) + 0.5 * cos(a_ * 0.4 - t * 0.9), cos(b_ - t * 3.7) + 0.5 * cos(b_ * 0.4 - t * 0.7));      /* (and are carried to and fro by them) */ ln.xz -= k_ * 6.0 * vec2(cos(a_ - t * 2.6), cos(b_ - t * 3.7)); ln = normalize(ln); }
        n = vec3(ln.x * cy - ln.z * sy, ln.y, ln.x * sy + ln.z * cy);
        P = base + vec3(lp.x * cy - lp.z * sy, lp.y, lp.x * sy + lp.z * cy);
        hf = clamp(lp.y / (high * s), 0.0, 1.0);
        float leaf = a_c.a > 0.45 ? 1.0 : 0.0;
        if (kind > 13.5 && kind < 14.5) P.y += clamp(mesh_h(P.xz) - mesh_h(at), -1.5, 1.5);      // (its feet on the slope)
        if (code > 11.5 && code < 12.5) P.y = mesh_h(P.xz) + lp.y + 0.015;      // (dead leaves lie on the ground, whatever its slope)
        if (leaf < 0.5 && code < 11.5 && lp.y < 0.9) { float up_ = mesh_h(P.xz) - base.y + ex.x, r_ = 0.35 * length(lp.xz); if (high * s < 0.6 && abs(ex.x) > 0.02) up_ = clamp(up_, -r_, r_);      // (a cushion on a ledge of rock: not as steep as the hill behind it, or it stands there like a board)
            P.y += up_ * (1.0 - smoothstep(0.10, 0.90, lp.y)); }      // (the roots follow the ground, up the slope and down it)
        rest = P; moved = true;
        float bend_ = hf * hf * high * s * (code > 5.5 && code < 6.5 ? 0.17 : 0.012) * (code > 11.5 ? a_p.w * (kind > 13.5 && kind < 14.5 ? 0.0 : 3.0) : 1.0); vec3 Q = P;
        if (kind > 14.5 && a_p.w > 0.5) {      // a bed of herbs is one mesh: each of them goes with the wind by itself, and what belongs to one (within a hand of it) goes together, stem, leaves and flower
            float ph_ = dot(P.xz, vec2(2.3, 1.7)), s1_ = 0.4 * sin(t * 1.7 + ph_) + 0.2 * sin(t * 2.9 + 2.0 * ph_), h_ = max(lp.y - 0.14, 0.0); bend_ = 0.055 * h_ * min(h_ * 1.6, 1.0); push = v.wind.xy * v.wind.z * (0.35 + 0.65 * gust + 1.4 * s1_ * (0.5 + 0.5 * gust)); v_fade.z = 13.0;      // (13: no moss on petals)
            float t0_ = t - dt, s0_ = 0.4 * sin(t0_ * 1.7 + ph_) + 0.2 * sin(t0_ * 2.9 + 2.0 * ph_); push0 = v.wind.xy * v.wind.z * (0.35 + 0.65 * gust0 + 1.4 * s0_ * (0.5 + 0.5 * gust0));
        }
        P.xz += push * bend_; Q.xz += push0 * bend_;
        if (code < 11.5) {                              // (each limb on its own: the trunk stands, its branches swing about it)
            float soft = code < 0.5 ? 0.6 : 1.0; P += branch_sway(P - base, phase, t, v.wind.xy, v.wind.z, gust, soft); if (dt > 0.0) Q += branch_sway(Q - base, phase, t - dt, v.wind.xy, v.wind.z, gust0, soft);
        }
        if (leaf > 0.5) { float fl = phase + dot(lp, vec3(2.1, 1.3, 1.7)), fk = 0.030 * v.wind.z * (0.35 + 0.65 * a_p.w); vec3 fd_ = kind > 12.5 ? normalize(vec3(n.x + 1.5 * v.wind.x, 0.12 * n.y, n.z + 1.5 * v.wind.y) + 1e-4) : n;      // (what is low and grows upright sways with the wind: along its leaves' normals, which look up, herbs went up and down like pads on water)
            P += fd_ * (sin(t * 5.3 + fl) * fk * (0.25 + 1.1 * gust)); if (dt > 0.0) Q += fd_ * (sin((t - dt) * 5.3 + fl) * fk * (0.25 + 1.1 * gust0)); }      // the sprays flutter
        was = Q - P; if (kind > 14.5 && ex.y > 3.5 && ex.y < 4.5 && v.boat2.z > 0.5) { vec2 o_ = P.xz - v.boat.xy; float c_ = cos(v.boat.z), s_ = sin(v.boat.z); was += vec3(o_.x * c_ + o_.y * s_ - o_.x - v.boat2.x, -v.boat.w, o_.y * c_ - o_.x * s_ - o_.y - v.boat2.y); }      // (the boat that carries one: where each of its planks was a frame ago)
        if (kind > 14.5 && ex.y > 4.5 && ex.y < 5.5) { int e_ = distance(v.oar[1].zw, at) < distance(v.oar[3].zw, at) ? 0 : 2; vec4 a_ = v.oar[e_], b_ = v.oar[e_ + 1]; vec3 l_ = a_p.xyz * 32.0 * b_.y; l_.y += l_.x * b_.x; float c_ = cos(a_.w), s_ = sin(a_.w); was = a_.xyz + vec3(l_.x * c_ - l_.z * s_, l_.y, l_.x * s_ + l_.z * c_) - P; }      // (an oar in somebody's hands has its own way)
        if (wheel) was += vec3(whw.x * cy, whw.y, whw.x * sy);
        v_uv = vec3(a_uv * 16.0, floor(a_c.a * 255.0 + 0.5) - 128.0 * leaf + v.hp.w);      // (+ 0.25 for the light mesh: the nearest layer is the same)
        v_col = vec4(a_c.rgb * a_c.rgb, leaf);
        v_misc.x = a_n.w; v_pic = vec2(base.y, 0.0);
#ifndef DEPTH_ONLY
        v_pic.y = float(a_d2.z >> 16);      // (the ground's colour there, 5 6 5 bits: plant.comp)
#endif
             // (what stands there knows how high over its foot it is)
    }
    float tint = fract(phase * 7.13);
    if (v_col.a > 0.5 && kind < 11.5) {                 // no two trees are the same green, and a stand leans to blue green or to yellow green as a whole (the way of llm-arzgebirg-1's forest.c); needles less than leaves
        float stand = 0.5 + 0.5 * sin(at.x * 0.063 + 1.7 * sin(at.y * 0.041)) * cos(at.y * 0.057 + 1.3 * sin(at.x * 0.037)), hue = mix(tint, stand, 0.45); if (kind < 0.5) hue = 0.30 + 0.40 * hue;
        v_col.rgb *= mix(vec3(0.76, 0.91, 1.06), vec3(1.22, 1.08, 0.88), hue) * (0.80 + 0.40 * fract(phase * 3.71)) * (1.07 - 0.14 * stand);
    } else v_col.rgb *= mix(vec3(0.82, 0.88, 0.85), vec3(1.13, 1.06, 1.0), tint);
    if (!moved) rest = P;
    v_wp = rest; v_n = n;
    if (v_col.a > 0.5 && kind > 0.5 && kind < 9.5) v_col.rgb *= 1.0 + 0.16 * min(v.wind.z, 1.5) * (gust - 0.4) * vec3(0.9, 1.0, 1.3) * (0.3 + 0.7 * a_p.w * step(v.hp.w, 0.5) + 0.35 * step(0.5, v.hp.w));      // (a gust turns the leaves over: their undersides are paler. It is seen to run over a wood)
#ifndef DEPTH_ONLY
    v_ir = 1.0 / vec2(max(crown.x * s * own.x, 0.1), max(crown.y * s, 0.1));
    v_cr = base + vec3(0.0, crown.z * s, 0.0);
    v_misc = vec4(v_misc.x, light.y > 0.5 ? land_sun(rest, base.y, light.y - 1.0) : light.x, crown.w, light.z);
#endif
#ifndef DEPTH_ONLY
    v_fog = fog_amount(v.cam.xyz, P, v.cam.w, v.wind.w);
#endif
    gl_Position = v.view_proj * vec4(P, 1.0);
    if (dt > 0.0) { vec4 q = v.view_proj * vec4(P + was, 1.0); if (min(q.w, gl_Position.w) > 0.1) v_mo = gl_Position.xy / gl_Position.w - q.xy / q.w; }
    send();
}
