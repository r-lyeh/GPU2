// tree_px.glsl: the light of plants and of all that is built; tree.frag and treel.frag are two programs of it
#include "film.glsl"
#include "air.glsl"
#include "stained.glsl"
#include "canopy.glsl"
#include "tree.glsl"
#include "motion.glsl"
// (treez.frag has settled which pixels these are: nothing is thrown away here)
// a tree's or a bush's pixel: bark, a spray of leaves cut out of its card, or the whole plant from a picture (colour, normal, shade) far away. A crown is lit as what it is, a cloud of small leaves: the
// sun fades on its way in, what comes through a leaf is yellower than what it sends back, and the sky's light is less the deeper a leaf hangs.
layout(location = 0) in vec4 o0;                        // (tree_vs.glsl says what is in them)
layout(location = 1) in vec4 o1;
layout(location = 2) flat in vec4 o2;
layout(location = 3) flat in vec4 o3;
layout(location = 4) in vec4 o4;
layout(location = 5) in vec4 o5;
layout(location = 6) in vec4 o6;
layout(location = 7) flat in vec3 o7;
vec3 v_wp, v_n, v_uv, v_view, v_cr; vec4 v_col, v_misc, v_fade; vec2 v_ir, v_pic, v_mo; float v_fog;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;
layout(set = 2, binding = 0) uniform sampler2DArray s_tile;      // rgb: the tint (0.4 is 1), a: the cover
layout(set = 2, binding = 1) uniform sampler2DArray s_pic;       // the pictures: colour and cover
layout(set = 2, binding = 2) uniform sampler2DArray s_picn;      // normal (x right, y up, z to the eye) and shade

layout(set = 2, binding = 3) uniform sampler2D s_can;      // the shade of the trees
layout(set = 2, binding = 6) uniform sampler2DArray s_bump;      // what a tile's relief does with light from three sides (library/scene/flora.c2: bumps), a: the sky it sees
layout(set = 3, binding = 0) uniform L {                // = LtFrame in src/common.h
    vec4 sun_dir;
    vec4 sun_rgb;
    vec4 ambient_rgb;
    ivec4 counts;
    vec4 sky_h;
    vec4 sky_z;
    vec4 sky_g;
    vec4 air0, air1;                                    // the air (air.glsl)
    vec4 can0, can1;                                    // the canopy map (canopy.glsl)
    vec4 lp[16];
    vec4 lc[16];
    vec4 sh[9];
    vec4 ld[16];
    vec4 la[16];                                         // x, y: half size of an area light, z: 1 when the light is one
    vec4 lm0, lm1;                                      // the leaf map (leaf.glsl)
    vec4 vol;                                           // (z less than 0: the sea of sand: its middle xz, -its radius)
} l;
layout(set = 3, binding = 1) uniform T { vec4 tr, eye; } t;      // x: how much light goes through the leaves, y: dew, z: the share of the rooms where nobody has a lamp lit

#define LAMPS_TEX 4
#define LAMPS_BLOCK 2
#include "lamps.glsl"
#define LEAF_TEX 5
#include "leaf.glsl"
#include "weather.glsl"


// the sky's light on a surface facing n (irradiance / pi, spherical harmonics made on the CPU: lt_sky_sh in src/lightlist.c)
vec3 sh_irr(vec3 n) {
    return max(l.sh[0].rgb + l.sh[1].rgb * n.y + l.sh[2].rgb * n.z + l.sh[3].rgb * n.x + l.sh[4].rgb * (n.x * n.y) + l.sh[5].rgb * (n.y * n.z)
             + l.sh[6].rgb * (3.0 * n.z * n.z - 1.0) + l.sh[7].rgb * (n.x * n.z) + l.sh[8].rgb * (n.x * n.x - n.y * n.y), vec3(0.0));
}
vec3 sky_to(vec3 d) { return sky_radiance(d, -l.sun_dir.xyz, l.sun_rgb.rgb, l.ambient_rgb.w, l.sky_h, l.sky_z, l.sky_g, l.air0, l.air1); }      // the sky's light from the direction d

float moss_h(vec2 c) { vec3 q = fract(vec3(c.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
layout(set = 2, binding = 7) uniform sampler2DArray s_rnd;    // chance numbers (r__rnd in src/gpu.c)
float moss_n(vec2 p) { vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); vec4 q = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 0.0)); return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y); }
#include "room.glsl"
const float NEAR_K = 0.92, LEAF_TILT = 1.1;
// how rough and how much of a metal each kind of shine is (shine_of in library/scene/flora.c2): 1 glass, 2 glazed, 3 painted, polished, 4 slate, wet wood, 5 steel, 6 dark steel, 7 iron from the forge
const vec2 SHINE[8] = vec2[8](vec2(1.0, 0.0), vec2(0.14, 0.0), vec2(0.28, 0.0), vec2(0.42, 0.0), vec2(0.55, 0.0), vec2(0.30, 1.0), vec2(0.42, 1.0), vec2(0.55, 0.85));
float ggx(float nh, float nv, float nl, float r) { float a = r * r, d = nh * nh * (a * a - 1.0) + 1.0, k = 0.5 * a; return a * a / (3.14159 * d * d) * 0.25 / ((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k)); }
#ifdef PLANT
#define BUILT_ false      // (treel.frag: for trees, bushes and ferns near by, without all that is for houses)
#else
#define BUILT_ (v_fade.z > 13.5)
#endif
void main() {
    v_wp = o0.xyz; v_fog = o0.w; v_uv = o1.xyz; v_col = vec4(o5.rgb, o1.w); v_fade = o2; v_fade.y = floor(v_fade.y * 64.0 + 0.5) / 64.0; const int shine = int(v_fade.y * 0.125); v_fade.y = mod(v_fade.y, 8.0); if (v_fade.z > 5.5 && v_fade.z < 6.5) v_fade.z = 3.0;      /* (reeds) */ v_pic = o3.xy; v_ir = o3.zw; v_n = o4.xyz; v_misc = vec4(o4.w, o5.w, o6.zw); v_mo = o6.xy;
    v_view = t.eye.xyz - v_wp; v_cr = (v_wp - o7) * v_ir.xyx;      // (v_cr: the place in the crown: the crown is the unit ball)
    // (a bare crown is a haze of twigs thinner than a pixel: as many pixels of it as it covers, others each frame)
    float cut = v_fade.z > 9.5 && v_fade.z < 10.5 ? 0.06 + 0.88 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))) + 0.61803399 * floor(v_fade.y)) : 0.42;
    vec3 alb = v_col.rgb, n = normalize(v_n), cr = v_cr, V = normalize(v_view);
    float glow_ = max(-v_misc.x, 0.0); v_misc.x = glow_ > 0.0 ? 0.6 : v_misc.x; float ao = v_misc.x, leaf = v_col.a, room = BUILT_ && v_col.a < 0.5 ? smoothstep(0.10, 0.60, v_misc.x) : 1.0;      // (room: 0 inside a building: no sun there, no green light from the woods, no moss. library/scene/flora.c2 says how dark each place is)
    const bool rough_ = v_col.a > 1.5 || fract(v_uv.z + 0.02) > 0.12;      /* (a tile's number comes out of the rasterizer a hair off, 47 as 46.9999: such pixels took the light mesh's shade, in a plaid of dots over whole walls) */      // (a picture, or the light mesh)
    vec3 built = vec3(0.0); const float BUILT_AO = 0.7;
    if (BUILT_ && leaf < 0.5 && ao > 0.58) ao = clamp(ao * 2.5 - 1.5, 0.08, 1.0);      // (what is built: outside from 0.6 on, library/scene/flora.c2)
    const bool leaf_pic = leaf > 1.5;
    if (leaf > 1.5) {
        const float side_ = v_pic.y > 1.5 ? -1.0 : 1.0; if (v_pic.y > 1.5) v_pic.y -= 2.0;      // (mirrored)
        // between two of the pictures: some pixels from the one, some from the other, more and more of the next as the eye goes round (others each frame: the TAA mixes them)
        float rnd_ = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * floor(v_fade.y), vec2(0.06711056, 0.00583715))) + 0.37);
        vec3 at_ = vec3(v_uv.xy, rnd_ < smoothstep(0.12, 0.88, v_pic.y) ? v_pic.x : v_uv.z);
        vec4 a = texture(s_pic, at_), b = texture(s_picn, at_);
        alb *= a.rgb;
        vec3 q = b.xyz * 2.0 - 1.0;
        n = normalize(vec3(v_n.z, 0.0, -v_n.x) * (q.x * side_) + vec3(0.0, q.y, 0.0) + v_n * q.z);
        ao = b.a;
        cr += n * vec3(0.85, 0.40, 0.85);               // (the picture is flat: the leaf stands about this much nearer)
        leaf = smoothstep(0.9, 1.15, alb.g / max(alb.r, 1e-3));      // (bark is redder than green)
        { vec3 b = v_cr; float r2 = dot(b, b); b += V * sqrt(max(1.0 - r2, 0.0)); n = normalize(mix(n, normalize(b + vec3(0.0, 0.15, 0.0)), 0.45 * leaf)); }      // (far away the eye takes a crown for a ball: some of a ball's light on top of the leaves' own)
    } else {
        vec2 uvx = dFdx(v_uv.xy), uvy = dFdy(v_uv.xy);
#ifndef PLANT
        // relief: near by, joints and the gaps between stones are really as deep as they look: the eye's ray goes on from the wall's face into it until it meets the tile's height (its alpha: 6 cm from 0.5 to 1), and the stone it meets is what is seen
        const float far_ = length(v_view);
        if (BUILT_ && leaf < 0.5 && v_uv.z > 4.5 && v_fade.w < 3.5 && far_ < t.tr.w) {
            const vec3 px = dFdx(v_wp), py = dFdy(v_wp), m = normalize(v_n), r1 = cross(py, m), r2 = cross(m, px); const float det = dot(px, r1), nv = dot(m, V);
            if (abs(det) > 1e-12 && nv > 0.03) {
                const float D = 0.060 * (1.0 - smoothstep(0.6, 1.0, far_ / t.tr.w)) * smoothstep(0.03, 0.22, nv); const int N = nv > 0.5 ? 8 : 14;
                const vec2 go = -vec2(dot(r1, V) * uvx.x + dot(r2, V) * uvy.x, dot(r1, V) * uvx.y + dot(r2, V) * uvy.y) / det * (D / max(nv, 0.16));      // (so far along the wall while the ray goes from its face to the deepest place)
                float h0 = 2.0 * textureGrad(s_tile, v_uv, uvx, uvy).a - 1.0, d0 = 0.0, d = 0.0; const float s = 1.0 / float(N);
                for (int i = 0; i < N; i++) { d += s; const float h = 2.0 * textureGrad(s_tile, vec3(v_uv.xy + go * d, v_uv.z), uvx, uvy).a - 1.0; if (h >= 1.0 - d) { const float u = h0 - (1.0 - d0), w = h - (1.0 - d); d = mix(d0, d, clamp(-u / max(w - u, 1e-4), 0.0, 1.0)); break; } h0 = h; d0 = d; }
                v_uv.xy += go * d;
            }
        }
#endif
        vec4 a = textureGrad(s_tile, v_uv, uvx, uvy);
        vec3 fn = cross(dFdx(v_wp), dFdy(v_wp)); float facing = abs(dot(fn, V)) / max(length(fn), 1e-9);
        alb *= a.rgb * 2.5;
        const bool wall_ = BUILT_; vec2 e = uvx, f = uvy; float near2 = wall_ ? 1.0 : 1.0 - smoothstep(0.015, 0.050, max(length(e), length(f)));      // (bark is flat again a few trees away)
        if (leaf > 0.5 && near2 > 0.0) {                        // near by each leaf leans its own way (core/foliage painted it so): that much of its own light on top of the crown's round one
            vec3 b = textureGrad(s_bump, v_uv, e, f).rgb, px = dFdx(v_wp), py = dFdy(v_wp), r1 = cross(py, n), r2 = cross(n, px); float s_ = sign(dot(px, r1)); vec3 gu = (r1 * e.x + r2 * f.x) * s_, gv = (r1 * e.y + r2 * f.y) * s_;
            n = normalize(n + 0.75 * near2 * (gu * inversesqrt(max(dot(gu, gu), 1e-20)) * (0.8164966 * b.r - 0.4082483 * (b.g + b.b)) + gv * inversesqrt(max(dot(gv, gv), 1e-20)) * (0.7071068 * (b.g - b.b))));
        }
        if (leaf < 0.5 && (wall_ || v_fade.z < 12.5) && v_uv.z > 3.5 && near2 > 0.0) {      // stones stand out of a wall and plates of bark out of a trunk, and shade each other. The three lights of the bump map add up to one normal that is shorter where less light gets to: any light, the sun or a torch, is its product with that
            vec4 b = mix(vec4(0.5773503, 0.5773503, 0.5773503, 1.0), textureGrad(s_bump, v_uv, e, f), near2);
            vec3 px = dFdx(v_wp), py = dFdy(v_wp), r1 = cross(py, n), r2 = cross(n, px); float det = dot(px, r1);
            if (abs(det) > 1e-12) {
                vec3 gu = (r1 * e.x + r2 * f.x) * sign(det), gv = (r1 * e.y + r2 * f.y) * sign(det);      // (which way u and v grow on the wall)
                built = gu * inversesqrt(max(dot(gu, gu), 1e-20)) * (0.8164966 * b.r - 0.4082483 * (b.g + b.b)) + gv * inversesqrt(max(dot(gv, gv), 1e-20)) * (0.7071068 * (b.g - b.b)) + n * (0.5773503 * (b.r + b.g + b.b));
                n = normalize(built); ao *= mix(1.0, b.a, BUILT_AO);
            }
        }
        if (leaf > 0.5 && v_fade.z < 9.5) {              // each leaf hangs its own way: its two chances are in its colour (own_leaf in library/core/material.c2)
            float warm = clamp((a.r / max(a.g, 1e-3) - 0.90) / 0.35, 0.0, 1.0), shade = clamp((a.g * 2.5 - 0.55) / 0.85, 0.0, 1.0);
            n = normalize(n + LEAF_TILT * vec3(warm - 0.5, 0.35 * (shade - 0.5), fract(warm * 7.0 + shade * 3.0) - 0.5));
        }
        if (v_fade.z > 9.5) leaf *= v_fade.z > 10.5 ? 0.6 : 0.0;       // (twigs are wood; petals let light through)
    }
    if (SPRING > 0.0 && v_fade.z > 0.5 && v_fade.z < 9.5) alb = mix(alb, alb * vec3(1.55, 1.38, 0.95), leaf * SPRING * (0.55 + 0.45 * v_fade.w));      // young leaves: thin and yellow green
    if (AUTUMN > 0.0 && v_fade.z > 0.5 && v_fade.z < 4.5 && leaf > 0.0) {         // each kind its colour, each tree its day, the top and the outside first
        float k = smoothstep(0.0, 0.45, AUTUMN * 1.45 - v_fade.w * 0.6 - 0.25 * (1.0 - ao) - 0.15 * (0.5 - 0.5 * n.y)), b = dot(alb, vec3(0.30, 0.55, 0.15));
        vec3 to = v_fade.z < 1.5 ? vec3(2.9, 1.75, 0.18) : v_fade.z < 2.5 ? vec3(2.7, 1.00, 0.14) : v_fade.z < 3.5 ? vec3(1.75, 0.86, 0.30) : vec3(2.5, 0.52, 0.14);      // birch, beech, oak, bramble
        alb = mix(alb, b * to, k * leaf);
    }
    const bool afloat_ = BUILT_ && v_fade.w > 3.5; const vec3 gn = normalize(v_n); float mossy = 0.0;
    if (BUILT_ && leaf < 0.5 && (afloat_ || room < 0.9)) {      // black mould: where it is damp and no sun comes, on the walls of rooms from the floor up and in the bilge of a boat; green moss is for what stands outside. (A boat's by its own planks' places, or it would swim over them as the boat goes)
        vec2 q = afloat_ ? v_uv.xy * 3.0 + v_uv.z : gn.y > 0.8 ? v_wp.xz + 7.0 : vec2(dot(v_wp.xz, abs(gn.x) > abs(gn.z) + 0.01 ? vec2(0.0, 1.0) : vec2(1.0, 0.0)), v_wp.y) + 7.0; float a = moss_n(q * 1.3) * 0.50 + moss_n(q * 4.1 + 9.0) * 0.28 + moss_n(q * 13.0) * 0.22, damp = afloat_ ? 0.10 + 0.10 * gn.y : 0.16 * smoothstep(1.3, 0.0, v_wp.y - v_pic.x) - 0.04 - 0.10 * max(gn.y, 0.0);
        float k = smoothstep(afloat_ ? 0.60 : 0.56, afloat_ ? 0.80 : 0.74, a + damp) * (afloat_ ? 0.62 : 0.62 * (1.0 - room)); k *= 0.55 + 0.45 * smoothstep(0.35, 0.65, moss_n(q * 31.0)); alb = mix(alb, alb * 0.16 + vec3(0.005, 0.0055, 0.005), k);
    } const float MOSS_TILE = 4.0;           // (how much of it is under moss: its look comes after)
    const bool pane_ = BUILT_ && v_col.a < 0.5 && v_col.r < 0.03 && v_col.b > 1.3 * v_col.r && v_uv.x > 10.9 && v_uv.x < 13.1;      // (a window of a house)
    const bool arid_ = l.vol.z < 0.0 && distance(v_wp.xz, l.vol.xy) < -1.25 * l.vol.z;      // (the desert: no moss, no ivy)
    if (v_col.a < 0.5 && v_fade.z != 13.0 && v_fade.z != 12.0 && !pane_ && !arid_) {                    // moss and lichen on the bark: on the side away from the sun, and where it lies level
        vec2 q = vec2(v_wp.x + v_wp.z, v_wp.y * 0.6); float a = moss_n(q * 1.9) * 0.6 + moss_n(q * 6.3) * 0.4, m = smoothstep(0.62, 0.85, a + 0.22 * max(-gn.z, 0.0) + 0.35 * max(gn.y, 0.0) - 0.10);
        mossy = m * (BUILT_ ? (afloat_ ? 0.0 : 0.45) * room * smoothstep(0.45, 0.75, moss_n(v_wp.xz * 0.7 + v_wp.y)) * (1.0 - 0.75 * smoothstep(0.25, 0.5, v_col.g)) : 0.8);
        if (v_fade.z < 10.5) {                                  // the years on a trunk: dark runs where the rain comes down, pale crusts of lichen, green at the foot
            vec2 qb = vec2((n.x - n.z) * 1.7 + v_fade.w * 40.0, v_wp.y); float r_ = moss_n(vec2(qb.x * 4.3, qb.y * 0.22)) * 0.65 + moss_n(vec2(qb.x * 11.0, qb.y * 0.6 + 5.0)) * 0.35, li = moss_n(q * 3.1 + 21.0) * 0.55 + moss_n(q * 12.0 + 3.0) * 0.45, foot = 1.0 - smoothstep(0.1, 1.5 + 1.2 * a, v_wp.y - v_pic.x);
            alb *= 1.12 - 0.62 * smoothstep(0.46, 0.76, r_); alb = mix(alb, vec3(0.235, 0.245, 0.205), 0.55 * smoothstep(0.60, 0.70, li) * (1.0 - 0.6 * foot)); mossy = max(mossy, 0.80 * foot * smoothstep(0.38, 0.62, a + 0.25 * foot));
        }
        float up_ = fract(v_fade.w * 7.31);                      // ivy: on one trunk in three, from the foot up, its leaves by cells; it stays green in winter
        if (up_ < 0.34 && v_fade.z < 10.5) {
            float axis = length(v_cr.xz) / max(v_ir.x, 1e-3); vec2 qi = vec2(atan(n.z, n.x) * (axis < 1.3 ? max(axis, 0.20) : 0.20), v_wp.y); float top = -1.0 + 1.0 * fract(v_fade.w * 23.7), thick = moss_n(qi * vec2(3.0, 1.1) + 40.0) + 0.55 * smoothstep(top + 0.25, top - 1.2, v_cr.y) - 0.9 * smoothstep(top - 0.35, top + 0.25, v_cr.y);
            vec2 c = qi * vec2(12.0, 13.0); c.x += 0.5 * mod(floor(c.y), 2.0); vec2 i = floor(c), o = i + 0.5 + 0.45 * (vec2(moss_h(i), moss_h(i + 9.0)) - 0.5); vec2 cb = mat2(0.82, 0.57, -0.57, 0.82) * c * 1.17 + 5.3, ib = floor(cb), e1 = (c - o) * vec2(1.0, 0.85), e2 = cb - ib - 0.5 - 0.4 * (vec2(moss_h(ib + 3.0), moss_h(ib + 14.0)) - 0.5); float d1 = length(e1) * (1.0 + 0.24 * cos(5.0 * atan(e1.x, -e1.y))), d2 = length(e2) * (1.0 + 0.24 * cos(5.0 * atan(e2.x, -e2.y))), d = min(d1, d2 + 0.06), h = d1 < d2 + 0.06 ? moss_h(i + 31.0) : 0.8 * moss_h(ib + 31.0), far = smoothstep(0.35, 1.2, fwidth(c.x) + fwidth(c.y));
            float m2 = smoothstep(0.62, 0.72, thick) * mix(1.0 - smoothstep(0.40, 0.50, d), 0.80, far);
            alb = mix(alb, mix(vec3(0.026, 0.060, 0.016), vec3(0.060, 0.115, 0.030), h) * mix(1.25 - 0.9 * d, 0.8, far), m2); if (m2 > 0.3) built = vec3(0.0); if (m2 > 0.3 && far < 0.9) n = normalize(n + (1.0 - far) * 0.5 * vec3(h - 0.5, 0.35 * (1.0 - 2.0 * d), moss_h(i + 77.0) - 0.5));
        }
    } else if (!arid_ && v_col.a < 0.5 && (v_fade.z < 11.5 || (BUILT_ || (v_fade.z > 12.5))) && v_fade.w < 2.0 && v_col.r < 0.25 && v_col.g > v_col.r * 0.64) { float a = moss_n(v_wp.xz * 3.1 + v_wp.y) * 0.6 + moss_n(v_wp.xz * 11.0) * 0.4; if (abs(v_uv.z - MOSS_TILE) > 0.5) mossy = 0.9 * smoothstep(0.35, 0.65, a) * smoothstep(0.2, 0.8, n.y); }      // (a fallen trunk: all of its upper side)
    if (mossy > 0.02) {                                     // cushions of strands (MOSS in library/core/material.c2), laid on from above or from the side it faces; where it is thin the high tufts come first
        vec3 an = abs(gn), px = dFdx(v_wp), py = dFdy(v_wp), U = an.x > max(an.z + 0.01, an.y * 1.2) ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0), W = an.y * 1.2 > max(an.x, an.z) ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0); const float R = 1.0 / 0.7;
        vec3 q = vec3(vec2(dot(v_wp, U), dot(v_wp, W)) * R, MOSS_TILE); vec2 e = vec2(dot(px, U), dot(px, W)) * R, f = vec2(dot(py, U), dot(py, W)) * R; float near3 = 1.0 - smoothstep(0.040, 0.120, max(length(e), length(f)));
        vec4 a = textureGrad(s_tile, q, e, f); float k = mix(mossy, smoothstep(0.32, 0.68, mossy + ((a.a - 0.5) * 4.0 - 0.45) * 0.8), near3);
        alb = mix(alb, vec3(0.056, 0.088, 0.021) * a.rgb * 2.5 * (0.75 + 0.5 * mossy), k);
        if (near3 > 0.0 && k > 0.05) { vec4 b = mix(vec4(0.5773503, 0.5773503, 0.5773503, 1.0), textureGrad(s_bump, q, e, f), near3 * k); vec3 m0 = normalize(v_n), gu = normalize(U - m0 * dot(U, m0) + 1e-5), gv = normalize(W - m0 * dot(W, m0) + 1e-5);
            vec3 to = gu * (0.8164966 * b.r - 0.4082483 * (b.g + b.b)) + gv * (0.7071068 * (b.g - b.b)) + m0 * (0.5773503 * (b.r + b.g + b.b)); built = mix(built != vec3(0.0) ? built : n, to, k); n = normalize(built); ao *= mix(1.0, b.a, 0.7); }
    }
    if (BUILT_ && v_col.a < 0.5 && v_uv.z > 3.5 && v_misc.x > 0.58 && !arid_) {      // the years: damp and green at the foot, dark runs below what juts out, soot and dirt where no rain comes, the edges that catch the weather paler
        float h = v_wp.y - v_pic.x, up = 1.0 - abs(n.y), q = v_wp.x * 0.83 + v_wp.z, r1 = moss_n(vec2(q * 5.3, v_wp.y * 0.30)), r2 = moss_n(vec2(q * 14.0, v_wp.y * 0.55 + 9.0)), b = moss_n(vec2(q * 1.3, v_wp.y * 1.1)), run = smoothstep(0.52, 0.80, r1 * 0.6 + r2 * 0.4) * up;
        float damp = up * (1.0 - smoothstep(0.05, 0.35 + 1.1 * b, h)), sooty = smoothstep(0.75, 0.30, ao);
        alb *= mix(vec3(1.0), vec3(0.50, 0.53, 0.42), 0.80 * damp); alb *= 1.0 - (0.09 + 0.30 * sooty) * run - 0.22 * sooty * (0.5 + b); alb *= 0.90 + 0.22 * b;
    }
    if (v_col.a < 0.5 && (v_fade.z < 11.5 || (BUILT_ && v_fade.w < 2.5 && room > 0.5)) && v_wp.y < v_pic.x + 0.9) {      // where it meets the ground: earth that the rain has thrown up, higher here and lower there, in the ground's own colour, and less light in the corner between the two
        float h = v_wp.y - v_pic.x, q = v_wp.x * 0.83 - v_wp.z, b = moss_n(vec2(q * 2.3, 3.0)) * 0.6 + moss_n(vec2(q * 9.0, v_wp.y * 6.0)) * 0.4, up = 1.0 - max(n.y, 0.0); uint c = uint(v_pic.y + 0.5); vec3 gc = vec3(c >> 11, (c >> 5) & 63u, c & 31u) / vec3(31.0, 63.0, 31.0);
        alb = mix(alb, gc * gc * (0.75 + 0.35 * b), 0.72 * up * (1.0 - smoothstep(0.02, 0.10 + 0.75 * b, h))); ao *= mix(1.0, 0.70 + 0.30 * smoothstep(-0.05, 0.40, h), up);
    }
    alb *= 1.0 - 0.22 * WET; float wet_b = 0.0;
    if (BUILT_ && leaf < 0.5) {                        // what is built: rain soaks its roofs and tops first, walls from above down and from the splashes at their foot; and what stands in the lake is dark as far up as the waves reach
        float up_ = v_wp.y - v_pic.x, run = afloat_ ? 0.5 : moss_h(floor(vec2(dot(v_wp.xz, vec2(n.z, -n.x)) * 7.0, 3.0))), wall = 1.0 - smoothstep(0.25, 0.6, n.y); wet_b = WET * mix(1.0, max(smoothstep(0.55, 0.05, up_), 0.35 + 0.65 * smoothstep(0.35, 0.8, WET * (0.7 + 0.6 * run))), wall);
        float at_ = v_wp.y - WATER_Y, lap_ = at_ > 0.6 || at_ < -1.0 ? 0.0 : 1.0 - smoothstep(0.07, 0.20, at_ - 0.05 * (afloat_ ? 0.5 : moss_h(floor(v_wp.xz * 9.0) + 3.0))); wet_b = max(wet_b, lap_); alb *= mix(1.0, 0.56, wet_b); if (lap_ > 0.0) alb = mix(alb, alb * vec3(0.72, 0.95, 0.60), 0.5 * lap_); }
    if (FROST > 0.0) { float a = v_fade.z > 9.5 && v_fade.z < 10.5 && leaf < 0.01 ? 0.72 : 0.50 * smoothstep(0.25, 0.8, ao * (0.6 + 0.4 * n.y)) + 0.10; alb = mix(alb, vec3(0.70, 0.75, 0.82), FROST * a * (v_col.a < 0.5 ? 0.22 : 1.0)); }      // (rime: twigs are white with it)
    if (LYING > 0.0) {                                  // snow: on what looks up; and blown against the trunks, on the side that the wind came from
        float up = n.y + 0.30 * (0.5 * moss_n(vec2(v_wp.x * 3.0, v_wp.y * 2.6 + v_wp.z)) + 0.5 * moss_n(vec2(v_wp.z * 3.0 + 7.0, v_wp.y * 2.6 - v_wp.x)) - 0.5), s;
        if (v_col.a < 0.5 && v_fade.z < 12.5) s = max(smoothstep(0.62 - 0.40 * LYING, 0.86 - 0.40 * LYING, up), 0.92 * smoothstep(0.76, 0.90, dot(normalize(n.xz + 1e-4), vec2(-0.77, -0.64)) * 0.75 + 0.55 * (moss_n(vec2(v_wp.x + v_wp.z, v_wp.y) * vec2(5.0, 1.6)) - 0.18)) * smoothstep(0.35, 0.8, LYING));
        else if (v_fade.z > 9.5 && v_fade.z < 10.5) s = 0.55 * smoothstep(0.75 - 0.45 * LYING, 1.10 - 0.45 * LYING, up * 0.6 + 0.6 * ao);      // (on twigs a line of it)
        else s = smoothstep(0.98 - 0.52 * LYING, 1.24 - 0.52 * LYING, up * 0.75 + 0.5 * ao) * ((BUILT_ || (v_fade.z > 12.5)) ? smoothstep(0.02, 0.30, up) : 1.0);      // (none on a wall, all of it on its top)
        alb = mix(alb, vec3(0.80, 0.83, 0.88), s * min(LYING * 1.5, 1.0)); leaf *= 1.0 - 0.8 * s;
    }
    float scoop_ = 0.0; const bool ice_ = BUILT_ && v_col.a < 0.5 && v_uv.z > 1.5 && v_uv.z < 2.9;
    if (ice_) {                                                 // old ice: warm air has worn hollows into it, each as wide as an arm is long, that meet in sharp edges. What is under its skin: layers with the dust of a summer, clouds of bubbles, cracks that closed again
        vec3 p = v_wp + 0.35 * vec3(moss_n(v_wp.yz * 0.9), moss_n(v_wp.xz * 0.9 + 5.0), moss_n(v_wp.xy * 0.9 + 9.0)), q = p * vec3(1.35, 1.75, 1.35), i = floor(q - 0.5), to = vec3(0.0); float best = 9.0, next = 9.0, r_ = length(v_view);
        for (int k = 0; k < 8; k++) { vec3 c = i + vec3(k & 1, (k >> 1) & 1, k >> 2); vec2 h = vec2(c.x + 17.0 * c.y, c.z + 31.0 * c.y); vec3 e = q - (c + 0.5 + 0.62 * (vec3(moss_h(h), moss_h(h + 3.7), moss_h(h + 8.1)) - 0.5)); float d = dot(e, e); if (d < best) { next = best; best = d; to = e; } else next = min(next, d); }
        float in_ = 1.0 - room, side = 1.0 - smoothstep(0.35, 0.75, n.y), k = mix(0.12 + 0.38 * side, 1.0, in_) * (1.0 - smoothstep(25.0, 70.0, r_)), rim = 1.0 - smoothstep(0.0, 0.16, next - best); rim *= rim;
        scoop_ = k * smoothstep(0.05, 0.75, best); to -= gn * dot(to, gn); n = normalize(n - to * 0.85 * k);
        vec2 q2 = vec2(dot(v_wp, vec3(0.80, 0.10, 0.60)), dot(v_wp, vec3(-0.35, 0.85, 0.40))); float ly = v_wp.y * 1.15 + 0.22 * v_wp.x + 0.13 * v_wp.z + 1.3 * moss_n(v_wp.xz * 0.23) + 0.16 * moss_n(q2 * 1.7), band = abs(fract(ly) - 0.5), old_ = moss_h(vec2(floor(ly), 3.0));
        float dirt = smoothstep(0.05 + 0.13 * old_ * old_, 0.0, band) * smoothstep(0.25, 0.55, old_) * smoothstep(0.30, 0.62, moss_n(q2 * vec2(0.9, 2.3) + 20.0)), bub = smoothstep(0.62, 0.80, moss_n(q2 * 23.0)) * smoothstep(0.48, 0.70, moss_n(q2 * 1.1 + 40.0)) * (1.0 - smoothstep(6.0, 14.0, r_)), heal = smoothstep(0.030, 0.0, abs(moss_n(q2 * vec2(0.55, 0.95) + 60.0) - 0.5)) * smoothstep(0.45, 0.65, moss_n(q2 * 0.5 + 80.0));
        float thin = clamp(0.55 * smoothstep(0.10, 0.90, best) + 0.13 * rim + 0.34 * (moss_n(q2 * 0.45 + 11.0) - 0.4), 0.0, 1.0); alb = mix(alb, alb * mix(vec3(0.40, 0.62, 0.84), vec3(1.55, 1.38, 1.22), thin), k);      // (blue where the light has a long way through it, pale at the edges)
        alb += k * vec3(0.20, 0.23, 0.24) * (0.8 * bub + 0.45 * heal); alb = mix(alb, vec3(0.085, 0.080, 0.070), 0.72 * dirt * mix(0.35, 1.0, max(side, in_)) * min(k * 1.6, 1.0)); built = vec3(0.0);
    }
    vec3 L = -l.sun_dir.xyz;
    float thru = crown_sun(cr, v_ir, L);
    const bool hangs = v_fade.z > 8.9 && v_fade.z < 9.1; if (hangs) { thru = 0.72; alb *= 0.75; }      // (what hangs on a wall is no ball: the crown's sums do not hold for it)
    if (v_fade.z > 9.5) thru = mix(1.0, thru, v_fade.z > 11.5 ? 0.0 : v_fade.z > 10.5 ? 0.7 : 0.25);
    ao = mix(ao, 1.0, 0.04); if (v_col.a > 1.5) ao = mix(ao, 1.0, 0.40 * smoothstep(0.8, 1.4, v_ir.x));      // (a sapling's picture: what is small is not that dark within)
    float self = mix(thru, 1.0, 0.0) * (v_col.a > 1.5 ? mix(0.40, 1.00, smoothstep(0.08, 0.80, ao)) : mix(0.45, 1.30, smoothstep(0.05, 0.6, ao))), sh = v_misc.y * v_misc.w * min(self, 1.2) * canopy_others(s_can, v_wp, v_wp.y + (0.25 - v_cr.y) / v_ir.y, l.can0, l.can1), ndl = dot(built != vec3(0.0) ? built : n, L);
    vec2 jit_ = vec2(fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * floor(v_fade.y), vec2(0.06711056, 0.00583715)))), fract(52.9829189 * fract(dot(gl_FragCoord.xy + 47.0 + 5.588238 * floor(v_fade.y), vec2(0.00583715, 0.06711056))))) - 0.5; if (v_fade.y < 1e-4) jit_ = vec2(0.0);      // (without the TAA it would stay as a pattern of dots) (along a wall the map's squares are drawn out into stairs under the eaves: each frame looks a little to one side)
    const float graze_ = BUILT_ ? min(0.15 * length(gn.xz) * L.y / max(dot(gn, L), 0.03), 1.4) : 0.0;      // (a face that the sun only just grazes climbs a long way within one square of the map: by that much more must hang over it, or it shades itself, in broad stripes that wander with the sun)
    vec2 cn = v_fade.z > 11.5 ? canopy_near(s_can, v_wp + (BUILT_ ? gn * 0.12 + vec3(jit_.x, 0.0, jit_.y) * 0.17 : vec3(0.0)), l.can0, l.can1, 0.10 + graze_, 0.30 + 0.5 * graze_, false) : canopy_near(s_can, v_wp + n * (v_col.a > 1.5 ? vec3(0.85, 0.40, 0.85) / v_ir.xyx : vec3(0.05)), l.can0, l.can1, (rough_ ? 0.6 : 0.05) * L.y, (rough_ ? 1.0 : 0.12) * L.y, false);      // (near the camera: what really hangs between this leaf and the sun)
    // (a picture and the light mesh have no leaf where the map's mesh has one: there only what hangs well nearer to the sun shades, on top of what the crown's own shape says)
    if (rough_) cn.x *= v_col.a > 1.5 ? 0.6 : 0.8;       // (its far side glows with what comes through it)
    sh = mix(sh, rough_ ? sh * (1.0 - cn.x) : v_misc.y * v_misc.w * (1.0 - cn.x) * NEAR_K, cn.y);
    if (v_col.a > 0.5 && v_col.a < 1.5 && leaf > 0.1 && v_fade.z < 9.5) {         // sun between leaves: some hang in it, the next ones in the shade of those (`ref` has it so; the mean stays)
        float px = max(length(dFdx(v_uv.xy)), length(dFdy(v_uv.xy))) * 11.0, dn = moss_n(v_uv.xy * 11.0 + v_uv.z * 7.0);
        sh *= mix(1.0, 0.25 + 1.5 * smoothstep(0.28, 0.72, dn), (0.8 - 0.25 * cn.y) * (1.0 - smoothstep(0.35, 1.2, px)));
    }
    float grain = 1.0;                                      // further out, in the light mesh and the pictures: the same in clumps of leaves as big as a pixel or two
    if (rough_ && leaf > 0.1 && v_fade.z < 9.5) {
        vec2 q = v_col.a > 1.5 ? v_uv.xy * (0.9 / v_ir.xy) * 3.2 + v_uv.z * 7.0 : (vec2(v_cr.x + 0.61 * v_cr.z, v_cr.y + 0.37 * v_cr.z) / v_ir.xy) * 2.6; float w = max(length(dFdx(q)), length(dFdy(q)));
        float a = mix(moss_n(q), 0.5, smoothstep(0.7, 1.6, w)), b = mix(moss_n(q * 0.43 + 9.0), 0.5, smoothstep(1.4, 3.6, w));
        grain = smoothstep(0.24, 0.76, a * 0.58 + b * 0.42);
        sh *= 0.12 + 1.78 * grain; grain = 0.62 + 0.62 * grain;
    }
    sh *= BUILT_ && v_col.a < 0.5 ? smoothstep(0.42, 0.58, v_misc.x) : 1.0;      // (in a room no sun at all: a light church is up to 0.4, outside begins at 0.6. With a share of it the shade map leaked through the walls in blocks)
    const float dune_ = arid_ && v_fade.z < 12.5 ? smoothstep(0.45, 0.90, v_ir.y) : 0.0;      // (a tussock or a low bush by itself on the sand: no crown, and nothing round it that takes its light)
    sh = mix(sh, v_misc.y * v_misc.w * (0.45 + 0.55 * ao), dune_);
    vec3 sun = l.sun_rgb.rgb * sh;
    // (under a high sun a leaf is lit at a slant more often than its crown's round normal says: `ref` has 30% less there than with the sun low)
    vec3 col = alb * sun * mix(max(ndl, 0.0), clamp((ndl + 0.30) / 1.30, 0.0, 1.0) * (1.0 - 0.30 * smoothstep(0.25, 0.7, L.y)), leaf);
    if (leaf > 0.0) {                                   // through the leaves: when the sun is behind them, most of all looking toward it
        float fwd = max(dot(-V, L), 0.0);
        vec3 tc = alb * (v_fade.z > 10.5 ? vec3(1.0) : vec3(1.18, 1.20, 0.50));
        col += tc * sun * (leaf * t.tr.x * (hangs ? 0.45 : 1.0) * (0.30 * clamp(0.35 - ndl, 0.0, 1.0) + 0.40 * pow(fwd, 6.0)));
    }
    float open_ = leaf_open(v_wp + (BUILT_ ? gn : n) * (v_col.a > 0.5 ? 2.0 : 0.6), n, canopy_sky_others(s_can, v_wp + (BUILT_ ? gn * vec3(0.4, 0.0, 0.4) : vec3(0.0)), v_wp.y + (0.25 - v_cr.y) / v_ir.y, l.can0, l.can1));      // (what the other crowns leave of the sky: measured with `ref`, which traces the woods)
    open_ = mix(open_, 1.0, dune_); float sky = 0.62 * grain * ao * v_misc.z * mix(mix(0.34, 0.22, leaf), 1.0, open_);
    float low = canopy_sky(s_can, v_wp + (BUILT_ ? gn * vec3(0.4, 0.0, 0.4) : vec3(0.0)), l.can0, l.can1);      // (and how light the ground under it is: what a leaf that looks down gets)
    if (BUILT_ && v_col.a < 0.5) sky *= mix(1.0, 1.45, room);      // (a wall is one even face, not a heap of leaves that shade each other: what hides the sky from it is in its own shade already)
    sky *= mix(0.45 + 0.55 * low, 1.0, smoothstep(-0.9, 0.1, n.y));
    vec3 green = mix(through(vec3(0.85, 1.0, 0.25)), vec3(1.0), v_fade.z > 10.5 ? 1.0 - 0.15 * room : max(open_ * mix(0.0, 0.40, ao), dune_));      // (what comes through leaves has lost its blue)
    vec3 bounce = l.sun_rgb.rgb * max(L.y, 0.0) * mix(vec3(0.03, 0.04, 0.015), vec3(0.16, 0.17, 0.19), LYING) * (arid_ ? vec3(6.0, 2.6, 3.6) : vec3(1.0)) * (0.5 - 0.5 * n.y) * v_misc.y * low * room;      // (the sunlit meadow under it)
    if (v_fade.z < 10.5 && v_col.a < 0.5) green = mix(green, vec3(dot(green, vec3(0.33, 0.45, 0.22))), 0.55);      // (on a grey trunk the eye takes most of that colour for the light's, not for the bark's)
    if (BUILT_ && v_col.a < 0.5) green *= mix(vec3(1.22, 1.0, 0.74), vec3(1.0), room);      // (in a room it has been to lime and wood before it comes here)
    if (built != vec3(0.0)) lamp_geo = normalize(v_n); lamp_out = room;
    col += alb * (sh_irr(n) * green * sky + bounce * sqrt(ao)) + lamps(v_wp, built != vec3(0.0) ? built : n, alb) * (BUILT_ ? mix(vec3(0.90, 1.05, 1.60), vec3(1.0), room) : vec3(1.0));      // (in a room lit by fire alone the eye soon stops seeing how red that light is)
    // light that has been from leaf to leaf keeps only the colour they do not eat: the inside of a crown is deep green, not black
    if (leaf > 0.0 && v_fade.z < 10.5) col += alb * alb * leaf * (l.sun_rgb.rgb * max(L.y, 0.0) * 0.9 + l.ambient_rgb.rgb * 2.0) * (1.0 - ao) * v_misc.y * 0.22 * open_ * open_ * (0.30 + 0.70 * sqrt(thru)) * (0.60 + 0.40 * low);
    if (leaf > 0.0 && v_fade.z < 9.5) col += alb * vec3(1.10, 1.18, 0.50) * sh_irr(-n) * (leaf * sky * 0.45);      // a leaf lets as much of the sky through as it sends back: from below a crown is lit by what is over it
    col += alb * leaf_glow(v_wp + (BUILT_ ? gn : n) * (v_col.a > 0.5 ? 1.2 : 0.6)) * l.sun_rgb.rgb * (room * v_misc.y * v_misc.w * (0.35 + 0.65 * ao));
    // the green light that seeps down through a wood under a high sun, from leaf to leaf, on what stands in the true shade of the near map (measured with `ref`)
    col += alb * mix(vec3(0.72, 0.80, 0.55), through(vec3(0.95, 0.95, 0.22)), v_col.a < 0.5 ? 0.35 : 1.0) * l.sun_rgb.rgb * (room * L.y * L.y * v_misc.y * v_misc.w * cn.y * (0.006 + 0.075 * (1.0 - open_)) * (0.25 + 1.15 * ao) * (0.45 + 0.95 * clamp(0.5 + 0.75 * n.y, 0.0, 1.0)));
    float F = 0.35 * (v_fade.z > 9.5 ? 2.8 : 1.0) * 0.04 * pow(1.0 - max(dot(n, V), 0.0), 3.0) + 0.006;
    col += sh_irr(reflect(-V, n)) * F * sky * leaf;     // the sheen of leaves
    float s2 = pow(max(dot(n, normalize(L + V)), 0.0), 18.0);
    col += sun * s2 * 0.05 * leaf;
    if (wet_b > 0.02) { float nv = clamp(dot(n, V), 0.0, 1.0), F_ = 0.02 + 0.98 * pow(1.0 - nv, 5.0); vec3 R_ = reflect(-V, n); R_.y = abs(R_.y); col += sh_irr(R_) * min(F_, 0.13) * wet_b * ao * (0.55 + 0.45 * smoothstep(0.2, 0.7, n.y)); }      // (a skin of water: it shines at a flat angle)
    float drops = max(max(t.tr.y, FROST * 0.5), 0.7 * smoothstep(0.70, 0.95, WET)), dv = length(v_view);
    if (drops > 0.01 && v_col.a > 0.5 && v_col.a < 1.5 && dv < 9.0) {      // drops on the leaves, of dew or after rain: lenses, as on the grass (sock.vert), each in a cell of the card
        vec2 q = v_uv.xy * 34.0, c = floor(q), o = c + 0.2 + 0.6 * vec2(moss_h(c), moss_h(c + 51.0)); float r = 0.05 + 0.13 * moss_h(c + 17.0), w = max(fwidth(q.x), 1e-3), e = length(q - o), k = (1.0 - smoothstep(max(r, w * 0.8) * 0.7, max(r, w * 0.8), e)) * min(1.0, r * r * 3.0 / (w * w));
        if (moss_h(c + 5.0) < drops * 0.7) { float mu = dot(-V, L), spark = 1.0 + 16.0 * pow(moss_h(c + 91.0 + floor(l.sun_rgb.w * 0.7 + moss_h(c) * 7.0)), 9.0); col += k * smoothstep(9.0, 5.0, dv) * (sun * (0.25 + 2.4 * smoothstep(0.45, 0.95, mu)) * spark * 0.8 + sh_irr(vec3(0.0, 1.0, 0.0)) * sky * mix(0.5, 0.13, WET)); }
    }
    if (shine > 0 && dot(v_view, v_view) < 3600.0) {             // what is smooth: the sun in it, the sky or the room, the fires near by. A metal has no colour of its own but what it mirrors
        vec2 sh_ = SHINE[min(shine, 7)]; float r_ = mix(sh_.x, 0.16, 0.75 * wet_b), nv = clamp(dot(n, V), 0.02, 1.0), near_ = 1.0 - smoothstep(35.0, 60.0, length(v_view)); { vec3 u_ = dFdx(n), w_ = dFdy(n); r_ = sqrt(sqrt(min(r_ * r_ * r_ * r_ + min(0.5 * (dot(u_, u_) + dot(w_, w_)), 0.18), 1.0))); }      // (a bend within a pixel makes it duller: or it sparkles)
        vec3 F0 = mix(vec3(0.04), max(alb * 1.6, vec3(0.16)), sh_.y), F_ = F0 + (max(vec3(1.0 - r_), F0) - F0) * pow(1.0 - nv, 5.0), H = normalize(L + V), R_ = reflect(-V, n); float nl = max(ndl, 0.0);
        vec3 sp = sun * min(ggx(max(dot(n, H), 0.0), nv, max(nl, 0.02), r_), 14.0) * nl * F0; float up_ = smoothstep(-0.25, 0.25, R_.y);
        vec3 env = mix(sh_irr(R_), r_ < 0.35 && R_.y > 0.0 ? sky_to(R_) : sh_irr(R_), 1.0 - smoothstep(0.15, 0.35, r_)) * mix(0.35, 1.0, up_) * sky; sp += env * F_;
        for (int i = 0; i < l.counts.x && i < 4; i++) { vec3 d = l.lp[i].xyz - v_wp; float e = dot(d, d); if (e > 144.0) continue; d *= inversesqrt(e); sp += l.lc[i].rgb * F0 * ggx(max(dot(n, normalize(d + V)), 0.0), nv, max(dot(n, d), 0.02), max(r_, 0.3)) * max(dot(n, d), 0.0) / (0.6 + e); }
        col = col * (1.0 - 0.75 * sh_.y * near_) + sp * near_;
    }
    if (glow_ > 0.0) { float g_ = glow_ * (0.88 + 0.24 * moss_n(v_wp.xz * 7.0 + vec2(v_wp.y * 5.0, l.sun_rgb.w * 0.8))); if (shine >= 5 || max(alb.r, alb.g) < 0.12) { vec2 q_ = vec2(dot(v_wp.xz, abs(v_n.x) > abs(v_n.z) + 0.01 ? vec2(0.0, 1.0) : vec2(1.0, 0.0)), v_wp.y); float T_ = l.sun_rgb.w; g_ = glow_ * (0.38 + 0.66 * moss_n(q_ * vec2(5.5, 2.3) - vec2(0.0, T_ * 2.1)) + 0.42 * moss_n(q_ * vec2(12.0, 5.5) - vec2(4.0, T_ * 3.7)) + 0.12 * moss_n(q_ * 21.0)); }      /* (fire behind an opening, or coals: it moves) */ col += shine >= 5 || max(alb.r, alb.g) < 0.12 ? mix(mix(vec3(0.55, 0.035, 0.004), vec3(2.2, 0.62, 0.05), smoothstep(0.28, 0.72, g_)), vec3(3.4, 1.75, 0.46), smoothstep(0.65, 1.15, g_)) * smoothstep(0.0, 0.45, g_) * (0.4 + 1.6 * g_) : alb * g_ * g_ * 5.0; }      // hot iron and stones, from dark red to nearly white; anything else in its own colour
    if (BUILT_ && v_col.a < 0.5 && v_col.r < 0.03 && v_col.b > 1.3 * v_col.r && v_col.b < 2.5 * v_col.r && abs(normalize(v_n).y) < 0.5) {      // (what lies flat is water in a barrel or a trough) the panes of a cottage: when it gets dark somebody lights a lamp, in most of the rooms
        float dark = 1.0 - smoothstep(0.04, 0.30, dot(sh_irr(vec3(0.0, 1.0, 0.0)), vec3(0.333)) + dot(l.sun_rgb.rgb, vec3(0.333)) * max(L.y, 0.0)); vec2 room = floor(v_wp.xz * 0.45 + 0.5);
        if (pane_) {             // a window of a house: one sees into the room
            const float which = floor(v_uv.y * 0.5), h = fract(which * 0.37 + v_fade.w * 7.13), lit_ = dark * step(t.tr.z, fract(h * 5.3)); vec2 q = vec2(v_uv.x - 12.0, v_uv.y - 2.0 * which); const float px = max(length(vec2(dFdx(q.x), dFdy(q.x))), length(vec2(dFdx(q.y), dFdy(q.y))));
            vec3 N = normalize(v_n), al = normalize(cross(vec3(0.0, 1.0, 0.0), N)); const float u = dot(v_wp, al); al *= dot(vec2(dFdx(u), dFdy(u)), vec2(dFdx(q.x), dFdy(q.x))) < 0.0 ? -1.0 : 1.0;      // (some houses are mirrored)
            const float far_ = max(smoothstep(0.035, 0.09, px), 1.0 - smoothstep(0.03, 0.15, t.eye.w)); vec3 in_ = vec3(0.0); if (far_ < 1.0) in_ = chamber(q, vec3(-dot(V, al), -V.y, dot(V, N)), h, lit_, sh_irr(N) + l.sun_rgb.rgb * max(dot(N, L), 0.0) * 0.3, l.sun_rgb.w, px);
            col += mix(in_, vec3(1.0, 0.46, 0.13) * lit_ * 0.15, far_) * (1.0 - 0.9 * pow(1.0 - max(dot(N, V), 0.0), 5.0));
        } else {
        if (v_uv.y < -2.0) room = vec2(v_fade.w * 97.0, floor(v_wp.y / 4.0));      /* (a hall with high windows is one room) */ float h = moss_h(room + 3.0); vec3 N = normalize(v_n); vec2 q = vec2(dot(v_wp, normalize(cross(vec3(0.0, 1.0, 0.0), N))), v_wp.y), g = vec2(q.x / 0.15 + q.y / 0.20, q.x / 0.15 - q.y / 0.20), e = abs(fract(g) - 0.5); const float soft = max(length(fwidth(q)) / 0.17, 0.02);      // (small panes set in lead, each a little brighter or darker)
        col += vec3(1.0, 0.46, 0.13) * dark * step(t.tr.z, h) * (0.10 + 0.13 * h) * (0.55 + 0.35 * moss_h(floor(g)) * (1.0 - smoothstep(0.15, 0.5, soft)) + 0.35 * moss_n(v_wp.xz * 2.3 + v_wp.y * 1.7)) * (1.0 - mix(0.17, smoothstep(0.455 - soft, 0.455 + soft, max(e.x, e.y)), 1.0 - smoothstep(0.15, 0.45, soft)));
        }
    }
    if (BUILT_ && v_col.a < 0.5 && v_uv.z < 3.9) {       // what has a light of its own (the first four tiles: library/scene/flora.c2)
        vec3 up = vec3(0.0, 1.0, 0.0), day = sh_irr(up), sunny = l.sun_rgb.rgb * max(L.y, 0.0) * v_misc.w;
        if (v_uv.z < 0.9) { float g = moss_n(v_wp.xz * 9.0 + v_wp.y * 7.0 + l.sun_rgb.w * 0.35); col = alb * (0.7 + 2.6 * g * g); }      // coals
        else if (v_uv.z < 1.9) {                         // still water: what is under it, and the sky in it
            vec2 q = v_wp.xz * 2.2 + l.sun_rgb.w * 0.25; vec3 N = normalize(vec3(0.035 * (moss_n(q) - 0.5), 1.0, 0.035 * (moss_n(q + 31.0) - 0.5))); float f = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0); vec3 R = reflect(-V, N); R.y = abs(R.y);
            col = alb * (sunny * v_misc.y * 0.75 + day * v_misc.z) * (0.85 + 0.3 * moss_n(v_wp.xz * 0.9)) * (1.0 - f) + sky_to(R) * f * v_misc.z + sun * pow(max(dot(R, L), 0.0), 400.0) * 6.0;
        } else if (v_uv.z < 2.9) {                       // ice: the light has been inside it; and it is wet: what is bright mirrors in it at a flat angle
            col += mix(alb, vec3(dot(alb, vec3(0.3333))), 0.35 * room) * vec3(0.76, 0.90, 1.0) * (day * 0.26 + sunny * 0.12) * (0.45 + 0.55 * smoothstep(0.0, 0.7, v_misc.x)) * (1.0 + 0.9 * scoop_ * (1.0 - room));
            vec3 R = reflect(-V, n); float f = 0.02 + 0.55 * pow(1.0 - max(dot(n, V), 0.0), 5.0); col += sh_irr(R) * f * mix(0.30, 0.8, room) * smoothstep(0.0, 0.5, v_misc.x) + sun * pow(max(dot(n, normalize(L + V)), 0.0), 90.0) * 0.8;
        }
        else {                                           // coloured glass, and the floor that its light falls on: what is what is in the colour (library/place/abbey.c2, stained.glsl)
            int kind = int(sqrt(v_col.r) * 255.0 / 8.0); vec2 q = v_uv.xy / 1.2;
            if (kind < 8) col = stained(q, kind, max(0.5 * max(fwidth(q.x), fwidth(q.y)), 0.002)) * (0.90 + 0.2 * moss_n(q * 31.0)) * (day * 1.25 + sunny * 0.5);
            else {
                vec2 a = dFdx(v_wp.xz), b = dFdx(q), a2 = dFdy(v_wp.xz), b2 = dFdy(q); if (dot(a2, a2) > dot(a, a)) { a = a2; b = b2; } vec2 cs = vec2(dot(a, b), a.x * b.y - a.y * b.x) / max(dot(a, a), 1e-12);      // (how the church is turned)
                vec2 g = vec2((q.x + 10.2) / 1.7, (q.y + 3.5) / 1.4), i = floor(g), f = min(fract(g), 1.0 - fract(g)) * vec2(1.7, 1.4); float w = max(fwidth(q.x), fwidth(q.y)), joint = 1.0 - smoothstep(0.006, 0.012 + w, min(f.x, f.y)), h = moss_h(i + 5.0), m = moss_n(q * 2.1) * 0.5 + moss_n(q * 7.0) * 0.3 + moss_n(q * 23.0) * 0.2;
                vec3 st = kind > 10 ? vec3(0.070, 0.046, 0.030) * (0.55 + 0.9 * moss_n(vec2(q.x * 3.0 + q.y * 41.0, v_wp.y * 37.0 + q.y * 3.0))) : mix(vec3(0.075, 0.072, 0.068), vec3(0.235, 0.220, 0.190), mod(i.x + i.y, 2.0)) * (0.80 + 0.35 * h) * (0.62 + 0.76 * m) * (1.0 - 0.6 * joint); float worn = kind > 10 ? 0.3 * max(n.y, 0.0) : smoothstep(1.1, 0.2, abs(q.y)); if (kind < 11) st *= 1.0 + 0.15 * worn;
                vec3 Ll = vec3(cs.x * L.x - cs.y * L.z, L.y, cs.y * L.x + cs.x * L.z), in_ = stained_floor(q, v_wp.y - v_pic.x, Ll, vec2(fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * floor(v_fade.y), vec2(0.06711056, 0.00583715)))), 0.0)) * l.sun_rgb.rgb * max(dot(n, L), 0.0) * v_misc.w * v_misc.y; float f_ = 0.03 + 0.5 * worn * pow(1.0 - max(V.y, 0.0), 5.0);
                col = st * (day * 0.16 * (0.4 + 0.6 * smoothstep(0.0, 0.4, v_misc.x)) + in_ * 3.2) + lamps(v_wp, n, st) + day * f_ * 0.10;      // (worn smooth where people walk)
            }
        }
    }
    vec3 SKY = air_haze(sky_to(normalize(vec3(-v_view.x, 0.0, -v_view.z) + vec3(1e-6))), l.ambient_rgb.rgb, l.air1);
    vec3 fog_t = pow(vec3(1.0 - v_fog), vec3(1.0 - 0.45 * l.sky_g.z, 1.0, 1.0 + 0.9 * l.sky_g.z));
    o_col = vec4(hdr_enc(mix(SKY, col, fog_t) * l.sh[1].w), 1.0);
    // no albedo for the TAA to divide by: a leaf has next to no blue, so the light of the leaf that was in this pixel a frame ago, times this one's albedo, came out as blue and yellow dots
    o_alb = mo_put(v_mo);
    if (l.counts.z == 1) o_col = vec4(pow(clamp(alb, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
    if (l.counts.z == 22) { vec2 z = vec2(leaf_pic ? textureSize(s_pic, 0).xy : textureSize(s_tile, 0).xy); float k = max(length(dFdx(v_uv.xy) * z), length(dFdy(v_uv.xy) * z)); o_col = vec4(clamp(log2(max(k, 1e-4)) / 8.0 + 0.5, 0.0, 1.0), 0.0, 0.0, 1.0); }      // (src/view.c)
}
