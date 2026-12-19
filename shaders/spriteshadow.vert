#version 450
#extension GL_GOOGLE_include_directive : require
#define SHADOW
#include "cloud.glsl"
// a flat picture that stands in the world and turns round its own upright line to the eye (src/sprite.c); with SHADOW: turned to the sun, into the near map of the plants' shade (as treeshadow.vert)
layout(location = 0) in vec4 a_at;                      // its feet, how high it is
layout(location = 1) in vec4 a_uv;                      // its cell: u0 v0 u1 v1
layout(location = 2) in vec4 a_tint;
layout(location = 3) in vec4 a_x;                       // how wide it is, how much of the sky it sees, how far it is drawn nearer (what lies on it), 0
layout(location = 4) in vec4 a_was;                     // where its feet were a frame ago
#ifdef SHADOW
layout(set = 1, binding = 0) uniform U { vec4 c0; vec4 c1; vec4 dir; } u;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out float v_h;
#else
layout(set = 1, binding = 0) uniform U { mat4 vp; vec4 cam; vec4 fog; vec4 cl; vec4 cl2; mat4 pvp, nvp; } u;      // cam.w: the fog's density, fog.x: its falloff
layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_mid;               // its middle, the fog
layout(location = 2) flat out vec4 v_tint;
layout(location = 3) flat out vec4 v_k;                 // the sky it sees, the clouds' shadow, how far it moved in the picture
layout(location = 4) flat out vec3 v_top;
#endif
void main() {
    int q = gl_VertexIndex % 6; vec2 c = vec2((q == 1 || q == 2 || q == 4) ? 1.0 : 0.0, (q == 2 || q == 4 || q == 5) ? 1.0 : 0.0); v_uv = mix(a_uv.xw, a_uv.zy, c);
#ifdef SHADOW
    vec2 f = length(u.c1.xy) > 1e-3 ? normalize(u.c1.xy) : vec2(0.0, 1.0); vec3 P = a_at.xyz + vec3(-f.y, 0.0, f.x) * ((c.x - 0.5) * a_x.x) + vec3(0.0, c.y * a_at.w, 0.0);
    v_h = (P.y + 0.42 - u.c0.w + 240.0) * 0.01;      /* (told 42 cm higher than it is: what hangs lower than 40 over the ground throws no full shade there, canopy_near, and people seemed to float) */ vec2 uv = (P.xz - P.y * u.c1.xy - u.c0.xy) * u.dir.x; gl_Position = vec4(uv.x * 2.0, -uv.y * 2.0, 0.5, 1.0);
#else
    vec3 e = u.cam.xyz - a_at.xyz; vec2 f = normalize(e.xz + vec2(1e-5)); vec3 P = a_at.xyz + vec3(f.y, 0.0, -f.x) * ((c.x - 0.5) * a_x.x) + vec3(0.0, c.y * a_at.w, 0.0) + vec3(f.x, 0.0, f.y) * a_x.z;
    gl_Position = u.vp * vec4(P, 1.0); vec3 M = a_at.xyz + vec3(0.0, a_at.w * 0.5, 0.0); float len = length(M - u.cam.xyz), a = u.fog.x * (M.y - u.cam.y), k = exp(-u.fog.x * u.cam.y) * (abs(a) < 1e-3 ? 1.0 : (1.0 - exp(-a)) / a);
    v_mid = vec4(M, 1.0 - exp(-len * u.cam.w * k)); v_top = a_at.xyz + vec3(0.0, a_at.w * 0.85, 0.0); v_tint = a_tint; vec4 n = u.nvp * vec4(M, 1.0), o = u.nvp * vec4(M + a_was.xyz - a_at.xyz, 1.0); v_k = vec4(a_x.y, cloud_shadow(M, u.cl, u.cl2), n.xy / max(n.w, 0.1) - o.xy / max(o.w, 0.1));
#endif
}
