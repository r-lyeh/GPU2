// lamps.glsl: the runtime point, spot and area lights on the ground and the plants, diffuse only. The four that matter most have shadows, from the same maps as the model's (prop.frag),
// so a lamp in a room does not light the hill through the floor. Needs the block l; LAMPS_TEX and LAMPS_BLOCK are the bindings
layout(set = 2, binding = LAMPS_TEX) uniform sampler2DArray s_pl;
layout(set = 3, binding = LAMPS_BLOCK) uniform Pl {
    mat4 face[24];                                      // per shadow slot (4): +x -x +y -y +z -z, world -> that face's clip
    vec4 info;                                          // x: near, y: far, z: 1 when the shadow exists
} pl;
// an area light (a rectangle that faces ld.xyz, half sizes in la.xy): the nearest point of the rectangle to P stands for the light, and only the front of it shines
vec3 area_point(int i, vec3 P) {
    vec3 c = l.lp[i].xyz, nr = l.ld[i].xyz;
    vec3 up = abs(nr.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    vec3 rt = normalize(cross(up, nr)), u = cross(nr, rt), q = P - c;
    return c + rt * clamp(dot(q, rt), -l.la[i].x, l.la[i].x) + u * clamp(dot(q, u), -l.la[i].y, l.la[i].y);
}
float lamp_shadow(int i, vec3 P) {
    int slot = int(l.lc[i].w + 0.5);
    if (pl.info.z < 0.5 || slot < 1) return 1.0;
    vec3 d = P - l.lp[i].xyz, a = abs(d);
    int f = (a.x >= a.y && a.x >= a.z) ? (d.x > 0.0 ? 0 : 1) : (a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5));
    bool one = l.ld[i].w > -0.5 || (l.la[i].z > 0.5 && l.la[i].z < 1.5);     // a spot or an area light has one face, along its direction
    if (one) f = 0;
    f += 6 * (slot - 1);
    vec4 c = pl.face[f] * vec4(P, 1.0);
    if (c.w <= 0.0) return one ? 0.0 : 1.0;
    vec2 uv = clamp(c.xy / c.w, -0.99, 0.99) * vec2(0.5, -0.5) + 0.5, px = 1.5 / vec2(textureSize(s_pl, 0).xy);      // (past the face's edge: what the edge says)
    float lit = 0.0;                                    // (the ground and the plants are not in the map, so they cannot shade themselves: hardly a margin)
    for (int k = 0; k < 4; k++) {
        float z = textureLod(s_pl, vec3(uv + (vec2(k & 1, k >> 1) - 0.5) * px, float(f)), 0.0).r;
        lit += c.w - 0.02 <= pl.info.x * pl.info.y / (pl.info.y - z * (pl.info.y - pl.info.x)) ? 0.25 : 0.0;
    }
    return lit;
}
// the light of a room that falls out of its window (la.z: 2): as if from a lamp a little behind the pane and over its middle, so the window's shape lies on the ground with its cross in it, wider and softer the farther out
float window_light(int i, vec3 P, out vec3 L) {
    vec3 N = l.ld[i].xyz, d = P - l.lp[i].xyz, S = l.lp[i].xyz - N * 0.95 + vec3(0.0, l.la[i].y, 0.0); L = S - P; const float z = dot(d, N), r2 = dot(L, L); L *= inversesqrt(r2); if (z < 0.01) return 0.0;
    const float f = 0.95 / (0.95 + z), soft = 0.016 + 0.10 * (1.0 - f); vec2 q = vec2(dot(d, vec3(N.z, 0.0, -N.x)) * f, l.la[i].y + (d.y - l.la[i].y) * f), e = smoothstep(vec2(-soft), vec2(soft), l.la[i].xy - abs(q));
    const float bars = 1.0 - 0.88 * (1.0 - smoothstep(0.018, 0.026 + soft, min(abs(q.x), abs(q.y)))) * smoothstep(0.20, 0.06, soft), w = max(1.0 - r2 / (l.lp[i].w * l.lp[i].w), 0.0);
    return (e.x * e.y * bars + 0.05 * smoothstep(0.0, 0.6, z)) * w * w / (0.35 + 0.30 * r2) / (1.0 + l.la[i].w * r2) * 2.6;      // (beyond three metres it is gone soon: four small windows lit the wall across the lane as if they were lamps on it)
}
// a fire in a shed or a house (la.z: 3): its walls and its roof, as planes round it (src/fire.c: fr_shed). Without them a forge lit the meadow behind it and its own shingles from above. true: P gets nothing
bool shed_shuts(int i, vec3 P, float ny) {
    vec3 o = P - l.lp[i].xyz; const vec4 a = l.la[i]; const vec2 far_ = abs(l.ld[i].yz); const float c = cos(l.ld[i].x), s = sin(l.ld[i].x); o = vec3(o.x * c + o.z * s, o.y, o.z * c - o.x * s); float t;
    if (o.x < -a.x) { t = -a.x / o.x; if (o.z * t > -a.y && o.z * t < far_.y) return true; }
    if (o.z < -a.y) { t = -a.y / o.z; if (o.x * t > -a.x && o.x * t < far_.x) return true; }
    if (o.x > far_.x) { t = far_.x / o.x; if (o.z * t > -a.y && o.z * t < far_.y) return l.ld[i].y < 0.0 || o.y * t > a.w; }
    if (o.z > far_.y) { t = far_.y / o.z; if (o.x * t > -a.x && o.x * t < far_.x) return l.ld[i].z < 0.0 || o.y * t > a.w; }
    return a.w < 20.0 && o.x > -a.x && o.z > -a.y && o.y > a.w - (ny > -0.3 ? 0.28 : 0.055) + 0.7 * (0.5 * (far_.y + a.y) - abs(o.z - 0.5 * (far_.y - a.y)));      // (on top of the roof. ny: what looks down is under it; the edges of its shingles look sideways)
}
// a fire in the open by a castle (la.z: 4, la.w: 1): what its walls leave of it. ld: the castle's middle and its turn, la.x: half the side of its yard, la.y: half the gate's width
float fort_shuts(int i, vec3 P) {
    const float H = l.la[i].x, c = cos(l.ld[i].z), s = sin(l.ld[i].z); if (P.y > l.lp[i].y + 6.5) return 1.0; vec2 a = l.lp[i].xz - l.ld[i].xy, b = P.xz - l.ld[i].xy; a = vec2(a.x * c + a.y * s, a.y * c - a.x * s); b = vec2(b.x * c + b.y * s, b.y * c - b.x * s);
    const bool round_ = l.la[i].w > 1.5, A = (round_ ? length(a) : max(abs(a.x), abs(a.y))) < H, B = (round_ ? length(b) : max(abs(b.x), abs(b.y))) < H; if (A == B) return 1.0;      // (la.w 2: a town's wall, which goes round)
    const float t = (H - a.y) / (b.y - a.y); if (t <= 0.0 || t >= 1.0) return 0.0;
    float w = abs(mix(a.x, b.x, t)); for (int e = -1; e <= 1; e += 2) { const float q = (H + 2.4 * float(e) - a.y) / (b.y - a.y); if (q > 0.0 && q < 1.0) w = max(w, abs(mix(a.x, b.x, q))); }      // (the gate is a passage, five metres long: in at one end and out at the other)
    return smoothstep(l.la[i].y + 0.25, l.la[i].y - 0.35, w);
}
#ifndef LAMP_WRAP
#define LAMP_WRAP 0.0
#endif
vec3 lamp_geo = vec3(0.0);      // the way the surface itself looks, when n is that of its bumps: a wall with its back to a fire had streaks of light on the edges of its stones
float lamp_out = 1.0;           // 0: inside a building, where a fire in the open (la.z: 4) does not reach: a castle's braziers lit the passages in its walls through the stone
vec3 lamps(vec3 P, vec3 n, vec3 alb) {
    vec3 c = vec3(0.0); const bool flat_ = lamp_geo != vec3(0.0);
    for (int i = 0; i < l.counts.x && i < 16; i++) {
        if (l.la[i].z > 1.5 && l.la[i].z < 2.5) { vec3 o = P - l.lp[i].xyz, to; if (dot(o, o) > l.lp[i].w * l.lp[i].w) continue; float k = window_light(i, P, to); if (k > 0.0 && flat_) k *= smoothstep(-0.02, 0.16, dot(lamp_geo, to)); if (k > 0.0) c += alb * l.lc[i].rgb * (k * max((dot(n, to) + LAMP_WRAP) / (1.0 + LAMP_WRAP), 0.0)); continue; }
        if (l.la[i].z > 2.5 && l.la[i].z < 3.5 && shed_shuts(i, P + n * 0.05, n.y)) continue;
        if (l.la[i].z > 4.5 && P.y > l.la[i].w) continue;
        bool area = l.la[i].z > 0.5 && l.la[i].z < 1.5;
        vec3 d = (area ? area_point(i, P) : l.lp[i].xyz) - P;
        float dist = length(d);
        if (dist >= l.lp[i].w) continue;
        vec3 L = d / dist;
        float w = clamp(1.0 - pow(dist / l.lp[i].w, 4.0), 0.0, 1.0), cw = l.ld[i].w;
        float spot = area ? max(dot(-L, l.ld[i].xyz), 0.0) : cw <= -0.5 ? 1.0 : smoothstep(cw, mix(cw, 1.0, 0.35), dot(-L, l.ld[i].xyz));
        float k = max((dot(n, L) + LAMP_WRAP) / (1.0 + LAMP_WRAP), 0.0) * (w * w / (1.0 + 0.1 * dist * dist)) * spot;
        if (flat_) k *= smoothstep(-0.02, 0.16, dot(lamp_geo, L));
        if (l.la[i].z > 3.5 && l.la[i].z < 4.5) { k *= lamp_out; if (l.la[i].w > 0.5 && k > 0.0) k *= fort_shuts(i, P); }
        if (k > 0.0) c += alb * k * l.lc[i].rgb * lamp_shadow(i, P + n * 0.1);
    }
    return c;
}
