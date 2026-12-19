#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "smoke.glsl"
// a puff of smoke, a tongue of flame, a spark (plume.vert)
layout(location = 0) in vec2 v_q;
layout(location = 1) in vec4 v_c;
layout(location = 2) in vec4 v_s;
layout(location = 3) in vec4 v_g;
layout(location = 4) in vec3 v_l;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 3, binding = 0) uniform C { vec4 t, cam, sun, sunc, amb; } u;           // x: the time, y: 1: no frames are gathered, z: the steps through smoke; the eye; toward the sun; its light, the exposure; the sky's
float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vn(vec2 p) { vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }
float h3(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
float n3(vec3 p) { vec3 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); return mix(mix(mix(h3(i), h3(i + vec3(1, 0, 0)), f.x), mix(h3(i + vec3(0, 1, 0)), h3(i + vec3(1, 1, 0)), f.x), f.y), mix(mix(h3(i + vec3(0, 0, 1)), h3(i + vec3(1, 0, 1)), f.x), mix(h3(i + vec3(0, 1, 1)), h3(i + vec3(1, 1, 1)), f.x), f.y), f.z); }
// how thick the smoke is at o (its place across the plume, in widths) and s seconds after it left. What left together stays together: the pattern goes with it, and boils a little
// (fp: how much of the plume's width a pixel covers: what is finer than that is left out, or it stands there as grains)
float thick(vec2 o, float s, float t, float seed, float fp) {
    vec3 q = vec3(o * (1.10 + 0.05 * s), (s - t) * (0.95 / (1.0 + 0.045 * s)) + seed); q.xy += 0.12 * sin(vec2(1.7, 2.3) * t * 0.35 + q.z); float w2 = 1.0 - smoothstep(0.10, 0.34, fp), w3 = 1.0 - smoothstep(0.04, 0.14, fp), n = n3(q * 1.15);
    q.xy += (n - 0.5) * 0.9; float m = w2 > 0.0 ? mix(0.5, n3(q * 2.7 + 5.0), w2) : 0.5, h = w3 > 0.0 ? mix(0.5, n3(q * 6.3 + 1.0), w3) : 0.5; n = n * 0.58 + m * 0.29 + h * 0.13; return smoothstep(-0.05, 0.75, 1.0 - length(o) + 1.75 * (n - 0.54)); }
float thick0(vec2 o, float s, float t, float seed) { vec3 q = vec3(o * (1.10 + 0.05 * s), (s - t) * (0.95 / (1.0 + 0.045 * s)) + seed); q.xy += 0.12 * sin(vec2(1.7, 2.3) * t * 0.35 + q.z); return smoothstep(-0.05, 0.75, 1.0 - length(o) + 1.75 * (n3(q * 1.15) - 0.54)); }      // (its large lumps alone: what shades the rest)
void smoke() {
    float Z = v_c.x, seed = v_c.z, L = smoke_life(Z), t = u.t.x; vec2 W = v_s.xy; vec3 A = v_g.xyz, rd = normalize(v_l - u.cam.xyz), rx = dFdx(rd), ry = dFdy(rd), ro = u.cam.xyz - A; float w = length(W); vec2 wd = w > 0.01 ? W / w : vec2(1.0, 0.0);
    vec2 E = vec2(smoke_up(L, Z), w * smoke_out(L)), D = normalize(E); vec3 D3 = vec3(wd.x * D.y, D.x, wd.y * D.y), side = vec3(-wd.y, 0.0, wd.x); float len = dot(E, D), big = smoke_wide(L, Z) * 1.3;
    float t0 = 0.05, t1 = 1e4; { vec3 lo = min(vec3(0.0), vec3(W.x * smoke_out(L), E.x, W.y * smoke_out(L))) - big, hi = max(vec3(0.0), vec3(W.x * smoke_out(L), E.x, W.y * smoke_out(L))) + big, ir = 1.0 / (rd + vec3(equal(rd, vec3(0.0))) * 1e-6), a = (lo - ro) * ir, b = (hi - ro) * ir, m = min(a, b), M = max(a, b); t0 = max(max(max(m.x, m.y), m.z), t0); t1 = min(min(M.x, M.y), M.z); }
    float pw = max(length(rx), length(ry)); if (t1 <= t0) discard;
    float j = (u.t.y > 0.5 ? 0.0 : mix(0.4, 1.0, v_s.z)) * fract(52.9829189 * fract(dot(gl_FragCoord.xy + (u.t.y > 0.5 ? 0.0 : 5.588238 * mod(floor(t * 60.0), 64.0)), vec2(0.06711056, 0.00583715)))), k = t0, T = 1.0, mu = dot(rd, u.sun.xyz), hz = v_s.z; vec3 c = vec3(0.0), sun = u.sunc.rgb * v_c.w * (1.0 + 0.25 * v_s.z) * (0.42 + 0.30 * mu * mu + mix(0.40, 0.08, v_s.z) * pow(max(mu, 0.0), 6.0)); bool first = true;
    for (int i = 0; i < int(u.t.z * (1.0 - 0.45 * hz)) && k < t1 && T > 0.03; i++) {
        vec3 p = ro + rd * k; float g = clamp(dot(p, D3), 0.0, len), s = L * g / len;
        for (int n = 0; n < 3; n++) { float e = exp(-0.32 * s), f = (smoke_up(s, Z) * D.x + w * smoke_out(s) * D.y) - g, df = ((0.80 + 0.35 * Z) * e + 0.16) * D.x + w * 1.05 * s * (s + 5.0) / ((s + 2.5) * (s + 2.5)) * D.y; s = clamp(s - f / max(df, 0.05), 0.0, L); }
        float R = smoke_wide(s, Z), wob = 0.055 * s; vec3 C = vec3(W.x * smoke_out(s), smoke_up(s, Z), W.y * smoke_out(s)) + vec3(sin((s - t) * 0.55 + seed), 0.5 * sin((s - t) * 0.8 + 2.0 * seed), cos((s - t) * 0.47 + seed * 1.7)) * wob, o = p - C; float r = length(o), out_ = r - 1.25 * R;
        if (out_ > 0.0) { k += max(out_ * 0.85, 0.16 * R + 0.015); continue; }
        float st = mix(0.21, 0.30, hz) * R + 0.008 * k; if (first) { first = false; k += st * j; continue; }
        vec3 up_ = normalize(cross(side, D3)); vec2 q = vec2(dot(o, side), dot(o, up_)) / R, l2 = vec2(dot(u.sun.xyz, side), dot(u.sun.xyz, up_)); float f = s / L, d = (hz > 0.5 ? smoothstep(1.22, 0.45, length(q)) * smoothstep(0.0, 1.0, 1.15 - length(q) * 1.05 + 1.5 * (n3(vec3(q * 0.75 + 0.15 * sin(vec2(0.5, 0.6) * t + s), (s - t * 0.45) * 0.42 + seed)) - 0.5) + 0.5 * (n3(vec3(q * 2.0, (s - t * 0.45) * 1.0 + seed * 1.7)) - 0.5)) : thick(q, s, t, seed, k * pw / R)) * smoothstep(0.0, mix(0.05, 0.42, hz), f + 0.02 * (1.0 - hz)) * pow(1.0 - f, 1.35);
        if (d > 0.004) {
            float sh = hz > 0.5 ? 0.25 : 0.62 * thick0(q + l2 * 0.40, s, t, seed) + 0.62 * thick0(q + l2 * 0.95, s, t, seed), a = 1.0 - exp(-d * v_c.y * st * mix(1.45, 0.42, hz) / R * (1.0 + 1.6 * (1.0 - hz) * (1.0 - f) * (1.0 - f))); vec3 alb = mix(vec3(0.36, 0.39, 0.46), vec3(0.60, 0.595, 0.59), smoothstep(0.0, 0.45, f)); alb = mix(alb, vec3(0.92), hz);      // (haze: thin, and white from the ground up)
            c += T * a * alb * (sun * exp(-2.3 * sh * (0.45 + 0.55 * (1.0 - f))) * (0.75 + 0.5 * clamp(dot(q, l2), -1.0, 1.0)) + u.amb.rgb * mix(1.0, 0.45, hz) * (0.62 + 0.20 * clamp(q.y * up_.y, -1.0, 1.0)));
            T *= 1.0 - a;
        }
        k += st;
    }
    float a = 1.0 - T; if (a < 0.006) discard; o_col = vec4(hdr_enc(c / a * u.sunc.w) * a, a); o_alb = vec4(vec3(a), a * 0.5);
}
// a fire: tongues that rise from a broad bed, part, and are pinched off at their tops; nearly white where it is hottest, deep in and low down, red where it goes out
void flames() {
    float y = v_q.y * 0.5 + 0.5, x = v_q.x, Z = v_c.x, T = u.t.x * 1.15 / sqrt(max(Z, 0.08)), sd = v_s.w; vec2 p = vec2(x * 0.95, y * 2.7);
    float n1 = vn(p * vec2(1.9, 1.1) + vec2(sd, -T * 1.35)), n2 = vn(p * vec2(4.1, 2.2) + vec2(sd + 7.0, -T * 2.3)), n3 = vn(p * vec2(8.6, 4.0) + vec2(sd + 3.0, -T * 3.6));
    float X = x + ((n1 - 0.5) * 1.05 + (n2 - 0.5) * 0.40) * smoothstep(0.02, 0.8, y), tall = 0.50 + 0.50 * vn(vec2(X * 2.6 + sd, T * 0.55)) * (1.0 - 0.35 * X * X), h = y / tall, w = 0.74 * (1.0 - pow(clamp(h, 0.0, 1.0), 1.4)) * mix(0.80, 1.0, smoothstep(0.0, 0.16, y));
    float v = 1.0 - abs(X) / max(w, 0.02) - (n2 * 0.55 + n3 * 0.45 - 0.22) * (0.25 + 1.25 * h), px_ = max(abs(dFdx(x)), abs(dFdy(y)) * 1.4), sf = clamp(px_ * 9.0, 0.0, 1.0), a = smoothstep(0.02, 0.24 + 0.55 * sf, v) * smoothstep(0.0, 0.05, y) * smoothstep(1.0, 0.93 - 0.35 * sf, h) * smoothstep(0.0, 1.0, w / max(px_ * 1.3, 1e-4));      // (px_: how much of it a pixel covers: a torch's flame is some ten pixels wide, and its tips, finer than one, stood there as steps)
   
    if (v_c.y > 0.5) a *= smoothstep(0.02, 0.10, y - 0.11 * x * x - 0.05 * n2);      // (in a row: each with a round foot, not a straight edge along them all)
    if (a < 0.05) discard;                          // (nothing half there: over the sky a pixel is taken for as much as it covers, and what is hardly there but bright was kept from frame to frame. Red dots lay all over the tower)
    float heat = clamp(v * 1.15 + 0.42 * (1.0 - h) - 0.10, 0.0, 1.0); vec3 c = mix(vec3(1.3, 0.12, 0.012), vec3(4.6, 1.25, 0.12), smoothstep(0.05, 0.50, heat)); c = mix(c, vec3(8.5, 4.6, 1.35), smoothstep(0.42, 0.95, heat)); if (v_c.y > 0.5) c = mix(mix(vec3(2.6, 0.62, 0.05), vec3(5.6, 2.1, 0.20), smoothstep(0.02, 0.30, heat)), vec3(7.4, 3.9, 0.85), smoothstep(0.50, 1.05, heat));
    o_col = vec4(hdr_enc(c * v_g.r * 0.62) * a, a * mix(0.55, 0.90, heat)); o_alb = vec4(vec3(a), a);
}
// the same fire near by, as a body in the air and not a sheet: the ray walks through it. Tongues rise from all of its bed, lean, part and go out; over the fuel it is thin and dark, hottest in the middle of its height
void flames3() {
    float Z = v_c.x, T = u.t.x * 1.15 / sqrt(max(Z, 0.08)), sd = v_s.w; vec3 rd = normalize(v_l - u.cam.xyz), ro = (u.cam.xyz - v_s.xyz) / Z; const float R = 0.95, H = 2.55;
    float a = dot(rd.xz, rd.xz) + 1e-5, b = dot(ro.xz, rd.xz), c = dot(ro.xz, ro.xz) - R * R, k = b * b - a * c; if (k <= 0.0) discard; k = sqrt(k); float t0 = (-b - k) / a, t1 = (-b + k) / a, y0 = (-0.06 - ro.y) / rd.y, y1 = (H - ro.y) / rd.y; t0 = max(max(t0, min(y0, y1)), 0.02); t1 = min(t1, max(y0, y1)); if (t1 <= t0) discard;
    const int N = 15; float st = (t1 - t0) / float(N), j = u.t.y > 0.5 ? 0.5 : fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * mod(floor(u.t.x * 60.0), 64.0), vec2(0.06711056, 0.00583715)))), sum = 0.0; vec3 e = vec3(0.0);
    for (int i = 0; i < N; i++) {
        vec3 p = ro + rd * (t0 + st * (float(i) + j)); float y = max(p.y, 0.0), h = y / H; p.xz -= v_c.zw * h * h * 2.0; if (dot(p.xz, p.xz) > R * R) continue;
        vec3 q = vec3(p.x * 1.7, p.y * 0.95 - T * 1.45, p.z * 1.7) + sd; float n1 = n3(q), n2 = n3(q.zxy + 17.0); p.xz += (vec2(n1, n2) - 0.5) * 1.25 * smoothstep(0.0, 0.55, h);
        float n = n3(vec3(p.x * 4.4, p.y * 1.9 - T * 2.6, p.z * 4.4) + sd), r = length(p.xz), tall = 0.34 + 0.66 * smoothstep(0.25, 0.80, vn(p.xz * 3.4 + vec2(sd, T * 0.45))) * (1.0 - 0.40 * r), g = y / (H * tall), w = 0.86 * (1.0 - pow(min(g, 1.0), 1.35)) * mix(0.72, 1.0, smoothstep(0.0, 0.22, y));
        float d = 1.0 - r / max(w, 0.02) - (n - 0.34) * (0.45 + 1.5 * g); if (d <= 0.0 || g >= 1.0) continue;
        float m = smoothstep(0.0, 0.40, d) * smoothstep(-0.05, 0.20, p.y), heat = clamp(0.25 + 0.95 * d + 0.25 * (n1 - 0.5) - 0.42 * smoothstep(0.35, 1.0, g) - 0.28 * smoothstep(0.30, 0.0, y), 0.0, 1.0);
        vec3 f = mix(vec3(1.0, 0.085, 0.006), vec3(1.0, 0.30, 0.030), smoothstep(0.05, 0.45, heat)); f = mix(f, vec3(1.0, 0.56, 0.15), smoothstep(0.45, 0.95, heat)); e += f * (m * st * (0.9 + 5.2 * heat * heat)); sum += m * st;
    }
    float A = 1.0 - exp(-sum * 3.2); if (A < 0.03) discard; o_col = vec4(hdr_enc(e / max(A, 0.08) * v_g.r * 3.3) * A, A * 0.80); o_alb = vec4(vec3(A), A);
}
void main() {
    if (v_g.w > 5.0) { smoke(); return; }
    if (v_g.w > 3.5) {                                          // a fish: its body and its tail, dark on the back and bright below
        vec2 f = v_q; float body = abs(f.y) - 0.62 * sqrt(max(1.0 - pow((f.x - 0.18) / 0.80, 2.0), 0.0)), tail = max(abs(f.y) - 0.75 * (-0.42 - f.x), -f.x - 0.98 + 0.25 * (1.0 - abs(f.y))); if (min(f.x > -0.62 ? body : 1.0, f.x < -0.42 ? tail : 1.0) > 0.0) discard;
        o_col = vec4(hdr_enc((v_c.rgb * 0.8 + v_s.rgb * 0.45) * mix(1.0, 0.18, smoothstep(-0.35, 0.45, f.y))), 1.0); o_alb = vec4(vec3(1.0), 0.5); return;
    }
    if (v_g.w > 0.5 && v_g.w < 1.5) { if (v_c.y < 0.5 && length(vec2(dFdx(v_q.y), dFdy(v_q.y))) < 0.028) flames3(); else flames(); return; }      // (some 70 pixels high and more)
    vec2 q = v_q; float r = dot(q, q); if (r >= 1.0) discard;
    if (v_g.w > 2.5) { float a = (1.0 - r); a *= a; if (a * v_g.r < 0.0004) discard; o_col = vec4(hdr_enc(v_g.rgb * a) * 0.6, 0.02); o_alb = vec4(vec3(0.02), 0.02); return; }      // the beam of a lighthouse: hardly more than light (but not nothing: over the sky, what covers nothing is not looked at, taa.frag)
    if (v_g.w > 1.5) { float a = (1.0 - r); o_col = vec4(hdr_enc(v_g.rgb * a + v_c.rgb * v_c.a * a) * a, a * max(v_c.a, 0.6)); o_alb = vec4(vec3(a), a); return; }
    vec2 p = q * 1.7 + v_s.w;
    float n = vn(p) * 0.55 + vn(p * 2.3 + 7.0) * 0.28 + vn(p * 5.1 + 3.0) * 0.17, k = 1.0 - r, a = v_c.a * smoothstep(0.10, 0.85, k * (0.35 + 1.30 * n) + 0.25 * k);
    if (a < 0.004) discard;
    vec3 nn = normalize(vec3(q + (vec2(vn(p * 2.1 + 11.0), vn(p * 2.1 + 23.0)) - 0.5) * 1.1, sqrt(max(k, 0.05)))); float w = clamp(dot(nn, v_l) * 0.5 + 0.55, 0.0, 1.0);      // (a ball lit from where the sun is, its light creeps round it)
    vec3 c = v_c.rgb * (0.80 + 0.35 * nn.y) * (0.72 + 0.40 * n) + v_s.rgb * w * (0.60 + 0.55 * n) + v_g.rgb * (0.4 + 1.2 * n * n);
    o_col = vec4(hdr_enc(c) * a, a); o_alb = vec4(vec3(a), a * 0.5);
}
