#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "bow.glsl"
// a puff of spray, or a drop (spray.vert)
layout(location = 0) in vec2 v_q;
layout(location = 1) in vec4 v_c;
layout(location = 2) in vec4 v_s;
layout(location = 3) in vec3 v_d;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 3, binding = 0) uniform C { vec4 sun; } u;         // toward the sun
float lump(vec3 p) {                                            // 0..1, soft lumps in the air
    vec3 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); vec4 h = fract(sin(vec4(0.0, 57.0, 113.0, 170.0) + dot(i, vec3(1.0, 57.0, 113.0))) * 437.58), g = fract(sin(vec4(1.0, 58.0, 114.0, 171.0) + dot(i, vec3(1.0, 57.0, 113.0))) * 437.58), m = mix(h, g, f.x);
    return mix(mix(m.x, m.y, f.y), mix(m.z, m.w, f.y), f.z);
}
void main() {
    float r = dot(v_q, v_q); if (r >= 1.0) discard;
    float a = v_c.a * (1.0 - r) * (1.0 - r); if (v_c.a > 0.02 && fwidth(v_q.x) < 0.35) { float n = lump(v_d * 1.9) * 0.55 + lump(v_d * 4.6 + 7.0) * 0.45; a *= smoothstep(0.20, 0.80, n + 0.45 * (1.0 - r) - 0.12) * 1.25; }      // (torn, not a ball)
    vec3 c = v_c.rgb + v_s.rgb;
    if (v_s.w > 0.0) c += v_s.rgb * rainbow(normalize(v_d), u.sun.xyz) * 2.2;
    if (a < 0.003) discard;
    o_col = vec4(hdr_enc(c) * a, a); o_alb = vec4(vec3(a), a * 0.5);
}
