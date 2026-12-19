#include "film.glsl"
#include "air.glsl"
#include "water.glsl"
// water_px.glsl: water.frag draws it on a mesh of waves; sea.frag (#define SEA) finds the surface by walking along the ray, with waves that know the shore (src/shore.c).
// water's pixel: waves as a sum of a few moving ripples (only the normal), the depth under the surface from the height texture (so the shore is soft without reading the depth buffer:
// the water takes the colour of the bottom where it is shallow and its own deep colour where it is not, red going first), foam on the shore, the sky and the sun in the surface by Fresnel, the fog.
#ifdef SEA
layout(location = 0) in vec3 v_top;                     // on the flat lid over the highest crests: the walk starts there
layout(depth_greater) out float gl_FragDepth;           // (so what stands before the lid still hides it before any of this runs)
vec3 v_wp; vec2 v_p0;
layout(set = 2, binding = 1) uniform sampler2D s_shore; // r: distance to the edge, g: the waves' delay (s), b: open water upwind 0..1, a: depth
layout(set = 2, binding = 2) uniform sampler3D s_sdf;   // the ground near the camera (src/ground.c)
layout(set = 2, binding = 3) uniform sampler2D s_base;
#else
layout(location = 0) in vec3 v_wp;
layout(location = 1) in vec2 v_p0;
#endif
#ifdef SEA
#include "canopy.glsl"
layout(set = 2, binding = 10) uniform sampler2D s_can;    // the shade of trees, boats, posts and houses
#endif
#ifdef RIVER
#include "canopy.glsl"
layout(location = 2) in vec4 v_r;
layout(location = 3) in vec3 v_d;
layout(set = 2, binding = 1) uniform sampler2D s_can;
#endif
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 2, binding = 0) uniform sampler2D s_hm;
#ifdef SEA
layout(set = 2, binding = 4) uniform sampler2D s_kind;  // what kind of water (src/shore.c, sh_kinds): r: the sea, g: cyan, b: mud, a: dark green
#define LAST 5
#elif defined(RIVER)
#define LAST 2
#else
#define LAST 1
#endif
layout(set = 2, binding = LAST) uniform sampler2D s_last;       // last frame's picture, and how far away each of its pixels was (the resolve's history): what the water mirrors
layout(set = 2, binding = LAST + 1) uniform sampler2D s_far;
#if defined(SEA)
#define RND_AT 12
#elif defined(RIVER)
#define RND_AT 7
#else
#define RND_AT 5
#endif
layout(set = 2, binding = RND_AT) uniform sampler2DArray s_rnd;       // h01 of 256 x 256 cells (r__rnd in src/gpu.c)
layout(set = 2, binding = LAST + 2) uniform sampler3D s_rip;      // the small waves: a square of the sea that repeats, over a time that repeats (r__make_ripples in src/gpu.c). rg: the slope along the wind and across it, 0.5 is none
#if defined(SEA)
#define THRU_AT 13
#elif defined(RIVER)
#define THRU_AT 8
#endif
#ifdef THRU_AT
layout(set = 2, binding = THRU_AT) uniform sampler2D s_sc_d;      // what was drawn before the water (under.frag): its depth and its light
layout(set = 2, binding = THRU_AT + 1) uniform sampler2D s_sc_c;
#endif
#if defined(SEA)
#define PANO_AT 15
#elif defined(RIVER)
#define PANO_AT 10
#else
#define PANO_AT 6
#endif
layout(set = 2, binding = PANO_AT) uniform sampler2D s_pano;      // what stands far off, all the way round (src/pano.c)
#if !defined(RIVER) && !defined(SEA)
#define LOCH                                                    // (a streamed world's water: the baked waves, but no map of its shores)
layout(set = 2, binding = LAST + 3) uniform sampler3D s_sea;
#endif
#ifdef RIVER
layout(set = 2, binding = LAST + 3) uniform sampler2D s_move;
layout(set = 2, binding = LAST + 4) uniform sampler2DArray s_bake;
#endif
#ifdef SEA
layout(set = 2, binding = LAST + 6) uniform sampler2DArray s_bake;      // (LAST + 5: s_can)
layout(set = 2, binding = LAST + 4) uniform sampler2D s_move;     // the slopes that whoever swims makes round the eye
layout(set = 2, binding = LAST + 3) uniform sampler3D s_sea;      // the open sea (src/sea.c): r: how high it stands (/ 5, in units of its root mean square), gb: its slopes along the wind and across (/ 1.5), a: foam
#endif
//
layout(set = 3, binding = 0) uniform L {                // = LtFrame in src/common.h
    vec4 sun_dir;
    vec4 sun_rgb;
    vec4 ambient_rgb;
    ivec4 counts;
    vec4 sky_h;
    vec4 sky_z;
    vec4 sky_g;
    vec4 air0, air1;                                    // the air (air.glsl)
    vec4 can0, can1;                                    // the canopy map (canopy.glsl)
    vec4 lp[16];
    vec4 lc[16];
    vec4 sh[9];             // [1].w: the eye adaptation's exposure
} l;
layout(set = 3, binding = 1) uniform U {
    vec4 cam;               // xyz, w: the fog's density
    vec4 hp;                // hmin, hrange, the height window's size, the fog's falloff with altitude
    vec4 wt;                // x: time (s), y: wave steepness, z: clarity, w: ice (0..1: from the shore outward)
    vec4 wind;              // xy: the direction the waves travel (unit), z: wind strength
    vec4 deep;              // rgb: the water's own colour (linear)
    vec4 sea;               // x: the big waves' omega, y: their speed over deep water, z: the lid's height over the level, w: the level
    vec4 grid;              // the ground's grid: 1 / side, lowest layer, 1 / height, its reach (0: none)
    mat4 vp;
    mat4 pvp;               // last frame's view-projection
    vec4 last;              // z: the tide (m). x: 1 when there is a last frame, y: 1 / the exposure its picture was made with
    vec4 swell;             // the open sea: how high (root mean square, m) the swell, the waves and the chop are
    vec4 cl, cl2;           // the clouds (cloud.glsl)
    vec4 rip;               // the square of water that is really moved (src/sea.c rp_step): its corner (m), 1 / its size, 1 when there is one
    vec4 more;              // x: how swollen the brooks are after long rain (0..1), y: how much of a storm it is (0..1), z: how many of the next there are
    vec4 rock[24];          // the scattered rocks that stand in this water near the eye, two each: where (xyz), turn; half its size along its x, up, along its z (scatter.comp makes them, r__rk_wet in src/gpu.c lists them)
    vec4 sq[4];             // the open sea's square in its three sizes (sw_step in src/sea.c): 1 / its side, its corner, the moment it shows; [3].x: how much white, against what the wind gives, yz: how large last frame's picture was drawn, w: and this one (width + 4096 * height)
    vec4 arch;              // the arch in the sea (wo_arch in src/world.c): where, the way it is long; 0 0 0 0: none
    vec4 pano;              // where the round picture was made from, 1: there is one
} u;
#include "caustic.glsl"
#include "screen.glsl"
#include "pano.glsl"
bool g_round = false;                                            // the round picture knows what stands there: no guess is needed
#include "mirror.glsl"
#include "motion.glsl"
vec3 sky_to(vec3 d) { return sky_radiance(d, -l.sun_dir.xyz, l.sun_rgb.rgb, l.ambient_rgb.w, l.sky_h, l.sky_z, l.sky_g, l.air0, l.air1); }      // the sky's light from the direction d
float fog_amount(vec3 eye, vec3 p, float dens, float k) {
    float len = length(p - eye), a = k * (p.y - eye.y);
    float f = abs(a) < 1e-3 ? exp(-k * eye.y) : exp(-k * eye.y) * (1.0 - exp(-a)) / a;
    return 1.0 - exp(-len * dens * f);
}
float h01(vec2 p) {                                              // an integer hash (a sine of a big number is not precise on every GPU: it shows as blocks)
    uvec2 q = uvec2(ivec2(floor(p + 0.5)));
    uint h = q.x * 374761393u + q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777216.0;
}
float vnoise(vec2 p) {                                           // (the four corners in one look, as in terrain.glsl: their hashes, a dozen whole-number steps each, were most of what water cost)
    vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); vec4 q = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 0.0)); return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y);
}

float land(vec2 p) {                                    // (past the edge of the world: the deep sea)
    vec2 uv = (p + 0.5 * u.hp.z) / u.hp.z; float o = max(max(abs(p.x), abs(p.y)) - 0.5 * u.hp.z, 0.0);
#ifndef SEA
    o = 0.0;                                                    // (a world that is streamed has its window of heights here, which wraps)
#endif
    float h = u.hp.x + u.hp.y * textureLod(s_hm, uv, 0.0).r - 0.10 * min(o, 900.0);
#ifdef SEA
    if (u.arch.z != 0.0 || u.arch.w != 0.0) { vec2 q = p - u.arch.xy; float a = abs(dot(q, vec2(-u.arch.w, u.arch.z))), b = abs(dot(q, u.arch.zw)); if (a < 26.0 && b < 10.0) h = min(h, mix(-3.4, h, max(smoothstep(8.6, 10.0, b), smoothstep(22.0, 26.0, a)))); }      // (the way through the sea's arch: the map knows only the rock over it, and under that there was no water)
#endif
    return h;
}
float depth_at(vec2 p) { return u.sea.w - land(p); }
#include "weather.glsl"
uint whash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float wh01(uint x) { return float(whash(x) & 0xffffffu) / 16777216.0; }
uint wih(ivec2 c, uint salt) { return whash(uint(c.x) * 0x9E3779B1u ^ whash(uint(c.y) + salt * 0x85ebca6bu)); }
float wood_at(vec2 p) { vec2 q = p / 8.0 + 256.0 - 0.5, i = floor(q), f = q - i; vec4 g = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 2.0)); return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y); }      // 0.7 * wnoise(p * 0.0065, 7) + 0.3 * wnoise(p * 0.021, 17), as fl_wood in src/flora.c has it
float woods(vec2 p, float y) { return y < 0.2 || y > 48.0 || l.sky_h.w > 300.0 ? 0.0 : smoothstep(0.52, 0.57, wood_at(p)); }

#ifdef RIVER
// a river's surface, in its own frame (along, across): a pattern that runs with the water, slower by the banks. It would be torn apart after a while by that, so two copies take turns, each starting anew while the other shows
vec3 rv_flow(vec2 st, float vel, float t, float near, out float streak) {      // xy: the slope along and across, z: the height (0..1)
    vec3 o = vec3(0.0); streak = 0.0;
    for (int k = 0; k < 2; k++) {
        float n = t / 2.6 + 0.5 * float(k), f = fract(n), w = 1.0 - abs(2.0 * f - 1.0); vec2 q = st - vec2(vel * (f - 0.5) * 2.6, 0.0) + float(k) * 37.0 + floor(n) * 5.7;
        vec2 a = textureLod(s_rip, vec3(q / vec2(6.4, 3.9), fract(t / 7.0)), 0.0).rg - 0.5, b = textureLod(s_rip, vec3(q.yx / vec2(1.9, 2.9) + 0.3, fract(t / 4.3)), 0.0).gr - 0.5, c = near > 0.0 ? textureLod(s_rip, vec3(q / vec2(1.25, 0.80) + 0.6, fract(t / 2.9)), 0.0).rg - 0.5 : vec2(0.0);
        o.xy += w * (a * 1.5 + b * 1.5 + c * 0.9 * near); o.z += w * (0.5 + a.x * 1.2 + b.y);
        streak += w * (vnoise(q * vec2(0.55, 3.4) + 20.0) * 0.6 + vnoise(q * vec2(1.7, 7.0)) * 0.4);
    }
    return o;
}
// the stones that stand out of the brook (the same rule as src/ways.c wy_stone): the current parts before each of them, piles up a little, closes again behind it in a white, broken wake, and small waves stand on both
// sides that do not move although the water runs through them. bend: how far to the side the water here has been pushed; o: xy the slope that makes (along, across), z: white, w: how broken the water is
vec4 rv_stones(vec2 st, float hw, float push, out float bend) {
    vec4 o = vec4(0.0); bend = 0.0; int c = int(floor(st.x / 2.6));
    for (int i = c - 3; i <= c + 1; i++) {
        float fi = float(i); if (h01(vec2(fi, 3.0)) > 0.62) continue; float b = h01(vec2(fi, 31.0)), rr = min(hw, 2.4) * (0.13 + 0.27 * b * b); vec2 q = st - vec2((fi + 0.2 + 0.6 * h01(vec2(fi, 11.0))) * 2.6, (1.5 * h01(vec2(fi, 23.0)) - 0.75) * hw);
        float d = length(q), x = q.x / rr, y = abs(q.y) / rr; if (x < -4.0 || y > 7.0) continue; bend += q.y * min(rr * rr / max(d * d, rr * rr * 0.5), 1.6) * exp(-d / (rr * 3.0));
        float wide = 0.80 + 0.13 * x, wake = smoothstep(-0.2, 0.9, x) * exp(-max(x, 0.0) / 6.5) * (1.0 - smoothstep(0.55 * wide, 1.15 * wide, y)); o.w = max(o.w, wake); o.z = max(o.z, wake * smoothstep(0.26, 0.75, push));
        o.z = max(o.z, (1.0 - smoothstep(1.02, 1.22 + 0.30 * push, d / rr)) * (0.10 + 0.7 * push));      // (a thin collar)
        float e = (x + 1.35) * 1.8, p = exp(-e * e - y * y * 0.8) * (0.35 + 0.5 * push); o.x += -2.0 * e * 1.8 * p * 0.30; o.y += -1.6 * y * sign(q.y) * p * 0.30;      // (the pillow before it)
        float arm = (x + 1.0) * 0.52 - y + 0.9, a = exp(-arm * arm * 0.55) * smoothstep(-1.4, 0.4, x) * exp(-max(x, 0.0) / 7.0) * (0.35 + 0.65 * push); float s_ = sin(arm * 3.4) * a * 0.42; o.x += s_ * 0.52; o.y -= s_ * sign(q.y);
    }
    return o;
}
#endif

#if defined(SEA) || defined(LOCH)
#define CL_RND
#include "cloud.glsl"
// the open sea is one square of waves looked up in three sizes: the swell (another storm's, from another side), the waves, the chop. Each size runs at the speed that waves of that size have
const vec3 SEA_A = vec3(-0.62, 0.0, 0.47);
vec4 sea_look(int i, vec2 q, float t) { float c = cos(SEA_A[i]), s = sin(SEA_A[i]); vec4 v = textureLod(s_sea, vec3(vec2(c * q.x + s * q.y, c * q.y - s * q.x) * u.sq[i].x + u.sq[i].yz, u.sq[i].w), 0.0) * vec4(5.0, 1.5, 1.5, 1.0); v.yz = vec2(c * v.y - s * v.z, s * v.y + c * v.z); return v; }
float sea_gusts(vec2 p) { return 0.72 + 0.56 * vnoise(p / 330.0 + 5.0); }      // (it is not equally rough everywhere: and so nobody sees the square repeat)
#ifdef SEA
// how much of each size there is at a place: the swell ends off the shore, where the train of breaking waves begins; the waves go on as a third of themselves until the ground takes them, the chop into knee-deep water
vec3 sea_share(vec4 m, float near) {
    float o = max(mix(0.03, 1.0, m.z) - 0.25 * min(1.2 * u.wt.w, 1.0), 0.0), wide = smoothstep(0.25, 0.55, m.z), f = 1.0 - near;      // (nothing moves under a lake's ice; a lake's edge stays calm)
    return o * vec3(f, max(f, 0.34 * wide * smoothstep(0.6, 6.0, m.w)), max(f, wide * smoothstep(0.2, 1.8, m.w)));
}
float swell_h(vec2 p, float y, float t, float far, vec3 K) {
    vec2 q = vec2(dot(p, u.wind.xy), dot(p, vec2(-u.wind.y, u.wind.x))); float g = sea_gusts(p), rest = 2.5 * (u.swell.x * K.x + u.swell.z * K.z), h = sea_look(1, q, t).r * u.swell.y * g * K.y;
    if (y > h + rest + 0.3) return h + rest;                    // (still well above it: the two others can wait)
    if (far < 260.0 && K.x > 0.0) h += sea_look(0, q, t).r * u.swell.x * K.x; if (far < 70.0) h += sea_look(2, q, t).r * u.swell.z * g * K.z * (1.0 - smoothstep(40.0, 70.0, far)); return h;
}
#endif
// g: the slope, h: the height, foam; rough: how much of the slope a pixel no longer sees (its variance): that is what widens the sun's path on the water
void swell_all(vec2 p, float t, float foot, vec3 K, out vec2 g, out float h, out float foam, out float rough) {
    vec2 q = vec2(dot(p, u.wind.xy), dot(p, vec2(-u.wind.y, u.wind.x))); float k = sea_gusts(p); vec3 see = 1.0 / (1.0 + foot * foot * vec3(0.0035, 0.018, 0.42)), H = u.swell.xyz * vec3(1.0, k, k * (0.50 + 1.0 * smoothstep(0.25, 0.75, vnoise(p / vec2(58.0) - u.wind.xy * t * 0.11 + 9.0)))) * K;      // (squalls cross the water: dark patches of chop that run with the wind)
   
    vec4 a = K.x > 0.0 ? sea_look(0, q, t) : vec4(0.0), b = sea_look(1, q, t), c = see.z > 0.03 ? sea_look(2, q, t) : vec4(0.0); vec3 sx = vec3(u.sq[0].x, u.sq[1].x, u.sq[2].x) * 180.0;      // (a square drawn larger has gentler slopes)
    vec2 s = a.yz * H.x * sx.x * see.x + b.yz * H.y * see.y + c.yz * H.z * sx.z * see.z; g = u.wind.xy * s.x + vec2(-u.wind.y, u.wind.x) * s.y;
    h = (a.r * H.x + b.r * H.y + c.r * H.z) / max(length(H), 1e-3); vec3 v = H * sx; rough = dot(v * v, 1.0 - see * see) * 0.040;
    foam = max(b.a * smoothstep(0.16, 0.75, H.y), c.a * smoothstep(0.09, 0.17, H.z) * 0.8 * see.z);
}
#endif
#ifdef SEA
// the surface over p, as seen at the height y (a breaking crest leans forward: the higher, the further ahead of its foot). foam: what the breakers leave
bool g_lake; vec2 g_froth; vec4 g_roll; float g_tube = 0.0, g_age, g_surf, g_lip, g_run, g_drift; vec2 g_dir;           // the last crest that went over this place: x: how near it is, y: its number, z: how high it was; how long ago (s); how much it broke here; the way it ran
vec4 shore_at(vec2 p) {                                 // (past the edge of the world: open sea. The map's last row went on out there for ever, as a beach with breakers)
    vec4 m = textureLod(s_shore, p / u.hp.z + 0.5, 0.0); float o = smoothstep(-330.0, -10.0, max(abs(p.x), abs(p.y)) - 0.5 * u.hp.z);
    if (u.arch.z != 0.0 || u.arch.w != 0.0) {           // the way through the sea's arch: the map saw rock there. Between its two mouths the waves of the one side run on to the other
        vec2 q = p - u.arch.xy, l_ = vec2(-u.arch.w, u.arch.z); float a = dot(q, l_), b = abs(dot(q, u.arch.zw)); if (abs(a) < 27.0 && b < 11.0) {
            vec4 e0 = textureLod(s_shore, (u.arch.xy - l_ * 27.0) / u.hp.z + 0.5, 0.0), e1 = textureLod(s_shore, (u.arch.xy + l_ * 27.0) / u.hp.z + 0.5, 0.0), w = mix(e0, e1, clamp(a / 54.0 + 0.5, 0.0, 1.0)); w.w = clamp(w.w, 1.4, 3.4); w.x = max(w.x, 4.0); w.z *= 0.75;
            m = mix(w, m, max(smoothstep(8.6, 11.0, b), smoothstep(23.0, 27.0, abs(a)))); }
    }
    return o > 0.0 ? mix(m, vec4(500.0, m.y, 1.0, 40.0), o) : m;
}
// by the shore: one train of waves that arrive when the map says. It gets shorter, higher and sharper on the way in, and breaks where it is higher than 0.8 of the depth. m: shore_at(p), w: the tide in it
// how high a wave stands up the sand, x: 0..1 through it: up quickly, a halt, and slowly back (measured by others from a film of such a beach: shadeland's swash.js)
float run_up(float x) { return x < 0.30 ? 1.0 - pow(1.0 - x / 0.30, 2.2) : 1.0 - pow(clamp((x - 0.42) / 0.53, 0.0, 1.0), 1.7); }
float strong(float k) { float r = h01(vec2(k, 17.0)); return mod(k, 2.0) > 0.5 ? 0.95 + 0.25 * r : 0.50 + 0.35 * r; }      // (a strong one, a weak one)
float train_h(vec2 p, float y, vec4 m, float near, bool last) {
    float ww = clamp(u.wt.y, 0.0, 2.5), t = u.wt.x, amp = max(mix(0.03, 1.0, m.z) - 0.25 * min(1.2 * u.wt.w, 1.0), 0.0);
    float d = m.w, group = 0.55 + 0.75 * vnoise(p * 0.028 + vec2(t * 0.045, 3.0)), H0 = 1.6 * ww * amp * group;
    float grow = H0 * (1.0 + 0.55 * exp(-max(d, 0.0) * 0.5)), lim = 0.8 * max(d, 0.0) + 0.05 * min(H0 * 4.0, 1.0), br = smoothstep(0.75, 1.3, grow / max(lim, 1e-3)), H = min(grow, lim), sharp = exp(-max(d, 0.0) * 0.35);
    float th = u.sea.x * (t - m.y) - dot(p, u.wind.xy) * u.sea.x / u.sea.y + (vnoise(p * 0.06) - 0.5) * 1.6;
    { float w_ = th / 6.2831853 + 0.5, k_ = floor(w_), s_ = mix(strong(k_ - 1.0), strong(k_), smoothstep(0.0, 0.25, w_ - k_)); s_ = mix(1.0, s_, smoothstep(14.0, 2.0, d)); grow *= s_; H0 *= s_; H = min(grow, lim); br = smoothstep(0.75, 1.3, grow / max(lim, 1e-3)); }
    float up = clamp((y - u.sea.w) / max(H, 0.05), 0.0, 1.2), steepen = smoothstep(0.45, 0.95, grow / max(lim, 1e-3));
    const float th0_ = th, lean_ = 0.35 * steepen + 1.05 * br;
    th += lean_ * up * up;               // (its top runs ahead of its foot: the front stands up, leans and falls over)
    th += (0.35 * sharp + 0.30 * steepen) * sin(th);            // (the front is steeper than the back)
    float c = 0.5 + 0.5 * cos(th), k = pow(c, 1.0 + 3.0 * sharp + 1.5 * steepen);
    float swash = 0.0; if (d < 1.2) {                          // the last of it runs up the sand in tongues, quickly, and slides back slowly in a thin sheet (the sand knows the same rule: terrain.glsl)
        float ph = th - 0.9; swash = 0.24 * min(H0, 1.2) * smoothstep(1.2, 0.0, d) * run_up(fract(ph / 6.2831853 + 0.33)) * (0.50 + 1.0 * vnoise(p * 0.16 + vec2(t * 0.03, 7.0)));
        if (amp < 0.5 && d < 0.5 && u.wt.w < 0.5) swash += 0.034 * (1.0 - 2.0 * amp) * smoothstep(0.5, 0.0, d) * (0.5 + 0.5 * sin(t * 2.1 + m.x * 2.4 + 6.0 * vnoise(p * 0.30))) * (0.35 + 1.1 * vnoise(p * 1.1 + vec2(t * 0.25, 0.0)));      // (a lake laps)
    }
    // where the ground falls off steeply there is no beach to break on: the wave stands up against the rock and is thrown back
    float rock = smoothstep(0.55, 1.1, d / max(m.x, 1.5)) * smoothstep(1.2, 2.5, d) * (1.0 - smoothstep(1.0, 11.0, m.x));
    if (last) {
        float turns = th / 6.2831853;
        g_surf = near * br * smoothstep(-0.3, 0.1, d) * smoothstep(0.03, 0.25, H0); g_age = fract(turns) * 6.2831853 / u.sea.x; g_roll = vec4(smoothstep(0.55, 0.97, c), floor(turns), H0, rock * smoothstep(0.05, 0.5, H0)); g_lip = steepen * smoothstep(0.25, 0.85, c) * smoothstep(0.08, 0.5, H0) * near;
        vec2 gt = vec2(shore_at(p + vec2(5.0, 0.0)).g - shore_at(p - vec2(5.0, 0.0)).g, shore_at(p + vec2(0.0, 5.0)).g - shore_at(p - vec2(0.0, 5.0)).g) / 10.0 + u.wind.xy / u.sea.y; g_dir = gt / max(length(gt), 1e-4); g_run = min(1.0 / max(length(gt), 0.05), 9.0);
    }
    float h_ = near * (H * (k - 0.32) * (1.0 + 0.9 * rock) + swash);
    // a strong one throws its lip forward as it breaks: a sheet of water that flies in an arc from the crest to the foot, and a hollow tube under it. Then it has fallen in, and all of it is foam
    const float throw_ = smoothstep(0.08, 0.72, br), gone_ = smoothstep(0.84, 0.98, br), strong_ = smoothstep(0.50, 0.75, group) * smoothstep(0.35, 0.80, H) * near * (1.0 - rock);
    if (strong_ * throw_ * (1.0 - gone_) > 0.02) {
        const float w_ = mod(th0_ + 3.14159265, 6.2831853) - 3.14159265, s_ = (-0.46 * lean_ - w_) * sqrt(9.81 * max(d, 0.3)) / u.sea.x, L_ = (2.0 * throw_ * strong_ + 0.02) * H;      // (s_: metres ahead of the crest)
        if (s_ > -1.2 * H && s_ < L_) {
            const float f_ = s_ / L_, drop_ = s_ > 0.0 ? 0.32 * s_ * s_ / H : 0.28 * s_ * s_ / H, thick_ = H * (0.13 - 0.075 * max(f_, 0.0)) * (1.0 - gone_) * smoothstep(-1.2 * H, -0.5 * H, s_) * smoothstep(0.02, 0.20, throw_ * strong_) * smoothstep(1.0, 0.90, f_ + 0.10 * vnoise(p * 2.3)), yl_ = H * 0.66 - thick_ - drop_, yy_ = y - u.sea.w;
            const float lip_ = abs(yy_ - yl_) - thick_; if (lip_ < yy_ - h_) { h_ = yy_ - lip_; if (last) g_tube = 1.0; }
        }
    }
    return h_;
}
vec4 sea_place(vec2 p, out float tide, out float near) {        // the shore map with the tide in it (the sea's own height: the lakes' level stays)
    vec4 m = shore_at(p); tide = u.last.z == 0.0 ? 0.0 : u.last.z * textureLod(s_kind, clamp(p / u.hp.z + 0.5, 0.002, 0.998), 0.0).r; m.w += tide; m.x += tide * 12.0; near = 1.0 - smoothstep(50.0, 170.0, m.x); return m;
}
float sea_h(vec2 p, float y, float far) {
    float tide, near; vec4 m = sea_place(p, tide, near); vec3 K = sea_share(m, near);
    // well above anything that can stand here there is no need to know it closely (an eye among the waves looks along them, over most of them): what the highest breaker and the highest seas could be, from the shore map alone
    { float ww = clamp(u.wt.y, 0.0, 2.5), H0 = 2.45 * ww * max(mix(0.03, 1.0, m.z) - 0.25 * min(1.2 * u.wt.w, 1.0), 0.0), H = min(H0 * (1.0 + 0.55 * exp(-max(m.w, 0.0) * 0.5)), 0.8 * max(m.w, 0.0) + 0.05 * min(H0 * 4.0, 1.0)), most = near * (1.30 * H + 0.24 * 1.6) + 2.6 * dot(vec3(u.swell.x, 1.3 * u.swell.y, 1.3 * u.swell.z), K) + 0.05;
      if (y - u.sea.w - tide > most + 0.4) return most + tide; }
    float h = near > 0.0 ? train_h(p, y, m, near, false) : 0.0;
    return h + tide + swell_h(p, y - u.sea.w - tide - h, u.wt.x, far, K);
}
float web(vec2 p) {                                             // a net of straight threads (the cracks in the ice)
    vec2 i = floor(p), f = p - i; float a = 9.0, b = 9.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = vec2(x, y); vec2 d = g + vec2(h01(i + g), h01(i + g + 57.0)) - f; float q = dot(d, d); if (q < a) { b = a; a = q; } else b = min(b, q); }
    return sqrt(b) - sqrt(a);
}
#endif
#if defined(SEA) || defined(RIVER)
// foam. It is thick where it was made and wears through from the thin places: round holes of all sizes open and grow until islands are left, and those shrink. So one field says how thick the foam is
// at a place of the water, and what is left of it is the part above a level that rises with its age. q: the place on the water, not on the ground: whoever calls moves it with the current
// what does not change is not worked out for each pixel but read from a picture that repeats (r__make_stones in src/gpu.c). Layer 0: the pebbles, 4.92 m of them; layer 1: 16 x 16 cells of r: bubbles, gb: two noises
const float BAKE_N = 1024.0;
vec4 baked(vec2 p, float px) { return textureLod(s_bake, vec3(p / 16.0, 1.0), max(log2(px * BAKE_N / 16.0 + 1e-6), 0.0)); }      // p in cells, px: how many of them a pixel is wide
float bubbles(vec2 p, float px) { return baked(p, px).r; }      // 0 in the middle of a hole, 1 between holes
vec3 pebbles(vec2 r, float dist, float Vy) {                     // round stones in two sizes, each its own grey or brown, dark between them
    return textureLod(s_bake, vec3(r / 4.923077, 0.0), max(log2(dist * 0.0034 / sqrt(max(Vy, 0.10)) * BAKE_N / 4.923077) - 0.3, 0.0)).rgb * 0.25;
}
float stick(vec2 p, vec2 a, vec2 b) { vec2 q = b - a; float h = clamp(dot(p - a, q) / dot(q, q), 0.0, 1.0); return length(p - a - q * h) * (1.0 + 0.6 * h); }      // (thinner towards its end)
vec4 sunken(vec2 p, float px) {                                 // branches on a lake's bed, one or none to a square of 7 m. x: their shade on the ground round them, y: how light they are, a: there is one
    vec4 o = vec4(0.0, 1.0, 0.0, 0.0); vec2 c0 = floor(p / 7.0);
    vec2 c = c0; if (h01(c + 71.0) > 0.42) return o; vec2 m = (c + 0.35 + 0.30 * vec2(h01(c + 5.0), h01(c + 9.0))) * 7.0, q = p - m; float a = 6.2832 * h01(c + 13.0), L = 0.8 + 1.0 * h01(c + 17.0), r = 0.055 + 0.07 * h01(c + 19.0); q = vec2(q.x * cos(a) + q.y * sin(a), q.y * cos(a) - q.x * sin(a)); if (max(abs(q.x), abs(q.y)) > L + 0.6) return o;
    q.y += 0.16 * sin(q.x * 1.7 + 9.0 * h01(c + 23.0)) + 0.05 * sin(q.x * 5.3); float f = h01(c + 29.0) < 0.5 ? 1.0 : -1.0, d = stick(q, vec2(-L, 0.0), vec2(L, 0.0)) - r, d2 = stick(q, vec2(-0.2 * L, 0.0), vec2(0.45 * L, 0.62 * f)) - r * 0.55, d3 = stick(q, vec2(0.25 * L, 0.0), vec2(0.85 * L, -0.42 * f)) - r * 0.45, e = min(d, min(d2, d3));
    o.a = 1.0 - smoothstep(-px, px + 0.012, e); o.x = exp(-max(e, 0.0) * 11.0); o.y = 0.55 + 0.9 * clamp(-e / r, 0.0, 1.0) + 0.5 * (vnoise(q * vec2(5.0, 26.0)) - 0.5); return o;
}
float foam_left(vec2 q, float left, float px) {                 // left: 1 all of it .. 0 none; px: a pixel's width (m)
    if (left <= 0.01) return 0.0;
    vec2 w = q + (baked(q * 0.7 + 5.0, px * 0.7).gb - 0.5) * 1.5 + (baked(q * 2.6, px * 2.6).gb - 0.5) * 0.45;
    float big = baked(w * 0.55, px * 0.55).g * 0.6 + baked(w * 1.35 + 7.0, px * 1.35).b * 0.4, f1 = 1.0 - smoothstep(0.15, 0.6, px), f2 = 1.0 - smoothstep(0.05, 0.2, px);
    float thick = big * 0.60 + (f1 > 0.0 ? mix(0.62, bubbles(w * 1.15 + 3.0, px * 1.15), f1) : 0.62) * 0.26 + (f2 > 0.0 ? mix(0.62, bubbles(w * 3.4, px * 3.4), f2) : 0.62) * 0.14;
    float level = mix(0.80, 0.16, left), soft = 0.035 + 0.10 * left + px * 0.25;
    return smoothstep(level - soft, level + soft, thick) * (0.55 + 0.45 * smoothstep(level, level + 0.35, thick));      // (thin at its edges)
}
// the same as a lace: threads of three nets (r__make_stones, layer 3) that wear thin with age. The small net goes first, then the middle one; the large one tears where the water is quiet
float foam_lace(vec2 q, float left, float px) {
    if (left <= 0.01) return 0.0;
    vec2 w = q + (baked(q * 0.55 + 5.0, px).gb - 0.5) * 1.3 + (baked(q * 2.1, px).gb - 0.5) * 0.22; vec3 d = textureLod(s_bake, vec3(w / 8.0, 3.0), max(log2(px * 128.0 + 1e-6), 0.0)).rgb * 0.32 - 0.08;
    float busy = baked(q * 0.30 + 2.0, px).g * 0.6 + baked(q * 0.95 + 9.0, px).b * 0.4, a = clamp(left * (0.45 + 1.10 * busy), 0.0, 1.0);
    vec3 hw = vec3(0.075 * smoothstep(0.42, 1.0, a) - 0.012 * (1.0 - smoothstep(0.35, 0.5, a)) , 0.062 * smoothstep(0.20, 0.85, a) - 0.012 * (1.0 - smoothstep(0.15, 0.3, a)), 0.070 * smoothstep(0.03, 0.75, a) - 0.010 * (1.0 - smoothstep(0.02, 0.12, a)));
    hw += vec3(0.05, 0.07, 0.10) * smoothstep(0.80, 1.0, a); vec3 in_ = hw - d; float m = max(in_.x, max(in_.y, in_.z)), e = max(px * 0.9, 0.007), film = 0.16 * smoothstep(0.35, 0.9, a);
    float f3 = 1.0 - smoothstep(0.012, 0.05, px), bub = f3 > 0.0 ? mix(1.0, 0.62 + 0.55 * smoothstep(0.25, 0.75, bubbles(w * 9.0, px * 9.0)), f3) : 1.0;
    return max(smoothstep(-e, e, m) * (0.66 + 0.34 * smoothstep(0.0, 0.045, m)) * bub, film);
}
#endif
#ifdef SEA
// how far the nearest ground or rock is, from the grid near the camera
float rock_dist(vec3 p) {
    if (length(p.xz - u.cam.xz) > u.grid.w * 0.9) return 3.0;
    vec2 c = p.xz * u.grid.x, b = textureLod(s_base, c, 0.0).rg;
    if ((b.x == 0.0 && b.y == 0.0) || abs(b.x + b.y - land(p.xz)) > 1.6) return 3.0;      // (a tile that is not made yet, or still holds another place: flying over a lake, patches of foam lay on open water)
    return textureLod(s_sdf, vec3(c.x, (p.y - b.x - b.y - u.grid.y) * u.grid.z, c.y), 0.0).r;
}
#endif

#if defined(SEA) || defined(RIVER)
// k: how cyan, muddy and green. T: what comes up from the bed, murk: 1 - how much of the water's own colour there is
void pond_tone(vec3 k, float depth, inout vec3 deep_, inout vec3 sand, inout vec3 T, inout vec3 murk) {
    float s = clamp(k.x + k.y + k.z, 0.0, 1.0); k /= max(k.x + k.y + k.z, 1e-3);
    vec3 c = k.x * vec3(0.022, 0.175, 0.205) + k.y * vec3(0.060, 0.0415, 0.0245) + k.z * vec3(0.0165, 0.0285, 0.0095), a = k.x * vec3(1.10, 0.42, 0.36) + k.y * vec3(5.0, 6.5, 9.0) + k.z * vec3(1.5, 1.1, 2.6);
    vec3 b = k.x * vec3(0.165, 0.305, 0.290) + k.y * vec3(0.105, 0.078, 0.052) + k.z * vec3(0.040, 0.036, 0.020), t = exp(-depth * a);
    deep_ = mix(deep_, c, s); sand = mix(sand, b, s); T = mix(T, t, s); murk = mix(murk, t, s);
}
#endif
#ifdef SEA
vec3 sea_sky(vec3 d) {                                          // the sky from there with its clouds: the last picture's, beyond its edges what stood at the edge
    vec3 s = mix(sky_to(d), l.ambient_rgb.rgb * 1.15 + l.sun_rgb.rgb * 0.10, 0.85 * smoothstep(0.35, 0.90, u.cl.x) * smoothstep(0.02, 0.25, d.y)); if (u.last.x < 0.5) return s;      // (where nothing is known of the clouds: as grey as there are many)
    vec4 b = u.pvp * vec4(d, 0.0); if (b.w <= 0.02) return s;
    vec2 uv = vec2(b.x, -b.y) / b.w * 0.5 + 0.5, e = clamp(uv, vec2(0.01, 0.012), vec2(0.99, 0.99)); if (far_at(e) < 5e4) return s;
    return mix(min(hdr_dec(SCR0(s_last, e, LAST_N).rgb) * u.last.y, s * 4.0 + 0.2), s, 0.9 * smoothstep(0.0, 0.30, length(uv - e)));
}
#endif
void main() {
#ifdef SEA
    g_drift = 0.0; g_froth = vec2(1e6);
    vec3 rd = normalize(v_top - u.cam.xyz);
    float t0 = length(v_top - u.cam.xyz), tl = rd.y < -1e-4 ? (u.sea.w - u.cam.y) / rd.y : 1e4, tw = mix(t0, tl, smoothstep(200.0, 420.0, tl)); const bool among = u.cam.y < u.sea.z + u.sea.w; if (among) tw = t0;        // (far away the waves are only in the normal: straight to the level)
    float lo = tw; bool hit_ = false, deep_in = false;
    float steep_ = mix(0.75, 1.15, smoothstep(0.8, 1.6, u.wt.y)), above = 0.0;      // (how steep the waves may be: a step that is too long jumps through a crest)
    int most_ = 28 + int(20.0 * u.deep.w) + (among ? 14 : 0); g_lake = false;
    if (tl < 380.0 && u.cam.y - u.sea.w > 0.4) {                // a lake or a harbour is flat: no walk, one look at how high its small waves stand where the ray meets the level
        vec2 q = u.cam.xz + rd.xz * tl; if (max(abs(q.x), abs(q.y)) < 0.5 * u.hp.z - 6.0 && max(textureLod(s_kind, q / u.hp.z + 0.5, 0.0).r, max(textureLod(s_kind, clamp((u.cam.xz + 0.5 * rd.xz * tl) / u.hp.z + 0.5, 0.0, 1.0), 0.0).r, textureLod(s_kind, clamp(u.cam.xz / u.hp.z + 0.5, 0.0, 1.0), 0.0).r)) < 0.02) {      // (all along the ray: it may meet the level behind a cliff, and the waves before it are the sea's)
            g_lake = true; hit_ = true; float a, b; vec4 m = sea_place(q, a, b); tw = tl + (m.w < 1.3 && b > 0.0 && tl < 90.0 ? train_h(q, u.sea.w, m, b, false) / min(rd.y, -0.05) : 0.0); }
    }
    for (int i = 0; i < most_ && !g_lake; i++) {
        vec3 q = u.cam.xyz + rd * tw;
        float fl = 1.0 - smoothstep(90.0, 400.0, tw), dy = q.y - u.sea.w - fl * sea_h(q.xz, q.y, tw);
        deep_in = false; if (dy < 0.002 * tw * -rd.y + 0.003) { if (dy < -0.02) { if (i == 0) { hit_ = true; break; } deep_in = true; tw = mix(lo, tw, above > 0.0 ? clamp(above / (above - dy), 0.2, 0.9) : 0.5); continue; } tw += dy / max(-rd.y + 0.35 * fl, 0.05); hit_ = true; break; }
        const float rate_ = i > 0 && above > dy ? (above - dy) / max(tw - lo, 1e-4) : 0.0;      // (how fast the ray came down to the water with its last step)
        lo = tw; above = dy;
        if (rd.y > -1e-4 && (q.y > u.sea.z + u.sea.w || tw > 380.0)) discard;      // (an eye in the waves looks up as well: past the highest crest there is only air)
        { const float safe_ = dy * 0.92 / max(-rd.y + steep_ * (among ? mix(1.9, 1.0, smoothstep(0.03, 0.30, dy)) : 1.0) * fl, 0.02), next_ = rate_ > 0.02 ? clamp(dy * 1.03 / rate_, safe_, (among && rd.y > -0.12 && dy < 0.35 ? 1.5 : 4.0) * safe_) : safe_;      /* (a flat look goes over a crest's thin tip: a long step jumped through it, and dark dashes stood along the crest) */ tw += next_ + (dy > 0.05 ? 0.007 * max(tw - 6.0, 0.0) : 0.0); }      // (the safe step alone took 40 to 60 looks for a pixel at one's feet: it came nearer by a sixth each time. One that goes a little too far finds the surface between the two)
             /* (seen from among them their fronts overhang: short steps close to one) */ if (among && tw > 330.0 && rd.y < -1e-4) tw = max(tw, tl);
    }
    if (!hit_ && (deep_in || above < 0.04 + 0.004 * tw) && !g_lake) hit_ = true;      // (the steps were used up a hand above the water, along the foot of a breaker: that is it. Those rays went on to the level behind the wave, and dots of its foam stood on the green)
    if (among && !hit_ && rd.y < -1e-4) tw = max(tw, tl);      // (an eye among the waves: the near ones stand up before the horizon and over it. All rays that look so far went straight to the level, and the waves were cut off along it with a ruler)
    if (!hit_ && rd.y > -1e-4) discard;
    v_wp = u.cam.xyz + rd * tw;
    v_p0 = v_wp.xz;
    vec4 cp = u.vp * vec4(v_wp, 1.0); gl_FragDepth = max(cp.z / cp.w, gl_FragCoord.z);
#endif
#ifdef RIVER
    // a high waterfall. The water comes over the lip in ropes, falls faster and faster and is torn into clots that trail veils behind them, like comets; it widens on its way and turns to mist. Everything in it is looked
    // up by how long it has been falling, so it is drawn out as it gains speed. v_d.z: 1 + a hundredth of how far it has fallen (m)
    float drop_ = smoothstep(1.2, 1.9, v_r.w), dense = 0.0, clot = 0.0, fell = 0.0;
    if (drop_ > 0.0) {
        float D = max((v_d.z - 1.0) * 100.0, 0.0), Y = v_wp.y, t = u.wt.x, px = length(u.cam.xyz - v_wp) / 290.0, tau = D < 6.0 ? sqrt(D / 4.9) : 1.107 + (D - 6.0) / 11.0; fell = min(9.8 * tau, 11.0); float top_ = 0.0;
        float x = (v_r.y + (0.30 * sin(Y * 0.11) + 0.12 * sin(Y * 0.31 + 2.0)) * smoothstep(0.0, 8.0, D)) / (0.62 + 0.38 * smoothstep(0.0, 26.0, D)), e = abs(x) / (v_r.z * 0.92), a = 0.0, sum = 0.0;
        for (int k = 0; k < 4; k++) {
            float w = k == 0 ? 0.62 : k == 1 ? 0.27 : k == 2 ? 0.12 : 1.55, share = k == 0 ? 0.30 : k == 1 ? 0.22 : k == 2 ? 0.14 : 0.34, see = 1.0 - smoothstep(0.35 * w, 0.95 * w, px), rate = k == 0 ? 0.62 : k == 1 ? 0.85 : k == 2 ? 1.15 : 0.40, m = 0.0; if (see <= 0.0) { a += share * 0.46; continue; }
            for (int j = 0; j < 2; j++) {      // (two sets of ropes, half a width apart, so that they overlap)
                float X = x / w + 0.5 * float(j) + 0.35 * (vnoise(vec2(x / w * 0.5, tau * 2.2 - t * 2.2)) - 0.5), id = floor(X) + 40.0 * float(j) + 90.0 * float(k), f = fract(X) - 0.5, n = tau * rate - t * rate + 13.0 * h01(vec2(id, 5.0)), h = fract(n), big = h01(vec2(id, floor(n)));
                float body = pow(h, 1.3) * (1.0 - smoothstep(0.90, 1.0, h)), wide = mix(0.24, 0.52, h) * (0.6 + 0.6 * big); m = max(m, body * (0.45 + 0.75 * big) * (1.0 - smoothstep(0.35 * wide, wide, abs(f))));
            }
            a += share * mix(0.46, m * 1.25, see); top_ = max(top_, m * 1.15 * see * (k == 2 ? 0.75 : 1.0));
        }
        a = mix(a, top_, 0.55);
        float rope = vnoise(vec2(x * 2.4, 3.0)) * 0.6 + vnoise(vec2(x * 6.0, Y * 0.25)) * 0.4; a = mix(rope * 0.9 + 0.1, a, smoothstep(0.5, 5.0, D));      // (smooth and whole at the lip)
        float ledge = vnoise(vec2(x * 1.3, Y * 0.13) + 60.0), side = x > 0.0 ? 9.0 : 0.0, lim = 0.55 + 0.40 * vnoise(vec2(side, Y * 0.17)) + 0.30 * vnoise(vec2(side + 4.0, tau * 2.0 - t * 2.0)); lim = mix(1.45, lim, smoothstep(1.0, 5.0, D));      // (ledges part it; its edges come and go. Not where it has only just begun to fall: a step of half a metre had a hole on either side)
        clot = a; float veil = 0.22 * (1.0 - e * e) * (0.6 + 0.8 * vnoise(vec2(x * 1.1, tau * 1.5 - t * 1.5) + 30.0)); dense = clamp(max(smoothstep(0.40, 0.84, a * 1.15 + 0.95 * (ledge - 0.47) * smoothstep(3.0, 16.0, D) + 0.06 * (1.0 - e)), veil), 0.0, 1.0) * (1.0 - smoothstep(lim - 0.26, lim, e)); dense = mix(1.0, dense, smoothstep(0.6, 3.5, D));
        float n = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))) + (u.last.x > 1.5 ? 0.0 : floor(t * 60.0)) * 0.6180340);
        if (min(dense * 1.10, 0.96) < n * drop_) discard;
    }
#endif
    vec2 p = v_wp.xz;
    vec3 V = u.cam.xyz - v_wp;
    float dist = length(V);
    V /= dist;
    // the waves: the big ones are the Gerstner waves of water.glsl (the same as the geometry's), the small ripples are added to the normal
    float t = u.wt.x;
    vec2 d0 = u.wind.xy, dp = vec2(-d0.y, d0.x);
#ifdef RIVER
    Waves wv = waves(v_p0, t, 0.0, d0, dist); wv.g = vec2(0.0); wv.sy = wv.jac = 0.0; wv.h = -1.0;
    if (v_r.w > 0.35 && abs(v_r.y) > v_r.z * (1.0 + 0.25 * vnoise(vec2(v_r.x * 0.9, v_r.y)))) discard;      // (over a lip the strip is wider than its water)
    float wd_ = min(v_d.z, 1.0), s_ = v_r.x, ac = v_r.y, hw = v_r.z, steep = v_r.w, edge_ = clamp(abs(ac) / hw, 0.0, 1.3), rough = smoothstep(0.03, 0.40, steep), streak, pond = max(-hw - 1.0, 0.0);      // (pond: a still water, the number of its kind: src/river.c rv_ponds)
    if (pond <= 0.0 && v_wp.y < -1.80) {      // where it comes to the lake the lake's own water takes over, bit by bit: the strip ended in a straight line across it
        float n_ = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))), k_ = smoothstep(-1.80, -1.97, v_wp.y + 0.10 * (vnoise(v_wp.xz * 0.8) - 0.5)); if (land(v_wp.xz) < -2.04 && k_ > 0.05 + 0.90 * n_) discard; }
    if (pond > 0.0) { if (ac > (abs(pond - 2.0) < 0.5 ? 0.30 * (vnoise(v_wp.xz * 2.1) - 0.5) + 0.12 * (vnoise(v_wp.xz * 6.0) - 0.5) : 0.6)) discard; edge_ = 0.0; }
    if (v_d.z < -0.5 || abs(pond - 4.0) < 0.5) {                // lava: plates of black crust that drift, the melt that glows between them; the middle of a stream stays open, and the further it has run the more of it is crust
        bool lake = pond > 0.0; float in_ = lake ? smoothstep(0.0, 7.0, -ac) : 1.0 - smoothstep(0.45, 1.0, edge_), cool = lake ? 0.0 : smoothstep(20.0, 330.0, s_), heat = 0.0, fine = vnoise(v_wp.xz * 2.7) * 0.6 + vnoise(v_wp.xz * 6.5 + 4.0) * 0.4;
        // the middle runs faster than the sides. Followed for long that would draw every plate out into a thread: two patterns take turns, each is carried along for 14 s only and is unseen when it starts again
        for (int ph = 0; ph < (lake ? 1 : 2); ph++) {
            float cyc = t / 14.0 + 0.5 * float(ph), f = fract(cyc), share = lake ? 1.0 : 1.0 - abs(2.0 * f - 1.0); vec2 q = lake ? v_wp.xz * 0.33 : vec2((s_ - t * 0.32 + (f - 0.5) * 14.0 * 0.32 * (edge_ * edge_ * 1.5 - 0.6)) * 0.50 + 37.0 * mod(floor(cyc), 53.0) + 19.0 * float(ph), ac * 0.62);
            if (lake) q += 1.1 * (vec2(vnoise(q * 0.35 + vec2(t * 0.020, 3.0)), vnoise(q * 0.35 + vec2(9.0, -t * 0.024))) - 0.5) + vec2(t * 0.012, t * 0.007);
            q += (vec2(vnoise(q * 1.7), vnoise(q * 1.7 + 31.0)) - 0.5) * 0.55; vec2 i = floor(q); float d1 = 9.0, d2 = 9.0, id = 0.0;
            for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 n = i + vec2(x, y), e = n + 0.5 + 0.8 * (vec2(h01(n), h01(n + 57.0)) - 0.5) - q; float d = length(e); if (d < d1) { d2 = d1; d1 = d; id = h01(n + 11.0); } else d2 = min(d2, d); }
            float px = clamp(dist * 0.004, 0.0, 0.6), gap = 1.0 - smoothstep(0.02, 0.16 + 0.22 * in_ * (1.0 - cool) + px, d2 - d1);
            float open2 = lake ? smoothstep(0.60, 0.74, vnoise(v_wp.xz * 0.085 + vec2(t * 0.016, 0.0))) : in_ * (1.0 - cool) * 0.55 * smoothstep(0.45, 0.75, vnoise(q * 0.45 + 50.0));
            heat += share * clamp(max(gap * (0.55 + 0.45 * in_), open2 * (0.65 + 0.5 * fine)) + 0.16 * (id - 0.4) * (1.0 - cool), 0.0, 1.0) * (0.85 + 0.15 * sin(t * 0.7 + id * 20.0));
        }
        vec3 glow = vec3(1.0, 0.17, 0.022) * heat * heat * 5.5 + vec3(1.0, 0.55, 0.12) * pow(heat, 6.0) * 5.0, crust = vec3(0.022, 0.020, 0.020) * (0.5 + 1.1 * fine);
        vec3 c = crust * (l.sun_rgb.rgb * max(-l.sun_dir.y, 0.0) * 0.8 + l.ambient_rgb.rgb * 1.2) + glow; c *= l.sh[1].w; float fg = fog_amount(u.cam.xyz, v_wp, u.cam.w, u.hp.w);
        o_col = vec4(hdr_enc(mix(sky_to(normalize(vec3(-V.x, 0.0, -V.z) + vec3(1e-6))) * l.sh[1].w, c, 1.0 - fg)), 1.0); o_alb = vec4(1.0); return;
    }
    float vel = pond > 0.0 ? 0.0 : (steep < -0.001 ? 0.6 : 1.0) * (1.0 + 0.5 * u.more.x) * (0.55 + 2.4 * rough + 1.2 * wd_) * (1.05 - 0.75 * edge_ * edge_), fine_ = 1.0 - smoothstep(25.0, 110.0, dist), shade_ = canopy_sun(s_can, v_wp, l.can0, l.can1), roof = canopy_sky(s_can, v_wp, l.can0, l.can1);
    float bend = 0.0; vec4 stone = pond > 0.0 || steep < -0.001 || steep > 0.9 || v_wp.y < -1.68 || dist > 90.0 ? vec4(0.0) : rv_stones(vec2(s_, ac), hw, clamp(rough * 1.6 + 0.25, 0.0, 1.0), bend); stone *= 1.0 - smoothstep(60.0, 90.0, dist); bend *= 1.0 - smoothstep(60.0, 90.0, dist);
    vec3 fl = rv_flow(vec2(s_, ac + bend), vel, t, 1.0 - smoothstep(9.0, 28.0, dist), streak);
    float boil = pond > 0.0 ? 0.0 : smoothstep(0.55, 0.95, wd_) * (1.0 - smoothstep(0.12, 0.30, steep));      // (where a fall lands: all of it churns)
#else
#ifndef SEA
    Waves wv; wv.d = vec3(0.0); wv.sy = wv.jac = 0.0;
#endif
#endif
    float rough_ = 0.0, froth = 0.0;                            // (the open sea: slopes too small for a pixel, foam on its crests)
#ifdef LOCH
    { float d_ = max(u.sea.w - land(p), 0.0); swell_all(p, t, dist * 0.0035 / pow(max(V.y, 0.012), 0.6), vec3(1.0, 1.0, 1.4) * smoothstep(0.1, 3.0, d_) * min(u.wt.y * 8.0, 1.0), wv.g, wv.h, froth, rough_); }
#endif
#ifdef SEA
    Waves wv; wv.d = vec3(0.0); wv.sy = wv.jac = 0.0; float tide_, near_; vec4 sm = sea_place(p, tide_, near_); vec3 K_ = sea_share(sm, near_); sm = shore_at(p);
    if (g_lake) { wv.g = vec2(0.0); wv.h = 0.0; } else swell_all(p, t, dist * 0.0035 / pow(max(V.y, 0.012), 0.6), K_, wv.g, wv.h, froth, rough_);
    vec4 kind = max(abs(p.x), abs(p.y)) > 0.5 * u.hp.z - 6.0 ? vec4(1.0, 0.0, 0.0, 0.0) : textureLod(s_kind, p / u.hp.z + 0.5, 0.0);
    rough_ += 0.010 * min(l.sun_dir.w, 1.0) * K_.z;             // (rain breaks up every mirror)
    float open_ = mix(0.03, 1.0, sm.z), off = max(K_.y, 0.45 * K_.z); wv.h = mix(-1.0, wv.h, off);
    g_surf = 0.0; g_age = 0.0; g_roll = vec4(0.0); g_dir = u.wind.xy; g_lip = 0.0; g_run = 0.0;
    if (near_ > 0.0 && !(g_lake && (sm.w > 1.3 || dist > 90.0))) {
        float e = max(0.06, dist * 0.004), fl = 1.0 - smoothstep(90.0, 400.0, dist), a, b; vec4 m = sea_place(p, a, b); float h0 = train_h(p, v_wp.y, m, near_, true);
        if (fl > 0.0) { float hx, hz, hy = 0.0; if (g_tube > 0.5) hy = (train_h(p, v_wp.y + 0.04, m, near_, false) - h0) / 0.04; m = sea_place(p + vec2(e, 0.0), a, b); hx = train_h(p + vec2(e, 0.0), v_wp.y, m, b, false); m = sea_place(p + vec2(0.0, e), a, b); hz = train_h(p + vec2(0.0, e), v_wp.y, m, b, false); vec2 d = vec2(hx, hz) - h0; if (g_tube > 0.5) { d /= max(1.0 - hy, 0.25); } wv.g += fl * d / e * min(1.0, (g_tube > 0.5 ? 3.5 : 2.2) * e / max(length(d), 1e-4)); }
    }
#endif
    vec2 g = vec2(0.0);
    {   // the same sea in two sizes, one turned against the other, so that neither is seen to repeat; in gusts
        const float c1 = cos(0.65), s1 = sin(0.65); vec2 q = vec2(dot(p, d0), dot(p, dp)), q2 = vec2(c1 * q.x - s1 * q.y, s1 * q.x + c1 * q.y);
        vec2 a = textureLod(s_rip, vec3(q / 13.0, fract(t / 8.0)), 0.0).rg - 0.5, b = textureLod(s_rip, vec3(q2 / 4.7 + 0.37, fract(t / 4.81)), 0.0).rg - 0.5; b = vec2(c1 * b.x + s1 * b.y, -s1 * b.x + c1 * b.y);
        float gust = 0.55 + 0.90 * vnoise(p * 0.045 - d0 * t * 0.10);
#ifdef SEA
        if (kind.r < 0.98) {      // on a lake: a breath of wind ruffles it in patches with clear edges that wander, between them it is a mirror; and before the sun has warmed the land there is hardly any wind
            float a = vnoise(p * 0.021 - d0 * t * 0.055 + 4.0) * 0.7 + vnoise(p * 0.075 - d0 * t * 0.13) * 0.3, day_ = smoothstep(0.06, 0.38, -l.sun_dir.y), w_ = clamp(u.wind.z, 0.0, 2.0), ruf = smoothstep(0.60 - 0.22 * w_, 0.72 - 0.20 * w_, a);
            gust = mix(mix(0.10, 1.25, ruf) * mix(0.30, 1.0, day_), gust, max(kind.r, smoothstep(1.2, 2.0, w_)));
        }
#endif
        vec2 s = (a * 0.44 + b * 0.36 * (1.0 - smoothstep(20.0, 140.0, dist))) * gust; g = d0 * s.x + dp * s.y;
    }
#ifdef SEA
    if (u.more.y > 0.0) {      // a gale roughens the backs of the seas down to a hand's width: without that they lay there like folds of silk
        float k_ = u.more.y * open_ * kind.r, f_ = 1.0 - smoothstep(12.0, 60.0, dist); g *= 1.0 + 1.1 * k_;
        if (f_ > 0.0) { vec2 a = textureLod(s_rip, vec3(vec2(dot(p, d0) * 1.5, dot(p, dp)) / 2.9 + vec2(-t * 0.35, 0.21), fract(t / 2.6)), 0.0).rg - 0.5, b = textureLod(s_rip, vec3(vec2(dot(p, d0) * 1.3 + 0.4 * dot(p, dp), dot(p, dp)) / 1.13 + 0.6, fract(t / 1.7)), 0.0).gr - 0.5; vec2 s = (a * 0.75 + b * 0.55 * (1.0 - smoothstep(6.0, 24.0, dist))) * k_ * f_; g += d0 * s.x + dp * s.y; }
    }
#endif
    g *= (0.5 + 0.35 * clamp(u.wind.z, 0.0, 2.0)) * (1.0 - smoothstep(40.0, 500.0, dist));
#ifdef RIVER
    {   // the ripples that run with it, and the ones that stand over the stones of the bed
        float still = vnoise(vec2(s_ * 1.1, ac * 1.6) + 70.0); vec2 q = vec2(0.15, 0.0), st = vec2(s_ * 1.1, ac * 1.6) + 70.0;
        vec2 sg = vec2(vnoise(st + q.xy) - still, vnoise(st + q.yx) - still) / 0.15 * vec2(1.1, 1.6) * 0.10;
        // where it runs quickly over a shallow bed a row of waves stands still, about as far apart as a step is long
        float quick = smoothstep(0.012, 0.05, steep) * (1.0 - smoothstep(0.18, 0.35, steep)) * smoothstep(0.35, 0.65, vnoise(vec2(s_ * 0.23, 9.0)) * 0.7 + vnoise(vec2(s_ * 0.6, ac * 0.8) + 14.0) * 0.3) * (1.0 - edge_ * edge_), k_ = 6.2832 / 0.78;      // (one length for all: when it followed the slope, a hundred metres down the brook the least change of slope moved the waves by many lengths, and they stood in rings a hand apart, like a grid seen through another)
        float row = cos(k_ * s_ + 2.2 * (vnoise(vec2(s_ * 0.7, ac * 1.1) + 33.0) - 0.5) * 2.0 + 0.5 * ac * ac / max(hw, 0.5)) * quick * 0.22;
        vec2 f = fl.xy * (0.10 + 0.85 * rough + 0.35 * wd_ + 0.55 * stone.w + 0.8 * boil) * fine_ + sg * (0.14 + rough) + (stone.xy + vec2(row, 0.0)) * fine_;
        if (pond > 0.0) g *= 0.45 * smoothstep(0.0, 3.0, -ac); else
        g = v_d.xy * f.x + vec2(-v_d.y, v_d.x) * f.y + v_d.xy * steep * 0.7;
    }
#endif
    float ice = 0.0;                                            // the ice: how much of this place is frozen
    if (u.wt.w > 0.0) {
        ice = 1.0;
#ifdef SEA
        if (u.wt.w < 0.999) ice = smoothstep(-2.0, 2.0, u.wt.w * 330.0 - sm.x + (vnoise(p * 0.045) - 0.5) * 60.0 * u.wt.w + (vnoise(p * 0.4) - 0.5) * 6.0);
        ice *= 1.0 - smoothstep(0.02, 0.35, kind.r);                // (the sea does not freeze)
#else
#ifdef RIVER
        ice = smoothstep(1.02 - 0.80 * u.wt.w, 1.12 - 0.80 * u.wt.w, edge_ + (vnoise(p * 0.5) - 0.5) * 0.5 - 0.5 * rough - 0.4 * wd_);      // (it freezes from the banks; the current keeps the middle open)
        if (abs(pond - 5.0) < 0.5) ice = 0.0; else if (pond > 0.0) ice = smoothstep(0.35, 0.65, u.wt.w + (vnoise(p * 0.5) - 0.5) * 0.2);
#else
        ice = u.wt.w;
#endif
#endif
        g = mix(g, (vec2(vnoise(p * 0.7), vnoise(p * 0.7 + 31.0)) - 0.5) * 0.035, ice);
    }
#if defined(SEA) || defined(RIVER)
    vec2 made = vec2(0.0); if (u.rip.w > 0.0 && abs(v_wp.y - (u.rip.w - 1000.0)) < 1.6) { vec2 q = (p - u.rip.xy) * u.rip.z; if (min(q.x, q.y) > 0.0 && max(q.x, q.y) < 1.0) { made = textureLod(s_move, q, 0.0).rg; g += made; } }
#endif
    // mud: thick and still. No wind moves it, it shows no picture of what stands round it, only a dull wet shine that comes and goes
#ifdef SEA
    float mud = kind.b;
#elif defined(RIVER)
    float mud = step(1.5, pond) * (1.0 - step(2.5, pond));
#else
    const float mud = 0.0;
#endif
    if (mud > 0.0) {                                            // no wind, no waves: only a slow fat swell, too flat to be seen but in what it mirrors, and what moves in it
        vec2 q = p * 0.42; float e = 0.12, a = vnoise(q + vec2(t * 0.020, 0.0)), k = 1.0 - smoothstep(0.35, 0.9, dist * 0.012); g = mix(g, vec2(vnoise(q + vec2(e + t * 0.020, 0.0)) - a, vnoise(q + vec2(t * 0.020, e)) - a) / e * 0.055 * k
#if defined(SEA) || defined(RIVER)
            + made * 1.5
#endif
            , mud);
#ifdef SEA
        wv.g *= 1.0 - mud;
#endif
    }
    if (l.sun_dir.w > 0.0 && ice < 0.5) g += rain_rings(p, t, l.sun_dir.w) * mix(0.75, 0.35, mud) * smoothstep(40.0, 8.0, dist) * (1.0 - smoothstep(0.0, 0.5, u.more.y));
#ifdef SEA
    if (u.wind.w > 0.0 && dist < 90.0 && ice < 0.5 && kind.r < 0.3 && kind.b < 0.5) {           // here and there a fish comes up: a ring that spreads
        for (int k = 0; k < 2; k++) {
            vec2 q = p / 13.0 + float(k) * 7.3, c = floor(q); float ph = t / 17.0 + h01(c + float(k) * 50.0), n_ = floor(ph), a = (ph - n_) * 17.0; if (a > 5.0 || h01(c + n_ * 3.0 + 90.0) > 0.55 * u.wind.w) continue;
            vec2 o = (c + 0.25 + 0.5 * vec2(h01(c + n_ * 5.0), h01(c + n_ * 7.0 + 31.0)) - float(k) * 7.3) * 13.0, d = p - o; float r = length(d), w = r - a * 0.55; if (depth_at(o) < 0.6) continue;
            g += d / max(r, 0.05) * sin(w * 17.0) * exp(-w * w * 9.0) * 0.34 * pow(1.0 - a / 5.0, 1.5) * smoothstep(90.0, 50.0, dist);
        }
    }
#endif
#ifdef SEA
    // seen flat over the water, only the faces that lean this way are seen, the others hide behind them: so the far sea does not mirror the bright rim of the sky but the darker sky above it
    wv.g -= normalize(V.xz + vec2(1e-5)) * sqrt(rough_ + 0.0012) * 1.1 * (1.0 - smoothstep(0.05, 0.45, V.y)) * off;
#endif
    vec3 n = normalize(vec3(-(wv.g.x + g.x), 1.0 - wv.sy, -(wv.g.y + g.y)));
    // (how much of the waves' slope a pixel still sees: far out one pixel holds many of them, and what it mirrors is their mean. One wave's slope alone, another one each frame, made the far water boil)
    float foot = dist * 0.0035 / max(V.y, 0.012), calm = 1.0 / (1.0 + foot * foot * 0.10);
#ifdef SEA
    calm = mix(calm, 1.0, off * kind.r);                        // (the open sea's slopes are sifted already)
#endif
    float F = 0.02 + 0.98 * pow(1.0 - clamp(dot(normalize(vec3(n.x * calm, n.y, n.z * calm)), V), 0.0, 1.0), 5.0);
    F = min(F + 0.04, 0.72); F = mix(F, F * F * 1.1 + 0.012, mud);      // (mud: a film of water over a dull thick thing: it mirrors, but dimly, and blurred, below)
#ifdef SEA
    float algae = kind.a;
#elif defined(RIVER)
    float algae = step(2.5, pond) * (1.0 - step(3.5, pond));
#else
    const float algae = 0.0;
#endif
    { float flat_ = smoothstep(0.20, 0.02, V.y); F *= mix(1.0, 0.07 + 0.38 * flat_, mud * (1.0 - ice)) * mix(1.0, 0.45 + 0.25 * flat_, algae * (1.0 - ice)); }      // (water full of earth sends back so much light of its own colour that the sky in it is hardly seen, only a sheen right at the far side; one full of algae mirrors half of what clear water does)

    // the depth under this spot
    vec2 huv = (p + 0.5 * u.hp.z) / u.hp.z;
    float bottom = land(p);
#ifdef SEA
    const bool inside = true;
#else
    bool inside = all(greaterThan(huv, vec2(0.0))) && all(lessThan(huv, vec2(1.0)));
#endif
    float depth = inside ? max(v_wp.y - bottom, 0.0) : 1e3;

#ifdef SEA
    if (depth < 0.30 && ice < 0.5 && dist < 70.0) {             // its edge is thinner than a finger: more and more of the ground shows until there is only ground (by dots that change every frame, the temporal filter makes a soft edge of them)
        float n_ = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * mod((u.last.x > 1.5 ? 0.0 : floor(t * 60.0)), 64.0), vec2(0.06711056, 0.00583715)))); if (u.last.x > 1.5) n_ = 0.5; if (depth < 0.05 * n_ * (kind.r > 0.5 ? 0.35 : 1.0)) discard;
        if (depth < 0.30) { float o_ = 0.0; for (int i = 0; i < 8; i++) { float a = 0.7854 * float(i); o_ = max(o_, v_wp.y - land(v_wp.xz + vec2(cos(a), sin(a)) * (i % 2 == 0 ? 5.0 : 9.0))); } if (o_ < 0.35) discard; } }      // (a hollow in the bank that lies a hand below the lake's level is no lake: a pale film lay there on dry sand)
#endif
    vec3 L = -l.sun_dir.xyz;
    float day = clamp(L.y * 3.0, 0.0, 1.0);
#ifdef SEA
    float cs_ = mix(1.0, cloud_shadow(v_wp, u.cl, u.cl2), 0.92);      // (the clouds' shadows run over the water as well)
    vec3 light = l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 * cs_ + l.ambient_rgb.rgb * 1.2;
#else
    vec3 light = l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 + l.ambient_rgb.rgb * 1.2;
#endif
#ifdef RIVER
    if (pond > 0.0 && dist < 120.0) {                           // still water full of something is lit all through: a shade's edge in it is metres wide, and leaves let spots of sun through (the crowns' map alone drew smooth flat shapes)
        float s_ = 0.0, j_ = u.last.x > 1.5 ? 0.8 : 6.2832 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * mod((u.last.x > 1.5 ? 0.0 : floor(t * 60.0)), 64.0), vec2(0.06711056, 0.00583715)))); for (int i = 0; i < 4; i++) { float a_ = j_ + 1.5708 * float(i), r_ = 0.4 + 0.75 * float(i); s_ += canopy_sun_fine(s_can, v_wp + vec3(cos(a_) * r_, 0.1, sin(a_) * r_), l.can0, l.can1, false); }
        shade_ = mix(0.25 * s_, 1.0, 0.22 * smoothstep(0.50, 0.72, vnoise(p * 1.1 + 5.0)));
    }
    light = l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 * shade_ + l.ambient_rgb.rgb * 1.2 * mix(vec3(0.20, 0.24, 0.12), vec3(1.0), roof);
#endif
#if defined(SEA) || defined(RIVER)
    // the part of a rock that is under water: the water works out its own bed, and that is the land's, so a rock out of the lake ended at the surface as if it floated
    vec4 wet_ = vec4(0.0); float foot_ = 0.0, depth0 = depth; if (u.more.z > 0.5 && dist < 60.0 && inside) {
        vec3 D = normalize(vec3(-V.x * 0.72, -max(V.y, 0.25), -V.z * 0.72)), O = v_wp + vec3(g.x, 0.0, g.y) * min(depth, 1.0) * 0.25; float best = depth / -D.y, lump = 0.80 + 0.22 * vnoise(v_wp.xz * 3.1) + 0.07 * vnoise(v_wp.xz * 9.0 + 5.0); vec3 bp = O + D * best;
        for (int i = 0; i < int(u.more.z); i++) {
            vec4 a = u.rock[i * 2], b = u.rock[i * 2 + 1] * lump; float c = cos(a.w), s_ = sin(a.w); vec3 o = O - a.xyz, q = vec3(c * o.x - s_ * o.z, o.y, s_ * o.x + c * o.z) / b.xyz, e = vec3(c * D.x - s_ * D.z, D.y, s_ * D.x + c * D.z) / b.xyz;
            float A = dot(e, e), B = dot(q, e), C_ = dot(q, q) - 1.0, h = B * B - A * C_; vec3 f = bp - a.xyz; vec2 f2 = vec2(c * f.x - s_ * f.z, s_ * f.x + c * f.z) / b.xz; foot_ = max(foot_, 1.0 - smoothstep(0.7, 1.7, length(f2)));
            if (h <= 0.0) continue; float t0 = (-B - sqrt(h)) / A, t1 = (-B + sqrt(h)) / A, t_ = C_ < 0.0 ? 0.0 : t0; if (t1 < 0.0 || t_ < 0.0 || t_ >= best) continue;
            best = t_; vec3 n = (q + e * t_) / b.xyz; n = normalize(vec3(c * n.x + s_ * n.z, n.y, -s_ * n.x + c * n.z)); wet_ = vec4(n, 1.0);
        }
        depth = max(best * -D.y, 0.0);
    }
    // and of everything else that stands in it: what was drawn behind this pixel, if it is no ground. (The bed is not taken from there: the water has a better one, and the ground under it is hardly lit)
    vec3 seen_c = vec3(0.0); float seen_k = 0.0; if (dist < 90.0 && inside && ice < 0.5) {
        const vec3 rd_ = -V; const vec4 c0 = u.vp * vec4(u.cam.xyz, 1.0), c1 = u.vp * vec4(rd_, 0.0); const float w_ = c0.w + c1.w * dist; ivec2 at_ = ivec2(gl_FragCoord.xy), mx = ivec2(int(u.sq[3].w) & 4095, int(u.sq[3].w) >> 12) - 1;
        for (int k = 0; k < 2 && seen_k == 0.0; k++) {                                 // (first where the ripples bend the look to, then straight)
            ivec2 q_ = clamp(at_ + (k == 0 ? ivec2(round(vec2(dot(g, vec2(-rd_.z, rd_.x)), g.y * rd_.z + g.x * rd_.x) * float(mx.y) * 0.45 * min(depth, 1.5) / max(dist, 1.0))) : ivec2(0)), ivec2(0), mx);
            float d_ = texelFetch(s_sc_d, q_, 0).r; const bool rk_ = d_ < 0.0; d_ = abs(d_); float s_ = (d_ * c0.w - c0.z) / (c1.z - d_ * c1.w); if (s_ < dist + 0.01 || d_ >= 1.0 || s_ > dist + 40.0) continue;
            vec3 S = u.cam.xyz + rd_ * s_; float hs_ = land(S.xz), over = S.y - hs_, lo_ = rk_ ? 0.30 : 0.020 + 0.0035 * dist, wall_ = 0.0;
            if (rk_) { vec2 hg_ = vec2(land(S.xz + vec2(1.0, 0.0)) - land(S.xz - vec2(1.0, 0.0)), land(S.xz + vec2(0.0, 1.0)) - land(S.xz - vec2(0.0, 1.0))) * 0.5; wall_ = smoothstep(0.55, 1.10, length(hg_)); }      // (a stack in the sea is in the height map too: its walls are never "over the land", and only what leaned out of them was seen. Where the land is that steep it is no bed)
            if (over < lo_ && wall_ <= 0.0) continue;
            seen_k = max(smoothstep(lo_, 2.2 * lo_ + 0.01, over), wall_) * (1.0 - smoothstep(3.0, 14.0, (v_wp.y - S.y) / max(u.wt.z, 0.3)));      /* (what is deep down is lost in the water, little by little) */ seen_c = hdr_dec(texelFetch(s_sc_c, q_, 0).rgb);
            // (it was lit as if it stood in the air: the sun had its own way through the water, slanting, the eye looks back through more of it than straight up, and a low sun leaves much of its light at the surface)
            { float sunk_ = max(v_wp.y - S.y, 0.0), way_ = 1.4 * sunk_ + min(s_ - dist, 1.5 * sunk_) - sunk_; seen_c *= exp(-max(way_, 0.0) * vec3(0.42, 0.115, 0.075) / max(u.wt.z, 0.05)) * mix(1.0, 0.35 + 0.65 * smoothstep(0.0, 0.65, -l.sun_dir.y), smoothstep(0.0, 0.25, sunk_)); }
            depth = mix(depth, max(v_wp.y - S.y, 0.0), seen_k); if (seen_k > 0.5) wet_.w = 0.0;
        }
    }
#endif
    vec3 absorb = vec3(0.42, 0.14, 0.11) / max(u.wt.z, 0.05);
    vec3 T = exp(-depth * absorb);
    vec3 sand = vec3(0.22, 0.19, 0.12);
#ifdef RIVER
    {   // stones on the bed, a little displaced by the ripples they are seen through
        vec2 q = p + g * 0.25; float a = vnoise(q * 2.3), b = vnoise(q * 5.9 + 4.0); sand = mix(vec3(0.052, 0.053, 0.042), vec3(0.120, 0.116, 0.096), smoothstep(0.25, 0.8, a * 0.55 + b * 0.45)) * (1.0 + 0.5 * (fl.z - 0.5)); sand = mix(sand, vec3(0.040, 0.056, 0.020), 0.75 * smoothstep(0.42, 0.68, vnoise(q * 0.7 + 21.0)) * smoothstep(0.35, 0.65, b)); }      // (weed on some of them)
        // the pebbles themselves, near by: round cells in two sizes, each its own grey or brown, dark between them
        float near_ = 1.0 - smoothstep(6.0, 22.0, dist);
        if (near_ > 0.0 && pond < 0.5) {
            vec3 c = pebbles(p - V.xz / max(V.y, 0.25) * depth * 0.72 + g * depth * 0.35, dist, V.y);
            sand = mix(sand, c * mix(vec3(1.0), vec3(0.80, 0.86, 0.68), smoothstep(0.45, 0.75, vnoise(p * 0.9 + 21.0))), near_ * (1.0 - smoothstep(0.5, 1.4, depth)));
        }
#endif
#ifdef SEA
    float lake = (1.0 - smoothstep(0.3, 0.6, kind.r)) * (1.0 - smoothstep(0.3, 0.6, kind.b)); vec2 bq = p - V.xz / max(V.y, 0.25) * depth * 0.72 + g * depth * 0.35; float branch = 0.0;
    if (lake > 0.0) {                                           // a lake's bed: washed stones, dark and green with weed, sand only where the waves break; here and there a branch that sank long ago
        float near2 = (1.0 - smoothstep(16.0, 42.0, dist)) * (1.0 - smoothstep(2.8, 6.5, depth)), bare = smoothstep(0.03, 0.40, depth + 0.35 * (vnoise(p * 0.8 + 9.0) - 0.5)) * mix(0.55, 1.0, smoothstep(0.30, 0.48, vnoise(bq * 0.21 + 50.0) * 0.65 + vnoise(bq * 0.8 + 9.0) * 0.35)); vec3 tone = mix(vec3(1.30, 1.24, 1.08), vec3(0.74, 0.86, 0.62), smoothstep(0.4, 1.8, depth)), c = vec3(0.098, 0.094, 0.080);
        if (near2 > 0.0 && depth < 7.0 && u.deep.w > 0.2) c = mix(c, pebbles(bq * 0.8, dist, V.y), near2);
        sand = mix(sand, c * tone, bare * lake);
        if (dist < 45.0 && depth > 0.15 && depth < 5.0 && u.deep.w > 0.2) { vec4 b = sunken(bq, dist * 0.004 / max(V.y, 0.2)); branch = b.a * lake * (1.0 - smoothstep(3.2, 5.0, depth)); sand = mix(sand * (1.0 - 0.45 * lake * b.x), vec3(0.050, 0.043, 0.028) * b.y, branch); }
    }
#endif
#if defined(SEA) || defined(RIVER)
    if (wet_.w > 0.5) { vec2 at_ = v_wp.xz - V.xz / max(V.y, 0.25) * depth * 0.72; float g0 = 0.6 * vnoise(at_ * 4.0 + depth * 3.0) + 0.4 * vnoise(at_ * 13.0 + depth * 9.0); sand = mix(vec3(0.215, 0.165, 0.112), vec3(0.070, 0.078, 0.036), smoothstep(0.15, 0.9, depth + 0.6 * (g0 - 0.5))) * (0.55 + 0.85 * g0) * (0.50 + 0.65 * max(dot(wet_.xyz, L), 0.0)); }      // (bare where the waves wash it, weed below)
#ifdef RIVER
    if (wet_.w > 0.5) sand = mix(vec3(0.150, 0.150, 0.125), vec3(0.060, 0.072, 0.036), smoothstep(0.05, 0.6, depth)) * (0.60 + 0.80 * vnoise((v_wp.xz - V.xz / max(V.y, 0.25) * depth * 0.72) * 6.0)) * (0.30 + 0.45 * max(dot(wet_.xyz, L), 0.0));      // (grey as the stone over it, green further down)
#endif
    else sand *= 1.0 - 0.5 * foot_;
#endif
    // the light that the ripples gather on the bed: bright lines that wander, sharpest a little under the surface, gone in the deep
#ifdef SEA
    float shade_ = 1.0, shade_b = 1.0; if (kind.r < 0.98 && dist < 160.0) { shade_ = canopy_sun_fine(s_can, v_wp + vec3(0.0, 0.12, 0.0), l.can0, l.can1, false); shade_b = depth < 6.0 ? canopy_sun_fine(s_can, vec3(bq.x, v_wp.y - depth, bq.y), l.can0, l.can1, dist < 14.0 && depth < 2.5) : shade_; float k_ = 1.0 - kind.r; shade_ = mix(1.0, shade_, k_); shade_b = mix(1.0, shade_b, k_); }
    vec3 bed = l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 * cs_ * shade_b + l.ambient_rgb.rgb * 1.2; light = l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 * cs_ * mix(shade_, 1.0, 0.35) + l.ambient_rgb.rgb * 1.2;      // (what stands over the water throws its shade on the surface and, further on, on the bed)
#else
    vec3 bed = light;
#endif
    float lines = exp(-depth * 0.45) * (1.0 - smoothstep(5.0, 9.0, depth)) * smoothstep(0.04, 0.35, depth) * (1.0 - smoothstep(14.0, 45.0, dist)) * smoothstep(0.05, 0.3, L.y) * (1.0 - ice) * (1.0 - mud); float dl_ = depth;
#ifdef SEA
    { float milk_ = kind.g * smoothstep(2.0, 6.0, depth) * (1.0 - smoothstep(30.0, 90.0, dist)) * smoothstep(0.05, 0.3, L.y) * (1.0 - ice); if (milk_ > lines) { lines = milk_; dl_ = 1.4; } }
#endif
    if (lines > 0.01) {
        vec2 q = p - V.xz / max(V.y, 0.25) * dl_ * 0.72 + g * dl_ * 0.5; float sp = 0.35 + 0.25 * min(u.wt.y, 1.5);
        q += (vec2(vnoise(q * 1.3 + vec2(t * sp, 0.0)), vnoise(q * 1.3 + vec2(40.0, -t * sp))) - 0.5) * 0.9;
        float a = 1.0 - abs(2.0 * vnoise(q * 2.1 + vec2(t * sp, t * 0.13)) - 1.0), b = 1.0 - abs(2.0 * vnoise(q.yx * 3.3 - vec2(t * 0.21, t * sp * 1.3) + 9.0) - 1.0);
        float c = pow(a, 7.0) * 1.9 + pow(b, 7.0) * 1.1 + pow(a * b, 3.0) * 1.2;
        if (u.more.w > 0.5) { float w_ = length(fwidth(q)) * 18.0; c = 0.72 + (min(caustic((p - V.xz / max(V.y, 0.25) * dl_ * 0.72 + g * dl_ * 0.5) / 1.8, t * (0.7 + 0.5 * sp)), 6.0) - 1.0) * 1.5 / (1.0 + w_); }
        bed += l.sun_rgb.rgb * max(L.y, 0.0) * 0.8 * (c - 0.72) * lines * 0.32
#ifdef RIVER
            * shade_ * 0.38
#else
#ifdef SEA
            * shade_b * mix(1.0, 0.75, lake)
#endif
#endif
            ;
    }
    vec3 deep_ = u.deep.rgb, murk = T;
#ifdef SEA
    // the sea is blue and clear, green only over the sand; lakes are the colour that is set. The small ones: cyan with rock flour, brown with mud, dark green with leaves and algae
    deep_ = mix(deep_, vec3(0.0024, 0.0165, 0.0290), kind.r);
    sand = mix(sand, vec3(0.30, 0.27, 0.19), kind.r);
    T = exp(-depth * mix(absorb, vec3(0.42, 0.115, 0.075) / max(u.wt.z, 0.05), kind.r)); murk = T;
    if (kind.g + kind.b + kind.a > 0.01) pond_tone(kind.gba, depth, deep_, sand, T, murk);
#elif defined(RIVER)
    if (abs(pond - 5.0) < 0.5) {                                // a hot spring: too hot for life in its deep blue middle, then turquoise, green, yellow and orange where it cools towards its edge
        float a = -ac + 0.9 * (vnoise(p * 0.45 + 3.0) - 0.5); vec3 c = mix(vec3(0.36, 0.130, 0.020), vec3(0.40, 0.300, 0.045), smoothstep(0.0, 1.0, a)); c = mix(c, vec3(0.110, 0.260, 0.090), smoothstep(1.0, 2.1, a)); c = mix(c, vec3(0.020, 0.190, 0.220), smoothstep(2.0, 3.6, a)); c = mix(c, vec3(0.004, 0.055, 0.170), smoothstep(3.6, 7.5, a));
        deep_ = sand = c; T = murk = vec3(0.35);
    } else if (pond > 6.5) {                                    // the long oasis: green water, clear at its edge and like jade in the middle
        pond_tone(vec3(0.45, 0.0, 0.55), depth * 1.15, deep_, sand, T, murk); deep_ = mix(vec3(0.030, 0.135, 0.072), vec3(0.012, 0.082, 0.050), smoothstep(0.8, 3.0, depth)); sand = vec3(0.205, 0.215, 0.100);
    } else if (pond > 5.5) { pond_tone(vec3(0.0, 0.0, 1.0), depth * 2.5, deep_, sand, T, murk); deep_ = vec3(0.0075, 0.0048, 0.0026); } else
    if (pond > 0.0) pond_tone(vec3(1.0 - step(1.5, pond), step(1.5, pond) * (1.0 - step(2.5, pond)), step(2.5, pond)), depth, deep_, sand, T, murk);
#endif
#ifdef RIVER
    if (steep < -0.001 && pond <= 0.0) { float k = smoothstep(-1.97, -1.80, v_wp.y); vec3 t_ = exp(-depth * vec3(1.15, 0.80, 1.75)); T = mix(T, t_, k); murk = mix(murk, t_, k); deep_ = mix(deep_, vec3(0.0215, 0.0330, 0.0135), k); sand = mix(sand, vec3(0.105, 0.098, 0.058), k); }      // (a slow river of the plain: olive, and one sees a metre into it. src/terrain.c: geo_river_slow)
    if (u.more.x > 0.0 && pond <= 0.0) { float k = u.more.x; vec3 t_ = exp(-(depth + 0.12) * vec3(4.2, 5.0, 6.6) * k); T *= t_; murk *= t_; deep_ = mix(deep_, vec3(0.092, 0.066, 0.036), k); }      // (after long rain it carries the earth of its banks)
#endif
    if (mud > 0.0) {      // nothing is seen through it: a slurry with folds and darker veins in it, and towards its edge it is the same wet earth as the bank
#ifdef SEA
        float rim = sm.x;
#elif defined(RIVER)
        float rim = -ac;
#else
        float rim = 9.0;
#endif
        float a = vnoise(p * 0.33 + 3.0) * 0.6 + vnoise(p * 1.1) * 0.4; vec3 c = vec3(0.0150, 0.0098, 0.0056) * (0.88 + 0.24 * a); c = mix(vec3(0.044, 0.0345, 0.0265) * (0.75 + 0.5 * a), c, smoothstep(-0.05, 0.9, rim + 0.4 * (a - 0.5))); deep_ = mix(deep_, c, mud); T *= 1.0 - mud; murk *= 1.0 - mud;
    }
#ifdef THRU_AT
    vec3 under = mix(sand * max(bed, vec3(0.0)), seen_c, seen_k) * T + deep_ * light * (1.0 - murk);
#else
    vec3 under = sand * max(bed, vec3(0.0)) * T + deep_ * light * (1.0 - murk);
#endif
#ifdef SEA
    depth = depth0;
#endif
    // foam: a band of it along the shore, broken up by moving noise
    float fn = vnoise(p * 1.3 + vec2(t * 0.3, -t * 0.2)) * 0.6 + vnoise(p * 4.1 - vec2(t * 0.5, t * 0.1)) * 0.4;
    float shore = (1.0 - smoothstep(0.0, 0.10 + 0.10 * sin(t * 0.8 + p.x * 0.2) + 0.10 * clamp(u.wt.y, 0.0, 2.0), depth + (fn - 0.5) * 0.22)) * smoothstep(0.35, 0.75, fn + 0.15) * 0.8;
    float fold = smoothstep(0.22, 0.55, wv.jac) + smoothstep(0.7, 1.0, wv.h) * 0.6 * clamp(u.wt.y - 0.5, 0.0, 1.0);     // whitecaps: where the crests fold (and the highest crests of a rough sea)
    float cap = clamp(fold, 0.0, 1.0) * smoothstep(0.25, 0.65, fn + 0.2) * (1.0 - smoothstep(60.0, 350.0, dist)) * smoothstep(0.2, 0.55, vnoise(p * 0.045 + 3.0));      // (the far crests are long straight lines from above: they fade out, and large patches break them up)
    float foam = max(shore, cap);
#ifdef SEA
    shore *= mix(0.12, 1.0, kind.r); g_surf *= kind.r;               // (surf belongs to the sea: a lake laps at its shore)
    {
        float rk = rock_dist(vec3(p.x, u.sea.w, p.y)), wash = (0.35 + 0.65 * clamp(u.wt.y * open_ * 1.5, 0.0, 1.0)), px = dist * 0.004;
        float ring = (1.0 - smoothstep(0.05, 0.30 + 0.75 * wash * (0.6 + 0.4 * sin(t * 1.4 - sm.y * 1.4 + p.x * 0.4)), rk)) * wash * step(0.02, depth) * kind.r;
        // a crest throws the water forward and lets it run back: the foam rides on that, so it is looked up where its water was. Each crest makes its own; the one before it lies there still, older by a period
        const float period = 6.2831853 / u.sea.x; float push = min(g_roll.z, 1.6) * 1.5, fw = push * ((1.0 - exp(-g_age * 1.8)) - 0.86 * smoothstep(0.9, period, g_age)), rest = push * 0.14, amount = 0.0;
        if (g_surf > 0.01) {
            float n = mod(g_roll.y, 64.0);
            vec2 q1 = p - g_dir * fw + vec2(n * 13.7, n * 5.3), q2 = p - g_dir * (fw + rest) + vec2((n - 1.0) * 13.7, (n - 1.0) * 5.3);
            float a1 = g_surf * exp(-g_age * 0.42), a2 = g_surf * exp(-(g_age + period) * 0.42) * smoothstep(0.0, 0.5, g_age);
            float roll = g_roll.x * g_surf, back = g_age > period * 0.5 ? g_age - period : g_age; vec2 rc = vec2(dot(p, vec2(-g_dir.y, g_dir.x)), back * 3.4 + t * 1.1);      // (the crest itself: nearly all white, tumbling, torn at its front and back. Its pattern goes with it)
            float churn = 0.70 + 0.30 * vnoise(rc * 2.6); roll = foam_left(rc * vec2(1.0, 0.8) + n * 7.7, min(roll * 1.15, 0.88), px) * smoothstep(0.02, 0.45, roll);
            g_froth = q1; float face_ = smoothstep(1.1, 2.0, length(wv.g));      // (a wall of water has drawn the old foam out to nothing: looked up by its place on the map, it stood there in posts)
            amount = max(max(foam_lace(q1, a1, px), foam_lace(q2, a2 * 0.9, px) * 0.85) * (1.0 - 0.9 * face_), roll * churn);
            if (g_tube > 0.5) { float th_ = vnoise(vec2(rc.x * 4.3, v_wp.y * 0.9 + t * 1.7)) * 0.6 + vnoise(vec2(rc.x * 11.0, v_wp.y * 1.6 + t * 2.4)) * 0.4; amount = max(amount, 0.75 * smoothstep(0.50, 0.72, th_)); }      // (the lip comes down in threads)
            g_drift = mix(push * 1.8 * exp(-g_age * 1.8) - 0.86 * push / (period - 0.9) * step(0.9, g_age), g_run, smoothstep(0.2, 0.6, roll));      // (how fast what one sees of it moves: the temporal filter follows it, or its edge comes out in blocks)
        }
        if (g_roll.w > 0.01) {                                  // against the rock: white where it strikes, and streaming back down for a while
            float hit = g_roll.w * (exp(-g_age * 0.60) * 0.95 + 0.25) * (1.0 - smoothstep(0.5, 2.5 + 4.5 * min(g_roll.z, 1.8), sm.x)), out_ = min(g_age, 2.2) * 1.1;
            amount = max(amount, foam_lace(p + g_dir * out_ + mod(g_roll.y, 64.0) * 7.3, hit * kind.r, px));
        }
        if (rk < 2.6 && kind.r > 0.3 && depth > 0.02) {         // round what stands in the water: a collar where they touch, and two crescents that leave it one after the other when a wave has passed. The rock's own distance field says how far it is and which way is off it
            vec3 P_ = vec3(p.x, u.sea.w, p.y); vec2 gr = vec2(rock_dist(P_ + vec3(0.25, 0.0, 0.0)) - rock_dist(P_ - vec3(0.25, 0.0, 0.0)), rock_dist(P_ + vec3(0.0, 0.0, 0.25)) - rock_dist(P_ - vec3(0.0, 0.0, 0.25))); vec2 of = gr / max(length(gr), 1e-3); float face = 0.55 + 0.45 * dot(of, -g_dir), age = g_age, hit_ = clamp(g_roll.z * 1.6, 0.25, 1.0) * wash;
            float r1 = 0.16 + 1.15 * (1.0 - exp(-age * 0.75)), r2 = 0.10 + 0.80 * (1.0 - exp(-max(age - 0.7, 0.0) * 0.75)), wob = 0.20 * (vnoise(p * 1.3) - 0.5), k1 = exp(-age * 0.55), k2 = exp(-max(age - 0.7, 0.0) * 0.6) * step(0.7, age);
            float b1 = smoothstep(r1 - 0.55, r1, rk + wob) * (1.0 - smoothstep(r1, r1 + 0.10, rk + wob)) * k1, b2 = smoothstep(r2 - 0.45, r2, rk + wob) * (1.0 - smoothstep(r2, r2 + 0.10, rk + wob)) * k2 * 0.8, collar = (1.0 - smoothstep(0.03, 0.12 + 0.30 * face * (0.35 + 0.65 * k1), rk + 0.5 * wob)) * (0.65 + 0.35 * k1);
            amount = max(amount, foam_lace(p - of * (r1 * 0.6) + mod(g_roll.y, 32.0) * 5.1, clamp(max(max(b1, b2) * (0.35 + 0.75 * face), collar) * (0.35 + 0.75 * hit_), 0.0, 0.96), px));
        }
        if (depth < 0.10 && kind.r > 0.3) amount = max(amount, foam_lace(p * 1.5 - g_dir * sin(g_age * 1.4) * 0.8 + mod(g_roll.y, 32.0) * 3.1, (1.0 - smoothstep(0.012, 0.09, depth)) * smoothstep(0.03, 0.30, g_roll.z) * 0.85, px * 1.5) * 0.9);      // (the lace at the edge of the sheet)
        if (depth < 0.06 && lake > 0.3) amount = max(amount, 0.42 * lake * (1.0 - smoothstep(0.006, 0.030, dist * 0.004 / max(V.y, 0.2))) * (1.0 - smoothstep(0.010, 0.05, depth)) * smoothstep(0.52, 0.66, vnoise(p * 9.0) * 0.45 + vnoise(p * 2.1 + 5.0) * 0.55));
        if (shore > 0.01) amount = max(amount, shore * 0.45 * smoothstep(0.35, 0.65, vnoise(p * 2.3 + vec2(t * 0.15, 0.0))));
        if (froth > 0.02) {      // whitecaps, and the streaks that they leave down the wind when it blows hard
            float gale = smoothstep(0.9, 1.5, u.wt.y), pxf = dist * 0.004 / max(V.y, 0.06), f2 = 1.0 - smoothstep(1.2, 6.0, pxf); vec2 w_ = vec2(dot(p, d0), dot(p, dp)) * vec2(1.15, 0.66);      /* (along the crest that broke) */
            float left = clamp(froth * (0.85 + 0.25 * gale + 0.55 * u.more.y) * u.sq[3].x, 0.0, 1.0); amount = max(amount, mix(left * left * 0.42, f2 > 0.0 ? foam_left(w_ + 11.0, left, pxf) : 0.0, f2) * kind.r);
        }
        if (u.more.y > 0.0) {                                   // the tops of the seas are blown over: white where they stand highest and steepest, and lace all down their lee side
            float pxf = dist * 0.004 / pow(max(V.y, 0.02), 0.6), st = length(wv.g), lee = smoothstep(-0.12, 0.25, -dot(wv.g, d0)), top_ = smoothstep(0.75, 1.75, wv.h + 0.9 * (vnoise(p * 0.11 + 7.0) - 0.5)) * smoothstep(0.03, 0.22, st) * (0.35 + 0.65 * lee); vec2 w_ = vec2(dot(p, d0) * 0.85 - t * 1.3, dot(p, dp));
            float left = clamp(u.sq[3].x * u.more.y * (0.95 * top_ + 0.10 * smoothstep(0.35, 0.7, vnoise(vec2(dot(p, d0) * 0.03, dot(p, dp) * 0.13) + 20.0)) * lee), 0.0, 0.93); amount = max(amount, mix(left * left * 0.45, foam_left(w_ + 70.0, min(left, 0.62), min(pxf, 0.6)), 1.0 - smoothstep(1.0, 6.0, pxf)) * kind.r * open_);
        }
        { float gale = smoothstep(0.95, 1.45, u.wt.y) * open_ * kind.r * smoothstep(60.0, 160.0, sm.x); if (gale > 0.0) {      // the streaks a gale lays down the wind: a thin veil of bubbles that lies on the backs of the seas and bends over them, never a solid strip (those lay there like torn paper, however short and narrow)
            float pxf = dist * 0.004 / pow(max(V.y, 0.02), 0.6), along = dot(p, d0) + 1.5 * vnoise(p * 0.21 + 60.0), across = dot(p, dp) + 5.0 * vnoise(p * 0.07) + 1.6 * vnoise(p * 0.31) + 1.2 * dot(wv.g, dp), where_ = 0.55 * vnoise(vec2(along * 0.030 - t * 0.020, across * 0.055) + 3.0) + 0.45 * vnoise(vec2(along * 0.071 - t * 0.030, across * 0.12 + t * 0.013) + 51.0);      // (they come and go: the time begins the same in every run, and one large patch lay where the storm is looked at from, always)
            // (rows of it, narrow or broken, were white stripes down the face of every sea, whatever they were made of. So: the torn net that a breaker leaves, thin, in wide soft patches, drawn out down the wind by no more than half)
            float left = u.sq[3].x * gale * smoothstep(0.36, 0.95, where_ * 0.72 + 0.28 * vnoise(p * 0.23 + 31.0)), k_ = 1.0 - smoothstep(0.10, 0.60, pxf); amount = max(amount, mix(left * 0.10, foam_lace(vec2(along * 0.65 - t * 0.4, across) * 0.62 + 40.0, 0.50 * left, pxf * 0.62) * 0.15 * smoothstep(0.02, 0.60, left), k_)); } }
        foam = amount;
    }
#endif
#ifdef RIVER
    {   // white water: in the falls all of it, below them torn into streaks; a thin line where it laps at the bank
        float amount = clamp(wd_ * 1.05 + 0.10 * rough, 0.0, 1.0) * (1.0 - 0.35 * edge_ * edge_), k = streak + 0.25 * (fl.z - 0.5);
        float torn = smoothstep(0.30, 0.72, k), run = vnoise(vec2(s_ * 0.8 - t * vel * 1.3, ac * 6.0)) * 0.6 + vnoise(vec2(s_ * 2.2 - t * vel * 1.6, ac * 11.0)) * 0.4;      // (in a fall: threads of water, dark between them)
        foam = smoothstep(1.0 - amount, 1.35 - amount, k + 0.12) * mix(torn, 0.50 + 0.62 * run, smoothstep(0.12, 0.6, steep)) * mix(0.55, 0.90, amount);
        if (steep > 0.20) {      // a cascade is not one white band: it parts round boulders, lies dark and smooth over a slab, and is whitest where it lands
            float px = dist * 0.004, k2 = vnoise(vec2(s_ * 0.30 + 5.0, ac * 0.75 + 80.0)) * 0.6 + mix(0.5, vnoise(vec2(s_ * 0.95, ac * 1.9 + 20.0)), 1.0 - smoothstep(0.3, 1.0, px)) * 0.4;
            foam *= mix(1.0, 0.22 + 0.88 * smoothstep(0.34, 0.58, k2 + 0.10 * run), smoothstep(0.20, 0.45, steep) * (1.0 - 0.75 * smoothstep(1.2, 1.9, steep)));
        }
        // what the falls whipped up drifts on: rafts of it that turn thin and come apart, and gather by the banks
        float raft = 0.80 * smoothstep(0.10, 0.45, wd_) * pow(clamp(wd_, 0.0, 1.0), 0.55) * (0.55 + 0.45 * edge_ * edge_) * (1.0 - smoothstep(0.10, 0.4, steep)), drift = 0.0;
        if (raft > 0.06) {
            for (int k = 0; k < 2; k++) { float f = fract(t / 5.0 + 0.5 * float(k)), n = floor(t / 5.0 + 0.5 * float(k)); drift += (1.0 - abs(2.0 * f - 1.0)) * foam_left(vec2(s_ - vel * 0.8 * (f - 0.5) * 5.0, (ac + bend) * 1.15) + vec2(n * 3.7, float(k) * 23.0), raft, dist * 0.004); }
            foam = max(foam, drift * 0.62);
        }
        if (max(stone.z, boil) > 0.02) {      // behind the stones, and where a fall lands: white that is made anew all the time
            float px = dist * 0.004, w = 0.0; for (int k = 0; k < 2; k++) { float n = t / 1.1 + 0.5 * float(k), f = fract(n); w += (1.0 - abs(2.0 * f - 1.0)) * foam_left(vec2(s_ - vel * (f - 0.5) * 1.1, ac + bend) * mix(2.4, 1.3, boil) + vec2(floor(n) * 3.1, float(k) * 17.0), clamp(max(stone.z * 0.95, boil * 0.9), 0.0, 0.95), px * 2.0); }
            foam = max(foam * (1.0 - 0.5 * boil), w * mix(0.80, 0.95, boil));
        }
        foam = max(foam, 0.30 * (1.0 - smoothstep(0.004, 0.025, depth)) * smoothstep(0.45, 0.7, k) * smoothstep(0.35, 0.65, vnoise(p * 7.0)) * fine_);
        if (pond > 0.0) foam = 0.0;
    }
#endif
    float white = 0.0;
    if (ice > 0.0) {
        // clear dark ice over the water, milky where it froze with snow in it, with cracks through its depth; and the snow that the wind left lying on it
        float milk = smoothstep(0.40, 0.75, vnoise(p * 0.035 + 7.0) * 0.6 + vnoise(p * 0.16) * 0.4), rim = 1.0 - smoothstep(0.05, 0.8, depth), px = max(dist * 0.004 / max(V.y, 0.08), 0.004), crack = 0.0;
#ifdef SEA
        {
            vec2 q = p + (vec2(vnoise(p * 0.12), vnoise(p * 0.12 + 40.0)) - 0.5) * 9.0 + (vec2(vnoise(p * 0.9), vnoise(p * 0.9 + 11.0)) - 0.5) * 0.7;
            float w1 = 0.05, w2 = 0.02, e1 = web(q * 0.045) / 0.045, e2 = web(q * 0.19 + 5.0) / 0.19;
            vec2 par = -V.xz / max(V.y, 0.15) * 0.12;          // (and the wall of a crack, seen down through the ice)
            float e3 = web((q + par) * 0.045) / 0.045;
            crack = (1.0 - smoothstep(0.0, max(w1, px), e1)) * min(1.0, w1 / px * 2.0) + 0.55 * (1.0 - smoothstep(0.0, max(w2, px), e2)) * min(1.0, w2 / px * 2.0) + 0.30 * (1.0 - smoothstep(0.0, max(0.12, px), e3)) * min(1.0, 0.24 / px);
            crack = min(crack, 1.0);
        }
#endif
        vec3 body = mix(under * 0.45 + vec3(0.012, 0.030, 0.036) * light, vec3(0.20, 0.27, 0.29) * light, 0.25 * milk + 0.45 * rim);
        body = mix(body, vec3(0.55, 0.62, 0.64) * light, crack * 0.75);
        under = mix(under, body, ice);
        float drift = vnoise(p * vec2(0.022, 0.05) + 3.0) * 0.5 + vnoise(p * 0.11 + 8.0) * 0.3 + vnoise(p * 0.6) * 0.2;
        white = ice * smoothstep(0.80 - 0.44 * LYING, 0.90 - 0.44 * LYING, drift + 0.25 * rim) * step(0.01, LYING);
        foam *= 1.0 - ice;
    }
#if defined(RIVER) || defined(SEA)
    // duckweed on a dark pond: a skin of small leaves that the wind has pushed together, thin and torn at its edge
    float weed = 0.0; vec3 weed_c = vec3(0.0);
#ifdef SEA
    float weedy = kind.a, by = sm.x;
#else
    float weedy = step(2.5, pond) * (1.0 - step(3.5, pond)), by = -ac;
#endif
    if (weedy > 0.3 && ice < 0.5) {
        float px = dist * 0.004 / max(V.y, 0.1), big = vnoise(p * 0.16 + 5.0) * 0.6 + vnoise(p * 0.5 + 9.0) * 0.28 + vnoise(p * 1.7) * 0.12, a = big + 0.22 * (1.0 - smoothstep(0.0, 4.0, by)) - 0.04;
        float dots = mix(0.5, 1.0 - bubbles(p * 9.0, px * 9.0), 1.0 - smoothstep(0.05, 0.16, px)); weed = smoothstep(0.50, 0.60, a + 0.16 * (dots - 0.5)) * smoothstep(0.3, 0.6, weedy) * (1.0 - LYING);
        weed_c = mix(vec3(0.034, 0.058, 0.012), vec3(0.078, 0.104, 0.026), mix(0.5, vnoise(p * 6.0), 1.0 - smoothstep(0.1, 0.4, px)) * 0.6 + 0.4 * dots);
    }
#endif
    // what the surface shows: the sky, and the sun's glint
    vec3 R = reflect(-V, n);
    R.y = abs(R.y);
    vec3 refl = sky_to(R), plain_ = refl;
    // what stands around it: found in last frame's picture
    vec4 mir = vec4(0.0);
#ifdef RIVER
    bool shows = steep < 0.45 && F * (1.0 - 0.8 * clamp(foam, 0.0, 1.0)) > 0.045;      // (under foam and on a cascade nobody sees a mirror: two walks saved)
#else
    bool shows = true;
#endif
    // (near: whatever stands there, trees and houses too, by a walk through the picture. Far out, where a ray nearly level crosses hundreds of metres of it in a few pixels, that walk hits or misses by chance: there
    // the walk over the height map below says where the land is, the same every frame, and the picture only what colour it has)
    float far_w = smoothstep(110.0, 200.0, dist);
    float seen_ = max(smoothstep(0.072, 0.100, F), clamp(ice, 0.0, 1.0));      // (looked at from above water mirrors a twentieth of the light: nobody sees what it shows, and the two walks are the dearest thing here)
#ifdef SEA
    // out on the open sea there is nothing near to mirror, only the sky and its clouds, from the last picture: a few looks as far apart as the waves too small to see lean
    float sea_k = smoothstep(0.80, 0.90, kind.r) * step(ice, 0.0) * smoothstep(0.1, 0.35, off), sea_w = smoothstep(130.0, 330.0, sm.x) * sea_k; bool sea_only = sea_w >= 1.0; vec3 open_sky = refl;
    if (sea_k > 0.0) {
        float lean = 0.03 + 1.3 * sqrt(rough_ + 0.0015); vec3 c = vec3(0.0);
        int looks = foam > 0.75 ? 1 : 2, odd = int(mod(floor(t * 60.0), 2.0)); const bool still_ = u.last.x > 1.5; if (still_ && looks > 1) looks = 3; for (int j = 0; j < looks; j++) { int i = still_ ? j : 2 * j + (u.deep.w > 0.5 ? odd : 0);      // (still_: no frames are gathered, so each has the same looks: with others in every second one the clouds in the water flickered)
            vec2 k = vec2(i == 1 ? 0.5 : i == 2 ? -0.5 : 0.0, i == 0 ? 0.0 : i == 3 ? 1.0 : 0.45) * lean, f = normalize(V.xz + vec2(1e-5)); vec3 d = reflect(-V, normalize(n + vec3(f.x * k.y - f.y * k.x, 0.0, f.y * k.y + f.x * k.x))); d.y = abs(d.y); c += sea_sky(d); }
        open_sky = c / float(looks); if (sea_only) refl = open_sky;
    }
    g_msky = false;
#endif
    // what stands far off, from the round picture: it knows what is above the last frame's top and past its sides, always the same from frame to frame
    vec4 round_ = vec4(0.0); const float mir_in = clamp(u.last.x * 2.0 - 1.0, 0.0, 1.0);      // (mir_in: just after a change of place what the pictures know comes in softly)
    if (shows && u.pano.w > 0.5 && F > 0.03 && seen_ > 0.0 && mud < 0.5
#ifdef SEA
        && !sea_only
#endif
        ) {
        vec3 d = reflect(-V, normalize(vec3(n.x * MIRROR_WAVE * calm, 1.0, n.z * MIRROR_WAVE * calm))); d.y = max(d.y, 0.004); d = normalize(d); round_ = pn_look(s_pano, v_wp, d, u.pano.xyz);
        if (round_.a > 0.0) { const bool sky_ = round_.a > 5e4; if (!sky_ && v_wp.y + d.y * round_.a < v_wp.y + 0.05) round_.a = 0.0; else round_.a = 1.0;
#ifdef SEA
            if (sky_) round_.a *= 1.0 - sea_k;
#endif
            if (sky_) { vec2 c_ = pn_uv(d), N_ = vec2(textureSize(s_pano, 0)); float k_ = 0.0; for (int i = 0; i < 8; i++) { float a_ = 0.785 * float(i) + 0.3, r_ = i % 2 == 0 ? 0.030 : 0.014; vec2 q_ = c_ + vec2(cos(a_), 3.0 * sin(a_)) * r_; k_ += q_.y >= 1.0 || q_.y < 0.0 ? 0.0 : step(1.0, texelFetch(s_pano, ivec2(fract(q_) * N_), 0).a); } round_.a *= smoothstep(0.0, 1.0, k_ / 8.0); }      // (where nobody has looked yet the plain sky goes on: no hard edge between the two)
        }
        round_.a *= mir_in; g_round = round_.a > 0.99;
    }
#ifdef SEA
    if (!sea_only)
#endif
    if (shows && u.last.x > 0.5 && F > 0.03 && far_w < 1.0 && seen_ > 0.0) { 
        vec2 soft = vec2(0.0);
#ifdef SEA
        { vec2 c = floor(gl_FragCoord.xy) + 5.588238 * mod((u.last.x > 1.5 ? 0.0 : floor(t * 60.0)), 64.0); float a = fract(52.9829189 * fract(dot(c, vec2(0.06711056, 0.00583715)))), b = fract(52.9829189 * fract(dot(c + 47.0, vec2(0.00583715, 0.06711056)))); soft = (vec2(a, b) - 0.5) * sea_k * (0.05 + 0.9 * sqrt(rough_ + 0.001)); }      // (what stands on the shore is mirrored by thousands of small waves: a little to one side in each frame, and the temporal filter makes a soft picture of it)
#endif
        { float wide = 0.34 * mud + 0.10 * min(l.sun_dir.w, 1.0) * (1.0 - mud); if (wide > 0.0) { vec2 c = floor(gl_FragCoord.xy) + 5.588238 * mod((u.last.x > 1.5 ? 0.0 : floor(t * 60.0)), 64.0); soft += (vec2(fract(52.9829189 * fract(dot(c, vec2(0.06711056, 0.00583715)))), fract(52.9829189 * fract(dot(c + 47.0, vec2(0.00583715, 0.06711056))))) - 0.5) * wide; } }      // (mud mirrors like a dull pan; rain breaks every picture)
        if (u.last.x > 1.5) soft *= 0.0;
        mir = mirror(v_wp, reflect(-V, normalize(vec3(n.x * MIRROR_WAVE * calm + soft.x, 1.0, n.z * MIRROR_WAVE * calm + soft.y))), dist); mir.a *= mir_in * (1.0 - far_w) * (1.0 - 0.72 * mud); }
#ifdef SEA
    if (g_msky) mir.a *= 1.0 - sea_k;                            // (the sky's own reflection is the softer one)
    if (!sea_only) refl = mix(refl, open_sky, sea_k);
#endif

    bool found_ = false;
    if (shows && mud < 0.5 && mir.a < 1.0 && round_.a < 1.0 && seen_ > 0.0 && F > 0.03
#ifdef SEA
        && !(sea_only && sm.x > 420.0)
#endif
        )
    // and where that knows nothing, the land: a walk over the height map along the reflected ray, the woods standing on it (src/flora.c's noise says where)
    {
        float t = 3.0, tp = 0.0, dh0 = 1.0, gp = v_wp.y;
        vec3 R0 = R, R = reflect(-V, normalize(vec3(n.x * 0.30 * calm, 1.0, n.z * 0.30 * calm)));      // (the small waves break the picture up less than they turn the sky: a pixel holds many of them)
        R.y = max(R.y, 0.01);
        for (int i = 0; i < 26; i++) {
            vec3 q = v_wp + R * t;
            float gh = land(q.xz), up_ = (gh - gp) / (t - tp), wd = woods(q.xz, gh) * (1.0 - smoothstep(0.55, 0.85, up_)); gp = gh;      // (no wood stands on a cliff: its dark crowns, that nobody has seen there, were painted on the mirror image of bare rock)
            float dh = q.y - gh - wd * 15.0;      // (spruces stand 20 m high: with 9 a snowy peak shone through a wall of them, a white patch with a hard edge on the water)
            if (dh < 0.0) {
                found_ = true; float tt = mix(tp, t, clamp(dh0 / (dh0 - dh), 0.0, 1.0));
                vec3 h = v_wp + R * tt;
                gh = land(h.xz);
                vec2 e = vec2(6.0, 0.0);
                vec3 hn = normalize(vec3(land(h.xz - e.xy) - land(h.xz + e.xy), 12.0, land(h.xz - e.yx) - land(h.xz + e.yx)));
                vec3 a = mix(vec3(0.28, 0.235, 0.15), vec3(0.085, 0.095, 0.035), smoothstep(-0.9, 0.7, gh));
                wd = min(wd, woods(h.xz, gh)) * (1.0 - smoothstep(0.20, 0.32, 1.0 - hn.y)); a = mix(a, vec3(0.200, 0.176, 0.138), smoothstep(0.17, 0.35, 1.0 - hn.y));
                a = mix(a, vec3(0.8), smoothstep(l.sky_h.w, l.sky_h.w + 20.0, gh));
                a = mix(a, vec3(0.050, 0.070, 0.026), wd);
                float lit = 1.0;                                 // (is it in the shade of a hill?)
                for (int j = 0; j < 4; j++) { vec3 g = h + L * (10.0 * pow(2.7, float(j))); lit = min(lit, clamp((g.y - land(g.xz)) * 0.5 + 0.5, 0.0, 1.0)); }
                vec3 lc = a * (l.sun_rgb.rgb * max(dot(hn, L), 0.0) * 0.85 * lit + l.ambient_rgb.rgb * 1.3);
                // (the colours above are this valley's guess. Last frame's picture knows better: if it shows this place, or shows ground as far away where it ends at that side, that is the colour)
                if (u.last.x > 0.5) {
                    vec4 c = u.pvp * vec4(h, 1.0); h.y = max(h.y, v_wp.y + 0.007 * c.w); c = u.pvp * vec4(h, 1.0); vec2 uv = vec2(c.x, -c.y) / max(c.w, 0.1) * 0.5 + 0.5; float past = max(-uv.y, uv.y - 1.0); uv = clamp(uv, vec2(0.012), vec2(0.988));      // (past: over the picture's top nobody knows its colour. The top row in its place was drawn out into stripes)
                     float s = far_at(uv);
                    if (c.w > 1.0 && s < 5e4 && seen_y(h, c.w, s) > v_wp.y + 0.0035 * s) lc = mix(lc, hdr_dec(SCR0(s_last, uv, LAST_N).rgb) * u.last.y, mir_in * mix(0.9, 1.0, far_w) * (1.0 - smoothstep(0.55, 1.6, abs(s - c.w) / c.w)) * (1.0 - smoothstep(-0.03, 0.05, past)));
                }
                refl = mix(refl, lc, exp(-tt * u.cam.w) * smoothstep(0.0, 0.5, tt / 6.0));
                break;
            }
            tp = t; dh0 = dh; t *= 1.27;
        }
        if (!found_ && far_w > 0.0 && u.last.x > 0.5
#ifdef SEA
            && sea_k < 0.5
#endif
            ) { vec4 c = mirror_sky(u.pvp * vec4(R, 0.0)); refl = mix(refl, c.rgb, c.a * mir_in); }
    }
    refl = mix(refl, round_.rgb, round_.a);
#ifdef RIVER
    refl *= mix(vec3(0.16, 0.20, 0.09), vec3(1.0), roof) * (1.0 - 0.55 * smoothstep(0.15, 0.6, steep));      // (under the trees it shows their leaves, not the sky)
#endif
    refl = mix(refl, mir.rgb, mir.a);
    if (seen_ < 1.0) refl = mix(plain_ * 0.55, refl, seen_);
    if (u.more.y > 0.0) refl = mix(refl, vec3(0.86, 0.98, 1.10) * 0.72 * dot(refl, vec3(0.30, 0.50, 0.20)), 0.85 * u.more.y);      // (under a storm's grey roof: = background() in taa.frag)
#ifdef SEA
    // the sun on open water: how likely a facet is to mirror it, for facets as steep as the waves too small to see are (Cox and Munk). Near: sparks on single waves. Far or from high up: a broad silver path
    vec3 glint; { vec3 H_ = normalize(V + L); float hy = max(H_.y, 0.05), s2 = 0.0011 + 0.0016 * min(u.wt.y, 1.5) + rough_ + 0.004 * smoothstep(60.0, 500.0, dist), moon = 1.0 - smoothstep(0.02, 0.25, max(l.sun_rgb.r, l.sun_rgb.g)); s2 += 0.0045 * moon * (1.0 - smoothstep(60.0, 300.0, dist)); vec2 e = H_.xz / hy - n.xz / max(n.y, 0.2);
      float P = exp(-dot(e, e) / (2.0 * s2)) / (6.2831853 * s2), Fh = 0.02 + 0.98 * pow(1.0 - clamp(dot(H_, V), 0.0, 1.0), 5.0), g_ = P * Fh / (4.0 * max(V.y, 0.09) * hy * hy * hy * hy); glint = l.sun_rgb.rgb * min(g_, mix(9.0, 2.5, moon)) * mix(1.0, 0.45 + 1.1 * smoothstep(0.35, 0.75, vnoise(p * vec2(2.3) + d0 * t * 0.9) * 0.5 + vnoise(p * 6.1 - d0 * t * 1.7) * 0.5), moon * (1.0 - smoothstep(20.0, 90.0, dist))) * smoothstep(-0.02, 0.03, L.y) * (1.0 - ice) / max(F, 0.02); }
    if (kind.r < 0.5 || ice > 0.0) glint = mix(l.sun_rgb.rgb * (pow(max(dot(R, L), 0.0), mix(2200.0, 260.0, ice)) * mix(9.0, 4.0, ice) + pow(max(dot(R, L), 0.0), 220.0) * 0.03) * step(0.0, L.y), glint, kind.r * (1.0 - ice));
#else
    vec3 glint = l.sun_rgb.rgb * (pow(max(dot(R, L), 0.0), mix(2200.0, 260.0, ice)) * mix(9.0, 4.0, ice) + pow(max(dot(R, L), 0.0), 220.0) * 0.03) * step(0.0, L.y);
#endif
#ifdef SEA
    glint *= cs_ * shade_;
#endif
    if (mud > 0.0) refl = mix(refl, refl * vec3(0.80, 0.62, 0.42), mud);
    glint = mix(glint, l.sun_rgb.rgb * (pow(max(dot(R, L), 0.0), 70.0) * 0.30 + pow(max(dot(R, L), 0.0), 14.0) * 0.05) * step(0.0, L.y), mud);
    // light through the thin crests: turquoise on the faces that look toward the sun's side
    float sss = pow(clamp(dot(V, -normalize(L + n * 0.35)), 0.0, 1.0), 3.0) * smoothstep(-0.2, 1.0, wv.h) * clamp(u.wt.y, 0.0, 1.5) * max(L.y, 0.0);
#ifdef RIVER
    glint *= shade_; sss = 0.0;
#endif
#ifdef SEA
    if (kind.r > 0.0) {      // the open sea's crests: the light goes in on the far side and comes out green on this one, most towards the sun, most where the water stands thin and high
        float top = smoothstep(-0.3, 2.4, wv.h) * open_ * off, to = pow(max(dot(L, -V), 0.0), 3.0), face = pow(clamp(0.5 - 0.5 * dot(L, n), 0.0, 1.0), 1.5), low = smoothstep(-0.02, 0.10, L.y);
        vec3 thru = vec3(0.004, 0.100, 0.092) * cs_ * l.sun_rgb.rgb * low * top * (2.0 * to * face * (0.4 + 1.2 * smoothstep(0.0, 0.5, length(n.xz))) + 0.16 * max(n.y - 0.2, 0.0) * max(dot(V, n), 0.0)); under += thru * kind.r * (1.0 - ice) * min(0.35 + u.wt.y, 1.3); sss *= 1.0 - kind.r;
        under += vec3(0.012, 0.190, 0.140) * l.sun_rgb.rgb * cs_ * low * kind.r * g_lip * (0.10 + 0.22 * max(dot(n, V), 0.0) + 1.3 * to);      // (the thin lip of a wave that is about to break)
    }
#endif
#if defined(SEA) || defined(RIVER)
    { vec2 q = normalize(V.xz + vec2(1e-5)); float m = clamp((dot(made, q) + 0.6 * dot(made, vec2(-q.y, q.x))) * 5.0, -0.50, 1.2); under *= 1.0 + 0.55 * m; refl *= 1.0 + 0.4 * m; F = clamp(F + 0.10 * m, 0.01, 0.8); foam = max(foam, 0.5 * smoothstep(0.30, 0.62, length(made)) * smoothstep(0.35, 0.6, vnoise(p * 9.0) * 0.6 + vnoise(p * 21.0) * 0.4)); }      // (looked at steeply such small waves would hardly show)
#endif
    if (mud > 0.0) foam *= 1.0 - mud;
    float lather = 1.0;                                         // foam is no white paint: heaps of bubbles, each with a light and a dark side
#if defined(SEA) || defined(RIVER)
    if (foam > 0.15 && u.deep.w > 0.2) {
#ifdef SEA
        vec2 q = g_froth.x > 9e5 ? p : g_froth;
#else
        vec2 q = p;
#endif
        float px = dist * 0.004, e = 0.09, f1 = 1.0 - smoothstep(0.10, 0.45, px), f2 = (1.0 - smoothstep(0.03, 0.12, px)) * step(0.4, u.deep.w); vec2 s_dir = normalize(L.xz + vec2(1e-4)) * e;
        float h = baked(q * 1.9, px * 1.9).g, d = h - baked(q * 1.9 + s_dir * 1.9, px * 1.9).g, h2 = baked(q * 6.3 + 8.0, px * 6.3).b, d2 = h2 - baked(q * 6.3 + s_dir * 3.4 + 8.0, px * 6.3).b, b = f2 > 0.0 ? bubbles(q * 9.0, px * 9.0) : 0.6;
        lather = mix(1.0, clamp(0.60 + 0.30 * h + (0.22 * h2 - d2 * 0.9) * f1 - d * 1.5 * f1 + 0.22 * (b - 0.4) * f2, 0.38, 1.12), smoothstep(0.15, 0.7, foam));
    }
#endif
    glint *= 1.0 - u.more.y; sss *= 1.0 - u.more.y;
    vec3 col = mix(under, refl, F) + glint * F + deep_ * vec3(0.5, 4.5, 3.5) * l.sun_rgb.rgb * sss + foam * mix(light, vec3(0.93, 1.0, 1.04) * dot(light, vec3(0.30, 0.50, 0.20)), 0.9 * u.more.y) * (0.9 + 0.75 * u.more.y) * lather;
#ifdef SEA
    if (u.more.y > 0.0) col += vec3(0.010, 0.058, 0.052) * dot(light, vec3(0.33)) * (u.more.y * kind.r * smoothstep(0.3, 1.9, wv.h) * (1.0 - F) * (1.0 - 0.6 * clamp(foam, 0.0, 1.0)) * (0.5 + 0.9 * smoothstep(0.02, 0.4, length(wv.g))));      // (light comes through the tops of high seas: bottle green over the slate)
#endif
#ifdef RIVER
    if (drop_ > 0.0) {
        float lit = shade_; for (int j = 0; j < 5; j++) { vec3 h = v_wp + vec3(v_d.x, 0.7, v_d.y) + L * (4.0 * pow(2.5, float(j))); lit = min(lit, clamp((h.y - land(h.xz)) * 0.35 + 0.5, 0.0, 1.0)); }
        float face = dot(normalize(vec3(v_d.x, 0.35, v_d.y)), L); vec3 w = vec3(0.80, 0.83, 0.86) * (l.sun_rgb.rgb * lit * step(0.0, L.y) * (0.26 + 0.62 * max(face, 0.0) + 0.5 * pow(max(-dot(V, L), 0.0), 4.0)) + l.ambient_rgb.rgb * 0.95) * (0.30 + 0.38 * dense + 0.75 * smoothstep(0.30, 0.72, clot));
        if (ice > 0.0) w = mix(w, w * vec3(0.72, 0.90, 1.0), ice);
        col = mix(col, w, drop_);
    }
#endif
#if defined(RIVER) || defined(SEA)
#ifdef SEA
    if (u.last.w > 0.0 && near_ > 0.0) col += vec3(0.010, 0.170, 0.260) * u.last.w * kind.r * (g_surf * (0.75 * g_roll.x * g_roll.x + 0.35 * foam * exp(-g_age * 0.9)) + 0.5 * g_roll.w * foam * exp(-g_age * 0.8));      // (on a warm dark night what lives in the water shines where it is shaken)
#endif
    if (weed > 0.0) col = mix(col, weed_c * light * 1.1 + refl * 0.03, weed);
#endif
    if (white > 0.0) col = mix(col, vec3(0.80, 0.83, 0.88) * light * 1.22, white);
    col *= l.sh[1].w;                                           // the eye adaptation (src/gpu.c r__adapt): 1 outdoors, more in the dark
    vec3 SKY = air_haze(sky_to(normalize(vec3(-V.x, 0.0, -V.z) + vec3(1e-6))), l.ambient_rgb.rgb, l.air1) * l.sh[1].w;      // (the haze is the sky at the horizon in this direction: far terrain meets the sky with no seam)
    float v_fog = fog_amount(u.cam.xyz, v_wp, u.cam.w, u.hp.w);
    vec3 fog_t = pow(vec3(1.0 - v_fog), vec3(1.0 - 0.45 * l.sky_g.z, 1.0, 1.0 + 0.9 * l.sky_g.z));      // the transmittance per channel: blue goes first (the look's haze_tint), so near haze is blue and far haze pale
    o_col = vec4(hdr_enc(mix(SKY, col, fog_t)), 1.0);              // (light, exposed: the film curve comes last, in grade.frag)
#ifdef SEA
    if ((foam > 0.12 || g_surf * g_roll.x > 0.03) && abs(g_drift) > 0.05) { vec4 a = u.vp * vec4(v_wp, 1.0), b = u.vp * vec4(v_wp - vec3(g_dir.x, 0.0, g_dir.y) * g_drift * u.swell.w, 1.0); o_alb = mo_put(a.xy / a.w - b.xy / b.w); return; }
#endif
#ifdef RIVER
    if (drop_ > 0.5 || (steep > 0.16 && pond <= 0.0)) { vec3 mv = drop_ > 0.5 ? vec3(0.0, -fell, 0.0) : vec3(v_d.x, 0.0, v_d.y) * vel * (1.0 - stone.w); vec4 a = u.vp * vec4(v_wp, 1.0), b = u.vp * vec4(v_wp - mv * u.swell.w, 1.0); o_alb = mo_put(a.xy / a.w - b.xy / b.w); return; }
#endif
    o_alb = vec4(1.0);                                         // (all of it is light: the temporal filter blends it as colour)
}
