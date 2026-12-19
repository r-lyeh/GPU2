#version 450
#extension GL_GOOGLE_include_directive : require
layout(set = 2, binding = 9) uniform sampler2DArray s_rnd;    // chance numbers (r__rnd in src/gpu.c)
#define CL_RND
#include "cloud.glsl"
#include "film.glsl"
#include "screen.glsl"
#include "air.glsl"
#include "canopy.glsl"
#include "motion.glsl"
// post resolve (ambient occlusion applied, then the temporal part): reproject last frame's result through the depth (camera motion only: the terrain is static), clamp it to the
// neighbourhood of the current frame's colour (kills ghosts), blend. The scene was drawn with a sub-pixel jitter.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_col;           // what is shown
layout(location = 2) out vec4 o_now;           // this frame alone, for the larger picture (super.frag)
layout(location = 3) out vec4 o_move;          // for super.frag: xy: where this pixel's place was a frame ago, from here, z: how far it was then (below 0: nobody knows), w: how far away what is seen here is, or the nearest beside it
layout(location = 1) out vec4 o_ill;           // the history: the light (colour / albedo), float; a: the distance

layout(set = 2, binding = 0) uniform sampler2D s_cur;
layout(set = 2, binding = 1) uniform sampler2D s_hist;
layout(set = 2, binding = 2) uniform sampler2D s_depth;
layout(set = 2, binding = 3) uniform sampler2D s_ao;
layout(set = 2, binding = 5) uniform sampler2D s_chist;    // last frame's shown colour (used where the albedo jumps: edges)
layout(set = 2, binding = 4) uniform sampler2D s_alb;      // the albedo the scene was drawn with
layout(set = 2, binding = 6) uniform sampler3D s_noise;   // the clouds' billows
layout(set = 2, binding = 8) uniform sampler3D s_sea;     // the open sea's waves (water_px.glsl)
layout(set = 2, binding = 10) uniform sampler2D s_stars;   // the real stars (src/stars.c); any picture when they are off
layout(set = 2, binding = 11) uniform sampler3D s_air;     // the light in the air of the woods, by direction and distance (shaft.comp)
layout(set = 2, binding = 7) uniform sampler2D s_can;      // the shade of the trees (canopy.glsl)
layout(set = 3, binding = 0) uniform T {
#include "taa_block.glsl"
} t;
#define NOW_(s, uv) SCR(s, uv, t.sq[3].xy)
#define NOW4_(s, uv, c) SCR4(s, uv, t.sq[3].xy, c)
#define WAS_(s, uv) SCR(s, uv, t.sq[3].zw)
layout(set = 3, binding = 1) uniform N { vec4 r0, r1, r2, moon, sun, light, real; } ns;     // the night (night.glsl)
#include "caustic.glsl"
#include "bow.glsl"
#include "night.glsl"
#include "clouds.glsl"

// the colour is encoded (film.glsl: hdr_enc, a power of 1/2.2 in the darks): the AO that darkens it in linear light is multiplied in as ao^(1/2.2)
float ao_enc(float ao) { return pow(max(ao, 0.0), 1.0 / 2.2); }
// the demodulation: the history holds colour / albedo, so a texture's detail never goes through the history's bilinear blur or the neighbourhood clamp. (a floor keeps dark albedo from blowing up)
vec3 alb_of(vec3 a) { return t.d.x > 0.5 && a.r > 0.001 ? max(a, vec3(0.08)) : vec3(1.0); }      // (red 0: a plant's motion, no albedo)
vec3 alb_at(vec2 uv) { return alb_of(NOW_(s_alb, uv).rgb); }
// what the light is divided by: the albedo's brightness alone. (With its colour, light kept from a brown pixel times the albedo of a green one gives magenta: dots at the foot of the grass.)
vec3 alb_div(vec3 a) { return vec3(dot(a, vec3(0.30, 0.59, 0.11))); }
float lin(float d) { return t.q.z * t.q.y / (t.q.z - d * (t.q.z - t.q.y)); }

// the AO is noisy by design (8 samples, one of 16 rotations per pixel): 4 x 4 linear taps at half-texel offsets cover each rotation of the 4 x 4 pattern
// equally; the weights stop at depth edges. The noise turns into a smooth gradient
// (a surface that turns away from the eye changes depth along the 4 x 4 span: the weights compare against the plane through the centre, or the taps on its far side drop out unevenly
// and a stripe pattern is left, most of all when the AO is at half or quarter resolution)
float ao_blur(vec2 uv, float zc, vec2 slope) {
    if (t.q.x < 0.5) return 1.0;
    // the 4 x 4 texels around here, each with its own distance beside it: eight looks, four texels each (it was 32)
    vec2 asz = t.more.zw, dsz = t.sq[3].xy, i0 = floor(uv * asz - 0.5); float zl = lin(zc), sum = 0.0, wsum = 0.0, k = 1.0 / (0.02 * zl + 0.05), most = 0.08 * zl;
    for (int q = 0; q < 4; q++) {
        vec2 b = i0 + vec2(q & 1, q >> 1) * 2.0, g = b / asz; vec4 v = SCR4(s_ao, g, asz, 0), z = SCR4(s_ao, g, asz, 1);      // (the texels b - 1 and b, both ways: w x-1 y-1, z x y-1, x x-1 y, y x y)
        vec2 lo = (floor((b - 0.5) / asz * dsz) + 0.5) / dsz - uv, hi = (floor((b + 0.5) / asz * dsz) + 0.5) / dsz - uv;      // (the depth pixels they were made for: ao.frag)
        vec4 w = exp(-abs(z - zl - clamp(slope.x * vec4(lo.x, hi.x, hi.x, lo.x) + slope.y * vec4(hi.y, hi.y, lo.y, lo.y), -most, most)) * k) + 1e-6;
        sum += dot(v, w); wsum += dot(w, vec4(1.0));
    }
    return sum / wsum;
}

#include "shaft.glsl"
// Worked out by shaft.comp for 96 x 56 directions and 20 distances, once a frame, and kept in the air from frame to frame: here one look. Each pixel walked through it by itself before: 2.3 ms of 22 in a wood, whatever was seen
// (air: r: the sun's light on the way so far, g: the wisps', b: the sky's)
vec3 shafts(vec3 eye, vec3 d, float dist, vec2 uv) {
    if (t.mist.x <= 0.0 || t.can0.w < 0.5) return vec3(0.0);
    float z = pow(clamp(dist / t.mist.y, 0.0, 1.0), 1.0 / SHAFT_POW) * SHAFT_Z; vec3 a = textureLod(s_air, vec3(uv, (max(z, 1.0) - 0.5) / SHAFT_Z), 0.0).rgb * min(z, 1.0), m = textureLod(s_air, vec3(uv, 1.0), 0.0).rgb; if (m.b + m.g <= 0.0) return vec3(0.0); g_air = true; float mu = dot(d, t.sun.xyz);
    float high = smoothstep(0.12, 0.45, t.sun.y), ph = mix(0.25, 0.13, high) + 1.6 * pow(max(mu, 0.0), 5.0) + 0.5 * max(mu, 0.0);      // (under a high sun the damp has gone: shafts toward the sun, but no grey veil over the rest)
    float m0_ = max(mu, 0.0), ph2 = 0.46 + 0.35 * m0_ + 0.45 * m0_ * m0_ * m0_ * m0_;      // (droplets are lit from every side)
    return t.sunc.rgb * (a.r * ph * t.mist.x + (1.0 - exp(-a.g * t.mist.x * 2.6)) * 0.26 * ph2) + t.amb.rgb * (a.b * max(t.mist.x, 0.0015) * mix(0.55, 0.17, high));      // (and the sky's light: with the sun's alone the evening woods stood in brown smoke)
}

// the mist that lies in the valleys and on the water: cold air runs down and collects like water, so it has a level, with slow swells and torn wisps on top. rgb: its light, a: what comes through it
float ramp_in(float x) { return x <= 0.0 ? 0.0 : x < 14.0 ? x * x / 28.0 : x - 7.0; }      // the integral of clamp(x / 14, 0, 1)
vec4 valley_mist(vec3 eye, vec3 d, float dist, float j) {
    if (t.fog.x <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);
    float hi = t.fog.y + 9.0, t0 = 0.0, t1 = min(dist, 5000.0);
    if (eye.y > hi) { if (d.y > -1e-4) return vec4(0.0, 0.0, 0.0, 1.0); t0 = (hi - eye.y) / d.y; } else if (d.y > 1e-4) t1 = min(t1, (hi - eye.y) / d.y);
    if (t1 <= t0) return vec4(0.0, 0.0, 0.0, 1.0);
    g_air = true;
    float mu = dot(d, t.sun.xyz), T = 1.0, L = min(t1 - t0, 40.0 / t.fog.x); vec3 sum = vec3(0.0);      // (what lies behind that much mist is not seen)
    float ph = 0.22 + 0.9 * pow(max(mu, 0.0), 4.0) + 2.2 * pow(max(mu, 0.0), 40.0), up = max(t.sun.y, 0.05); int n = int(t.fog.w);
    float h0 = 1e9, h1 = -1e9;                          // where the ray is in the model
    if (t.mlo.w > 0.5) { vec3 id = 1.0 / (d + vec3(1e-7)), a = (t.mlo.xyz - eye) * id, b = (t.mhi.xyz - eye) * id, lo = min(a, b), up_ = max(a, b); h0 = max(max(lo.x, lo.y), max(lo.z, 0.0)); h1 = min(up_.x, min(up_.y, up_.z)); }
    for (int i = 0; i < n; i++) {
        float f0 = float(i) / float(n), f1 = float(i + 1) / float(n); f0 *= f0; f1 *= f1;      // (short steps near the eye)
        float s = t0 + L * mix(f0, f1, 0.35 + 0.3 * j); vec3 p = eye + d * s;
        float swell = textureLod(s_noise, vec3((p.x - t.fog.z) / 420.0, t.fog.z / 900.0, (p.z - t.fog.z * 0.6) / 420.0), 0.0).r;
        float wisp = s < 500.0 ? textureLod(s_noise, vec3((p.x - t.fog.z * 1.6) / 62.0, p.y / 24.0 + t.fog.z / 160.0, (p.z - t.fog.z) / 62.0), 0.0).r : 0.5;
        float top = t.fog.y + (swell - 0.5) * 16.0 * smoothstep(150.0, 40.0, L * (f1 - f0)) + (wisp - 0.62) * mix(13.0, 19.0, t.mhi.w) * smoothstep(mix(60.0, 130.0, t.mhi.w), 12.0, L * (f1 - f0)), below = top - p.y, gap = 1.0;
        if (t.mhi.w > 0.0) {                            // torn: banks that drift with the wind, long and flat, and clear air between them
            float bank = textureLod(s_noise, vec3((p.x - t.fog.z * 1.3) / 190.0, p.y / 40.0 + t.fog.z / 420.0, (p.z - t.fog.z * 0.8) / 120.0), 0.0).r;
            gap = mix(1.0, 1.7 * smoothstep(0.40, 0.66, bank * 0.62 + wisp * 0.38), t.mhi.w);
        }
        // its density grows with the depth under the top: the mean of that over the step, exactly (a ray that skims the top went through all or nothing of it with one sample a step, as dots)
        float b0 = top - (eye.y + d.y * (t0 + L * f0)), b1 = top - (eye.y + d.y * (t0 + L * f1)), k = abs(b1 - b0) < 0.05 ? clamp(below / 14.0, 0.0, 1.0) : (ramp_in(b1) - ramp_in(b0)) / (b1 - b0);
        if (h1 > h0) { float a0 = t0 + L * f0, a1 = t0 + L * f1; k *= 1.0 - max(min(a1, h1) - max(a0, h0), 0.0) / (a1 - a0); }
        k *= gap;
        if (k <= 0.0) continue;
        float a = 1.0 - exp(-t.fog.x * k * L * (f1 - f0)), in_ = max(below, 0.0) * t.fog.x * 0.5 / up;           // (how much mist the sun has crossed to get here)
        sum += (t.sunc.rgb * (ph * (0.75 * exp(-in_) + 0.25 * exp(-in_ * 0.2))) + t.amb.rgb * 0.95) * (T * a);
        T *= 1.0 - a;
        if (T < 0.02) { T = 0.0; break; }
    }
    return vec4(sum, T);
}

// cloud caught on the mountains: a layer half way up, in ragged banks with clear air between them, thicker the nearer it is to a slope (known by where the ray ends)
vec4 slope_cloud(vec3 eye, vec3 d, float dist, float j) {
    if (t.cling.x <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);
    float lo = t.cling.y - t.cling.z * 1.6, hi = t.cling.y + t.cling.z * 2.4, dy = abs(d.y) < 1e-4 ? 1e-4 : d.y, a = (lo - eye.y) / dy, b = (hi - eye.y) / dy, t0 = max(min(a, b), 0.0), t1 = min(max(a, b), min(dist, 1700.0));
    if (t1 <= t0) return vec4(0.0, 0.0, 0.0, 1.0);
    g_air = true; float T = 1.0, mu = dot(d, t.sun.xyz), ph = 0.34 + 0.8 * pow(max(mu, 0.0), 6.0); vec3 sum = vec3(0.0); int n = int(t.cling.w); float L = t1 - t0, w = t.fog.z, land = dist < 4e3 ? 1.0 : 0.0;
    for (int i = 0; i < n; i++) {
        float s = t0 + L * (float(i) + j) / float(n); vec3 p = eye + d * s;
        float big = textureLod(s_noise, vec3((p.x - w * 1.5) / 640.0, 0.31, (p.z - w) / 520.0), 0.0).r, rag = textureLod(s_noise, vec3((p.x - w * 2.0) / 118.0, p.y / 56.0 - w / 90.0, (p.z - w * 1.3) / 104.0), 0.0).r, fine = textureLod(s_noise, vec3((p.x - w * 2.4) / 37.0, p.y / 24.0 - w / 40.0, (p.z - w) / 33.0), 0.0).r;
        float y = p.y - t.cling.y + (big - 0.5) * 34.0 + (rag - 0.5) * 16.0, h = y / (y > 0.0 ? t.cling.z * 1.5 : t.cling.z * 0.8);
        float k = smoothstep(0.47, 0.70, big * 0.60 + rag * 0.27 + fine * 0.13 + 0.13 * land * exp(-(dist - s) / 90.0) - 0.05 - 0.34 * h * h) * smoothstep(20.0, 110.0, s) * smoothstep(1700.0, 900.0, s);
        if (k <= 0.0) continue;
        float al = 1.0 - exp(-t.cling.x * k * L / float(n)); sum += (t.sunc.rgb * ph * mix(0.55, 1.0, smoothstep(-0.8, 0.6, h)) + t.amb.rgb * 0.95) * (T * al); T *= 1.0 - al;
        if (T < 0.02) { T = 0.0; break; }
    }
    return vec4(sum, T);
}
vec4 mists(vec3 eye, vec3 d, float dist, float j) { vec4 a = valley_mist(eye, d, dist, j), b = slope_cloud(eye, d, dist, j); return eye.y > t.fog.y + 9.0 ? vec4(b.rgb + a.rgb * b.a, a.a * b.a) : vec4(a.rgb + b.rgb * a.a, a.a * b.a); }

float bg_more = 0.0;     // (added to the clouds' noise: who has no last frame to average with looks again)
// the background: the sky, the sun's disc, the clouds in front of them; as light, exposed
// under water: what a ray meets, seen through it. col: what lies at the ray's end (light, exposed), dist: how far. The surface from below: straight up a round window onto the world above, past that a mirror of the deep;
// on the bed the light that the waves gather; the light fades with every metre, red first
vec3 over(vec2 p) {                                             // the waves over the eye: the slope, the height (two of the three sizes of water_px.glsl's sea)
    vec2 q = vec2(dot(p, t.usea.xy), dot(p, vec2(-t.usea.y, t.usea.x))); const float c = cos(0.47), s = sin(0.47);
    vec4 a = textureLod(s_sea, vec3(q * t.sq[1].x + t.sq[1].yz, t.sq[1].w), 0.0) * vec4(5.0, 1.5, 1.5, 1.0), b = textureLod(s_sea, vec3(vec2(c * q.x + s * q.y, c * q.y - s * q.x) * t.sq[2].x + t.sq[2].yz, t.sq[2].w), 0.0) * vec4(5.0, 1.5, 1.5, 1.0);
    vec2 g = a.yz * t.usea.z * t.sq[1].x * 180.0 + vec2(c * b.y - s * b.z, s * b.y + c * b.z) * t.usea.w * 180.0 * t.sq[2].x; return vec3(t.usea.xy * g.x + vec2(-t.usea.y, t.usea.x) * g.y, a.r * t.usea.z + b.r * t.usea.w);
}
vec3 dive(vec3 eye, vec3 d, float dist, vec3 col) {
    const int pond_ = int(-t.usea.z + 0.5);      // (GEO_POND_: green with algae, brown with mud or peat, pale with rock flour)
    vec3 deep = (pond_ <= 0 ? vec3(0.010, 0.105, 0.135) : pond_ == 3 ? vec3(0.036, 0.070, 0.020) : pond_ == 1 ? vec3(0.055, 0.150, 0.150) : pond_ == 5 ? vec3(0.030, 0.110, 0.120) : vec3(0.075, 0.045, 0.018)) * t.uw.w * exp(-0.045 * (t.uw.y - eye.y)), a = (pond_ <= 0 || pond_ == 1 || pond_ == 5 ? vec3(3.4, 1.0, 0.80) : pond_ == 3 ? vec3(1.6, 0.8, 2.6) : vec3(0.9, 1.3, 2.2)) * t.uw.x; float up = d.y > 1e-3 ? (t.uw.y - eye.y) / d.y : 1e9;
    vec3 far_ = deep * (0.35 + 0.95 * smoothstep(-0.7, 0.9, d.y));
    if (up < dist + 4.0 && t.usea.z > 0.0) {      // the real waves, from below
        vec3 o = vec3(0.0); for (int i = 0; i < 4; i++) { o = over((eye + d * up).xz); up = mix(up, max(t.uw.y + o.z / (1.0 + 0.01 * up) - eye.y, 0.01) / d.y, 0.7); }
        if (up < dist) {
            float calm = 1.0 / (1.0 + 0.02 * up); vec3 n = normalize(vec3(-o.xy * calm, 1.0)).xzy; float c = dot(d, n), k = smoothstep(0.62, 0.70, c), w = dot(o.xy, -t.sun.xz) * calm;
            vec3 r = reflect(d, -n), low = deep * (0.30 + 1.15 * smoothstep(-0.75, 0.1, r.y));      // (past the window it mirrors the deep: each wave another piece of it)
            col = mix(low * (1.0 + 1.9 * clamp(w * 3.2 + 1.5 * (dot(o.xy, d.xz) * calm), -0.40, 1.6)), col * 0.95 * (0.35 + 0.65 * smoothstep(0.62, 0.85, c)) + deep * 1.2 * max(w, 0.0), k); dist = up; up = -1.0;
        } else up = 1e9;
    }
    if (up < 0.0) {} else if (up < dist) {
        vec2 p = (eye + d * up).xz; float w = wnoise(p * 0.55 + t.uw.z * 0.5, 91u) + 0.6 * wnoise(p * 1.7 - t.uw.z * 0.8, 92u) + 0.35 * wnoise(p * 4.3 + t.uw.z * 1.3, 93u) - 0.975, k = smoothstep(0.60, 0.72, d.y + 0.34 * w / (1.0 + 0.03 * up));
        col = mix(far_ * (1.0 + 2.6 * max(w, 0.0) - 0.5 * max(-w, 0.0)), col * 0.95 + deep * (1.4 * max(w, 0.0)), k); dist = up;
    } else {
        vec3 q = eye + d * dist; float under = max(t.uw.y - q.y, 0.0), fade = exp(-dist * 0.02) * smoothstep(0.0, 0.5, under) * exp(-under * 0.07); vec2 p = q.xz + q.y * 0.4;
        p += (vec2(wnoise(p * 1.1 + t.uw.z * 0.45, 94u), wnoise(p * 1.1 - t.uw.z * 0.45, 95u)) - 0.5) * 1.1; float c = pow(1.0 - abs(2.0 * wnoise(p * 1.5 + t.uw.z * 0.3, 96u) - 1.0), 6.0) + 0.7 * pow(1.0 - abs(2.0 * wnoise(p.yx * 2.4 - t.uw.z * 0.35, 97u) - 1.0), 6.0);
        if (t.more.x > 0.5) c = 0.206 + (min(caustic((q.xz + q.y * 0.4) / 2.3, t.uw.z), 6.0) - 1.0) * 0.19 / (1.0 + dist * dist * 0.0016);
        col *= exp(-under * a * 0.8) * (1.0 + (c * 3.4 - 0.7) * fade * (pond_ > 1 ? 0.15 : 1.0));
    }
    vec3 T = exp(-dist * a), res = col * T + far_ * (1.0 - T);
    // shafts of light: where the waves over it gather the sun, followed down along its way
    if (t.sun.y > 0.05 && t.usea.z > 0.0) {
        float s = 0.0, j = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * t.d.z, vec2(0.06711056, 0.00583715)))); vec2 b = t.sun.xz / max(1.33 * sqrt(1.0 - (1.0 - t.sun.y * t.sun.y) / 1.77), 0.3) * 1.0;
        for (int i = 0; i < 5; i++) { float r = min(dist, 26.0) * (float(i) + j) / 5.0; vec3 q = eye + d * r; float h = t.uw.y - q.y; if (h < 0.0) continue; vec2 p = q.xz + b * h; float n = wnoise(p * 0.42 + t.uw.z * 0.16, 98u) * 0.62 + wnoise(p * 1.15 - t.uw.z * 0.27, 99u) * 0.38; s += pow(smoothstep(0.42, 0.86, n), 2.0) * exp(-0.055 * (h + r)); }
        res += deep * s * (0.36 * min(dist, 26.0) / 26.0) * (0.5 + 2.2 * pow(max(dot(d, t.sun.xyz), 0.0), 4.0)) * 2.2;
    }
    return res;
}
float h_bolt(float x) { return fract(sin(x * 12.9898) * 43758.5453); }
float zig(float y, float s) { float o = 0.0, a = 0.085, q = 9.0; for (int i = 0; i < 4; i++) { float u = y * q + s, k = floor(u), f = u - k; o += a * (mix(h_bolt(k + float(i) * 17.0), h_bolt(k + 1.0 + float(i) * 17.0), f) - 0.5); a *= 0.45; q *= 2.3; } return o; }      // a jagged line: how far aside it is at the height y
vec3 background(vec2 uv) {
    vec2 nd = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    vec4 a = t.inv_vp * vec4(nd, 0.0, 1.0), b = t.inv_vp * vec4(nd, 1.0, 1.0);
    vec3 eye = a.xyz / a.w, d = normalize(b.xyz / b.w - eye);
    vec3 col = sky_radiance(d, t.sun.xyz, t.sunc.rgb, t.sun.w, t.sky_h, t.sky_z, t.sky_g, t.air0, t.air1);
    if (t.sky_g.w > 0.0 && (ns.light.w <= 0.0 || dot(t.sun.xyz, ns.sun.xyz) > 0.99)) {                                              // the sun's disc (the look's sun_disc scales its size), hidden below the horizon; far brighter than the sky: the film and the bloom make the glare of it
        float r = 0.0047 * t.sky_g.w, cs = dot(d, t.sun.xyz);
        col += t.sunc.rgb * (60.0 * smoothstep(cos(r * 1.6), cos(r), cs) * smoothstep(0.0, 0.03, d.y));
    }
    col += ns.light.w > 0.0 ? night_sky(d, ns.light.rgb, ns.light.w) : vec3(0.0);
    // high ice clouds: thin, combed out by the wind, far above the others; the sun shines through them
    if (t.cl.y > 0.0 && d.y > 0.02) {
        vec2 q = (eye.xz + d.xz * (8500.0 / d.y)) * 0.00011 + t.cl2.xy * 0.00004;
        float w = cl_fbm(q * 0.55 + 3.7, 3);
        vec2 c = vec2(dot(q, vec2(0.82, 0.57)) * 0.55, dot(q, vec2(-0.57, 0.82)) * 2.4) + (w - 0.5) * 1.6;
        float ci = smoothstep(0.50, 0.86, cl_fbm(c * 1.9, 4) * 0.75 + w * 0.35) * smoothstep(0.02, 0.25, d.y);
        float mu = dot(d, t.sun.xyz);
        vec3 lc = t.sunc.rgb * (0.30 + 0.9 * pow(max(mu, 0.0), 12.0)) + t.amb.rgb * 0.7;
        col = mix(col, lc, ci * 0.42);
        float an = degrees(acos(clamp(mu, -1.0, 1.0))); if (an > 19.0 && an < 34.0) {      // the ice in them bends the light by 22 degrees and more, red least: a ring round the sun, sharp inside; and when the sun is low, a bright spot at its own height to each side
            vec3 e = vec3(an) - vec3(21.6, 22.0, 22.5), ring = smoothstep(-0.7, 0.25, e) * exp(-max(e, 0.0) * 0.42); float low = t.sun.y, side = 22.0 / max(sqrt(1.0 - low * low), 0.3), off = degrees(asin(clamp(d.y, -1.0, 1.0)) - asin(clamp(low, -1.0, 1.0))), dog = exp(-off * off * 0.9) * smoothstep(0.62, 0.35, low); vec3 g = vec3(an) - side * vec3(0.985, 1.0, 1.02); vec3 spot = smoothstep(-0.8, 0.2, g) * exp(-max(g, 0.0) * 0.8) * dog;
            float ice = smoothstep(0.34, 0.66, cl_fbm(c * 0.9 + 3.0, 3) * 0.6 + w * 0.5) * smoothstep(0.03, 0.12, d.y) * smoothstep(0.02, 0.12, low); col += t.sunc.rgb * (0.060 * ring + 0.30 * spot) * ice; }
    }
    float j = fract(bg_more + 52.9829189 * fract(dot(floor(uv / t.p.xy) + 5.588238 * mod(t.d.z, 64.0), vec2(0.06711056, 0.00583715))));      // (interleaved gradient noise, another one each frame: the history averages it)
    vec4 c = clouds_march(eye, d, t.sun.xyz, t.sunc.rgb, t.amb.rgb, t.cl, t.cl2, int(t.d.w) % 100, j);
    vec4 m = mists(eye, d, 1e5, j);
    if (t.sunc.w > 0.0) c.rgb += t.sunc.rgb * rainbow(d, t.sun.xyz) * t.sunc.w * smoothstep(-0.02, 0.06, d.y);
    vec3 sky = col * c.a + c.rgb;
    if (t.air1.w > 2.5) {                                       // a sandstorm: the sky is gone behind it, browner toward the ground, a paler patch where the sun stands; thicker and thinner veils pass
        float s_ = sqrt(clamp(t.air1.w - 3.0, 0.0, 1.0)), up_ = smoothstep(0.0, 0.75, d.y); vec2 q = d.xz / (max(d.y, 0.0) + 0.25) * 0.8 - t.lean.xy * t.lean.z * 0.10; float v_ = cl_fbm(q, 3); float y_ = dot(t.amb.rgb, vec3(0.30, 0.50, 0.20)) * 0.72;
        sky = mix(sky, AIR_SAND * y_ * mix(1.0, 0.62 + 0.55 * v_, 0.35 + 0.65 * up_) * (1.0 + 0.9 * pow(max(dot(d, t.sun.xyz), 0.0), 24.0)), s_ * mix(0.985, 0.90, up_));
    }
    if (t.more.y > 0.0) {                                       // a gale: no gap is left; low rags of cloud drive over the grey, and at the horizon hangs the rain
        vec2 q = d.xz / (max(d.y, 0.0) + 0.09) * 0.55 + t.cl2.xy * 0.0016; float a = cl_fbm(q, 4), b = cl_fbm(q * 2.7 + 5.1, 3), y = 0.55 * dot(sky, vec3(0.30, 0.50, 0.20)) + 0.45 * dot(t.amb.rgb, vec3(0.30, 0.50, 0.20)), rag = smoothstep(0.38, 0.64, a * 0.75 + b * 0.25);
        sky = mix(sky, vec3(0.86, 0.98, 1.10) * y * mix(0.50, 0.92, rag) * mix(0.80, 1.0, smoothstep(0.0, 0.10, d.y)), 0.92 * t.more.y);
    }
    if (t.bolt.x > 0.0 && d.y > -0.02) {                        // lightning, some kilometres off: the clouds over it light up from inside, and a forked thread comes down out of them
        float across = d.x * t.bolt.z - d.z * t.bolt.y, ahead = d.x * t.bolt.y + d.z * t.bolt.z; if (ahead > 0.0) {
            float y = d.y / ahead, x = across / ahead, s = t.bolt.w * 7.31, px = 1.2 * t.p.y, k = t.bolt.x; sky += vec3(0.62, 0.70, 1.0) * k * 0.55 * exp(-x * x * 3.0 - (y - 0.30) * (y - 0.30) * 9.0) * (0.5 + 0.9 * cl_fbm(vec2(x, y) * 4.0 + s, 3));
            for (int i = 0; i < 3 && y < 0.34; i++) {           // (the trunk, and two arms that leave it on the way down and end in the air)
                float f = float(i), y0 = i == 0 ? 0.34 : 0.27 - 0.09 * h_bolt(s + f), y1 = i == 0 ? -0.02 : y0 - 0.10 - 0.08 * h_bolt(s + f + 3.0); if (y > y0 || y < y1) continue;
                float w = zig(y, s) + (i == 0 ? 0.0 : (y0 - y) * (h_bolt(s + f * 5.0) - 0.5) * 2.6 + zig(y * 1.3, s + 11.0 * f) - zig(y0 * 1.3, s + 11.0 * f)), e = abs(x - w) / px;
                sky += vec3(0.80, 0.86, 1.0) * k * (i == 0 ? 1.0 : 0.45 * (y - y1) / (y0 - y1)) * (9.0 * exp(-e * e * 1.4) + 0.35 * exp(-e * 0.22)) * smoothstep(0.34, 0.29, y);
            }
        }
    }
    return (sky * m.a + m.rgb + shafts(eye, d, 1e6, uv)) * t.d.y;
}

// the history between its pixels: a Catmull-Rom filter (4 x 4 texels in five bilinear looks, the corners left out). A plain bilinear look blurs a little, and as each frame looks at the last one's,
// a moving camera saw everything soft
#ifndef TAA_STILL
#define TAA_STILL 0.35
#define TAA_MOVE 0.12
#define TAA_LONG 0.7
#endif
vec3 sharp(sampler2D s, vec2 uv) {
    vec2 sz = t.sq[3].zw, p = uv * sz, c = floor(p - 0.5) + 0.5, f = p - c;
    if (dot(abs(f), vec2(1.0)) < 0.01) return WAS_(s, uv).rgb;       // (nothing moves)
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w = w1 + w2;
    vec2 a = (c - 1.0) / sz, b = (c + w2 / w) / sz, d = (c + 2.0) / sz;
    vec4 r = vec4(WAS_(s, b).rgb, 1.0) * (w.x * w.y) + vec4(WAS_(s, vec2(b.x, a.y)).rgb, 1.0) * (w.x * w0.y) + vec4(WAS_(s, vec2(b.x, d.y)).rgb, 1.0) * (w.x * w3.y)
           + vec4(WAS_(s, vec2(a.x, b.y)).rgb, 1.0) * (w0.x * w.y) + vec4(WAS_(s, vec2(d.x, b.y)).rgb, 1.0) * (w3.x * w.y);
    return max(r.rgb / r.a, vec3(0.0));
}

// (the first frame must not touch the old picture: a new texture can hold anything, and 0 times 'not a number' is not 0)
vec3 averaged(vec3 c) { if (t.p.z >= 1.0) return c; return mix(WAS_(s_hist, v_uv).rgb, c, t.p.z); }
void main() {
    vec2 px = t.p.xy;
    float z0 = NOW_(s_depth, v_uv).r;
    float zl0 = lin(z0);                                                // (the derivatives are taken here, outside any branch)
    vec2 slope = vec2(dFdx(zl0), dFdy(zl0)) / px;                       // view distance per uv step, along the screen axes
    float aob = z0 < 1.0 ? ao_blur(v_uv, z0, slope) : 1.0;
    if (t.q.w > 1.5) { o_col = vec4(vec3(SCR(s_ao, v_uv, t.more.zw).r), 1.0); return; }
    if (t.q.w > 0.5) { o_col = vec4(vec3(aob), 1.0); return; }
    vec3 beam = vec3(0.0);
    vec3 bg = vec3(0.0);                                 // the background, where this pixel or a neighbour shows it
    bool sky0 = z0 >= 1.0 && t.sun.w > 0.0, solid = false, open_ = sky0;
    float zs[9]; { vec2 e = 0.5 * px; vec4 a = NOW4_(s_depth, v_uv - e, 0), b = NOW4_(s_depth, v_uv + e, 0); zs[0] = a.w; zs[1] = a.z; zs[3] = a.x; zs[4] = z0; zs[5] = b.z; zs[7] = b.x; zs[8] = b.y; zs[2] = NOW_(s_depth, v_uv + vec2(px.x, -px.y)).r; zs[6] = NOW_(s_depth, v_uv + vec2(-px.x, px.y)).r; }      // (this pixel's and its neighbours', kept for below)
    { bool far_ = max(max(max(zs[0], zs[1]), max(zs[2], zs[3])), max(max(zs[5], zs[6]), max(zs[7], zs[8]))) >= 1.0, near_ = min(min(min(zs[0], zs[1]), min(zs[2], zs[3])), min(min(zs[4], zs[5]), min(zs[6], min(zs[7], zs[8])))) < 1.0; if (far_ || z0 >= 1.0) open_ = t.sun.w > 0.0; solid = near_; }
    // open sky: nine tenths of what is shown there are the last frames'. So in each frame only every other square of 8 x 8 pixels looks through the clouds, and the ones between keep what they had, turned with the camera
    if (sky0 && !solid && t.p.w > 0.5 && t.p.w < 1.5 && t.p.z < 1.0 && t.uw.x <= 0.0 && t.q.w < 0.5) {
        ivec2 b_ = ivec2(gl_FragCoord.xy) >> 3; if (((b_.x + b_.y + int(t.d.z)) & 1) == 0 && NOW_(s_alb, v_uv).a > 0.995) {
            vec4 w = t.inv_vp * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, 1.0, 1.0), hc = t.prev_vp * (w / w.w); vec2 huv = vec2(hc.x / hc.w * 0.5 + 0.5, 0.5 - hc.y / hc.w * 0.5);
            if (hc.w > 0.0 && all(greaterThanEqual(huv, vec2(0.0))) && all(lessThanEqual(huv, vec2(1.0)))) { vec4 h = WAS_(s_chist, huv); if (h.a > 0.995) { o_now = vec4(h.rgb, 1.0); o_ill = vec4(h.rgb, 6e4); o_col = vec4(h.rgb, 1.0); o_move = vec4(huv - v_uv - mo_get(NOW_(s_alb, v_uv)) * vec2(0.5, -0.5), 6e4, 6e4); return; } }
        }
    }
    if (open_) bg = hdr_enc(background(v_uv)); vec3 w_eye = vec3(0.0), w_d = vec3(0.0);
    bool wet_ = t.uw.x > 0.0; float line_ = 0.0;
    if (t.uw.x > 0.0) { vec2 nd = vec2(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0); vec4 a = t.inv_vp * vec4(nd, 0.0, 1.0), b = t.inv_vp * vec4(nd, 1.0, 1.0); w_eye = a.xyz / a.w; w_d = normalize(b.xyz / b.w - w_eye);
        if (t.lens.x > 0.0) {                                   // half in the water: it climbs a little up the glass, and its edge there is a dark line with a bright one over it
            float h = t.lens.z - w_eye.y - w_d.y * t.lens.y + t.lens.w * nd.x + 0.0035 * sin(nd.x * 5.0 + t.uw.z * 2.3) + 0.0020 * sin(nd.x * 13.0 - t.uw.z * 3.1); wet_ = h > 0.0; line_ = exp(-h * h * 90000.0) - 0.8 * exp(-(h + 0.006) * (h + 0.006) * 160000.0); }
        if (open_ && wet_) bg = hdr_enc(dive(w_eye, w_d, 1e8, hdr_dec(min(bg, vec3(0.985))))); }
    float still = NOW_(s_alb, v_uv).a;                       //               // 1; less where something small and quick is in front (small.frag): last frame's picture knows nothing of it
    const bool veil_ = t.amb.w > 0.0 && still < 1.0 && still > 0.55; const float sky_ = veil_ ? 2.0 * still - 1.0 : still;      // (haze and smoke write half of what they cover (plume.frag): bright haze before a bright sky was more than all the light there is)
    o_move = vec4(0.0, 0.0, -1.0, 6e4); const float quick = still < 0.62 ? 0.34 : 1.0; o_now = vec4(1.0);      // (two bits of alpha: something small and quick is in front here)
    if (sky0 && !solid) {                                // open sky: last frame's, turned with the camera (it is infinitely far), smooths the clouds' steps
        vec3 col = bg; if (veil_) col = bg * sky_ + NOW_(s_cur, v_uv).rgb;      // (haze before the sky is slow and soft: both are smoothed together. Without that the clouds behind it stood there in dots)
        if (t.p.w > 1.5) {                               // an average of many frames that stand still (r_set_accumulate)
            if (still < 1.0 && !veil_) col = col * still + NOW_(s_cur, v_uv).rgb;
            o_ill = vec4(averaged(col), 6e4); o_col = vec4(o_ill.rgb, 1.0); return;
        }
        bool known = false;
        if (t.p.w > 0.5 && t.p.z < 1.0) {
            vec4 w = t.inv_vp * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, 1.0, 1.0), hc = t.prev_vp * (w / w.w);
            vec2 huv = vec2(hc.x / hc.w * 0.5 + 0.5, 0.5 - hc.y / hc.w * 0.5); if (hc.w > 0.0) o_move = vec4(huv - v_uv - mo_get(NOW_(s_alb, v_uv)) * vec2(0.5, -0.5), 6e4, 6e4);
            if (hc.w > 0.0 && all(greaterThanEqual(huv, vec2(0.0))) && all(lessThanEqual(huv, vec2(1.0)))) {
                vec4 h = WAS_(s_chist, huv);
                if (h.a > 0.995) { col = mix(clamp(h.rgb, col - 0.2, col + 0.2), col, 0.08); known = true; }      // (alpha 1: it was sky there too)
            }
        }
        if (!known && t.p.w > 0.5 && !wet_ && !veil_) for (int i = 1; i < 4; i++) { bg_more = 0.25 * float(i); col = mix(col, hdr_enc(background(v_uv)), 1.0 / float(i + 1)); }      // (new in the picture: at the edge one turns to, behind what has moved on, after a jump. One look a pixel stood there as dots)
        if (still < 1.0 && !veil_) col = col * still + NOW_(s_cur, v_uv).rgb;      // (the target was black behind it)
        o_now = vec4(col, quick); o_ill = vec4(col, 6e4); o_col = vec4(col, still > 0.995 || veil_ ? 1.0 : 0.5);      // (not to be taken for sky by the next frame: drops left trails)
        return;
    }
    vec3 acol = alb_at(v_uv), ac = alb_div(acol);
    vec3 cc = sky0 ? bg * sky_ + (still < 1.0 ? NOW_(s_cur, v_uv).rgb : vec3(0.0)) : NOW_(s_cur, v_uv).rgb * ao_enc(aob);   // the colour; c is the light (colour / albedo)
    vec4 vm = vec4(0.0, 0.0, 0.0, 1.0); const float ao_ = ao_enc(aob);
    if (line_ != 0.0) { bg *= 1.0 - 0.55 * line_; }
    if ((wet_ || t.lens.x > 0.0) && !sky0) {      // (half out of the water as well: the light of a moment ago was the water's)
        vec4 b = t.inv_vp * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, z0, 1.0); float d_ = length(b.xyz / b.w - w_eye); if (still < 0.6) d_ = min(d_, 2.5);      /* (specks and bubbles keep no depth of their own) */ if (wet_) cc = hdr_enc(dive(w_eye, w_d, d_, hdr_dec(min(cc, vec3(0.985))))); cc *= 1.0 - 0.55 * line_; o_now = vec4(cc, quick);
        vec2 huv = v_uv; vec4 hc = t.prev_vp * (b / b.w); if (hc.w > 0.0) { huv = vec2(hc.x / hc.w * 0.5 + 0.5, 0.5 - hc.y / hc.w * 0.5); if (t.p.w > 0.5) o_move = vec4(huv - v_uv, hc.w, min(lin(z0), 6e4)); } bool in_ = t.p.w > 0.5 && all(greaterThanEqual(huv, vec2(0.0))) && all(lessThanEqual(huv, vec2(1.0)));
        vec3 h = in_ ? clamp(WAS_(s_chist, huv).rgb, cc - 0.05, cc + 0.05) : cc, o = mix(h, cc, max(t.p.z, 0.22)); if (t.p.w > 1.5) o = averaged(cc); o_ill = vec4(t.p.w > 1.5 ? o : o / ac, min(lin(z0), 6e4)); o_col = vec4(o, 0.0); return;      // (soft everywhere: a plain history does)
    }
    if (!sky0 && (t.mist.x > 0.0 || t.fog.x > 0.0 || t.cling.x > 0.0 || t.sunc.w > 0.0)) {
        vec4 a = t.inv_vp * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, 0.0, 1.0), b = t.inv_vp * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, z0, 1.0);
        vec3 e = a.xyz / a.w, r = b.xyz / b.w - e;
        float dl = length(r), j = t.d.z > 1000.0 ? 0.5 : fract(52.9829189 * fract(dot(floor(v_uv / t.p.xy) + 5.588238 * mod(t.d.z, 64.0), vec2(0.06711056, 0.00583715))));
        vm = mists(e, r / max(dl, 1e-3), dl, j); vm.rgb *= t.d.y;
        if (t.sunc.w > 0.0 && dl > 60.0) cc = hdr_enc(hdr_dec(cc) + t.sunc.rgb * rainbow(r / dl, t.sun.xyz) * t.sunc.w * t.d.y * (1.0 - exp(-(dl - 60.0) / 500.0)));
        if (vm.a < 1.0) cc = hdr_enc(hdr_dec(cc) * vm.a + vm.rgb);
        beam = hdr_enc(hdr_dec(cc) + shafts(e, r / max(dl, 1e-3), dl, v_uv) * t.d.y) - cc;
        cc += beam;
    }
    if (t.p.w > 1.5) { o_ill = vec4(averaged(cc), min(z0 < 1.0 ? lin(z0) : 6e4, 6e4)); o_col = vec4(o_ill.rgb, 0.0); return; }      // (each pixel the plain mean of all it saw: every frame looks through another place in it)
    o_now = vec4(cc, quick);
    vec3 c = cc / ac;
    vec3 mn = c, mx = c, cmn = cc, cmx = cc, near_ = vec3(0.0); float nw = 0.0;
    float zc = z0, edge = 0.0;
    vec2 zuv = v_uv;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec2 o = v_uv + vec2(x, y) * px;
        float z = zs[(y + 1) * 3 + x + 1]; vec4 al = NOW_(s_alb, o);
        if (z < zc) { zc = z; zuv = o; }                 // the closest neighbour's depth: edges follow the foreground
        if (al.a < 0.62 && al.a < still - 0.3) continue;               // (something small and quick is in front of that one: its colour is nothing this pixel may keep. A slow leaf passed from pixel to pixel that way, and drew a tail)
        vec3 sc = z >= 1.0 && open_ ? bg : NOW_(s_cur, o).rgb * ao_;
        vec3 an = alb_of(al.rgb);
        vec3 s = sc / alb_div(an);
        float sw = abs(lin(z) - zl0) < 0.12 * zl0 + 0.1 ? 1.0 : 0.02; near_ += sc * sw; nw += sw;      // (what lies around it at its own distance)
        mn = min(mn, s); mx = max(mx, s); cmn = min(cmn, sc); cmx = max(cmx, sc);
        edge = max(edge, max(abs(an.r - acol.r), max(abs(an.g - acol.g), abs(an.b - acol.b))));       // an edge between surfaces: the light of one is not the light of the other (a sky is another)
    }
    if (vm.a < 0.999) { vec3 a = hdr_enc(hdr_dec(cmn) * vm.a + vm.rgb), b = hdr_enc(hdr_dec(cmx) * vm.a + vm.rgb), m = 0.02 + abs(b - cmx) * 0.5; cmn = a - m; cmx = b + m; }      // (what the history may be, seen through the same mist)
    cmx += beam * 2.5;            // (the shafts are noisy, a few steps a frame: the history may be anywhere between none of them and rather more than this frame's, and so averages them)
    // (light that hangs in the air is not the surface's: kept as light / albedo, that of a dark pixel came back on a pale one many times too bright, as sparks along every edge)
    bool colour_hist = t.d.x < 0.5 || g_air || edge > 0.12;       // (no demodulation, or an edge: blend the colour itself, as before)
    float blend = mix(1.0, t.p.z, still);
    vec3 col = c;
    if (t.p.w > 0.5 && zc < 1.0) {
        vec4 w = t.inv_vp * vec4(zuv.x * 2.0 - 1.0, 1.0 - zuv.y * 2.0, zc, 1.0);
        w /= w.w;
        vec4 hc = t.prev_vp * w;
        vec2 huv = vec2(hc.x / hc.w * 0.5 + 0.5, 0.5 - hc.y / hc.w * 0.5);
        huv = v_uv + (huv - zuv) - mo_get(NOW_(s_alb, zuv)) * vec2(0.5, -0.5);                        // only the motion of the closest neighbour, applied to this pixel (its position is not ours: a static camera must give huv == v_uv)
        if (hc.w > 0.0) o_move = vec4(huv - v_uv, hc.w, z0 < 1.0 ? min(lin(zc), 6e4) : 6e4);
        if (t.d.z < 1000.0 && hc.w > 0.0 && all(greaterThanEqual(huv, vec2(0.0))) && all(lessThanEqual(huv, vec2(1.0)))) {
            // a blade's tip or a leaf thinner than a pixel is in one frame and not in the next: the neighbourhood of this frame alone would throw out what the last frames knew of it. So the bounds are taken
            // a little wider where the picture stands still, less where it moves (there the wrong history would trail)
            // what something nearer covered a frame ago has no history: the trunk that was there would trail over it
            float gone = 0.92; vec4 was = SCR4(s_hist, huv, t.sq[3].zw, 3); float own = lin(z0) + hc.w - lin(zc), bare_ = z0 < 1.0 ? 1.0 - smoothstep(0.78, 0.90, max(max(was.x, was.y), max(was.z, was.w)) / max(own, 0.1)) : 0.0;
            if (bare_ > 0.0) {                                  // (= super.frag: what was in front may still be close by, only too thin for this frame)
                vec2 e = 1.5 * px; vec4 a_ = NOW4_(s_depth, v_uv - e, 0), b_ = NOW4_(s_depth, v_uv + e, 0), f_ = NOW4_(s_depth, v_uv + vec2(e.x, -e.y), 0), g_ = NOW4_(s_depth, v_uv + vec2(-e.x, e.y), 0), m_ = min(min(a_, b_), min(f_, g_));
                bare_ *= 1.0 - smoothstep(0.78, 0.90, max(max(was.x, was.y), max(was.z, was.w)) / max(lin(min(min(m_.x, m_.y), min(m_.z, m_.w))), 0.1));
            }
            if (min(min(was.x, was.y), min(was.z, was.w)) < 0.0) { bare_ = 1.0; gone = 1.0; }      // (something small and quick was here: a falling leaf left a row of itself over the trees, one for each frame)
            blend = mix(blend, max(blend, gone), bare_); if (bare_ > 0.0) { vec3 fresh = mix(cc, clamp(near_ / nw + (cc - NOW_(s_cur, v_uv).rgb * ao_enc(aob)), cmn, cmx), 0.7 * bare_); c += (fresh - cc) / ac; cc = fresh; }      // (and as one frame alone is rough, its neighbours lend it theirs)
            float slow = 1.0 - smoothstep(0.0, 1.5, length((huv - v_uv) / px)); vec3 more = (cmx - cmn) * mix(TAA_MOVE, TAA_STILL, slow); cmn -= more; cmx += more; blend *= mix(1.0, TAA_LONG, slow * still);
            if (colour_hist) col = mix(clamp(sharp(s_chist, huv), cmn, cmx), cc, blend) / ac;
            else {
                // a pixel whose colour is saturated (a very bright light) has lost its light: colour / albedo then jumps with every texel of the albedo's detail and the neighbourhood is wide
                // and wrong. There the history is kept as it is (not clamped to that neighbourhood) and trusted more, so the detail does not sparkle
                vec3 hh = sharp(s_hist, huv);
                float satur = smoothstep(0.9, 1.0, max(cc.r, max(cc.g, cc.b)));
                col = mix(mix(clamp(hh, mn, mx), hh, satur), c, blend * (1.0 - 0.75 * satur));
            }
        }
    }
    o_ill = vec4(col, min(z0 < 1.0 ? lin(z0) : 6e4, 6e4) * (still < 0.62 ? -1.0 : 1.0));      // (a: how far away it was, to know next frame what has just been uncovered; below 0: something small and quick was in front of it, which the next frame must not keep)
    o_col = vec4(col * ac, 0.0);                         // (alpha 0: not open sky)
}
