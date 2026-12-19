#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "screen.glsl"
// what the lens and the shutter do to the picture, in the scene's light: what is nearer or further than where it is focused goes soft (a disc), and what moved while the shutter was open is drawn out along its way
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_col;
layout(set = 2, binding = 0) uniform sampler2D s_img;
layout(set = 2, binding = 1) uniform sampler2D s_dist;      // a: how far away
layout(set = 2, binding = 2) uniform sampler2D s_move;      // where each pixel was a frame ago (taa.frag)
layout(set = 3, binding = 0) uniform U {
    vec4 p;                 // the picture's size, near, far
    vec4 q;                 // x: how wide the lens is open (pixels of blur for 1/m out of focus), y: 1 / the distance it is focused at, z: the shutter: the share of the frame it is open, w: the frame's number
} u;
#define LK(s, uv) SCR(s, uv, u.p.xy)
#define LK2(s, uv) SCR(s, uv, min(u.p.xy, vec2(textureSize(s, 0))))      // (these may be half as large)
float coc(float s) { return clamp(u.q.x * (1.0 / max(s, 0.15) - u.q.y), -5.0, 5.0); }      // (pixels; above 0: nearer than the focus)
void main() {
    vec3 c = LK(s_img, v_uv).rgb; o_col = vec4(c, 1.0);
    vec4 mv = LK2(s_move, v_uv); float s = abs(LK2(s_dist, v_uv).a), r = abs(coc(s)); vec2 vel = vec2(0.0);
    float rn = max(coc(mv.w), 0.0);                          // (something near and soft spreads over what is behind it: the nearest around here, which taa.frag has found for each pixel of the smaller picture)
    if (u.q.z > 0.0) {
        if (mv.z > 0.1) vel = -mv.xy * u.q.z;
        float l = length(vel * u.p.xy); vel *= min(1.0, 14.0 / max(l, 1e-3));
    }
    float R = max(r, rn), m = length(vel * u.p.xy);
    if (R < 0.35 && m < 0.8) return;
    float j = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * u.q.w, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    if (R < 0.35) {                                         // only moved, as most of what there is outdoors: a few looks along the way, more on a longer one
        vec3 a = vec3(0.0); int n = int(clamp(m * 0.8 + 2.0, 3.0, 12.0)); float o = fract(j * 0.159); for (int i = 0; i < n; i++) a += hdr_dec(LK(s_img, v_uv + vel * ((float(i) + o) / float(n) - 0.5)).rgb);
        o_col.rgb = hdr_enc(a / float(n)); return;
    }
    vec3 sum = hdr_dec(c); float ws = 1.0; const int N = 14; float clampd = dot(sum, vec3(0.33)) * 6.0 + 0.005;      // (a spark in the dark, a firefly say, must not show as the dots of these few looks)
    for (int i = 0; i < N; i++) {
        float f = (float(i) + 0.5) / float(N), a = 2.3999632 * float(i) + j, rr = sqrt(f) * R; vec2 o = vec2(cos(a), sin(a)) * rr / u.p.xy + vel * (fract(f * 7.0 + j * 0.159) - 0.5), t = v_uv + o;
        float st = abs(LK2(s_dist, t).a), ct = coc(st), w = st < s * 0.93 ? smoothstep(rr - 1.0, rr + 0.5, abs(ct)) : r > 0.35 ? 1.0 : smoothstep(rr - 1.0, rr + 0.5, abs(ct)) ;      // (what is sharp does not leak into what is soft before it)
        w = max(w, m > 0.8 ? 0.6 : 0.0); vec3 x = min(hdr_dec(LK(s_img, t).rgb), vec3(clampd)); sum += x * w; ws += w;
    }
    o_col.rgb = hdr_enc(sum / ws);
}
