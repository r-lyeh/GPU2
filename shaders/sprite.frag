#version 450
#extension GL_GOOGLE_include_directive : require
#include "film.glsl"
#include "air.glsl"
#include "canopy.glsl"
#include "motion.glsl"
// a sprite is lit as a whole, as if it were round: the sun or its shade at its middle and at its head, the sky, the lamps, the fog. (By its flat normal it would go dark at once when it turns.)
layout(location = 0) in vec2 v_uv;
layout(location = 1) flat in vec4 v_mid;
layout(location = 2) flat in vec4 v_tint;
layout(location = 3) flat in vec4 v_k;
layout(location = 4) flat in vec3 v_top;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 2, binding = 0) uniform sampler2D s_img;
layout(set = 2, binding = 1) uniform sampler2D s_can;
layout(set = 3, binding = 0) uniform L {                // = LtFrame in src/common.h
    vec4 sun_dir; vec4 sun_rgb; vec4 ambient_rgb; ivec4 counts; vec4 sky_h; vec4 sky_z; vec4 sky_g; vec4 air0, air1; vec4 can0, can1; vec4 lp[16]; vec4 lc[16]; vec4 sh[9]; vec4 ld[16]; vec4 la[16]; vec4 lm0, lm1;
} l;
#define LAMPS_TEX 2
#define LAMPS_BLOCK 1
#define LAMP_WRAP 1.0
#include "lamps.glsl"
layout(set = 3, binding = 2) uniform E { vec4 eye; } e;      // w: how much less of the light's colour and of the film's grade it gets (r_sprite_plain)
vec3 sh_irr(vec3 n) { return max(l.sh[0].rgb + l.sh[1].rgb * n.y + l.sh[2].rgb * n.z + l.sh[3].rgb * n.x + l.sh[4].rgb * (n.x * n.y) + l.sh[5].rgb * (n.y * n.z) + l.sh[6].rgb * (3.0 * n.z * n.z - 1.0) + l.sh[7].rgb * (n.x * n.z) + l.sh[8].rgb * (n.x * n.x - n.y * n.y), vec3(0.0)); }
float sun_at(vec3 p) { vec2 n = canopy_near(s_can, p, l.can0, l.can1, 0.66, 0.35, true); return mix(canopy_sun(s_can, p, l.can0, l.can1), 1.0 - n.x, n.y); }
void main() {
    vec4 a = textureLod(s_img, v_uv, 0.0); if (a.a < 0.5) discard;
    vec3 alb = a.rgb * v_tint.rgb, L = -l.sun_dir.xyz, view = v_mid.xyz - e.eye.xyz, to = normalize(vec3(-view.x, 0.0, -view.z) + 1e-6);
    float sun = 0.5 * (sun_at(v_mid.xyz) + sun_at(v_top)) * v_k.y * smoothstep(-0.02, 0.06, L.y), side = 0.60 + 0.25 * dot(to, L);      // (seen with the sun behind it, more of what one sees is its shaded side)
    float open_ = mix(canopy_sky(s_can, v_mid.xyz, l.can0, l.can1), 1.0, 0.25) * v_k.x;
    vec3 lit = l.sun_rgb.rgb * (sun * side) + sh_irr(normalize(to + vec3(0.0, 0.7, 0.0))) * (0.75 * open_) + l.sun_rgb.rgb * max(L.y, 0.0) * vec3(0.05, 0.05, 0.035) * v_k.x + lamps(v_mid.xyz, to, vec3(1.0)) * 0.75; const vec3 Y = vec3(0.30, 0.55, 0.15); float k = e.eye.w;
    lit = mix(lit, vec3(dot(lit, Y)), 0.75 * k); vec3 col = alb * lit; col = mix(col, vec3(dot(col, Y)), 0.36 * k) * (1.0 - 0.30 * k);      // (a drawing has its colours already: the grade makes them stronger once more)
    vec3 SKY = air_haze(sky_radiance(normalize(vec3(view.x, 0.0, view.z) + 1e-6), L, l.sun_rgb.rgb, l.ambient_rgb.w, l.sky_h, l.sky_z, l.sky_g, l.air0, l.air1), l.ambient_rgb.rgb, l.air1), fog_t = pow(vec3(1.0 - v_mid.w), vec3(1.0 - 0.45 * l.sky_g.z, 1.0, 1.0 + 0.9 * l.sky_g.z));
    o_col = vec4(hdr_enc(mix(SKY, col, fog_t) * l.sh[1].w), 1.0); o_alb = mo_put(v_k.zw);
}
