#version 450
#extension GL_GOOGLE_include_directive : require
#include "canopy.glsl"
// everything small that moves: falling leaves, pollen, fireflies, butterflies, birds, rain, snow (src/small.c). No buffer and no simulation: where the thing number i is follows from i and the time.
// The things of a kind fill a box round the camera that repeats, so walking always finds new ones; which of them exist (in the woods? over a meadow?) and how far they can be seen (their size in pixels) is decided here.
layout(set = 0, binding = 0) uniform sampler2D s_hm;
layout(set = 0, binding = 1) uniform sampler2D s_can;
layout(set = 0, binding = 2) uniform sampler2D s_where;      // what is where (src/where.c): r: how high one flies clear of all, g: how high what is built stands, b: grass with flowers, a: water with a level of its own
layout(set = 1, binding = 0) uniform S {
    mat4 vp;
    vec4 cam;               // xyz, w: the time (s)
    vec4 rt, up;            // the camera's right and up; rt.w: pixels per radian, up.w: the least size in pixels
    vec4 sun, sunc, amb;    // toward the light (w: the kind), its colour (w: the exposure), the sky's light (w: how many there are)
    vec4 box;               // xyz: the box, w: a thing's size (m)
    vec4 wind;              // xy: where it blows, z: its strength, w: autumn 0..1
    vec4 hp;                // the height texture: lowest, range, side; w: the water's level
    vec4 can0, can1;
    vec4 room[12];          // the rooms around the camera: the middle (x, z), the turn (cos, sin); half the sizes, from and to which height (src/small.c: sm_rooms)
} u;
layout(location = 0) out vec2 v_q;                      // -1..1 across the thing
layout(location = 1) out vec4 v_c;                      // its light (exposed), how solid it is
layout(location = 2) flat out ivec2 v_k;                // the kind, a number of its own
uint sh(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float h01(uint x) { return float(sh(x) & 0xffffffu) / 16777216.0; }
uint ih(ivec2 c, uint s) { return sh(uint(c.x) * 0x9E3779B1u ^ sh(uint(c.y) + s * 0x85ebca6bu)); }
float vn(vec2 p, uint s) { vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); ivec2 c = ivec2(i); return mix(mix(h01(ih(c, s)), h01(ih(c + ivec2(1, 0), s)), f.x), mix(h01(ih(c + ivec2(0, 1), s)), h01(ih(c + ivec2(1, 1), s)), f.x), f.y); }
float wood(vec2 p) { return 0.7 * vn(p * 0.0065, 7u) + 0.3 * vn(p * 0.021, 17u); }      // = fl_wood in src/flora.c
float land(vec2 p) { return u.hp.x + u.hp.y * textureLod(s_hm, p / u.hp.z + 0.5, 0.0).r; }
vec4 where(vec2 p) { return textureLod(s_where, p / u.hp.z + 0.5, 0.0) * vec4(63.75, 63.75, 1.0, 1.0); }
float clear_(vec2 p, vec2 d) { return (where(p).r * 2.0 + where(p + d * 5.0).r + where(p - d * 5.0).r) * 0.25; }      // (d: the way it flies: the bends of its path are rounded off)
vec2 water(vec2 p) { ivec2 n = textureSize(s_where, 0); int c = int(texelFetch(s_where, clamp(ivec2((p / u.hp.z + 0.5) * vec2(n)), ivec2(0), n - 1), 0).a * 255.0 + 0.5); return vec2(float(c / 32), float(c % 32) / 8.0); }      // its kind (1 a brook, 2 clear, 3 mud, 4 green, 5 peat, 6 hot, 7 lava), its depth
void none() { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); v_q = vec2(0.0); v_c = vec4(0.0); }
void main() {
    int kind = int(u.sun.w + 0.5), side = gl_VertexIndex / 6; uint id = uint(gl_InstanceIndex), h = sh(id * 0x9E3779B1u + uint(kind) * 7919u);
    const vec2 Q[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 q = Q[gl_VertexIndex % 6]; float t = u.cam.w, r1 = h01(h + 1u), r2 = h01(h + 2u), r3 = h01(h + 3u), r4 = h01(h + 4u);
    v_k = ivec2(kind, int(h & 0xffffu)); v_q = q;
    vec3 base = vec3(r1, r2, r3) * u.box.xyz, drift = vec3(0.0), W = vec3(u.wind.x, 0.0, u.wind.y) * u.wind.z;
    if (kind == 0) drift = vec3(W.x * 0.9 * t, -(0.7 + 0.5 * r4) * t, W.z * 0.9 * t);
    else if (kind == 1) drift = W * 0.25 * t + vec3(0.0, -0.02 * t, 0.0);
    else if (kind == 5) drift = W * 2.2 * t + vec3(0.0, -(7.5 + 2.0 * r4) * t, 0.0);
    else if (kind == 6) drift = W * 1.1 * t + vec3(0.0, -(1.0 + 0.6 * r4) * t, 0.0);
    else if (kind == 22) drift = W * 0.55 * t + vec3(0.0, 0.10 * t, 0.0);
    vec3 p = base + drift; 
    if ((kind != 4 && kind < 7) || kind == 22) p = p - floor((p - u.cam.xyz) / u.box.xyz + 0.5) * u.box.xyz;
    float gone = 0.0, size = u.box.w * (0.7 + 0.6 * r4), solid = 1.0; vec3 col = vec3(1.0), ax = u.rt.xyz, ay = u.up.xyz; vec2 e = abs(p.xz - u.cam.xz) / (u.box.xz * 0.5);
    float edge = smoothstep(1.0, 0.75, max(e.x, e.y));
    if (kind == 0) {                                            // a leaf: it swings and turns on its way down, only under trees
        float w = 1.3 + 1.2 * r3; p += vec3(sin(t * w + r1 * 40.0), 0.25 * cos(2.0 * t * w + r1 * 80.0), cos(t * w * 0.8 + r2 * 40.0)) * 0.45;
        float g = land(p.xz); if (p.y < g || p.y > g + 13.0 || g < u.hp.w + 0.5 || smoothstep(0.49, 0.57, wood(p.xz)) < h01(h + 9u) + 0.02 || canopy_sky(s_can, vec3(p.x, g + 1.0, p.z), u.can0, u.can1) > 0.97) { none(); return; }
        float a = t * w + r2 * 30.0, b = t * w * 1.7 + r3 * 30.0; ax = vec3(cos(a), sin(b) * 0.6, sin(a)); ay = normalize(cross(ax, vec3(sin(b), cos(b), 0.3)));
        vec3 green = vec3(0.10, 0.16, 0.03), gold = mix(vec3(0.42, 0.24, 0.03), vec3(0.34, 0.10, 0.02), h01(h + 12u)); col = mix(green, gold, max(u.wind.w, 0.35 * step(0.4, r1)));
        float s = canopy_sun(s_can, p, u.can0, u.can1); col *= u.sunc.rgb * s * (0.25 + 0.75 * abs(dot(normalize(cross(ax, ay)), u.sun.xyz))) + u.amb.rgb * 0.8;
    } else if (kind == 1) {                                     // pollen and dust: seen only where the light passes
        p += vec3(sin(t * 0.7 + r1 * 40.0), 0.6 * sin(t * 0.5 + r2 * 40.0), cos(t * 0.6 + r3 * 40.0)) * 0.25;
        float g = land(p.xz); if (p.y < g || p.y > g + 9.0) { none(); return; }
        vec3 d = normalize(p - u.cam.xyz); float mu = max(dot(d, u.sun.xyz), 0.0);
        col = u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.05 + 1.3 * pow(mu, 6.0)); solid = 0.8;
    } else if (kind == 2) {                                     // a firefly: a slow wander, low over the grass near a wood, with a glow that comes and goes
        float a = t * (0.25 + 0.2 * r4) + r1 * 60.0; p.xz += vec2(sin(a) + 0.5 * sin(2.3 * a + r2 * 9.0), cos(a * 0.9) + 0.5 * cos(1.9 * a + r3 * 9.0)) * 1.6;
        float g = land(p.xz), wd = wood(p.xz); p.y = g + 0.25 + 2.0 * r2 * r2 + 0.3 * sin(a * 2.7);
        float likes = max(max(smoothstep(0.42, 0.52, wd) * smoothstep(0.66, 0.58, wd), 0.45 * smoothstep(0.52, 0.60, wd)), max(0.60 * smoothstep(9.0, 3.0, g - u.hp.w), 0.16));      // (most at the edge of the woods, many in them and by the water, a few in any meadow)
        if (g < u.hp.w + 0.3 || g > 60.0 || likes < r3 || where(p.xz).g > 0.4) { none(); return; }
        float b = fract(t * (0.16 + 0.10 * r4) + r1), on = smoothstep(0.0, 0.05, b) * smoothstep(0.34, 0.12, b); if (on <= 0.0) { none(); return; }
        col = vec3(0.62, 1.0, 0.16) * 0.80 * on; solid = 0.0;
    } else if (kind == 3) {                                     // a butterfly: two wings that clap, a path with sudden turns
        float a = t * 0.35 + r1 * 60.0, k = floor(t * 1.3 + r2 * 9.0), f = fract(t * 1.3 + r2 * 9.0); f = f * f * (3.0 - 2.0 * f);
        vec3 j0 = vec3(h01(h + uint(k) * 3u + 20u), h01(h + uint(k) * 3u + 21u), h01(h + uint(k) * 3u + 22u)), j1 = vec3(h01(h + uint(k) * 3u + 23u), h01(h + uint(k) * 3u + 24u), h01(h + uint(k) * 3u + 25u));
        vec3 off = mix(j0, j1, f) - 0.5; p.xz += vec2(sin(a), cos(a * 1.3)) * 2.2 + off.xz * 1.1; float g = land(p.xz); p.y = g + 0.45 + 0.9 * r3 + off.y * 0.7;
        vec4 W_ = where(p.xz); if (g < u.hp.w + 0.6 || g > 90.0 || wood(p.xz) > 0.56 || W_.g > 0.25 || W_.a > 0.05 || (textureSize(s_where, 0).x > 1 && W_.b < r2 * 0.75 + 0.05)) { none(); return; }      // (where flowers grow: not over mud, not through walls)
        size *= clamp(3.2 * length(p - u.cam.xyz) / max(2.0 * size * u.rt.w, 1e-4), 1.0, 3.0);      // (at least about three pixels wide, up to three times its size: the small ones were gone past 7 m)
        float yaw = a * 1.7 + off.x * 5.0, fl = sin(t * 26.0 + r1 * 50.0) * 0.95 + 0.25, sg = side == 0 ? 1.0 : -1.0; vec3 fw = vec3(sin(yaw), 0.15, cos(yaw)), rt = normalize(cross(fw, vec3(0, 1, 0)));
        ax = (rt * cos(fl) * sg + vec3(0, 1, 0) * sin(fl)); ay = fw; v_q = vec2(q.x * 0.5 + 0.5, q.y); p += ax * size * (v_q.x - 0.0) * 1.0 - ax * size * q.x; 
        int c = int(h01(h + 30u) * 4.0); col = c == 0 ? vec3(0.75, 0.72, 0.60) : c == 1 ? vec3(0.70, 0.55, 0.06) : c == 2 ? vec3(0.60, 0.20, 0.03) : vec3(0.14, 0.24, 0.60);
        col *= u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.4 + 0.6 * abs(dot(normalize(cross(ax, ay)), u.sun.xyz))) + u.amb.rgb;
    } else if (kind == 4) {                                     // birds: a loose flock that circles high over the valley, and one or two that sail alone
        // three flocks: rooks, not far over the crowns and round about where one is; swallows, that hunt low over the grass and the water (in winter they are in Africa); and the high ones over the valley
        int fk = int(id) / 14; bool lone = int(id) % 14 == 13, low = fk % 3 == 1 && !lone, rook = fk % 3 == 0 && !lone; if (low && u.wind.w > 0.5) { none(); return; } uint fh = sh(uint(fk) * 77u + 5u);
        float cell = low ? 90.0 : rook ? 150.0 : 340.0, R = lone ? 60.0 + 60.0 * h01(fh) : low ? 16.0 + 26.0 * r1 : rook ? 38.0 + 34.0 * h01(fh) : 80.0 + 50.0 * h01(fh), sp = lone ? 9.0 : low ? 11.0 + 3.0 * r2 : rook ? 10.0 : 13.0, a = t * sp / R * (low && r3 > 0.5 ? -1.0 : 1.0) + (low ? r4 : h01(fh + 1u)) * 6.2832 + (lone ? 2.0 : 0.0), dirn = low && r3 > 0.5 ? -1.0 : 1.0;
        vec2 c = floor(u.cam.xz / cell + 0.5) * cell + (vec2(h01(fh + 2u), h01(fh + 3u)) - 0.5) * cell * 0.5;
        vec3 fo = lone || low ? vec3(0.0) : vec3((r1 - 0.5) * 26.0 + 3.0 * sin(t * 0.6 + r2 * 9.0), (r2 - 0.5) * 9.0 + 1.5 * sin(t * 0.8 + r3 * 9.0), (r3 - 0.5) * 26.0);
        p = vec3(c.x + cos(a) * R, 0.0, c.y + sin(a) * R) + fo; if (low) p.xz += 9.0 * vec2(sin(t * 0.7 + r1 * 40.0), cos(t * 0.53 + r2 * 40.0)); float gull = low ? 0.0 : step(land(c), u.hp.w - 0.5) * step(-1e4, u.hp.w);
        if (low) { float g = 0.0; for (int i = 0; i < 4; i++) g = max(g, land(p.xz + 7.0 * vec2(i == 0 ? 1.0 : i == 1 ? -1.0 : 0.0, i == 2 ? 1.0 : i == 3 ? -1.0 : 0.0))); p.y = max(g, u.hp.w) + 1.6 + 4.0 * r4 + 2.2 * sin(t * 0.9 + r3 * 30.0) + clear_(p.xz, dirn * vec2(-sin(a), cos(a))); }
        else p.y += gull > 0.5 ? u.hp.w + 9.0 + 16.0 * h01(fh + 4u) : rook ? max(max(land(c), land(p.xz)), u.hp.w) + 20.0 + 10.0 * h01(fh + 4u) : max(u.hp.w + 40.0, land(c) + 26.0) + 20.0 * h01(fh + 4u);      // (over the water: gulls, low and white)
        if (!low) p.y = max(p.y, max(land(p.xz), u.hp.w) + 3.0 + clear_(p.xz, vec2(-sin(a), cos(a))));
        vec3 fw = dirn * vec3(-sin(a), 0.0, cos(a)), rt = normalize(cross(fw, vec3(0, 1, 0)) + vec3(0, low ? 0.45 : 0.25, 0)); size *= lone && gull < 0.5 ? 2.4 : low ? 0.62 : rook ? 1.5 : 1.45 + 0.4 * gull;
        float fl = lone ? 0.18 + 0.06 * sin(t + r1) : 0.15 + 0.65 * sin(t * ((rook ? 6.5 : low ? 15.0 : 9.0) + 3.0 * r4) + r1 * 40.0) * smoothstep(-0.4, 0.3, sin(t * 0.9 + r2 * 30.0)), sg = side == 0 ? 1.0 : -1.0;
        ax = rt * sg * cos(fl) + vec3(0, 1, 0) * sin(fl); ay = fw * 0.55; v_q = vec2(q.x * 0.5 + 0.5, q.y); p += ax * size * v_q.x - ax * size * q.x;
        col = mix(vec3(0.035), vec3(0.62, 0.63, 0.65) * (v_q.x > 0.86 ? 0.25 : 1.0), gull) * (u.sunc.rgb * 0.5 + u.amb.rgb * 1.5); edge = smoothstep(420.0, 330.0, length(p.xz - u.cam.xz));
    } else if (kind == 5) {                                     // a drop of rain: the line that it draws in 1/50 s
        vec3 v = normalize(W * 2.2 + vec3(0.0, -8.0, 0.0)); ay = v; ax = normalize(cross(v, p - u.cam.xyz)); float g = land(p.xz);
        if (p.y < max(g, u.hp.w) || canopy_sky(s_can, p, u.can0, u.can1) < r1 * 0.9) { none(); return; }      // (few under the trees)
        vec3 d = normalize(p - u.cam.xyz); col = u.amb.rgb * 0.62 + u.sunc.rgb * (0.02 + 0.25 * pow(max(dot(d, u.sun.xyz), 0.0), 8.0)); solid = 0.75;
    } else if (kind == 7) {                                     // gnats: a cloud of them dances over one spot in the last sun, by the water and at the edge of the woods
        int c = int(id) / 40; uint ch = sh(uint(c) * 131u + 9u); vec2 o = vec2(h01(ch), h01(ch + 1u)) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz; float g = land(o), w = wood(o);
        vec2 A_ = water(o); if (A_.x > 5.5 || where(o).g > 0.4 || (A_.x < 0.5 && (g < u.hp.w + 0.05 || (g > u.hp.w + 2.2 && abs(w - 0.51) > 0.03)))) { none(); return; } g += A_.y;
        float a = t * (1.6 + 2.0 * r4) + r1 * 40.0; p = vec3(o.x, g + 1.7 + 0.5 * h01(ch + 2u), o.y) + vec3((r1 - 0.5) * 0.9 + 0.16 * sin(a * 1.7), (r2 - 0.5) * 1.1 + 0.30 * sin(a) + 0.12 * sin(a * 2.9 + 1.0), (r3 - 0.5) * 0.9 + 0.16 * cos(a * 1.3)) + W * 0.10 * sin(t * 0.4 + h01(ch) * 9.0);
        vec3 d = normalize(p - u.cam.xyz); col = u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.10 + 1.7 * pow(max(dot(d, u.sun.xyz), 0.0), 5.0)) + u.amb.rgb * 0.12; solid = 0.9; edge = smoothstep(24.0, 16.0, length(p - u.cam.xyz));
    } else if (kind == 8) {                                     // a bat: quick turns over the clearing and the shore
        float a = t * (0.42 + 0.16 * r4) + r1 * 60.0; vec2 c = floor(u.cam.xz / 60.0 + 0.5) * 60.0, q0 = vec2(sin(a) + 0.55 * sin(2.7 * a + r2 * 9.0) + 0.22 * sin(6.1 * a), cos(a * 1.2) + 0.55 * cos(2.3 * a + r3 * 9.0) + 0.22 * cos(5.3 * a)), dq = vec2(cos(a) + 1.485 * cos(2.7 * a + r2 * 9.0) + 1.342 * cos(6.1 * a), -1.2 * sin(a * 1.2) - 1.265 * sin(2.3 * a + r3 * 9.0) - 1.166 * sin(5.3 * a));
        if (u.box.y > 1.5) { c = u.can0.xy; float R_ = u.can0.w; p.xz = c + q0 * R_ * 0.42; p.y = u.can0.z + u.box.y * (0.52 + 0.22 * r2) + 0.9 * sin(a * 3.1); } else {      // (in a cave: round the hall, under its roof)
        float far_ = 17.0; if (u.box.y > 1.2) { c = u.can0.xy + u.can0.w * sqrt(r2) * vec2(cos(r3 * 6.2832), sin(r3 * 6.2832)); far_ = 12.0; }      // (over the hamlet: each has its own beat there)
        p.xz = c + q0 * far_; p.y = max(land(c), u.hp.w) + 6.0 + 5.0 * r2 + 1.8 * sin(a * 3.1); p.y = max(p.y, max(land(p.xz), u.hp.w) + 2.5 + clear_(p.xz, normalize(dq + 1e-4))); } vec3 fw = normalize(vec3(dq.x, 0.0, dq.y)), rt = normalize(cross(fw, vec3(0, 1, 0)));
        float fl = 0.15 + 0.85 * sin(t * (34.0 + 8.0 * r4) + r1 * 40.0), sg = side == 0 ? 1.0 : -1.0; ax = rt * sg * cos(fl) + vec3(0, 1, 0) * sin(fl); ay = fw * 0.62; v_q = vec2(q.x * 0.5 + 0.5, q.y); p += ax * size * v_q.x - ax * size * q.x;
        col = vec3(0.020, 0.017, 0.015) * (u.sunc.rgb * 0.3 + u.amb.rgb * 1.2); edge = 1.0; v_k.x = 4;
    } else if (kind == 9) {                                     // a dragonfly: it stands in the air over the water's edge, then it is somewhere else
        float k = floor(t * 0.55 + r2 * 9.0), f = smoothstep(0.80, 1.0, fract(t * 0.55 + r2 * 9.0)); vec2 o = vec2(r1, r3) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz;
        vec2 j0 = vec2(h01(h + uint(k) * 2u + 20u), h01(h + uint(k) * 2u + 21u)), j1 = vec2(h01(h + uint(k) * 2u + 22u), h01(h + uint(k) * 2u + 23u)); p.xz = o + (mix(j0, j1, f) - 0.5) * 6.0; float g = land(p.xz);
        vec2 A_ = water(p.xz); bool own_ = A_.x > 0.5 && A_.x < 5.5 && A_.x != 3.0; if (!own_ && (g > u.hp.w + 0.5 || g < u.hp.w - 1.6)) { none(); return; } if (own_) g += A_.y;
        p.y = max(g, u.hp.w) + 0.35 + 0.9 * r4 + 0.05 * sin(t * 3.0 + r1 * 9.0); vec2 to = j1 - j0; float yaw = atan(to.x, to.y); vec3 fw = vec3(sin(yaw), 0.05, cos(yaw)), rt = normalize(cross(fw, vec3(0, 1, 0)));
        if (side == 0) { ax = normalize(cross(fw, p - u.cam.xyz)) * 0.16; ay = fw; col = mix(vec3(0.02, 0.16, 0.42), vec3(0.03, 0.30, 0.16), step(0.6, h01(h + 40u))); }      // its body
        else { ax = rt * 1.15; ay = fw * 0.42; p += fw * size * 0.35; col = vec3(0.50, 0.55, 0.58); solid = 0.42; }                      // its wings, a blur
        v_k.x = 9 + side; col *= u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * 0.8 + u.amb.rgb; edge = smoothstep(22.0, 17.0, length(p.xz - u.cam.xz));
    } else if (kind == 10) {                                    // ducks: a few families on the open water, each bird with a way of its own
        // (src/small.c sm_families says where they are and what: ducks and swans on the lakes, ducks on the green ponds, gulls on the sea and on the beach)
        int fk = int(id) / 5; uint fh = sh(uint(fk) * 313u + 3u); if (fk > 11) { none(); return; } vec4 F = u.room[fk]; int what = int(F.w); float R = fract(F.w) * 100.0; bool swan = what == 2, stands = what == 4; if (what == 0 || (swan && int(id) % 5 > 1)) { none(); return; }
        float a = t * 0.022 * (1.0 + h01(fh + 2u)) + h01(fh + 3u) * 6.2832, b = t * 0.09 + r1 * 40.0, w = swan ? 2.6 : stands ? 9.0 : min(5.0, 0.7 * R + 1.2), m = swan ? 0.5 : min(0.8, 0.12 * R + 0.1); vec2 c = F.xy + vec2(cos(a), sin(a)) * R, dc = vec2(-sin(a), cos(a)) + 0.6 * vec2(cos(b), -sin(b * 0.8));
        if (stands) { float n = t * 0.11 + r1 * 9.0, f = smoothstep(0.80, 0.98, fract(n)), i = floor(n), j = h01(h + uint(int(i)) * 7u), k = h01(h + uint(int(i) + 1) * 7u); c = F.xy + 1.3 * mix(vec2(cos(j * 6.28), sin(j * 6.28)), vec2(cos(k * 6.28), sin(k * 6.28)), f); dc = f > 0.0 && f < 1.0 ? vec2(cos(k * 6.28) - cos(j * 6.28), sin(k * 6.28) - sin(j * 6.28)) : -u.wind.xy + 0.7 * (vec2(r4, r2) - 0.5); }      // (they stand with their head to the wind, now and then one walks a little)
        p.xz = c + (vec2(r2, r3) - 0.5) * w + (stands ? vec2(0.0) : vec2(sin(b), cos(b * 0.8)) * m); float gr = land(p.xz);
        if (stands ? gr < u.hp.w + 0.25 : gr > F.z - (abs(F.z - u.hp.w) < 3.0 ? 0.35 : -0.6)) { none(); return; }
        size = (swan ? 0.72 : what > 2 ? 0.30 : 0.27) * (0.92 + 0.16 * r4); p.y = (stands ? gr + size * 0.20 : F.z + 0.012 * sin(t * 1.9 + r1 * 30.0)) + size * 0.50; vec2 hd = normalize(dc + 1e-4); vec3 to = p - u.cam.xyz, rt = normalize(vec3(-to.z, 0.0, to.x)); float s = dot(vec3(hd.x, 0.0, hd.y), rt);
        ax = rt * (s < 0.0 ? -1.0 : 1.0) * (0.52 + 0.48 * abs(s)); ay = vec3(0, 1, 0); v_k.x = 11; v_k.y = swan ? 2 : what == 3 ? 3 : stands ? 4 : h01(h + 50u) < 0.5 ? 0 : 1; edge = swan ? smoothstep(240.0, 210.0, length(to)) : smoothstep(180.0, 140.0, length(to));
        col = u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.30 + 0.45 * max(dot(-normalize(to), u.sun.xyz), 0.0)) + u.amb.rgb * 0.8;
    } else if (kind == 12) {                                    // a swarm round one spot (can0: where, how wide; box.y: 0 bees at their hives, 1 moths round a flame)
        float a = t * (1.1 + 1.3 * r4) + r1 * 50.0; vec3 o = u.can0.xyz; float R = u.can0.w;
        if (u.box.y < 0.5) {                                    // out and home again, each on a line of its own, or hanging before the door
            float f = fract(t * (0.10 + 0.06 * r4) + r2), out_ = r3 < 0.35 ? 0.10 : 1.0 - abs(2.0 * f - 1.0), an = r1 * 6.2832; vec3 d = vec3(cos(an), 0.30 + 0.5 * r4, sin(an)); p = o + vec3((r2 - 0.5) * 1.4, 0.0, (r3 - 0.5) * 0.5) + d * R * out_ * out_ + 0.13 * vec3(sin(a * 5.1), sin(a * 6.7 + 1.0), cos(a * 4.3)); col = vec3(0.30, 0.18, 0.05) * (u.sunc.rgb * 0.9 + u.amb.rgb * 1.2);
        } else if (u.box.y > 1.5) {                             // before a lit window (box.xz: outward): up and down the pane, now and then against it
            vec2 n = u.box.xz; float w = R * (0.3 + 0.7 * r2) * (1.0 + 0.4 * sin(a * 0.7)), off = 0.05 + 0.50 * r3 * abs(sin(a * 0.83 + r2 * 20.0)); vec3 s = vec3(-n.y, 0.0, n.x) * sin(a * 2.3 + r3 * 9.0) * w + vec3(0.0, 1.0, 0.0) * 0.9 * w * sin(a * 1.7 + r2 * 20.0);
            p = o + s + vec3(n.x, 0.0, n.y) * off + 0.04 * vec3(sin(a * 13.0), cos(a * 11.0), sin(a * 9.0)); float roll = a * 2.9 + 3.0 * sin(a * 1.3), seen = dot(normalize(u.cam.xz - p.xz), n);      // (against the pane a dark thing with thin wings, from beside it a lit one)
            col = vec3(0.90, 0.62, 0.30) * mix(0.40, 0.11, clamp(seen * 1.2, 0.0, 1.0)) / (1.0 + 3.0 * dot(p - o, p - o)) + u.amb.rgb * 0.15; v_k.x = 39; ax = u.rt.xyz * cos(roll) + u.up.xyz * sin(roll); ay = u.up.xyz * cos(roll) - u.rt.xyz * sin(roll); ax *= 0.35 + 0.65 * abs(sin(t * 31.0 + r1 * 40.0));
        } else { float w = R * (0.25 + 0.75 * r2) * (1.0 + 0.4 * sin(a * 0.7)); p = o + vec3(sin(a * 2.3 + r3 * 9.0) * w, 0.10 + 0.5 * R * sin(a * 1.7 + r2 * 20.0) * r4, cos(a * 1.9) * w) + 0.05 * vec3(sin(a * 13.0), cos(a * 11.0), sin(a * 9.0)); col = vec3(0.90, 0.66, 0.36) * 3.5 / (1.0 + 6.0 * dot(p - o, p - o)); }
        solid = 0.95; edge = smoothstep(26.0, 18.0, length(p - u.cam.xyz));
    } else if (kind == 13) {                                    // the smallest animals (src/crit.c): a frog, a crab, a lizard on a wall, a wagtail
        vec4 C = u.room[id]; int w = int(C.w), k = w / 64; float pose = fract(C.w), yaw = float(w % 64) / 64.0 * 6.2831853; p = C.xyz; vec3 to = p - u.cam.xyz, hd = vec3(cos(yaw), 0.0, sin(yaw)), rt = normalize(vec3(-to.z, 0.0, to.x)); if (k < 1 || side == 1) { none(); return; }
        float s = dot(hd, rt), lit = canopy_sun(s_can, p, u.can0, u.can1); v_k = ivec2(13 + k, int(pose * 255.0)); ax = rt * (s < 0.0 ? -1.0 : 1.0) * (0.55 + 0.45 * abs(s)); ay = vec3(0, 1, 0);
        if (k == 1) { size = 0.062; p.y += pose > 0.0 ? 0.03 : size * 0.70; }
        else if (k == 2) { size = 0.085; ax = rt; vec3 up_ = normalize(cross(rt, normalize(to))); ay = normalize(mix(vec3(0, 1, 0), up_, 0.4)); p.y += size * 0.42; }
        else if (k == 3) { size = 0.095; ax = vec3(-hd.z, 0.0, hd.x); ay = vec3(0, 1, 0); lit *= max(dot(hd, u.sun.xyz), 0.0) * 1.3; }
        else if (k > 4) {                                       // on the sand of the desert: a beetle, a lizard, flat on the ground as it slopes
            size = k == 5 ? 0.030 : 0.105; vec3 nn = normalize(vec3(land(p.xz - vec2(1.5, 0.0)) - land(p.xz + vec2(1.5, 0.0)), 3.0, land(p.xz - vec2(0.0, 1.5)) - land(p.xz + vec2(0.0, 1.5)))); ay = normalize(hd - nn * dot(hd, nn)); ax = cross(ay, nn); p += nn * (k == 5 ? 0.018 : 0.022); lit *= 0.5 + 0.5 * max(dot(nn, u.sun.xyz), 0.0); if (k == 6) { v_k.x = 16; } }
        else { size = 0.125; p.y += size * 0.80 + (pose > 0.0 ? 0.0 : 0.004 * sin(t * 9.0)); }
        col = u.sunc.rgb * lit * (k == 3 ? 0.8 : 0.35 + 0.40 * max(dot(-normalize(to), u.sun.xyz), 0.0)) + u.amb.rgb * 0.8; if (k == 6) col *= vec3(3.6, 2.5, 2.2); edge = smoothstep(40.0, 32.0, length(to));
    } else if (kind == 14) {                                    // what floats (src/boat.c): leaves, twigs, bark, flat on the water
        vec4 C = u.room[id]; int w = int(C.w), k = w / 64; float yaw = float(w % 64) / 64.0 * 6.2831853; if (k < 1) { none(); return; } p = C.xyz; size = 0.052 * (0.8 + 0.5 * r4); if (k == 3) size *= 1.7; ax = vec3(cos(yaw), 0.0, sin(yaw)); ay = vec3(-sin(yaw), 0.0, cos(yaw)) * (k == 3 ? 0.11 : k == 4 ? 0.42 : 0.62);
        v_k = ivec2(30, k); col = (k == 1 ? vec3(0.33, 0.20, 0.035) : k == 2 ? vec3(0.17, 0.085, 0.030) : k == 3 ? vec3(0.085, 0.060, 0.040) : vec3(0.14, 0.17, 0.045)) * (u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * 0.75 + u.amb.rgb * 0.8); solid = fract(C.w); edge = smoothstep(17.0, 13.0, length(p - u.cam.xyz));
    } else if (kind == 16) {                                    // where a drop has landed: a little crown of water, gone in a seventh of a second
        float f = t * 2.2 + r2, n_ = floor(f), a = fract(f) / 0.42; if (a > 1.0) { none(); return; } uint hn = sh(h + uint(int(n_)) * 2654435u); vec2 o = vec2(h01(hn), h01(hn + 1u)) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz; float g = land(o), y = g; vec2 A_ = water(o); if (A_.x > 0.5) y += A_.y; bool on = A_.x > 0.5; if (y < u.hp.w + 0.02) {      // on the sea or a lake: as high as the water stands there now (room: 8 x 6 heights round the camera, src/small.c). Not over the eye, nor right before it
            vec2 q = clamp((o - u.cam.xz) / u.box.x + 0.5, 0.0, 1.0) * vec2(7.0, 5.0), f_ = fract(q); ivec2 i_ = min(ivec2(q), ivec2(6, 4)); f_ = q - vec2(i_); int k_ = i_.y * 8 + i_.x; float s_ = mix(mix(u.room[k_ >> 2][k_ & 3], u.room[(k_ + 1) >> 2][(k_ + 1) & 3], f_.x), mix(u.room[(k_ + 8) >> 2][(k_ + 8) & 3], u.room[(k_ + 9) >> 2][(k_ + 9) & 3], f_.x), f_.y);
            if (s_ > g) { y = s_; on = true; if (y > u.cam.y - 0.25 || distance(o, u.cam.xz) < 0.8) { none(); return; } }
        }
        if (where(o).g > 0.4 || canopy_sky(s_can, vec3(o.x, y + 0.5, o.y), u.can0, u.can1) < 0.75 * r1) { none(); return; }
        size = (on ? 0.030 : 0.023) * (0.7 + 1.3 * a); p = vec3(o.x, y + size * 0.75 * (1.0 - 0.5 * a), o.y); v_k = ivec2(32, int(a * 255.0)); col = u.amb.rgb * 1.8 + u.sunc.rgb * 0.08; solid = 0.90 * (1.0 - a * a); edge = smoothstep(13.0, 9.0, length(p - u.cam.xyz));
    } else if (kind == 17) {                                    // water that runs off a roof: the drops fall from their own places along the eaves
        int sg_ = int(id) / 30, j = int(id) % 30; vec4 A = u.room[sg_ * 2], B = u.room[sg_ * 2 + 1]; int m = min(int(A.w / 0.21), 30); if (j >= m || A.w < 0.05) { none(); return; } uint hs = sh(uint(j) * 977u + uint(B.w) * 131u); float sp = A.w / float(m), al = (float(j) + 0.5 + 0.6 * (h01(hs) - 0.5)) * sp, T = mix(3.4, 0.42, u.box.y) * (0.6 + 0.9 * h01(hs + 1u)), f = fract(t / T + h01(hs + 2u)) * T, H = A.y - B.z, fall = sqrt(max(H, 0.1) / 4.9);
        p = vec3(A.x + B.x * al, A.y, A.z + B.y * al); if (f < fall) { p.y -= 4.9 * f * f; ay = vec3(0, 1, 0); v_k = ivec2(33, 0); size = 0.02; } else if (f < fall + 0.15) { float a = (f - fall) / 0.15; size = 0.030 * (0.6 + 1.2 * a); p.y = B.z + size * 0.7; v_k = ivec2(32, int(a * 255.0)); solid = 1.0 - a; } else { none(); return; }
        col = u.amb.rgb * 1.6 + u.sunc.rgb * 0.12; edge = smoothstep(20.0, 15.0, length(p - u.cam.xyz)); ax = u.rt.xyz;
        if (v_k.x == 33) { float d_ = max(length(p - u.cam.xyz), 0.05), w_ = 0.0055, px_ = 2.0 * w_ / d_ * u.rt.w, m_ = max(0.9 / px_, 1.0); ax *= w_ * m_ / size; ay *= (0.022 + 0.085 * f) / size; solid = clamp(px_ * 2.6, 0.35, 1.0); }
    } else if (kind == 20) {                                    // under the trees the rain goes on when it has stopped: each leaf lets its drops go in its own time
        float T = mix(4.5, 0.9, u.box.y) * (0.6 + 0.9 * r3), f = t / T + r2, n_ = floor(f); f = (f - n_) * T; uint hn = sh(h + uint(int(n_)) * 2654435u); vec2 o = vec2(h01(hn), h01(hn + 1u)) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz; float g = land(o), H = 2.2 + 4.0 * r4, fall = sqrt(H / 4.9);
        if (f > fall + 0.15 || g < u.hp.w || where(o).g > 0.4 || canopy_sky(s_can, vec3(o.x, g + 1.0, o.y), u.can0, u.can1) > 0.60) { none(); return; }
        p = vec3(o.x, g + H - 4.9 * f * f, o.y); if (f < fall) { ay = vec3(0, 1, 0); v_k = ivec2(33, 0); size = 0.02; } else { float a = (f - fall) / 0.15; size = 0.026 * (0.6 + 1.2 * a); p.y = g + size * 0.7; v_k = ivec2(32, int(a * 255.0)); solid = 1.0 - a; }
        col = u.amb.rgb * 1.7 + u.sunc.rgb * 0.15 * canopy_sun(s_can, p, u.can0, u.can1); edge = smoothstep(11.0, 8.0, length(p - u.cam.xyz)) * smoothstep(0.4, 0.9, length(p - u.cam.xyz));
        if (v_k.x == 33) { float d_ = max(length(p - u.cam.xyz), 0.05), w_ = 0.0050, px_ = 2.0 * w_ / d_ * u.rt.w, m_ = max(0.9 / px_, 1.0); ax *= w_ * m_ / size; ay *= (0.018 + 0.085 * f) / size; solid = clamp(px_ * 2.6, 0.35, 1.0); }
    } else if (kind == 21) {                                    // hail: hard grains, each comes down, jumps once more and lies there until it has melted
        const float T = 4.0, V = 13.0, FALL = 0.70; float f = t / T + r2, n_ = floor(f); f = (f - n_) * T; uint hn = sh(h + uint(int(n_)) * 2654435u); vec2 o = vec2(h01(hn), h01(hn + 1u)) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz; float an = h01(hn + 2u) * 6.2831853, b = 1.3 + 1.9 * h01(hn + 3u), tb = max(f - FALL, 0.0), up = 2.0 * b / 9.8;
        vec2 to = (vec2(cos(an), sin(an)) * 0.5 + W.xz * 0.5) * min(tb, up); o += f < FALL ? -W.xz * 1.6 * (FALL - f) : to; float g = land(o); vec2 A_ = water(o); bool on = A_.x > 0.5 || g < u.hp.w; if (on) g = max(g + A_.y, u.hp.w); if ((on && f > FALL) || where(o).g > 0.4 || canopy_sky(s_can, vec3(o.x, g + 0.5, o.y), u.can0, u.can1) < 0.8 * r1) { none(); return; }
        p = vec3(o.x, f < FALL ? g + V * (FALL - f) : g + 0.006 + (tb < up ? b * tb - 4.9 * tb * tb : 0.0), o.y); size *= f > FALL ? 1.0 : 1.0; v_k = ivec2(37, 0); if (f < FALL) { vec3 v = normalize(vec3(W.x * 1.6, -V, W.z * 1.6)); ay = v * 5.0; ax = normalize(cross(v, p - u.cam.xyz)); solid = 0.6; } else solid = 1.0 - smoothstep(T * 0.6, T, f);
        col = vec3(0.86, 0.90, 0.95) * (u.amb.rgb * 1.25 + u.sunc.rgb * 0.45); edge = smoothstep(8.3, 6.5, length(p.xz - u.cam.xz)) * smoothstep(0.3, 0.7, length(p - u.cam.xyz)); { float d_ = length(p - u.cam.xyz), px_ = 2.0 * size / d_ * u.rt.w, m_ = max(1.1 / px_, 1.0); size *= m_; solid /= m_; }
    } else if (kind == 22) {                                    // fluff: a seed under its parachute; it glows when the sun is behind it
        p += vec3(sin(t * 0.5 + r1 * 40.0), 0.7 * sin(t * 0.37 + r2 * 40.0), cos(t * 0.43 + r3 * 40.0)) * 0.7; float g = max(land(p.xz), u.hp.w); if (p.y < g + 0.05 || p.y > g + 8.0) { none(); return; }
        vec3 to = normalize(p - u.cam.xyz); float mu = max(dot(to, u.sun.xyz), 0.0); col = vec3(0.92, 0.91, 0.88) * (u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.22 + 1.5 * pow(mu, 5.0)) + u.amb.rgb * 0.9); v_k = ivec2(36, int(h & 0xffffu)); float a = 0.5 * sin(t * 0.8 + r4 * 30.0); ax = u.rt.xyz * cos(a) + u.up.xyz * sin(a); ay = u.up.xyz * cos(a) - u.rt.xyz * sin(a); solid = 0.85;
    } else if (kind == 23) {                                    // a rook that has gone up from the field (src/rook.c says where it is)
        vec4 C = u.room[id]; int w = int(C.w), b_ = w & 7; float yaw = float(w >> 3) / 256.0 * 6.2831853, ph = fract(C.w), d_ = length(C.xyz - u.cam.xyz); p = C.xyz; vec3 fw = vec3(cos(yaw), 0.0, sin(yaw)), rt = normalize(cross(fw, vec3(0, 1, 0)));
        float fl = 0.16 + 0.95 * float(b_) / 7.0 * sin(t * (23.0 + 5.0 * ph) + ph * 40.0), sg = side == 0 ? 1.0 : -1.0; ax = rt * sg * cos(fl) + vec3(0, 1, 0) * sin(fl); ay = fw * 0.55; size = u.box.w; v_q = vec2(q.x * 0.5 + 0.5, q.y); p += ax * size * v_q.x - ax * size * q.x;
        vec3 n_ = normalize(cross(ax, ay)); col = vec3(0.022, 0.024, 0.033) * (u.sunc.rgb * canopy_sun(s_can, p, u.can0, u.can1) * (0.2 + 1.1 * pow(abs(dot(n_, u.sun.xyz)), 3.0)) + u.amb.rgb * 1.5); edge = smoothstep(320.0, 250.0, d_); v_k.x = 38;
    } else if (kind == 18) {                                    // specks that hang in the water
        p = base + W * 0.03 * t + vec3(0.0, -0.012 * t, 0.0); p -= floor((p - u.cam.xyz) / u.box.xyz + 0.5) * u.box.xyz; p += 0.10 * vec3(sin(t * 0.5 + r1 * 40.0), sin(t * 0.37 + r2 * 40.0), cos(t * 0.43 + r3 * 40.0)); if (p.y > u.hp.w - 0.08 || p.y < land(p.xz)) { none(); return; }
        v_k = ivec2(34, 0); col = vec3(0.20, 0.34, 0.30) * (u.sunc.rgb * 0.45 + u.amb.rgb) * exp(-0.12 * (u.hp.w - p.y)); edge = smoothstep(4.4, 3.0, length(p - u.cam.xyz)) * smoothstep(0.25, 0.7, length(p - u.cam.xyz));
    } else if (kind == 19) {                                    // bubbles: where the waves beat air into the shallows, now here, now there; and a thread of them out of the bed, once in a while
        int c = int(id) / 14; uint ch = sh(uint(c) * 131u + 77u); float tn = floor(t / 6.0 + h01(ch + 5u)); ch = sh(ch + uint(int(tn))); vec2 o = vec2(h01(ch), h01(ch + 1u)) * u.box.x; o -= floor((o - u.cam.xz) / u.box.xz + 0.5) * u.box.xz; float g = land(o), D = u.hp.w - g; if (D < 0.5) { none(); return; } bool surf = D < 3.0; float f = fract(t * (0.22 + 0.10 * r4) + r1), wide = surf ? 0.9 : 0.05;
        p = vec3(o.x + (r2 - 0.5) * wide, surf ? u.hp.w - (1.0 - f) * min(D, 1.4) * (0.4 + 0.6 * r3) : g + D * f, o.y + (r3 - 0.5) * wide) + 0.03 * vec3(sin(t * 7.0 + r1 * 60.0), 0.0, cos(t * 6.1 + r2 * 60.0)); if (p.y > u.hp.w - 0.05) { none(); return; } size *= 0.5 + 0.9 * f; v_k = ivec2(35, 0); col = vec3(0.42, 0.60, 0.60) * (u.sunc.rgb * 0.5 + u.amb.rgb) * exp(-0.10 * (u.hp.w - p.y)); edge = smoothstep(9.0, 6.0, length(p - u.cam.xyz));
    } else {                                                    // a flake
        p += vec3(sin(t * 1.1 + r1 * 40.0), 0.0, cos(t * 0.9 + r2 * 40.0)) * 0.3; float g = land(p.xz);
        if (p.y < max(g, u.hp.w) || canopy_sky(s_can, p, u.can0, u.can1) < r1 * 0.8) { none(); return; }
        col = u.amb.rgb * 1.5 + u.sunc.rgb * 0.35 * canopy_sun(s_can, p, u.can0, u.can1); solid = 0.9;
    }
    if (kind == 0 || kind == 2 || kind == 3 || (kind > 4 && kind < 8) || (kind > 19 && kind != 23)) for (int i = 0; i < 12 && u.room[i + 1].x > 0.0; i += 2) {      // (dust may be in a room, and moths and bats: no leaf, no butterfly, no rain)
        vec4 a = u.room[i], b = u.room[i + 1]; vec2 o = p.xz - a.xy; o = abs(vec2(o.x * a.z + o.y * a.w, o.y * a.z - o.x * a.w)); if (o.x < b.x && o.y < b.y && p.y > b.z && p.y < b.w) { none(); return; }
    }
    float d = max(length(p - u.cam.xyz), 0.05), px = 2.0 * size / d * u.rt.w; vec2 half_ = vec2(size);
    bool glow = kind == 18 || kind == 1 || kind == 2 || kind == 6 || kind == 7 || kind == 12 || kind == 22;
    if (kind == 5) { half_ = vec2(0.004, 0.085); px = 2.0 * half_.x / d * u.rt.w; float m = max(0.8 / px, 1.0); half_.x *= m; solid *= clamp(px * 2.4, 0.30, 1.0) * smoothstep(0.35, 0.9, d); }      // (thinner than a pixel: a pixel wide and as much fainter)
    else if (glow) { float m = max((kind == 2 ? 4.2 : kind == 7 ? 1.4 : 1.7) / px, 1.0), k = 1.0 / (m * m); half_ *= m; if (kind == 2) { float u_ = d / u.rt.w; half_ = vec2(max(size * 5.0, max(0.0254 * d / (1.0 + d / 18.0), 2.4 * u_))); solid = max(size * 0.8, 1.35 * u_) / half_.x; col *= min(k * 34.0, 1.0); } else solid *= kind == 6 ? clamp(k * 2.5, 0.40, 1.0) : min(k * (kind == 7 ? 7.0 : kind == 22 ? 9.0 : kind == 12 ? 5.0 : 3.0), 1.0); solid *= smoothstep(0.15, 0.6, d); }
    else if (kind == 17 || kind == 20 || kind == 21) {}
    else if (kind == 4 || kind == 23 || (kind == 8 && u.box.y < 1.5)) { float m = max(2.2 / px, 1.0); half_ *= m; solid *= px < 0.45 ? 0.0 : clamp(1.6 / m, 0.55, 1.0); }      // (birds are looked for in the sky: small ones stay, as a speck two pixels wide and fainter. By the rule of the others none was left past 80 m, and they are seldom nearer)
    else gone = 1.0 - smoothstep(u.up.w, u.up.w * 1.5, px);
    if (kind == 2) col *= edge; else solid *= edge * (1.0 - gone); if (kind == 4 || kind == 23) solid = solid < 0.5 ? 0.0 : solid;      // (super.frag takes only what covers more than 0.38 for small and quick: fainter birds left trails in the sky)
    if (solid <= 0.004 && kind != 2) { none(); return; }
    p += ax * half_.x * q.x + ay * half_.y * q.y;
    v_c = vec4(col * (kind == 2 ? 1.0 : u.sunc.w), solid);      // (a firefly: as bright as the eye takes it for, whatever it is used to; w: how much of its halo is the animal)
    gl_Position = u.vp * vec4(p, 1.0);
}
