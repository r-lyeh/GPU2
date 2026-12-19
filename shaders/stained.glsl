// stained.glsl: the windows of a church (library/place/abbey.c2), drawn here and not in a texture: the panes and the light that falls through them on the floor are the same picture.
// p: metres, from the middle of the sill; kind: 0 .. 3 the windows along the walls, 4 the great one over the altar, 5 the one over the door; soft: how blurred, in metres. Black outside of it
const vec3 SG[7] = vec3[7](vec3(0.70, 0.022, 0.018), vec3(0.025, 0.095, 0.78), vec3(0.92, 0.52, 0.055), vec3(0.035, 0.40, 0.12), vec3(0.78, 0.80, 0.72), vec3(0.26, 0.055, 0.46), vec3(0.80, 0.25, 0.27));      // ruby, cobalt, gold, green, white, violet, rose
vec2 sg_size(int kind) { return kind == 4 ? vec2(3.0, 5.2) : kind == 5 ? vec2(1.7, 2.6) : vec2(1.25, 3.4); }
float sg_top(float x, vec2 s) { float h = min(s.x * 0.85, s.y), u = min(abs(x) / (0.5 * s.x), 1.0); return s.y - h * (1.0 - sqrt(max(1.0 - pow(u, 1.7), 0.0))); }      // (as `glaze` in library/place/shell.c2 cuts it)
float sg_h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
// a round of petals: q from its middle, r how big, m how many; c: its colour so far, d: how near the next lead is
void sg_round(vec2 q, float r, float m, int ground, int petal, int heart, inout int c, inout float d, inout vec2 id) {
    float l = length(q); if (l > r + 0.03) return; float e = abs(l - r); d = min(d, e); if (l > r) return;
    float a = atan(q.y, q.x) * m / 6.2831853, k = floor(a + 0.5), f = a - k; id = vec2(k + 3.0 * float(ground), 1.0);
    float r1 = r * 0.80; if (l > r1) { c = mod(k, 2.0) > 0.5 && m > 5.0 ? 4 : 2; d = min(d, min(l - r1, (0.5 - abs(f)) * 6.2831853 / m * l)); return; }      // a ring of beads
    d = min(d, r1 - l); float r2 = r * 0.20; if (l < r2) { c = heart; d = min(d, r2 - l); return; } d = min(d, l - r2);
    float edge = r1 * (0.93 - 1.55 * f * f - 0.6 * abs(f)); c = l < edge ? petal : ground; d = min(d, abs(l - edge) * 0.8); if (l < edge) d = min(d, abs(f) < 0.5 ? (0.5 - abs(f)) * 6.2831853 / m * l : 1.0);
}
vec3 stained(vec2 p, int kind, float soft) {
    vec2 s = sg_size(kind); float top = sg_top(p.x, s), side = 0.5 * s.x - abs(p.x), e = min(min(side, p.y), (top - p.y) * 0.72); if (e < -soft) return vec3(0.0);
    int c = 1; float d = 1.0; vec2 id = vec2(0.0); const float B = kind == 4 ? 0.13 : 0.10;
    if (e < B) {                                                // the border: a row of small panes
        float w = B * 1.35, t = side < min(p.y, (top - p.y) * 0.72) ? p.y : p.x + 9.0 * w, k = floor(t / w), f = t / w - k; int m = int(mod(k, 4.0)); c = m == 0 ? 0 : m == 2 ? 2 : kind == 1 ? 3 : 1; d = min(min(f, 1.0 - f) * w, B - e); id = vec2(k, side > 0.3 ? 7.0 : 2.0);
    } else {
        // the ground: lozenges, a spark of another colour where they meet
        const int G0 = kind == 1 ? 0 : kind == 2 ? 3 : kind == 3 ? 5 : 1, G1 = kind == 1 ? 1 : kind == 2 ? 2 : kind == 3 ? 6 : 0; const float L = kind == 4 ? 0.24 : 0.19;
        vec2 q = vec2(p.x + p.y * 0.62, p.x - p.y * 0.62) / L, i = floor(q + 0.5), f = abs(q - i); d = min(0.5 - f.x, 0.5 - f.y) * L * 0.75; c = G0; id = i; { float k = max(0.5 - f.x, 0.5 - f.y); if (k < 0.17) { c = G1; d = min(d, (0.17 - k) * L); } else d = min(d, (k - 0.17) * L); }
        d = min(d, e - B);
        if (kind == 4) {                                        // a rose over three lights
            vec2 r = p - vec2(0.0, 3.62); float l = length(r); if (l < 1.17) { d = abs(l - 1.17); if (l < 1.14) { float a = atan(r.y, r.x) * 12.0 / 6.2831853, k = floor(a + 0.5), an = k * 6.2831853 / 12.0; vec2 o = r - 0.90 * vec2(cos(an), sin(an)); c = 0; id = vec2(k, 5.0); d = min(d, (0.5 - abs(a - k)) * 0.5236 * l); if (l > 0.60) sg_round(o, 0.20, 6.0, mod(k, 2.0) > 0.5 ? 3 : 5, 4, 2, c, d, id); else sg_round(r, 0.60, 12.0, 1, 0, 2, c, d, id); d = min(d, abs(l - 0.60)); } }
            else for (int x = -1; x <= 1; x++) for (int y = 0; y < 2; y++) sg_round(p - vec2(0.86 * float(x), 0.62 + 0.92 * float(y)), 0.37, 8.0, (x + y & 1) == 0 ? 0 : 3, y == 0 ? 4 : 6, 2, c, d, id);
        } else if (kind == 5) sg_round(p - vec2(0.0, 1.25), 0.62, 12.0, 0, 2, 1, c, d, id);
        else for (int y = 0; y < 3; y++) sg_round(p - vec2(0.0, 0.62 + 0.92 * float(y)), 0.41, (kind & 1) == 0 ? 8.0 : 6.0, kind == 0 ? 0 : kind == 1 ? 1 : kind == 2 ? 5 : 3, y == 1 ? 4 : kind == 3 ? 2 : 6, kind == 3 ? 0 : 2, c, d, id);
    }
    vec3 o = SG[c] * (0.62 + 0.75 * sg_h(id + float(kind) * 13.0));      // (no two panes are as thick)
    const float LEAD = 0.011; o *= mix(0.02, 1.0, smoothstep(max(LEAD - soft, 0.0), LEAD + soft, d));
    return o * smoothstep(-soft, soft, e);
}
// what the sun throws on the floor of the church: q: the place, lengthwise and across, y: how high; L: toward the sun, in the church's own space. Its measures are `Church` in library/place/abbey.c2: 22 by 8.6 m
vec3 stained_floor(vec2 q, float y, vec3 L, vec2 jit) {
    if (L.y < 0.04) return vec3(0.0); const float X = 11.0, Z = 4.3, IN = 0.42, B = 4.4;
    for (int w = 0; w < 2; w++) {                               // through a side wall, or through one of the ends
        float a = w == 0 ? L.z : L.x, wall = (w == 0 ? Z : X) - IN; if (abs(a) < 1e-3) continue; float g = a > 0.0 ? 1.0 : -1.0, t = (g * wall - (w == 0 ? q.y : q.x)) / a; if (t <= 0.0) continue; vec2 o = w == 0 ? vec2(q.x + L.x * t, y + L.y * t) : vec2(q.y + L.z * t, y + L.y * t), so = (w == 0 ? vec2(L.x, L.y) : vec2(L.z, L.y)) / abs(a);
        if (abs(o.x) > (w == 0 ? X : 0.5 * Z)) continue; int kind = w == 1 ? (g < 0.0 ? 4 : 5) : 0; float u = o.x, y0 = kind == 4 ? 2.2 : kind == 5 ? 5.0 : 2.5;
        if (w == 0) { float j = clamp(floor((o.x + X) / B), 0.0, 4.0); u = o.x + X - (j + 0.5) * B; kind = g > 0.0 ? int(j) & 3 : int(6.0 - j) & 3; } vec2 p = vec2(u, o.y - y0), s = sg_size(kind);
        // (the wall is 0.8 m thick: what its two edges leave of the light)
        float open = 1.0; for (int e = 0; e < 2; e++) { vec2 r = p + so * (e == 0 ? IN : -0.38); open *= smoothstep(-0.01, 0.13, min(min(0.5 * s.x - abs(r.x), r.y), sg_top(r.x, s) - r.y)); } if (open <= 0.0) continue;
        float blur = 0.0045 * t; vec3 c = vec3(0.0); for (int i = 0; i < 4; i++) { float an = 1.5708 * float(i) + 0.46; c += stained(p + blur * 1.05 * vec2(cos(an), sin(an)), kind, blur * 0.9 + 0.004); } return c * open / 4.0; }      // (the sun is no point: the picture is as sharp as it is near. Four places that stay where they are: three that turned from pixel to pixel left grain)
    return vec3(0.0);
}
