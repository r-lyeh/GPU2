#version 450
#extension GL_GOOGLE_include_directive : require
// what the last frame saw, put into the round picture (pano.glsl, src/pano.c). Only things 20 m away and more; what is behind them stays as it was
#include "film.glsl"
#include "screen.glsl"
#include "pano.glsl"
layout(location = 0) in vec2 v_uv;
layout(set = 2, binding = 0) uniform sampler2D s_last;
layout(set = 2, binding = 1) uniform sampler2D s_far;
layout(set = 2, binding = 2) uniform sampler2D s_old;       // the round picture from where it stood before
layout(set = 3, binding = 0) uniform U {
    mat4 pvp;                                               // the last frame's view-projection
    vec4 at;                                                // where the picture stands, 1 / the exposure of the last frame
    vec4 old;                                               // where it stood before, 1: it moves now
    vec4 n;                                                 // how large the last frame was drawn; 1: there is one
} u;
layout(location = 0) out vec4 o_col;
float far_at(vec2 uv) { return abs(SCR0(s_far, (floor(uv * u.n.xy) + 0.5) / u.n.xy, u.n.xy).a); }
void main() {
    vec3 d = pn_dir(v_uv); vec4 a = u.pvp * vec4(u.at.xyz, 1.0), b = u.pvp * vec4(d, 0.0), c = b; o_col = vec4(0.0); bool ok = u.n.z > 0.5; float s = 6e4, t = 0.0; vec2 uv = vec2(0.0);
    for (int i = 0; i < 3 && ok; i++) {
        if (c.w <= 0.0) { ok = false; break; }
        uv = vec2(c.x, -c.y) / c.w * 0.5 + 0.5; vec2 e = min(uv, 1.0 - uv); if (min(e.x, e.y) < 0.003) { ok = false; break; }
        s = far_at(uv); if (s > 5e4) break;
        t = (s - a.w) / max(b.w, 1e-3); c = a + b * t;
    }
    if (ok && s < 5e4) { uv = vec2(c.x, -c.y) / c.w * 0.5 + 0.5; ok = t > 20.0 && t < 4e4 && all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))) && abs(far_at(uv) - s) < 0.12 * s; }
    if (ok) { o_col = vec4(min(hdr_dec(SCR0(s_last, uv, u.n.xy).rgb) * u.at.w, vec3(900.0)), s < 5e4 ? t : 6e4); return; }
    if (u.old.w < 0.5) discard;
    vec4 w = pn_look(s_old, u.at.xyz, d, u.old.xyz); if (w.a > 0.0 && w.a < 5e4) { vec3 m = u.at.xyz - u.old.xyz; float q = dot(m, d); w.a = max(sqrt(max(q * q - dot(m, m) + w.a * w.a, 0.0)) - q, 1.0); } o_col = w;
}
