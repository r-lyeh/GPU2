#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "screen.glsl"
// the last step on the internal image, on a copy, so the history never sees it: from the scene's light to the picture. Bloom (the lens spreads what is brighter than white), exposure, the film's curve,
// contrast, saturation, warm highlights against cool shadows, a vignette, grain.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_col;
layout(set = 2, binding = 0) uniform sampler2D s_img;
layout(set = 2, binding = 1) uniform sampler2D s_bloom;
layout(set = 2, binding = 2) uniform sampler2D s_depth;
layout(set = 3, binding = 0) uniform G {
    vec4 p;                 // xy: texel size, z: bloom strength, w: vignette
    vec4 q;                 // exposure, contrast, saturation, warmth
    vec4 r;                 // x: 1 for a debug view (shown as it is), y: the film (0: ACES, saturated and hard; 1: AgX, bright colours go pale as on film), z: grain, w: the grain's seed
    vec4 s;                 // x: how much the darks are opened up (0: not), y: the light under which that begins, z: how little colour the eye sees in the dark (0: all), w: the sensor's noise
    vec4 t;                 // x: how much the shade goes blue green and the sun's side yellow green, y: how much a still picture is sharpened (0: not), z: 1: no dithering, w: 1: jagged edges smoothed
    vec4 h;                 // the air over hot ground: x: how much it trembles (in heights of the picture; 0: not), y: where the horizon is, z: the time
    vec4 z;                 // xy: 1 / (x * depth + y) is how far away a pixel is, zw: the depth's size
} g;
#define LK(s, uv) SCR(s, uv, 1.0 / g.p.xy)

vec3 aces(vec3 c) { return pow(clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0), vec3(1.0 / 2.2)); }
// AgX (Troy Sobotka), the polynomial fit by Benjamin Wrensch, with a little more contrast than its base look
vec3 agx(vec3 c) {
    const mat3 M = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 I = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    vec3 x = clamp((log2(max(M * c, vec3(1e-6))) + 12.47393) / (4.026069 + 12.47393), 0.0, 1.0), x2 = x * x, x4 = x2 * x2;
    x = 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
    x = pow(max(x, vec3(0.0)), vec3(1.38));
    float y = dot(x, vec3(0.2126, 0.7152, 0.0722));
    return clamp(I * (y + 1.25 * (x - y)), 0.0, 1.0);
}
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }

// the debug views (src/view.c): a number as a colour, and the scale along the lower edge with a mark at 1, 2, 4 .. (cost: at every 10000 instructions)
vec3 heat(float x) { x = clamp(x, 0.0, 1.0) * 6.0; const vec3 C[7] = vec3[7](vec3(0.02, 0.02, 0.05), vec3(0.10, 0.15, 0.75), vec3(0.05, 0.65, 0.75), vec3(0.15, 0.75, 0.15), vec3(0.95, 0.90, 0.10), vec3(0.95, 0.15, 0.05), vec3(1.0)); int i = min(int(x), 5); return mix(C[i], C[i + 1], x - float(i)); }
vec3 level_(float v) { v = clamp(v * 2.0 - 1.0, -1.0, 1.0); return v < 0.0 ? mix(vec3(0.15, 0.75, 0.20), vec3(0.10, 0.15, 0.90), -v) : v < 0.5 ? mix(vec3(0.15, 0.75, 0.20), vec3(0.95, 0.90, 0.10), v * 2.0) : mix(vec3(0.95, 0.90, 0.10), vec3(0.95, 0.10, 0.05), v * 2.0 - 1.0); }
vec3 view(vec3 e, int k) {
    bool bar = v_uv.y > 0.975; float x = v_uv.x, full = k == 1 ? 6.0 : k == 3 ? 8.0 : 16.0;
    if (k == 5 || k == 7) return e;
    if (k == 6) return bar ? level_(x) : e.b > 0.1 ? vec3(e.b * 0.8) : e.r <= 0.0 ? vec3(0.0) : level_(e.r);
    float v = bar ? x : sqrt(k == 1 ? e.r : k == 3 ? e.b : e.g);
    if (bar) { float t = x * x * full, w = 2.0 * x * g.p.x * full; if (k == 1) { if (abs(t - round(t)) < w && t > 0.5) return vec3(0.0); } else if (abs(t - exp2(round(log2(max(t, 0.5))))) < w) return vec3(0.0); }
    return heat(v);
}

// FXAA (after Timothy Lottes, in its short form): where the light changes sharply, a look along the edge instead of across it
float lum_(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 fxaa(vec3 m) {
    vec2 px = g.p.xy; vec3 nw = LK(s_img, v_uv + vec2(-0.5, -0.5) * px).rgb, ne = LK(s_img, v_uv + vec2(0.5, -0.5) * px).rgb, sw = LK(s_img, v_uv + vec2(-0.5, 0.5) * px).rgb, se = LK(s_img, v_uv + vec2(0.5, 0.5) * px).rgb;
    float a = lum_(nw), b = lum_(ne), c = lum_(sw), d = lum_(se), o = lum_(m), lo = min(o, min(min(a, b), min(c, d))), hi = max(o, max(max(a, b), max(c, d))); if (hi - lo < max(0.03, hi * 0.10)) return m;
    vec2 dir = vec2((c + d) - (a + b), (a + c) - (b + d)); dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + max((a + b + c + d) * 0.03125, 0.0078)), -8.0, 8.0) * px;
    vec3 A = 0.5 * (LK(s_img, v_uv + dir * (1.0 / 3.0 - 0.5)).rgb + LK(s_img, v_uv + dir * (2.0 / 3.0 - 0.5)).rgb), B = 0.5 * A + 0.25 * (LK(s_img, v_uv - dir * 0.5).rgb + LK(s_img, v_uv + dir * 0.5).rgb); float l = lum_(B);
    return l < lo || l > hi ? A : B;
}

void main() {
    vec2 v_uv_ = v_uv;
    if (g.h.x > 0.0) {                                           // hot air rises off the ground and bends what lies far behind it: near the horizon, and only what is far
        float y = (v_uv.y - g.h.y) / 0.045, k = exp(-y * y); if (k > 0.02) { float far = 1.0 / max(g.z.x * SCR(s_depth, v_uv, g.z.zw).r + g.z.y, 1e-6); k *= smoothstep(45.0, 220.0, far); float T = g.h.z, x = v_uv.x * g.p.y / g.p.x;
            v_uv_ += g.h.x * k * vec2(0.45 * g.p.x / g.p.y, 1.0) * vec2(sin(x * 170.0 + T * 5.1 + 2.1 * sin(v_uv.y * 390.0 + T * 7.3)), sin(x * 83.0 - T * 3.7 + 1.7 * sin(v_uv.y * 250.0 + T * 5.9 + 1.0))); } }
    vec3 e = LK(s_img, v_uv_).rgb; if (g.t.w > 0.5 && g.r.x < 0.5) e = fxaa(e);
    if (g.r.x > 1.5) { o_col = vec4(view(e, int(g.r.x + 0.5) - 1), 1.0); return; }
    if (g.r.x > 0.5) { o_col = vec4(e, 1.0); return; }
    if (g.t.y > 0.0) {                                           // the mean of many frames weighs all of a pixel alike, which is a little soft: what it took from the finest detail is given back, never brighter or darker than what lies around by much
        vec3 a = LK(s_img, v_uv_ + vec2(g.p.x, 0.0)).rgb, b = LK(s_img, v_uv_ - vec2(g.p.x, 0.0)).rgb, c = LK(s_img, v_uv_ + vec2(0.0, g.p.y)).rgb, d = LK(s_img, v_uv_ - vec2(0.0, g.p.y)).rgb;
        vec3 lo = min(e, min(min(a, b), min(c, d))), hi = max(e, max(max(a, b), max(c, d))), o = (hi - lo) * 0.15; e = clamp(e + g.t.y * (4.0 * e - a - b - c - d), max(lo - o, vec3(0.0)), hi + o);
    }
    vec3 lin = hdr_dec(e);
    vec4 bl = SCR(s_bloom, v_uv, min(vec2(textureSize(s_bloom, 0)), floor((1.0 / g.p.xy + 1.01) * 0.5)));                            // (bloom.frag, made at the size that the scene was drawn in)
    lin += bl.rgb * g.p.z;
    vec2 d = v_uv - 0.5;
    lin *= g.q.x * (1.0 - g.p.w * dot(d, d) * 3.0);               // (the vignette is the lens': less light, before the film)
    if (g.s.x > 0.01) {                                          // the shade of an evening opened up. By the light round the pixel, not the pixel's own, so that leaves and blades keep their contrast
        float y = bl.a * g.q.x;
        lin *= 1.0 + g.s.x / (1.0 + pow(y / g.s.y, 1.5));
    }
    if (g.s.z > 0.0) { float y = dot(lin, vec3(0.2, 0.6, 0.2)); lin = mix(lin, y * vec3(0.72, 0.92, 1.30), g.s.z / (1.0 + y * y * 14.0)); }       // (night: the rods see no colour, and blue best)
    vec3 c = mix(aces(lin), g.r.y > 0.0 ? agx(lin) : vec3(0.0), g.r.y);
    c = mix(c, c * c * (3.0 - 2.0 * c), g.q.y);                  // contrast
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(luma), c, g.q.z);                               // saturation
    c *= mix(vec3(1.0 - 0.5 * g.q.w, 1.0, 1.0 + 0.5 * g.q.w), vec3(1.0 + 0.5 * g.q.w, 1.0, 1.0 - 0.5 * g.q.w), luma);    // warm lights, cool shadows
    if (g.t.x > 0.0) {                                           // the light of a green valley: the sky fills the shade, the sun gilds the rest. What has no colour (rock, snow, cloud) hardly changes, and what is bright not at all
        float sat = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b)), k = g.t.x * smoothstep(0.02, 0.16, sat) * smoothstep(-0.02, 0.05, c.g - c.b), dark = smoothstep(0.42, 0.10, luma), sunny = smoothstep(0.24, 0.52, luma) * smoothstep(0.92, 0.70, luma);
        c = mix(c, c * vec3(0.80, 1.00, 1.22), 0.75 * k * dark); c = mix(c, c * vec3(1.06, 1.04, 0.84), 0.75 * k * sunny);
    }
    // the sensor: photons are counted, so what is dark is noisy, more so with a longer exposure (g.s.w), and there each colour by itself. A pixel's noise is half its neighbours': the colours were filled in between them
    vec2 px = floor(v_uv / g.p.xy), sd = g.r.w * vec2(17.13, 9.71);
    vec3 n = vec3(hash(px + sd), hash(px + 31.7 + sd), hash(px + 71.3 + sd)) + 0.6 * vec3(hash(px + vec2(1, 0) + sd), hash(px + vec2(32.7, 31.7) + sd), hash(px + vec2(71.3, 72.3) + sd)) - 0.8;
    float gray = dot(n, vec3(0.33)) * 1.5, dk = 1.0 - luma;
    c += vec3(gray) * (g.r.z * (0.35 + luma * (1.0 - luma) * 2.6)) + mix(vec3(gray), n, 0.55 * dk) * g.s.w * 0.016 * (0.25 + 0.75 * dk * dk) * smoothstep(0.0, 0.10, luma + 0.03);
    // dithering, so that skies and fog do not go in bands: a noise of less than a colour step, each colour its own (Iestyn's of Portal 2, seven instructions; Alex Vlachos, "Advanced VR Rendering", GDC 2015)
    if (g.t.z < 0.5) { vec3 d = vec3(dot(vec2(131.0, 312.0), px + g.r.w)); c += (fract(d / vec3(103.0, 71.0, 97.0)) - 0.5) * (0.375 * 2.0 / 255.0); }
    o_col = vec4(clamp(c, 0.0, 1.0), 1.0);
}
