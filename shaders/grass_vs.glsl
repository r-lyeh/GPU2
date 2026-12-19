// grass_vs.glsl: the corners of the grass, of the tufts (tuft.vert) or of the cards (card.vert): what veg.vert does for both, with fewer rows from here to the pixels
#include "wind.glsl"
struct Tuft { vec4 p; uvec4 q; };                               // see grass.comp
layout(std430, set = 0, binding = 0) readonly buffer I { Tuft tuft[]; };
layout(set = 1, binding = 0) uniform V {
    mat4 view_proj;
    vec4 cam;               // xyz, w: the fog's density
    vec4 hp;                // hmin, hrange, the height window's size, w: how many flowers (grass.comp)
    vec4 wd;                // x: time (s), y: density scale (the planner), z: tree line (m), w: the grass's height
    vec4 wind;              // xy: the direction it blows toward (unit), z: strength (0: still, 1: a breeze, 2: a storm), w: the fog's falloff with altitude
    vec4 k;                 // radius, cell, density (0..1), x: 1 when a model stands on the terrain
    vec4 lv[8];             // the virtual texture's levels (see terrain.frag; [6], [7]: the model's bounds)
    vec4 cells;             // per ring: its cell (m)
    vec4 blades;            // per ring: the blades across a card (0: tufts)
    vec4 cl;                // the clouds (cloud.glsl)
    vec4 cl2;
    vec4 sunv;              // xyz: where the sun's light goes, w: 1 to cull the grass outside the view
    vec4 rk;                // the rocks (scatter.comp): x density (0: none), y their cell (m); the grass and the bushes do not grow under one
    vec4 ring;              // the ring being made (grass.comp): x: where it starts to fade in (m), y: where it is full (the ring inside's outer radius, 0 for the first ring), z: the last ring's outer radius (the blades shrink toward it), w: the ring's number. Drawing (veg.vert): x: the list's first tuft, y: 1 for cards, z: how near the flowers' heads are sock.vert's (m)
    vec4 ring_dt;           // x: seconds since the last frame (0: nothing to tell of how things moved)
} v;

// (in as few rows as it fits, what all corners of a tuft share flat: a blade is a pixel or two wide, so what is written for its corners costs as much as its light)
layout(location = 0) out vec4 o0;                       // the place, the fog
layout(location = 1) out vec4 o1;                       // the colour, the shade
layout(location = 2) flat out vec4 o2;                  // the sun's shadow, how high the sun stands over the slope, the sky the ground sees, the clouds' shadow
layout(location = 3) out vec2 o3;                       // how far it moved
#ifdef CARD
layout(location = 4) out vec2 o4;                       // a card: across, up
layout(location = 5) flat out vec2 o5;                  // its number + 1, the blades across
#endif

const float TAU = 6.2831853;
uint hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float h01(uint x) { return float(hash(x) & 0xffffffu) / 16777216.0; }
// the fog's share of the colour: 1 - the transmittance through a fog whose density falls off with altitude (exp(-k y), k = the look's fog_falloff), integrated along the ray from the eye to the point
float fog_amount(vec3 eye, vec3 p, float dens, float k) {
    float len = length(p - eye), a = k * (p.y - eye.y);
    float f = abs(a) < 1e-3 ? exp(-k * eye.y) : exp(-k * eye.y) * (1.0 - exp(-a)) / a;
    return 1.0 - exp(-len * dens * f);
}

void main() {
    Tuft s = tuft[uint(v.ring.x + 0.5) + uint(gl_InstanceIndex)];
    uint hh = s.q.x;
    vec4 a0 = unpackUnorm4x8(s.q.y), a1 = unpackUnorm4x8(s.q.z);
    vec2 wnd = unpackHalf2x16(s.q.w), pos = s.p.xz;
    float y = s.p.y, fade = wg_share(s.p.w), sc = v.wd.w, shade, d = length(pos - v.cam.xz);
    vec3 col = a0.rgb * a0.rgb, P; vec2 dw = wg_diff(s.p.w), mv = vec2(0.0); o3 = vec2(0.0);
    int vi = gl_VertexIndex, rs = int(a1.w * 255.0 + 0.5), ringno = rs & 3;      // (and in the other six bits how high the sun stands over the slope)
#ifdef CARD
    {                                       // a card of blades: two crossed quads, the blades are cut out by the pixel stage
        int qd = vi / 6, q = vi % 6;
        float ci = (q == 1 || q == 3 || q == 4) ? 1.0 : 0.0, cj = (q == 2 || q == 4 || q == 5) ? 1.0 : 0.0;
        float a = TAU * h01(hh + 7u) + (1.2 + 0.7 * h01(hh + 43u)) * float(qd);
        vec2 bd = vec2(cos(a), sin(a));
        float wide_ = v.cells.w > 0.0 && ringno == 2 ? max(d / v.cells.w, 1.0) : 1.0, Hc = (0.34 + 0.4 * h01(hh + 13u)) * sc * fade * (1.0 + 0.22 * (wide_ - 1.0));      // (wider by as much as there are fewer of them)
        vec2 bp = pos + bd * (ci - 0.5) * (1.1 * v.cells[ringno] * wide_);
        vec2 sway = wnd * Hc * 0.8;
        P = vec3(bp.x + sway.x * cj, y - 0.02 + Hc * cj, bp.y + sway.y * cj); mv = dw * Hc * 0.8 * cj;
        shade = mix(0.16, 1.0, cj);
        col *= mix(vec3(0.72, 0.88, 0.70), vec3(1.18, 1.14, 0.88), cj);
        o4 = vec2(ci, cj); o5 = vec2(1.0 + h01(hh + 41u) * 50.0 + float(qd) * 7.0, max(v.blades[ringno], 2.0));
    }
#else
    {                                                           // a tuft: 3 blades
        int b = vi / 3, corner = vi % 3;
        uint hb = hh + uint(b) * 0x9E3779B1u;
        float a = TAU * h01(hb + 7u), H = (0.30 + 0.55 * h01(hb + 13u) * h01(hb + 17u) + 0.15 * h01(hb + 19u)) * sc * fade, w = 0.037 * (0.6 + 0.9 * h01(hb + 21u)) * (1.0 + d * 0.075), ra = TAU * h01(hb + 29u);
        vec2 bd = vec2(cos(a), sin(a)), perp = vec2(-bd.y, bd.x), base = pos + vec2(cos(ra), sin(ra)) * 0.14 * h01(hb + 31u);
        int fl = b == 0 ? int(a1.z * 255.0 + 0.5) : 0;          // (a flower: this blade is only a head, a small triangle where its tip would be; the other two hide that it has no stem)
        if (fl > 0 && fl < 5 && d < v.ring.z) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); o0 = o1 = o2 = vec4(0.0); return; }      // (near the camera the head has petals: sock.vert draws it)
        const int hd = b == 1 ? int(a1.z * 255.0 + 0.5) : 0;
        if (hd > 4 && d < 45.0) {                               // the stalk under such a head (the next blade's place): without one the heads hung over the meadow like little candles
            uint h0 = hh; float H0 = (0.30 + 0.55 * h01(h0 + 13u) * h01(h0 + 17u) + 0.15 * h01(h0 + 19u)) * sc * fade; H0 = max(H0, 0.55 * sc * fade) * (1.10 + 0.30 * h01(h0 + 5u)); float a_ = TAU * h01(h0 + 7u), r_ = TAU * h01(h0 + 29u), sz = (hd == 5 ? 0.0050 : 0.0045) * (1.0 + d * 0.10);
            vec2 bd_ = vec2(cos(a_), sin(a_)), b0 = pos + vec2(cos(r_), sin(r_)) * 0.14 * h01(h0 + 31u), t0 = b0 + vec2(-bd_.y, bd_.x) * (0.6 * H0 * (h01(h0 + 37u) - 0.5)) + wnd * H0 * 0.75;
            P = corner == 2 ? vec3(t0.x, y + H0 * (1.02 - 0.10 * min(dot(wnd, wnd), 1.0)), t0.y) : vec3(b0.x, y - 0.02, b0.y) + vec3(bd_.x, 0.0, bd_.y) * (corner == 0 ? -sz : sz); shade = corner == 2 ? 0.95 : 0.25; mv = corner == 2 ? dw * H0 * 0.75 : vec2(0.0); col = mix(col * vec3(0.9, 0.95, 0.7), hd == 5 ? vec3(0.30, 0.26, 0.12) : vec3(0.16, 0.14, 0.05), corner == 2 ? 0.75 : 0.2);
        } else if (fl > 4) {                                           // a seed head (5), a spike of sorrel (6) or thyme (7): long and thin, over the leaves, straw to purple
            H = max(H, 0.55 * sc * fade) * (1.10 + 0.30 * h01(hb + 5u)); float up = corner == 2 ? 1.0 : 0.0, lg = 0.17 * sc * (0.8 + 0.5 * h01(hb + 6u)), sz = (fl == 5 ? 0.0050 : 0.0045) * (1.0 + d * 0.14);
            vec2 top = base + perp * (0.6 * H * (h01(hb + 37u) - 0.5)) + wnd * H * (0.75 + 0.35 * up); P = vec3(top.x, y + H * (0.98 - 0.10 * min(dot(wnd, wnd), 1.0)) + lg * up, top.y) + (corner == 2 ? vec3(0.0) : vec3(bd.x, 0.0, bd.y) * (corner == 0 ? -sz : sz));
            vec3 own = col; shade = 0.95; mv = dw * H * (0.75 + 0.35 * up); col = mix(vec3(0.42, 0.34, 0.17), vec3(0.30, 0.20, 0.19), h01(hb + 8u) * h01(hb + 8u)) * (0.8 + 0.4 * h01(hb + 9u)); if (fl > 5) { col = (fl == 6 ? vec3(0.27, 0.090, 0.052) : vec3(0.205, 0.125, 0.265)) * (0.7 + 0.6 * h01(hb + 9u)); } else { float gr = smoothstep(0.35, 0.28, own.b / max(own.r, 1e-3)) * smoothstep(0.17, 0.24, own.r); col = mix(col, own * 1.08, gr * (0.4 + 0.6 * smoothstep(5.0, 22.0, d))); } if (corner < 2) col = mix(col, own * 0.85, 0.7);      // (out of the stalk's green into straw)
        } else if (fl > 0) {
            H = max(H, 0.42 * sc * fade);
            vec2 top = base + perp * (0.5 * H * (h01(hb + 37u) - 0.5)) + wnd * H * 0.7;
            float sz = (fl == 2 ? 0.030 : 0.040) * (1.0 + d * 0.09);
            P = vec3(top.x, y + H * 1.02, top.y) + (corner == 2 ? vec3(0.0, sz, 0.0) : vec3(bd.x, -0.5, bd.y) * (corner == 0 ? -sz : sz) * vec3(1.0, corner == 0 ? -1.0 : 1.0, 1.0));
            shade = 0.9; mv = dw * H * 0.7;
            col = fl == 1 ? vec3(0.60, 0.58, 0.50) : fl == 2 ? vec3(0.62, 0.42, 0.03) : fl == 4 ? vec3(0.55, 0.035, 0.015) : vec3(0.24, 0.12, 0.40);
        } else if (corner == 2) {
            vec2 away = base - v.cam.xz;                        // the blades near the camera bend away from it and lower their tips (the camera stands for what moves through the grass)
            float da = length(away), push = (1.0 - smoothstep(0.6, 3.2, da)) * 0.55;
            vec2 tip = base + perp * (0.9 * H * (h01(hb + 37u) - 0.5)) + wnd * H * 0.8 + (da > 1e-3 ? away / da : vec2(0.0)) * push * H;
            P = vec3(tip.x, y + H * 0.93 * (1.0 - 0.4 * push), tip.y);
            shade = 1.0; mv = dw * H * 0.8;
            col *= vec3(1.18, 1.14, 0.88);                 // straw tips over greener bases
        } else {
            vec2 bp = base + bd * (corner == 0 ? -0.5 : 0.5) * w;
            P = vec3(bp.x, y - 0.02, bp.y);
            shade = 0.16;
            col *= vec3(0.72, 0.88, 0.70);
        }
    }
#endif
    o0 = vec4(P, fog_amount(v.cam.xyz, P, v.cam.w, v.wind.w)); o1 = vec4(col, shade); o2 = vec4(a0.a, float(rs >> 2) / 31.5 - 1.0, a1.x, a1.y);
    gl_Position = v.view_proj * vec4(P, 1.0);
    if (v.ring_dt.x > 0.0) { vec4 q = v.view_proj * vec4(P - vec3(mv.x, 0.0, mv.y), 1.0); if (min(q.w, gl_Position.w) > 0.1) o3 = gl_Position.xy / gl_Position.w - q.xy / q.w; }
}
