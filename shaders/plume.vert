#version 450
#extension GL_GOOGLE_include_directive : require
#include "canopy.glsl"
#include "smoke.glsl"
// what rises: smoke, flames with their sparks, steam, a geyser, a volcano's ash, blobs of lava. src/fire.c says where, the rest follows from the time: no buffer and no simulation
layout(set = 0, binding = 0) uniform sampler2D s_hm;
layout(set = 0, binding = 1) uniform sampler2D s_can;
layout(set = 1, binding = 0) uniform S { mat4 vp; vec4 cam; vec4 rt, up; vec4 sun, sunc, amb; vec4 box; vec4 wind; vec4 hp; vec4 can0, can1; } u;      // = sock.vert's
layout(set = 1, binding = 1) uniform F { vec4 f[48]; } l;       // two for each: its foot, its kind | its size (m), how strong it is, a number of its own, how many puffs
layout(location = 0) out vec2 v_q;
layout(location = 1) out vec4 v_c;                              // the light of the sky, how solid
layout(location = 2) out vec4 v_s;                              // the sun's; w: the pattern's own number
layout(location = 3) out vec4 v_g;                              // what glows by itself; w: 0 a puff, 1 a tongue of flame, 2 a spark or a drop
layout(location = 4) out vec3 v_l;                              // toward the sun, as the picture has it: right, up, to the eye
#define NIGHT (1.0 - smoothstep(0.03, 0.25, dot(u.amb.rgb, vec3(0.4))))      // (by night the eye is wide open: the same flame came out white, without its colours)
uint sh(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float h01(uint x) { return float(sh(x) & 0xffffffu) / 16777216.0; }
float land(vec2 p) { return u.hp.x + u.hp.y * textureLod(s_hm, p / u.hp.z + 0.5, 0.0).r; }
void none() { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); v_q = vec2(0.0); v_c = v_s = v_g = vec4(0.0); v_l = vec3(0.0); }
void main() {
    int row = int(fract(l.f[1].w) * 128.0 + 0.5), k = gl_InstanceIndex % row, w = gl_InstanceIndex / row; vec4 a = l.f[w * 2], b = l.f[w * 2 + 1]; int kind = int(a.w + 0.5), N = int(b.w); float Z = b.x, t = u.cam.w;
    if (k >= N || b.y <= 0.0) { none(); return; }
    const vec2 T[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0)); vec2 q = T[gl_VertexIndex], shape = vec2(1.0);
    uint h0 = sh(uint(k) * 0x9E3779B1u + uint(b.z * 977.0)), h; vec3 P = a.xyz, W = vec3(u.wind.x, 0.0, u.wind.y) * u.wind.z, glow = vec3(0.0); float size = 0.0, solid = 0.0, tint = 1.0, tongue = 0.0, life, n, f, s; vec3 col = vec3(0.80);
    if (kind == 0) {                                            // smoke from a chimney or over a fire: one square round its whole way. All the rest is plume.frag's
        if (k > 0) { none(); return; } vec3 F = cross(u.up.xyz, u.rt.xyz), W = vec3(u.wind.x, 0.0, u.wind.y) * u.wind.z; float L_ = smoke_life(Z), zf = max(dot(P - u.cam.xyz, F), 0.3); vec2 lo = vec2(1e9), hi = vec2(-1e9);
        for (int j = 0; j < 4; j++) { float s_ = L_ * float(j * j) / 9.0, r_ = 1.35 * smoke_wide(s_, Z) + 0.07 * s_; vec3 c = P + vec3(0.0, smoke_up(s_, Z), 0.0) + W * smoke_out(s_) - u.cam.xyz; float z_ = dot(c, F); if (z_ < 1.2 * r_ + 0.2) { lo = vec2(-4.0 * zf); hi = vec2(4.0 * zf); break; }
            vec2 e = vec2(dot(c, u.rt.xyz), dot(c, u.up.xyz)); float m = zf / z_, m2 = zf / (z_ - r_); lo = min(lo, min((e - r_) * m, (e - r_) * m2)); hi = max(hi, max((e + r_) * m, (e + r_) * m2)); }
        vec2 e = mix(lo, hi, q * 0.5 + 0.5); vec3 X = u.cam.xyz + F * zf + u.rt.xyz * e.x + u.up.xyz * e.y; float lit = canopy_sun(s_can, P + vec3(0.0, 2.0, 0.0), u.can0, u.can1); for (int j = 0; j < 4; j++) { vec3 g = P + vec3(0.0, 2.0, 0.0) + u.sun.xyz * (8.0 * pow(3.0, float(j))); lit = min(lit, clamp((g.y - land(g.xz)) * 0.25 + 0.5, 0.0, 1.0)); }
        if (fract(a.w) > 0.1) lit = 0.45 + 0.55 * max(lit, canopy_sun(s_can, P + vec3(0.0, 7.0, 0.0), u.can0, u.can1));      // (haze goes up into the light, and it is lit from all round)
        v_q = vec2(0.0); v_c = vec4(Z, b.y, b.z, lit); v_s = vec4(W.x, W.z, fract(a.w) > 0.1 ? 1.0 : 0.0, 0.0); v_g = vec4(P, 6.0); v_l = X; gl_Position = u.vp * vec4(X, 1.0); return;
    }
    #define BORN(L) life = L; n = t / life + float(k) / float(N) + 0.3 * h01(h0); f = fract(n); h = sh(h0 + uint(int(floor(n))) * 0x85ebca6bu); s = f * life; float r1 = h01(h + 1u), r2 = h01(h + 2u), r3 = h01(h + 3u), r4 = h01(h + 4u); vec3 out_ = vec3(cos(6.2832 * r1), 0.0, sin(6.2832 * r1));
    if (kind == 1) {                                     // a fire: tongues of flame, sparks, and over them a little smoke
        if (k < N * 5 / 8) {                                    // one sheet that stands up and turns to the eye: its tongues are plume.frag's
            float row = fract(a.w) > 0.1 ? 1.0 : 0.0, w_ = row * (float(k) - 2.0); if (k > int(row) * 4) { none(); return; } if (row > 0.5) { P += vec3(cos(b.z), 0.0, sin(b.z)) * w_ * 0.36 * Z + vec3(-sin(b.z), 0.0, cos(b.z)) * (k % 2 == 0 ? 0.16 : -0.16) * Z; Z *= 0.86 + 0.40 * h01(uint(k) * 7u + 3u) - 0.05 * abs(w_); }
            float y = q.y * 0.5 + 0.5, d_ = distance(P, u.cam.xyz); vec3 X = P + vec3(0.0, (y * 2.7 - 0.10) * Z, 0.0) + u.rt.xyz * q.x * Z * 0.95 + W * (0.20 * y * y * Z) + normalize(u.cam.xyz - P) * min(0.30 * Z, 0.3 * d_);
            v_q = q; v_c = vec4(Z, row, W.xz * 0.20); v_s = vec4(P, b.z + w_ * 7.3); v_l = X; v_g = vec4(vec3(smoothstep(0.3, 1.2, d_ / Z) * b.y * u.sunc.w * mix(mix(1.0, 0.085, NIGHT), 0.45, clamp(dot(u.amb.rgb, vec3(0.8)), 0.0, 1.0))), 1.0); gl_Position = u.vp * vec4(X, 1.0); return;
        } else if (k < N * 6 / 8) { BORN(1.6) float in_ = mix(0.22, 1.0, smoothstep(0.50, 0.60, Z)); P += out_ * Z * (0.15 + 0.55 * f) * r2 + vec3(sin(s * 7.0 + 9.0 * r3) * 0.12 * in_, Z * 0.6 + (1.1 + 1.6 * r4) * s * in_, cos(s * 6.0 + 9.0 * r2) * 0.12 * in_) + W * 0.6 * s * in_;      // (a hearth or a torch stands under a roof: its sparks go out low)
            if (Z < 0.18) { none(); return; } size = 0.011 + 0.010 * r3; glow = mix(vec3(1.0, 0.16, 0.02), vec3(1.0, 0.42, 0.08), 1.0 - f) * mix(16.0, 1.3, NIGHT) * (1.0 - f) * (0.55 + 0.45 * sin(s * 23.0 + 40.0 * r4)) * step(r1, 0.75); solid = 0.02; tongue = 2.0;
        } else { BORN(5.0) P += vec3(0.0, Z * 1.3 + 1.15 * s, 0.0) + W * 0.8 * s * s / (s + 1.5) + out_ * 0.10 * s; size = Z * (0.35 + 0.30 * s) * (0.8 + 0.4 * r3); solid = 0.11 * smoothstep(0.0, 0.30, f) * pow(1.0 - f, 1.4); col = vec3(0.34); glow = vec3(1.0, 0.35, 0.10) * 0.20 * exp(-s * 2.2); }
    } else if (kind == 2) {                                     // steam over hot water: it hangs low, drifts and is gone
        BORN(5.5 + 3.0 * h01(h0 + 5u)) P += out_ * Z * sqrt(r2) + vec3(0.0, 0.1 + (0.30 + 0.55 * r3) * s, 0.0) + W * 0.45 * s; size = min(Z, 7.0) * (0.20 + 0.12 * s) * (0.7 + 0.6 * r4) + 0.25; solid = 0.30 * smoothstep(0.0, 0.25, f) * pow(1.0 - f, 1.3); col = vec3(0.95);
    } else if (kind == 3) {                                     // a geyser: every couple of minutes a column of hot water and steam. Z: how high it goes
        float T_ = 60.0, c = fract((t + b.z * 37.0) / T_) * T_, on = smoothstep(0.0, 1.5, c) * (1.0 - smoothstep(9.0, 15.0, c)), pulse = 0.72 + 0.28 * sin(c * 2.1) * sin(c * 0.9);
        if (k < N / 2) { BORN(1.9 + 0.7 * h01(h0 + 5u)) float e = c - s; e = smoothstep(0.0, 1.2, e) * (1.0 - smoothstep(8.0, 13.0, e)); if (e < 0.02) { none(); return; } float v = sqrt(2.0 * 9.81 * Z) * sqrt(e) * pulse * (0.55 + 0.5 * r2); P += vec3(0.0, v * s - 4.9 * s * s, 0.0) + out_ * (0.10 + v * 0.045 * r3) * s + W * 0.25 * s * s; size = Z * (0.022 + 0.030 * f) * (0.7 + 0.8 * r4) + 0.10; shape = vec2(0.8, 1.6); solid = 0.75 * (1.0 - 0.6 * f) * e; col = vec3(1.05); if (P.y < a.y - 0.3) solid = 0.0; }
        else { BORN(9.0) float e = c - s; e = smoothstep(0.0, 2.0, e) * (1.0 - smoothstep(11.0, 17.0, e)); float idle = 0.12 * step(0.5, r1); P += vec3(0.0, Z * (0.25 + 0.65 * r2) * e + (0.5 + 1.2 * r3) * s, 0.0) + W * 0.9 * s + out_ * 0.12 * Z * f; size = (Z * 0.05 + 0.4) * (0.6 + 1.9 * f) * (0.35 + 0.65 * e); solid = 0.42 * max(e, idle) * smoothstep(0.0, 0.15, f) * pow(1.0 - f, 1.5); col = vec3(0.97); }
    } else if (kind == 4) {                                     // a volcano's ash: it boils up out of the crater, leans over with the wind high up, and spreads
        BORN(70.0) float up = Z * 5.2 * (1.0 - exp(-s * 0.055)), hi = up / Z; P += vec3(0.0, up, 0.0) + W * (s * s * 0.075) * (0.5 + Z * 0.015) + out_ * Z * (0.10 + 0.20 * hi) * r2 + vec3(sin(s * 0.10 + 6.0 * r3), 0.0, cos(s * 0.09 + 6.0 * r4)) * Z * 0.05 * hi;
        size = Z * (0.24 + 0.34 * hi) * (0.7 + 0.6 * r3); solid = 0.93 * smoothstep(0.0, 0.03, f) * pow(1.0 - f, 0.85); col = mix(vec3(0.17, 0.155, 0.145), vec3(0.42, 0.40, 0.38), smoothstep(0.1, 1.0, f)); glow = vec3(1.0, 0.22, 0.05) * 1.6 * exp(-hi * 3.4) * (0.6 + 0.4 * sin(t * 1.3 + r1 * 6.0));
    } else if (kind == 7) {                                     // a shoal: they swim round together, each on its own ring, and turn as one
        float r1 = h01(h0 + 1u), r2 = h01(h0 + 2u), r3 = h01(h0 + 3u), R = Z * (0.55 + 0.75 * r1), an = t * 0.55 / (0.55 + 0.75 * r1) + 1.9 * r2 + 0.3 * sin(t * 0.4 + 6.0 * r3); vec3 D = vec3(-sin(an), 0.10 * cos(t * 0.5 + 6.0 * r2), cos(an)), C = P + vec3(cos(an) * R, 1.3 * (r3 - 0.5) * Z * 0.8 + 0.2 * sin(t * 0.7 + 6.0 * r2), sin(an) * R);
        C += vec3(sin(t * 0.09 + b.z), 0.0, cos(t * 0.07 + b.z)) * 3.0; float len = (0.12 + 0.13 * r2) * smoothstep(1.6, 3.2, distance(C, u.cam.xyz)); if (len < 0.01) { none(); return; } C += D * q.x * len + vec3(0.0, 1.0, 0.0) * q.y * len * 0.42 + cross(D, vec3(0.0, 1.0, 0.0)) * (0.10 * len * sin(t * 11.0 + 6.0 * r3 + q.x * 2.0) * (0.4 - 0.6 * q.x));
        v_q = q; v_c = vec4(u.amb.rgb * u.sunc.w * mix(vec3(0.30, 0.36, 0.40), vec3(0.55, 0.50, 0.36), step(0.8, r1)), 1.0); v_s = vec4(u.sunc.rgb * u.sunc.w * 0.35, 0.0); v_l = vec3(0.0); v_g = vec4(0.0, 0.0, 0.0, 4.0); gl_Position = u.vp * vec4(C, 1.0); return;
    } else if (kind == 6) {                                     // a lighthouse: two beams that go round in half a minute, made of long soft pieces, and the lamp itself, which flashes when a beam points here
        float an = t * 0.2094 * 2.0; vec3 D = vec3(cos(an), -0.012, sin(an)) * (k % 2 == 0 ? 1.0 : -1.0), E = u.cam.xyz - P; int seg = k / 2; float at_ = pow(max(dot(normalize(E), D), 0.0), 600.0);
        if (k < 2) { size = 0.9 + 5.0 * at_; float d = length(E), px = size / d * u.rt.w, m = max(1.5 / px, 1.0); size *= m; glow = vec3(1.0, 0.86, 0.58) * (2.0 + 26.0 * at_) / m * b.y; P += u.rt.xyz * q.x * size + u.up.xyz * q.y * size; v_q = q; v_c = v_s = vec4(0.0); v_g = vec4(glow * u.sunc.w, 2.0); v_l = vec3(0.0); gl_Position = u.vp * vec4(P, 1.0); return; }
        float a0 = pow(float(seg - 1) / 14.0, 1.6) * 420.0, a1 = pow(float(seg) / 14.0, 1.6) * 420.0; if (seg > 14) { none(); return; } a0 = max(a0, 0.4);
        float along = mix(a0, a1, q.y * 0.5 + 0.5), wide = 0.7 + 0.030 * along; vec3 X = P + D * along, S_ = cross(D, u.cam.xyz - X); float ls = length(S_); S_ /= max(ls, 1e-3); X += S_ * q.x * wide; float end = 1.0 - ls / max(length(u.cam.xyz - X), 1e-3);
        v_q = vec2(q.x, 0.0); v_c = v_s = vec4(0.0); v_l = vec3(0.0); v_g = vec4(vec3(1.0, 0.88, 0.64) * 0.032 * b.y * u.sunc.w * exp(-along * 0.0065) / (0.6 + 0.012 * along) * (1.0 - 0.7 * end), 3.0); gl_Position = u.vp * vec4(X, 1.0); return;
    } else if (kind == 9) {                                     // sand that streams off the crest of a dune: a low veil that leaves along the crest and comes down behind it. Z: how much of the crest
        float gust = smoothstep(0.35, 0.95, u.wind.z) * (0.25 + 0.75 * smoothstep(0.25, 0.8, 0.5 + 0.5 * sin(t * 0.31 + b.z) + 0.25 * sin(t * 0.83 + 2.0 * b.z))); if (gust < 0.02) { none(); return; } const vec3 D = vec3(0.940, 0.0, 0.342), A_ = vec3(-0.342, 0.0, 0.940);
        BORN(1.7 + 1.1 * h01(h0 + 5u)) P += A_ * Z * (2.0 * r1 - 1.0) + D * (-1.5 + (3.2 + 2.0 * r2) * s); P.y += 0.25 + 2.1 * s * (0.30 + r3) - 0.50 * s * s;
        size = 0.30 + 0.70 * s; shape = vec2(2.3, 0.55); solid = 0.42 * gust * smoothstep(0.0, 0.12, f) * pow(1.0 - f, 1.3); col = vec3(0.80, 0.47, 0.24);
    } else {                                                    // blobs of lava thrown out of the crater
        BORN(3.4 + 1.2 * h01(h0 + 5u)) float burst = 0.5 + 0.5 * sin(t * 0.7 + b.z) * sin(t * 0.31), v = sqrt(2.0 * 9.81 * Z) * (0.45 + 0.55 * r2) * (0.55 + 0.45 * burst); P += vec3(0.0, v * s - 4.9 * s * s, 0.0) + out_ * v * 0.30 * r3 * s; size = Z * (0.010 + 0.020 * r4 * r4) + 0.05; glow = mix(vec3(1.0, 0.50, 0.12), vec3(0.9, 0.10, 0.01), f) * 9.0 * (1.0 - 0.7 * f); solid = 0.6; tongue = 2.0; if (P.y < land(P.xz)) { none(); return; }
    }
    solid *= b.y; glow *= b.y; vec3 d = P - u.cam.xyz; float dist = length(d), px = size / dist * u.rt.w; d /= dist;
    if (tongue > 1.5) { float m = max(0.60 / px, 1.0); size *= m; glow *= min(1.0, 1.5 / (m * m)) * (kind == 1 ? smoothstep(0.05, 0.16, px) : 1.0); solid /= m; } else { float near_ = smoothstep(0.5, 1.7, dist / max(size, 0.15)); solid *= near_; glow *= near_; }
    if (kind != 4 && tongue < 0.5) solid *= smoothstep(-0.4, 0.7, (P.y - land(P.xz)) / size);
    if (solid < 0.003 && max(glow.r, glow.g) < 0.01) { none(); return; }
    vec3 L = u.sun.xyz; float lit = kind == 4 ? 1.0 : canopy_sun(s_can, P, u.can0, u.can1);
    for (int j = 0; j < 4; j++) { vec3 g = P + vec3(0.0, 1.0, 0.0) + L * (8.0 * pow(3.0, float(j))); lit = min(lit, clamp((g.y - land(g.xz)) * 0.25 + 0.5, 0.0, 1.0)); }
    float mu = dot(d, L), an = 6.2832 * h01(h0 + 21u) * (1.0 - min(tongue, 1.0)) + (tongue < 0.5 ? (h01(h0 + 22u) - 0.5) * 0.25 * s / max(life * 0.1, 1.0) : 0.0); vec2 e = q * shape * size;
    P += u.rt.xyz * e.x + (tongue > 0.5 && tongue < 1.5 ? vec3(0.0, 1.0, 0.0) : u.up.xyz) * e.y;
    v_q = mat2(cos(an), sin(an), -sin(an), cos(an)) * q; vec2 lr = mat2(cos(an), sin(an), -sin(an), cos(an)) * vec2(dot(L, u.rt.xyz), dot(L, u.up.xyz)); v_l = vec3(lr, -mu);
    v_c = vec4(u.amb.rgb * 0.70 * col * u.sunc.w, solid); v_s = vec4(u.sunc.rgb * col * lit * (0.62 + 1.3 * pow(max(mu, 0.0), 6.0) * (kind == 4 ? 0.2 : 1.0)) * u.sunc.w, h01(h + 9u) * 40.0); v_g = vec4(glow * u.sunc.w * mix(1.0, 0.35, clamp(dot(u.amb.rgb, vec3(0.8)), 0.0, 1.0)), tongue);
    gl_Position = u.vp * vec4(P, 1.0);
}
