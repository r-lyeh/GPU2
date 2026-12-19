// terrain.glsl: the ground. terrain.frag draws it as a mesh; terrain_hole.frag as a mesh that leaves out the rocky places near the camera; sdf.frag draws those (#define SDF_HOLE, SDF_MARCH; src/ground.c)
#include "film.glsl"
#include "air.glsl"
#include "canopy.glsl"
// the terrain's pixel shader: the material comes from the virtual texture (a clipmap of 5 levels, src/gpu.c, shaders/vt_bake.frag),
// milestone 3's lighting: metal-rough PBR (GGX, Smith, Schlick) for the sun, a hemisphere ambient with a specular rim, distance fog,
// ACES tone-map. The virtual texture holds the base colour and the sun shadow (roughness comes from the material rules); the detail textures add the fine structure.
#ifndef CAVE_
#define CAVE_ false      // (true in sdf_cave.frag: the grid of the deep caves. A program of its own, so that a hill's rock does not carry all that is for them)
#endif
#ifdef SDF_MARCH
layout(location = 0) in vec3 v_dir;
vec3 v_n, v_wp, v_view; vec2 v_uv; float v_fog, v_cs; vec4 v_pr;
#else
layout(location = 0) in vec3 v_n;
layout(location = 1) in vec3 v_wp;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in float v_fog;
layout(location = 6) in float v_cs;                                 // the sun's share under the clouds
layout(location = 5) in vec4 v_pr;                      // the probes' light here (rgb) and its weight (w), from the vertex stage
layout(location = 4) in vec3 v_view;
#endif
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_alb;                                    // the albedo (display encoded; fogged toward 1) for the demodulated TAA: colour / this = the light

layout(set = 2, binding = 3) uniform sampler2D s_can;      // the shade of the trees
layout(set = 3, binding = 0) uniform L {                // = LtFrame in src/common.h
    vec4 sun_dir;                                       // where the light goes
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
    vec4 vol;                                           // the volcano: x, z, radius; how much of a moor the land is
    vec4 mouth[4];                                      // the nearest caves' mouths: the middle, half the height (0: none)
    vec4 surf;                                          // the waves, the way the wind blows, the tide + 100 (0: no shore map)
} l;

#ifdef SDF_MARCH
layout(set = 2, binding = 10) uniform sampler2D s_shore;   // when the waves arrive (src/shore.c)
#elif !defined(FAR_GROUND)
layout(set = 2, binding = 9) uniform sampler2D s_shore;
#endif
#ifndef SDF_MARCH
layout(set = 2, binding = 5) uniform sampler2D s_land;     // the land (src/ways.c): rg its normal, with mips: a far hill keeps the light and shade of its gullies, whatever its mesh is
#endif
#ifdef SDF_MARCH
#define LAMPS_TEX 6
#else
#define LAMPS_TEX 4
#endif
#define LAMPS_BLOCK 3
float g_wrap = 0.0;                                         // in a cave the rock round about throws the fire's light back: a face that looks a little away from it is not black
#define LAMP_WRAP g_wrap
#include "lamps.glsl"
#ifdef SDF_MARCH
#define LEAF_TEX 7
#else
#define LEAF_TEX 6
#endif
#include "leaf.glsl"
#include "weather.glsl"
#include "wind.glsl"


// the sky's light on a surface facing n (irradiance / pi, spherical harmonics made on the CPU: lt_sky_sh in src/lightlist.c)
vec3 sh_irr(vec3 n) {
    return max(l.sh[0].rgb + l.sh[1].rgb * n.y + l.sh[2].rgb * n.z + l.sh[3].rgb * n.x + l.sh[4].rgb * (n.x * n.y) + l.sh[5].rgb * (n.y * n.z)
             + l.sh[6].rgb * (3.0 * n.z * n.z - 1.0) + l.sh[7].rgb * (n.x * n.z) + l.sh[8].rgb * (n.x * n.x - n.y * n.y), vec3(0.0));
}

layout(set = 3, binding = 1) uniform Vt { vec4 lv[8]; vec4 sea; } vt;      // sea: x: the ground under this height is hidden by water, from an eye over it, up to y metres away     // per level: xy the center, z: 1 / extent (level 5: the whole world; its w: 1 when the world is streamed (level 4 then follows the camera and fades at its edge) + 2 once the model's ground shadow is painted into the material); then the model's bounds in the world: [6] min (w: 1 + its east colour, packed), [7] max (w: its west colour, packed)
layout(set = 2, binding = 0) uniform sampler2DArray s_vt;
layout(set = 2, binding = 2) uniform sampler2DArray s_sky;    // how much of the sky the ground sees (vt_bake.frag, the same levels): the outdoor ambient
layout(set = 2, binding = 1) uniform sampler2DArray s_g;      // the detail: layers grass, rock, sand, snow (rgb: albedo modulation around 0.5, a: height)

#ifdef SDF_MARCH
vec2 g_x, g_y;                                                  // what a pixel covers on the ground (main): the sampler would ask its neighbour, who may see another place
#define PAINT(s, uv, i) textureGrad(s, vec3(uv, float(i)), g_x * vt.lv[i].z, g_y * vt.lv[i].z)
#else
#define PAINT(s, uv, i) texture(s, vec3(uv, float(i)))
#endif
// one level at this fragment: rgba, and in w how far from its edge (1: inside, 0: at the edge)
#include "view.glsl"
vec4 level_of(int i, out float inside, out float shadow) {
    vec2 uv = (v_wp.xz - vt.lv[i].xy) * vt.lv[i].z + 0.5;
    float d = max(abs(uv.x - 0.5), abs(uv.y - 0.5));
    inside = (i == 5 || (i == 4 && mod(vt.lv[5].w, 2.0) < 0.5)) ? 1.0 : 1.0 - smoothstep(0.38, 0.48, d);
    vec4 t = PAINT(s_vt, uv, i);
    shadow = t.a;                                                // (the sun's shadow rides in the alpha)
    if (v_n.y < 0.86) {                                         // (painted from above: down a steep face its texels are long, and the shadow's edge came out as the teeth of a saw. There it is softer)
        float e = 0.9 / float(textureSize(s_vt, 0).x); shadow = 0.2 * (t.a + textureLod(s_vt, vec3(uv + vec2(e, 0.4 * e), float(i)), 0.0).a + textureLod(s_vt, vec3(uv + vec2(-0.4 * e, e), float(i)), 0.0).a + textureLod(s_vt, vec3(uv - vec2(e, 0.4 * e), float(i)), 0.0).a + textureLod(s_vt, vec3(uv - vec2(-0.4 * e, e), float(i)), 0.0).a);
    }
    return t;
}

float sky_level(int i) {                                         // the sky the ground sees, from level i
    vec2 uv = (v_wp.xz - vt.lv[i].xy) * vt.lv[i].z + 0.5;
    return PAINT(s_sky, uv, i).r;
}

float h21(vec2 p) {                                              // an integer hash (a sine of a big number is not precise on every GPU: it shows as blocks)
    uvec2 q = uvec2(ivec2(floor(p + 0.5)));
    uint h = q.x * 374761393u + q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777216.0;
}
#ifdef SDF_MARCH
layout(set = 2, binding = 8) uniform sampler2DArray s_rnd;    // chance numbers (r__rnd in src/gpu.c)
layout(set = 2, binding = 11) uniform sampler2DArray s_bake;  // layer 2: fallen leaves (r__make_stones)
#else
layout(set = 2, binding = 7) uniform sampler2DArray s_rnd;
#ifndef FAR_GROUND
layout(set = 2, binding = 10) uniform sampler2DArray s_bake;
#endif
#endif
float vnoise(vec2 p) {                                           // (the four corners in one look: the hash itself, four times three whole-number products, was a good part of all that a pixel of ground cost)
    vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f);
    vec4 q = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 0.0));        // (w: this corner, z: the next in x, x: the next in y)
    return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y);
}
#include "bank.glsl"
// value noise from three sides (weights tw): no direction is stretched
float n3(vec3 p) { vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); float k = i.y * 57.0; return mix(vnoise(p.xz + k * vec2(1.7, 2.3)), vnoise(p.xz + (k + 57.0) * vec2(1.7, 2.3)), f.y); }
// the same from one look: its two layers are in the picture's two colours, and the filter does the rest (r__rnd3 in src/gpu.c)
#ifdef SDF_MARCH
layout(set = 2, binding = 12) uniform sampler2D s_rnd3;
#else
layout(set = 2, binding = 8) uniform sampler2D s_rnd3;
#endif
float n3q(vec3 p) { vec3 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); vec2 q = textureLod(s_rnd3, fract((i.xz + vec2(37.0, 17.0) * i.y) / 256.0) + (f.xz + 0.5) / 256.0, 0.0).rg; return mix(q.x, q.y, f.y); }
// (they were three flat noises, one from each side, mixed by the slope: up to three looks each, some twenty of them a pixel, and most of what a pixel of rock cost. tw, those weights, stays for the textures)
float tnoise(vec3 p, vec3 tw, float f) { return n3q(p * f); }
// the same, turned: where creases are cut out of it (abs(2n - 1)) they follow the noise's own squares, and squares that stand upright look like masonry
float rnoise(vec3 p, vec3 tw, float f) { const mat3 R = mat3(0.754, 0.574, -0.319, -0.528, 0.819, 0.224, 0.390, 0.0, 0.921); return n3q(R * p * f); }

float hf(float i) {                                              // an integer hash of a whole number: 0..1
    uint u = uint(int(i) + 100000) * 747796405u + 2891336453u;
    u = ((u >> ((u >> 28) + 4u)) ^ u) * 277803737u; u = (u >> 22) ^ u;
    return float(u & 0xffffu) / 65536.0;
}
// the texture without a visible repeat (hex-tiling: M. S. Mikkelsen, Practical Real-Time Hex-Tiling, JCGT 2022): each corner of a grid of triangles has its own copy of the texture, shifted and (turn) turned, and the three copies round
// a place fight for it: the nearest and, where two are about as near, the higher one wins, so a stone stays whole. By the seventh power: over most of the ground two of them are nothing, and are not read
uint hx_hash(ivec2 v) { uint h = uint(v.x) * 0x9E3779B1u ^ uint(v.y) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0x2C1B3C6Du; return h ^ h >> 13; }
const vec2 HX_TURN[8] = vec2[8](vec2(1.0, 0.0), vec2(0.6216, 0.7833), vec2(-0.2272, 0.9738), vec2(-0.9041, 0.4274), vec2(-0.8968, -0.4425), vec2(-0.2108, -0.9775), vec2(0.6347, -0.7728), vec2(0.9998, 0.0213));
vec4 hx_copy(float layer, vec2 uv, vec2 dx, vec2 dy, ivec2 v, bool turn) {
    uint h = hx_hash(v); vec2 o = vec2(h & 0xfffu, h >> 12 & 0xfffu) / 4096.0, r = turn ? HX_TURN[h >> 29] : vec2(1.0, 0.0); mat2 m = mat2(r.x, r.y, -r.y, r.x);
    return textureGrad(s_g, vec3(m * uv + o, layer), m * dx, m * dy);
}
vec4 detail_tap(float layer, vec2 p, vec2 dx, vec2 dy, float size, float gs, bool turn) {
    vec2 uv = p / size, s = uv * 1.7, k = vec2(s.x - 0.57735027 * s.y, 1.15470054 * s.y), f = fract(k); ivec2 b = ivec2(floor(k)); dx *= gs / size; dy *= gs / size;
    float z = 1.0 - f.x - f.y; bool up = z < 0.0; ivec2 q = ivec2(up ? 1 : 0); vec3 w = up ? vec3(-z, 1.0 - f.y, 1.0 - f.x) : vec3(z, f.y, f.x); vec3 w2 = w * w; w *= w2 * w2 * w2; w /= w.x + w.y + w.z;
    vec4 o = vec4(0.0); float sum = 0.0;
    if (w.x > 0.04) { vec4 c = hx_copy(layer, uv, dx, dy, b + q, turn); float a = w.x * (0.25 + c.a); o += a * c; sum += a; }
    if (w.y > 0.04) { vec4 c = hx_copy(layer, uv, dx, dy, b + ivec2(q.x, 1 - q.x), turn); float a = w.y * (0.25 + c.a); o += a * c; sum += a; }
    if (w.z > 0.04) { vec4 c = hx_copy(layer, uv, dx, dy, b + ivec2(1 - q.x, q.x), turn); float a = w.z * (0.25 + c.a); o += a * c; sum += a; }
    return o / sum;
}

// one detail layer: rgb: modulation around 1, a: height (0..1). turn: it may lie any way round (not the beds of a rock)
const mat2 ROT = mat2(0.8, -0.6, 0.6, 0.8);
// (the taps use explicit gradients, so a layer can be skipped where its weight is nil without breaking the mip selection at the branch's edge; gs: extra blur, as a scale of the footprint)
float moss_h_(vec2 c) { vec3 q = fract(vec3(c.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
vec4 detail(float layer, vec2 p, vec2 dx, vec2 dy, float size, float gs, bool turn) {
    if (l.counts.w == 2) { vec4 a = textureGrad(s_g, vec3(p / size, layer), dx * (gs / size), dy * (gs / size)), b = textureGrad(s_g, vec3((ROT * p + 37.0) / (size * 0.43), layer), ROT * dx * (gs / (size * 0.43)), ROT * dy * (gs / (size * 0.43))); return vec4(a.rgb + b.rgb, (a.a + b.a) * 0.5); }      // (as it was: two sizes, to compare)
    vec4 a = l.counts.w == 1 ? textureGrad(s_g, vec3(p / size, layer), dx * (gs / size), dy * (gs / size)) : detail_tap(layer, p, dx, dy, size * 0.72, gs, turn); return vec4(1.0 + 1.4 * (a.rgb - 0.5), a.a);
}

// bump mapping from a height in metres (Mikkelsen's surface gradient): the normal tilts by the height's slope on the screen, nothing else is needed
#ifdef SDF_MARCH
// (here a pixel's neighbour may have been thrown away (`discard`), and then there is nothing in it, or anything: on an Intel GPU a black line ran round every near rock against the sky. So what a pixel covers comes from its own ray,
// dpx, dpy, and a difference is taken only if it is a number and no step. By its bits: a compiler may take `x < y` for true when x is not a number)
float sound(float d, float most) { return (floatBitsToUint(d) & 0x7fffffffu) < floatBitsToUint(most) ? d : 0.0; }
vec3 bump(vec3 n, float hh, vec3 dpx, vec3 dpy) {
    float dhx = sound(dFdx(hh), 0.5), dhy = sound(dFdy(hh), 0.5);
#else
vec3 bump(vec3 n, float hh, vec3 dpx, vec3 dpy) {
    float dhx = dFdxFine(hh), dhy = dFdyFine(hh);      // (a pixel's own, not one for each block of four: far rock walls were drawn in little squares)
#endif
    vec3 r1 = cross(dpy, n), r2 = cross(n, dpx);
    float det = dot(dpx, r1);
    vec3 g = sign(det) * (dhx * r1 + dhy * r2);
    g /= max(abs(det), 1e-9); float s = length(g); g *= min(1.0, 1.3 / max(s, 1e-6));      // (at the rim of a hill the pixels of a block of four lie metres apart: no slope can be read from them)
    return normalize(n - g);
}

uint whash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float wh01(uint x) { return float(whash(x) & 0xffffffu) / 16777216.0; }
uint wih(ivec2 c, uint salt) { return whash(uint(c.x) * 0x9E3779B1u ^ whash(uint(c.y) + salt * 0x85ebca6bu)); }
float wood_at(vec2 p) { vec2 q = p / 8.0 + 256.0 - 0.5, i = floor(q), f = q - i; vec4 g = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 2.0)); return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y); }      // 0.7 * wnoise(p * 0.0065, 7) + 0.3 * wnoise(p * 0.021, 17), as fl_wood in src/flora.c has it
vec3 sky_to(vec3 d) { return sky_radiance(d, -l.sun_dir.xyz, l.sun_rgb.rgb, l.ambient_rgb.w, l.sky_h, l.sky_z, l.sky_g, l.air0, l.air1); }      // the sky's light from the direction d

#if defined(SDF_HOLE) || defined(SDF_MARCH)
layout(set = 3, binding = 2) uniform S {
    mat4 vp;
    vec4 cam;                                           // xyz, w: the frame's number (the fade's pattern)
    vec4 grid[3];                                       // per grid (src/ground.c, the finest first): x: 1 / its side in metres, y: its lowest layer against the ground, z: 1 / its height, w: a cell
    vec4 size[3];                                       // (in the deep caves' grid the second one is the water of its lake: x, z, how far it reaches, how high it stands) x: a tile (m), y: how many times the usual cell its cells are, zw: between these distances a pixel goes over to the next grid
    vec4 reach;                                         // where the fade to the mesh starts and ends (m), z: fog density, w: its falloff
    vec4 ring;                                          // x: the grid that is drawn, y: how many there are, z: debug, w: the most steps
    ivec4 win[3];                                       // the first tile (xy), tiles a side (z); w of the first: 1 in the grid of the deep caves (src/ground.c gd_cellar)
    uvec4 on[54];                                       // a bit per tile, 18 of these per grid: there is rock in it
    vec4 cl, cl2;
    vec4 cen, cen2;                                     // the nearest cenote: x, z, half the width of the hole, the land there; how high its water stands, half the width of the room, 1 when there is one, how many rock pools are near
    vec4 pool[8];                                       // those: x, z, half the width, how high the water stands
    vec4 jump[6];                                       // rings on an underground lake: x, z, their age, how strong (src/ground.c gd_splash)
    uvec4 sky[64];                                      // 16 bits a tile, all grids one after the other (w of win: where the second and third begin): how high its highest rock is, in 1/16 m from 2048 m under the eye
} sd;
float tile_sky(ivec2 c, int e) { ivec2 k = c - sd.win[e].xy; int i = (e > 0 ? sd.win[e].w : 0) + k.y * sd.win[e].z + k.x; return i > 511 || CAVE_ ? 1e9 : float(sd.sky[i >> 3][(i >> 1) & 3] >> uint((i & 1) * 16) & 0xffffu) / 16.0 - 2048.0 + sd.cam.y; }
bool tile_on(ivec2 c, int e) {
    ivec2 k = c - sd.win[e].xy;
    if (any(lessThan(k, ivec2(0))) || any(greaterThanEqual(k, ivec2(sd.win[e].z)))) return false;
    int b = k.y * sd.win[e].z + k.x;
    return (sd.on[18 * e + (b >> 7)][(b >> 5) & 3] >> uint(b & 31) & 1u) != 0u;
}
// how far a grid counts for this pixel: the next one goes on from there. Each pixel and frame has its own place for it, so no seam is seen; the mesh's holes go by the same
float hand(int e) { return e + 1 >= int(sd.ring.y) ? sd.reach.y : mix(sd.size[e].z, sd.size[e].w, fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 5.588238 * sd.cam.w, vec2(0.06711056, 0.00583715))))); }
// how much the rock's shape has sunk back into the hill there (near the end of its reach, so that the mesh takes over from the same surface)
float sunk(vec3 p) { return smoothstep(sd.reach.x, sd.reach.y, length(p.xz - sd.cam.xz)); }
#endif
#ifdef SDF_MARCH
layout(set = 2, binding = 4) uniform sampler3D s_sdf;   // r: the distance to the ground (m), g: how much of it is rock. Its columns stand on the ground's own height
layout(set = 2, binding = 5) uniform sampler2D s_base;  // that height, and what 16 bits left out of it
layout(set = 2, binding = 9) uniform sampler2D s_seen;    // the depth of all that was drawn before: grass, trees, the mesh (seen.frag)
#define CL_RND
#include "cloud.glsl"
#define RG int(sd.ring.x)
#define CS sd.size[RG].y                                    // (what goes by the size of a cell)
float shift(float a) { return a > 2.0 || CAVE_ ? a / 64.0 : 0.0; }   // over a gallery the columns stand lower than the ground (src/ground.c); in the deep caves' grid they may stand higher too, where the way in comes out of the hill
float base(vec2 p) { vec4 h = textureLod(s_base, p * sd.grid[RG].x, 0.0); return h.x + h.y + shift(h.a); }
float top(vec2 p) { vec4 h = textureLod(s_base, p * sd.grid[RG].x, 0.0); return h.x + h.y + h.b + shift(h.a); }      // the rock's own surface, seen from above
float f_base, f_top;                                         // the ground and the rock's own surface over the last look: read with it, not again
float f_low;                                                // how far over the lowest layer the last look at the field was (below 0: under all that this grid knows)
vec2 field(vec3 p) {
    vec2 c = p.xz * sd.grid[RG].x;
    vec4 hb = textureLod(s_base, c, 0.0); float up = p.y - hb.x - hb.y, y = (up - sd.grid[RG].y) * sd.grid[RG].z, k = sunk(p); f_low = y; f_base = hb.x + hb.y + shift(hb.a); f_top = f_base + hb.b;
    vec2 f = textureLod(s_sdf, vec3(c.x, y, c.y), 0.0).rg;
    f.x += max(y - 1.0, 0.0) / sd.grid[RG].z * 0.45;                 // (over the grid: at least that much further)
    return vec2(mix(f.x, (up - shift(hb.a)) * 0.55, k), f.y * (1.0 - k));
}
#ifdef SDF_MARCH
// the sun in a cenote: where the ray to the sun passes the hole says how much of it comes through (branches and leaves hang over the edge), so the same pattern lies on the walls and stands in the damp air as shafts
float cen_sun(vec2 q) { return smoothstep(sd.cen.z * 1.02, sd.cen.z * 0.80, length(q)) * (0.10 + 0.90 * smoothstep(0.40, 0.62, 0.65 * vnoise(q * 0.95 + 3.0 + 0.10 * sin(l.sun_rgb.w * 0.5)) + 0.35 * vnoise(q * 2.6 + 0.14 * sin(l.sun_rgb.w * 0.9)))); }
vec2 cen_at(vec3 p) { vec3 L = -l.sun_dir.xyz; return p.xz + L.xz / max(L.y, 0.05) * (sd.cen.w - p.y) - sd.cen.xy; }
float ripple(vec2 p) { float a = l.sun_rgb.w * 0.35; return pow(1.0 - abs(2.0 * vnoise(p + vec2(a, 0.6 * a) + 0.8 * vnoise(p * 1.7 - a)) - 1.0), 5.0); }      // the net of light under moving water
vec3 cen_air(vec3 ro, vec3 rd, float t, float wl, float j) {
    vec3 L = -l.sun_dir.xyz; float NS = floor(10.0 * (sd.cen2.z - 1.0) + 0.5); if (NS < 1.0 || L.y < 0.12) return vec3(0.0);
    vec2 q0 = cen_at(ro), dq = rd.xz - L.xz / L.y * rd.y; float a = dot(dq, dq) + 1e-6, b = dot(q0, dq), c = dot(q0, q0) - sd.cen.z * sd.cen.z, h = b * b - a * c; if (h <= 0.0) return vec3(0.0);
    h = sqrt(h); float t0 = max((-b - h) / a, 0.0), t1 = min((-b + h) / a, t), up = (sd.cen.w - 1.5 - ro.y) / (abs(rd.y) < 1e-4 ? 1e-4 : rd.y); if (rd.y > 0.0) t1 = min(t1, up); else t0 = max(t0, up);      // (only under the land)
    if (t1 <= t0) return vec3(0.0);
    const float in_ = smoothstep(1.25, 0.70, length(q0) / sd.cen.z) * step(ro.y, sd.cen.w - 1.0);      // (the eye is in the beam itself: it saw nothing but lit air, a milky veil with dots in it, over all of the walls)
    float st = (t1 - t0) / NS, ph = 0.55 + mix(2.2, 0.5, in_) * pow(max(dot(rd, L), 0.0), 6.0); vec3 s = vec3(0.0);
    for (int i = 0; i < int(NS); i++) { float k = t0 + (float(i) + j) * st, g = cen_sun(q0 + dq * k); s += wl > 0.0 && k > wl ? g * vec3(0.12, 0.85, 1.0) * 1.6 * exp(-(k - wl) * vec3(0.45, 0.12, 0.09)) : vec3(g); }
    s *= mix(1.0, 0.06, smoothstep(-7.0, -1.0, ro.y - sd.cen.w));      // (shafts are seen against the dark, from in there. Looked into from the rim there is only the lit water)
    return s * st * 0.022 * mix(1.0, 0.18, in_) * ph * l.sun_rgb.rgb * cloud_shadow(vec3(sd.cen.x, sd.cen.w, sd.cen.y), sd.cl, sd.cl2);
}
#endif
// what the grid is too coarse for: chips and grain, a few centimetres deep, on the rock only
float h1(float x) { return fract(sin(x * 91.7 + 3.1) * 437.58); }
float g_cave = 0.0;                                          // 1: in a gallery: water has worn it smooth, there are no beds and hardly a split
// what changes slowly from place to place, worked out once for a pixel (fine_at) and not for each of the up to nine looks at the detail: how the beds are bent, and where cracks are at all. More than half of the detail's cost
vec3 g_bend = vec3(0.0), g_bend_c = vec3(0.0); float g_part = 1.0, g_part2 = 1.0;
void fine_at(vec3 p, float fp, float k) {
    vec3 q = vec3(p.x, p.y + 0.20 * p.x + 0.09 * p.z, p.z);
    g_bend = fp < 0.14 ? 0.22 * (vec3(vnoise(q.zy * 2.7), vnoise(q.xz * 2.7 + 5.0), vnoise(q.xy * 2.7 + 9.0)) - 0.5) : vec3(0.0); q += g_bend;      // (or the splits run in smooth loops, like agate)
    g_part = 0.15 + 0.85 * smoothstep(0.40, 0.62, vnoise(q.xz * 0.55 + q.y * 0.4 + 17.0));      // (a crack begins and ends somewhere: whole, these lines close in on themselves, like the ones in agate or on a map)
    if (fp < 0.14) g_part2 = 0.2 + 0.8 * smoothstep(0.42, 0.60, vnoise(q.xz * 1.3 - q.y * 0.9 + 5.0));
    if (k > 0.0) g_bend_c = 1.6 * (vec3(n3q(p * 0.45), n3q(p * 0.45 + 7.0), n3q(p * 0.45 + 13.0)) - 0.5);
}
float fine(vec3 p, float rock, float fp) {
    if (rock < 0.02 || fp > 0.35) return 0.0;
    vec3 q = vec3(p.x, p.y + 0.20 * p.x + 0.09 * p.z, p.z);
    bool close = fp < 0.14;
    q += g_bend;
    float a = n3q(q * vec3(0.9, 1.7, 0.9)), c1 = smoothstep(0.0, 0.10 + 1.3 * fp, abs(a - 0.5));                    // splits along and across the beds: flat faces between narrow cracks
    c1 = mix(1.0, c1, g_part);
    float h = (1.0 - 0.88 * g_cave) * ((c1 - 1.0) * 0.10 + smoothstep(0.40 - 0.5 * fp, 0.60 + 0.5 * fp, a) * 0.07) * (1.0 - smoothstep(0.12, 0.35, fp));
    if (close) {                                                // (all of this is smaller than a pixel further away)
        float b = n3q(q * vec3(2.1, 4.2, 2.1) + 9.0), c2 = mix(1.0, smoothstep(0.0, 0.14 + 3.5 * fp, abs(b - 0.5)), g_part2);      // (a crack is never narrower than a pixel: under a low sun such ones lit and darkened pixel by pixel)
        h += (1.0 - 0.70 * g_cave) * ((c2 - 1.0) * 0.035 + smoothstep(0.38 - 1.5 * fp, 0.62 + 1.5 * fp, b) * 0.03) * (1.0 - smoothstep(0.05, 0.14, fp)) + (n3q(p * 9.0) - 0.5) * 0.035 * (1.0 - smoothstep(0.018, 0.055, fp));
        if (fp < 0.035) h += (n3q(p * 31.0) - 0.5) * 0.014 * (1.0 - smoothstep(0.012, 0.035, fp));        // the grain, finer from near
    }
    return rock * h;
}
// on a cliff (k over 0) the grid holds only the biggest shapes: the beds, blocks and splits between those and the chips are added here
float fine_k(vec3 p, float rock, float fp, float k) {
    float h = fine(p, rock, fp) * (1.0 - 0.35 * k);
    if (k > 0.0 && rock > 0.02) {
        vec3 q = vec3(p.x, p.y + 0.20 * p.x + 0.09 * p.z, p.z) + g_bend_c;
        float bed = q.y / 1.35, b0 = floor(bed), e = min(bed - b0, 1.0 - bed + b0), a = n3q(vec3(q.x * 0.42 + b0 * 3.7, b0 * 1.3, q.z * 0.42 + b0 * 1.9)), sp = smoothstep(0.0, 0.05, abs(a - 0.5));
        h += rock * k * ((h1(b0) - 0.55) * 0.38 + (step(0.5, a) - 0.5) * 0.24 - 0.16 * exp(-e * 16.0) - 0.12 * (1.0 - sp));
    }
    return h;
}
#endif

float open_sky(vec3 p) { return canopy_sky(s_can, p, l.can0, l.can1); }
// loose stones that lie on the ground: one in some of the cells of a grid, flattened and half sunk. n: how much of the cells have one, f: cells a metre. xy: the slope of its top, z: how much of this pixel it covers,
// w: its colour's chance (negative: its shadow on the ground, and what gathers around its foot)
vec4 stones(vec2 p, float f, float n, float fp, vec2 sun) {
    vec2 q = p * f, i = floor(q); vec4 best = vec4(0.0); float dark = 0.0, px = fp * f;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec2 c = i + vec2(x, y); float h = moss_h_(c + f * 7.0); if (h > n) continue;
        float a = moss_h_(c + 31.0), b = moss_h_(c + 57.0), r = mix(0.16, 0.46, b * b) * min(1.0, 0.45 + 2.0 * (n - h) / max(n, 0.01)); vec2 e = q - (c + 0.5 + 0.55 * (vec2(a, moss_h_(c + 77.0)) - 0.5));
        float ca = cos(a * 6.28), sa = sin(a * 6.28); mat2 R = mat2(ca, -sa, sa, ca); vec2 k = R * e; k.y *= 1.0 + 0.7 * a; float an = atan(k.y, k.x), l_ = length(k) / (r * (1.0 + 0.10 * sin(an * 3.0 + b * 9.0) + 0.06 * sin(an * 5.0 + a * 20.0)));
        float cov = 1.0 - smoothstep(1.0 - 0.6 * px / r, 1.0 + 0.6 * px / r, l_);
        if (cov > best.z) best = vec4((k * vec2(1.0, 1.0 + 0.7 * a)) * R / r * smoothstep(0.35, 1.0, l_) * 0.9, cov, 0.02 + 0.98 * moss_h_(c + 91.0));
        vec2 s = R * (e + sun * r * 0.55); s.y *= 1.0 + 0.7 * a; dark = max(dark, (1.0 - smoothstep(0.75, 1.15 + px, length(s) / r)) * 0.75);
        dark = max(dark, (1.0 - smoothstep(1.0, 1.25 + px, l_)) * 0.45);
    }
    if (best.z < 0.01) return vec4(0.0, 0.0, 0.0, -dark);
    best.w = max(best.w, 0.02); return best;
}
// last year's leaves, lying over each other: one in each cell of a grid, turned as it fell. xy: how it is tilted, z: its colour's chance (below 0: the ground between them), w: how far from its edge
#ifndef FAR_GROUND
vec4 fallen(vec2 p, float f) { vec4 q = texelFetch(s_bake, ivec3(ivec2(floor(p * f * 16.0)) & 1023, 2), 0); return vec4((q.xy - 0.5) * 4.0, q.z < 0.01 ? -1.0 : q.z, q.w); }      // (painted once, 64 x 64 of them, r__make_stones in src/gpu.c)
#endif
// (FAR_GROUND: terrain_far.frag, for the pieces of land where a pixel covers more than 32 cm: without all that is finer. The same picture, from a much shorter program)
#ifdef FAR_GROUND
#define GROUND_SHADE canopy_sun_fine(s_can, v_wp, l.can0, l.can1, false)
#else
#define GROUND_SHADE canopy_sun_fine(s_can, v_wp + (fp < 0.25 ? shade_sway(v_wp.xz, l.sun_rgb.w, WIND.xy, WIND.z) * smoothstep(0.25, 0.12, fp) : vec3(0.0)), l.can0, l.can1, fp < 0.35)      // (from further off nobody sees a shade sway, nor its soft edge)
#endif
#ifdef SDF_HOLE
// (the rocky places are left out by their depth, as far as can be, and not with `discard`: in a shader that has one, a pixel's neighbours are not to be trusted on every GPU, and the light takes differences between them. It drew dashed lines along the triangles' edges)
void ground();
void main() {
    float d = length(v_wp.xz - sd.cam.xz); int e = sd.ring.y < 1.5 || d < hand(0) ? 0 : sd.ring.y < 2.5 || d < hand(1) ? 1 : 2; bool gone = d < sd.reach.y && tile_on(ivec2(floor(v_wp.xz / sd.size[e].x)), e);
    if (gone) { vec2 q = v_wp.xz / sd.size[e].x, m = vec2(0.06 + 0.004 * d) / sd.size[e].x, a = floor(q - m), b = floor(q + m); if (a != b) gone = tile_on(ivec2(a), e) && tile_on(ivec2(b), e) && tile_on(ivec2(a.x, b.y), e) && tile_on(ivec2(b.x, a.y), e); }      // (a hand's breadth further where the next tile is the mesh's own: far from the eye, and with few triangles, it lies lower or higher than the grid, and looking along the tiles' edge one saw between the two)
    if (!gone && d < sd.reach.y && abs(normalize(cross(dFdx(v_wp), dFdy(v_wp))).y) < 0.004) { vec2 q = v_wp.xz / sd.size[e].x, m = vec2(0.10) / sd.size[e].x; gone = tile_on(ivec2(floor(q - m)), e) || tile_on(ivec2(floor(q + m)), e); }      // (the skirt of a piece of land, which hangs straight down to hide the seam between two of them: where the near rock is set back from its tile's edge it stood before it, as a thin brown spike)
    // (a block of four that is only half gone is worked out whole: the light takes differences between the four, and one that was skipped had nothing in it. It drew dotted dark lines along the squares on sand)
    float left_ = gone ? 0.0 : 1.0; left_ = max(left_, abs(dFdxFine(left_))); left_ = max(left_, abs(dFdyFine(left_)));
    if (left_ > 0.5) ground();
    if (gone) { o_col = vec4(0.0); o_alb = vec4(0.0, 0.0, 0.0, 1.0); }      // (alpha 1: where the sky is seen through an arch, nothing covers it)
    gl_FragDepth = gone ? 1.0 : gl_FragCoord.z;
}
void ground() {
#else
void main() {
#endif
    o_alb = vec4(1.0);
#ifdef SDF_MARCH
    if (abs(sd.ring.z - (!CAVE_ ? 6.0 : 7.0)) < 0.5) discard;
    vec3 rd = normalize(v_dir), ro = sd.cam.xyz, ir = 1.0 / (rd + vec3(equal(rd, vec3(0.0))) * 1e-6);
    vec3 rx = dFdx(rd), ry = dFdy(rd);
    const float TILE = sd.size[RG].x, flat_ = 1.0 / max(length(rd.xz), 1e-3);
    float t = RG > 0 ? max(hand(RG - 1) * flat_, 0.3) : 0.3, te = min((hand(RG) + 0.4) * flat_, 1600.0), px = length(rx) + 1e-5, rock = 0.0;
    const bool under = CAVE_ && tile_on(ivec2(floor(ro.xz / TILE)), RG) && ro.y < base(ro.xz) - 0.5;
    float solid = 0.0; bool filled = false, lazy = false, hit = false, inside = RG == 0 && tile_on(ivec2(floor(ro.xz / TILE)), RG) && field(ro).x < 0.05, fresh = true, begin = RG > 0; // (inside: the camera is in a rock; fresh: the ray has just come into a tile with rock)
    int st = 0; float leap = 0.0; bool side_ = false;                               // (the step that led here)
    float tv = 1e9; { float d_ = texelFetch(s_seen, ivec2(gl_FragCoord.xy), 0).r; vec4 c0 = sd.vp * vec4(ro, 1.0), c1 = sd.vp * vec4(rd, 0.0); if (d_ < 1.0) tv = (d_ * c0.w - c0.z) / (c1.z - d_ * c1.w) * 1.002 + 0.02; }      // (how far this ray is seen: something stands there)
    const int most = int(sd.ring.w);
    for (; st < most && t < te; st++) {
        if (t > tv) discard;
        vec3 p = ro + rd * t;
        ivec2 c = ivec2(floor(p.xz / TILE));
        if (!tile_on(c, RG)) { begin = false;                                      // plain ground here, the mesh's: on to the tile's end
            if (!fresh) { vec2 q = field(p); if ((q.x < 0.12 * CS || (!CAVE_ && f_low >= 0.0 && p.y < f_base - 0.06)) && (!CAVE_ || p.y < f_base - (length(rd.xz) * t < sd.size[0].z ? 9.4 : 0.3))) { hit = true; rock = q.y; break; } }      // (out of a tile just over its ground: the mesh next door may be a little higher)
            vec2 b = (vec2(c) + step(vec2(0.0), rd.xz)) * TILE, k = (b - ro.xz) * ir.xz;
            t = max(min(k.x, k.y), t) + 0.01;
            fresh = true;
            continue;
        }
        { float s_ = tile_sky(c, RG); if (p.y > s_) {                             // over all of this tile's rock: on to its end, or down to that height. (The field says no more than that the rock is further than some 1.3 m: thirty steps through the air over a meadow, for every pixel of the valley behind it, and half of the time of its frame)
            vec2 b = (vec2(c) + step(vec2(0.0), rd.xz)) * TILE, k = (b - ro.xz) * ir.xz; t = max(min(min(k.x, k.y), rd.y < 0.0 ? (s_ - ro.y) * ir.y : 1e9), t) + 0.01; fresh = begin = inside = false; leap = 0.0; continue; } }
        vec2 q = field(p);
        float d = q.x; if (leap > (f_low < 0.0 ? 0.10 : 1.0) && !fresh && !CAVE_ && (d < -0.3 || f_low < 0.0)) { leap *= 0.4; t -= 1.5 * leap; continue; }      // (beside a cliff the way down says little about the way ahead: through its face in one step. Back, and a shorter one. Holes with black walls hung there, or not, by where one stood. On a wall as steep as 5 to 1 a step of less than a metre already ends under the foot of a column: there every one is taken back)
        leap = 0.0; if (f_low < 0.0 && !CAVE_) { fresh = true; inside = false; t += rd.y < 0.02 ? clamp(-0.35 * f_low / sd.grid[RG].z, 0.45, 2.5) : clamp(-f_low / sd.grid[RG].z / rd.y, 0.05, 2.5); continue; }      // (level and downward too: toward a mouth in a cliff the columns come down to meet the ray. It gave up there, and below the horizon one saw the valley through the cave's floor)
        //                  // (a shaft or a gallery that goes on deeper than the hill's columns: the grid of the deep caves has the rest)
        if (d < 0.0 && begin) { hit = true; rock = q.y; break; }      // (the finer grid's rock was a little lower here)
        begin = false;
        if (CAVE_) { float o_ = p.y - f_base + (length(rd.xz) * t < sd.size[0].z ? 6.0 : 0.3); if (o_ > 0.0) { fresh = true; t += clamp(o_ * 0.6, 0.3, 8.0); continue; } }      // (over the hill the walls that this grid has are not real; and down to 9.4 m under it the hill's own grid has the cave as well, and finer, as far as that one reaches)
        if (d < 0.0 && fresh && CAVE_ && under) { hit = lazy = filled = true; rock = q.y; for (int i = 0; i < 24 && q.x < -0.02; i++) { t = max(t + min(q.x * 1.1, -0.06), 0.3); q = field(ro + rd * t); } break; }      // (and back to the floor itself: taken where the ray was let into this grid, deep in the rock, it was black)
             // (from inside a cave: what lies in the part that is the hill's has not been drawn by it, or it is nearer and in front. Slits to the sky stood there. All but those few pixels are hidden, though: what costs much is left out for them, lazy)
        if (d < 0.0 && fresh && CAVE_) { float a_ = max(-d * 0.9, 0.3); solid += a_; if (solid > 3.0) discard; t += a_; continue; }      // (after 3 m of solid rock whatever comes is hidden: the hill's side is in front. All of it was lit for nothing)
             // (the deep caves' grid knows nothing of the air outside the hill: on through the rock until there is a hollow)
        if (d < 0.0 && fresh) {
            if (!inside && d > -0.5 * CS) { hit = true; rock = q.y; break; }        // (just under the ground at the tile's edge: the mesh next door is a few centimetres lower. A gap showed there as a dark line)
            if (!inside || t > 8.0) discard;                    // (deep under it: the mesh is in front)
            t += max(-d, 0.1); continue;                        // (out of the rock first)
        }
        inside = false;
        fresh = false;
        if (d < 0.35 * px * t + 0.002 + 0.098 * min(q.y * 8.0, 1.0)) { hit = true; rock = q.y; break; }      // (the detail reaches 8 cm out of the grid's surface)
        vec2 b = (vec2(c) + step(vec2(0.0), rd.xz)) * TILE, k = (b - ro.xz) * ir.xz;      // (no further than just into the next tile: from high up a step would jump over it, into one that is not made yet and still holds another place's hill)
        leap = t; t += min(max(d * 0.92, max(st * 3 > most * 2 ? 0.30 : 0.010, 0.10 * px * t)), max(min(k.x, k.y) - t, 0.0) + 0.02); leap = t - leap;
    }
    if (!hit && st >= most && t < te && (!CAVE_ || !fresh)) {      // (not in the deep caves' grid while the ray is still over the hill: black dots stood along every ridge)
        vec2 q = field(ro + rd * t); if (tile_on(ivec2(floor((ro.xz + rd.xz * t) / TILE)), RG)) { hit = true; rock = q.y; } }      // (a ray that has crept along the rock until its steps were used up: better rock than a hole)
    if (!hit && !CAVE_ && t >= te) {           // out of this grid just under its hill, and the next grid has no rock there: nobody else would draw it
        const bool last_ = RG + 1 >= int(sd.ring.y); if (last_) te -= 0.45 * flat_;      // (the last grid: just inside its reach, past it the tiles hold anything)
        vec3 p = ro + rd * te; ivec2 c = ivec2(floor(p.xz / TILE));
        if (tile_on(c, RG) && (RG + 1 >= int(sd.ring.y) || !tile_on(ivec2(floor(p.xz / sd.size[min(RG + 1, 2)].x)), min(RG + 1, 2))) && p.y < base(p.xz) + 0.05 + 0.007 * te) { hit = true; t = te; rock = field(p).y; if (p.y < base(p.xz) - 1.0) { side_ = true; rock = 1.0; for (int i = 0; i < 40; i++) { vec3 b_ = ro + rd * (t - 0.2 * flat_); if (!tile_on(ivec2(floor(b_.xz / TILE)), RG) || b_.y > base(b_.xz)) break; t -= 0.2 * flat_; } } }      // (far under the hill: on a wall of 10 to 1 the mesh of the next tile, with fewer triangles, stands back from this grid by half a metre, and the ray came in between the two. Back to where it went in: drawn here it was a thin brown spike)
    }
    float dt = 0.0, cliff = 0.0;                                // (a cliff's grid holds only the big shapes: the pixels add more)
    if (hit && rock > 0.02) { vec3 p = ro + rd * t; g_cave = side_ ? 0.0 : CAVE_ ? 1.0 : smoothstep(0.8, 2.2, top(p.xz) - p.y); cliff = (1.0 - g_cave) * smoothstep(1.0, 2.2, length(vec2(base(p.xz + vec2(1.0, 0.0)) - base(p.xz - vec2(1.0, 0.0)), base(p.xz + vec2(0.0, 1.0)) - base(p.xz - vec2(0.0, 1.0)))) * 0.5); }
    if (hit && !lazy && !side_ && int(sd.ring.z + 0.5) != 4) for (int i = 0; i < 5; i++) {                      // the last centimetres: the detail, which is worked out only here (it costs more than all the steps before), and right onto the surface
        vec3 p = ro + rd * t;                                   // (rays that stop at uneven depths tilt the bumps, which are taken from pixel to pixel: threads of light under a low sun)
        vec2 q = field(p);
        rock = q.y; if (i < 2 && rock > 0.02) fine_at(p, max(px * t, 0.036), cliff); dt = q.x - fine_k(p, rock, max(px * t, 0.036), cliff);      // (without the finest grain: it shows in the light, further down, not in the shape)
        if (abs(dt) < max(0.002, 0.15 * px * t)) break;
        t += clamp(dt * (rock > 0.02 ? 0.9 : 1.2), -0.12, 0.15);
    }
    const int DBG = int(sd.ring.z + 0.5);                       // what a pixel costs, part by part (ticket: ground 2 to 8, src/serve.c)
    if (DBG == 1) { o_col = vec4(vec3(float(st) / 110.0), 1.0); gl_FragDepth = gl_FragCoord.z; return; }
    v_wp = ro + rd * t;
    if (!hit) discard;
    const float top_ = side_ ? v_wp.y : top(v_wp.xz);
    float wl = 0.0;                                             // the underground lake: how far away its surface is, when the ray meets it before the bed. The bed is lit as ever; the water comes over it at the end
    if (CAVE_ && rd.y < -1e-3) { float k = (sd.size[1].w - ro.y) / rd.y; vec2 q = ro.xz + rd.xz * k - sd.size[1].xy; if (k > 0.0 && k < t && dot(q, q) < sd.size[1].z * sd.size[1].z) wl = k; }
    if (CAVE_ && (wl > 0.0 ? wl : t + (v_wp.y > base(v_wp.xz) - 9.6 ? filled ? 1.6 : 0.9 : 0.0)) > tv) discard;      // (it will lose against the hill's own grid, by as much as its depth is pushed back below: no light for it)
    if (!CAVE_ && RG == 0 && rd.y < -1e-3) for (int i = 0; i < int(sd.cen2.w); i++) { float k = (sd.pool[i].w - ro.y) / rd.y; vec2 q = ro.xz + rd.xz * k - sd.pool[i].xy; if (k > 0.0 && k < t && dot(q, q) < sd.pool[i].z * sd.pool[i].z) wl = k; }
    if (l.counts.z == 20 || l.counts.z == 21) { vec4 c = sd.vp * vec4(v_wp, 1.0); gl_FragDepth = c.z / c.w; o_col = l.counts.z == 20 ? vec4(0.25, 1.0, 0.0, 1.0) : vec4(0.8); return; }      // (src/view.c)
    float fpx = px * t; vec2 e = vec2(1.0, -1.0) * max(fpx * 0.8, 0.012), E = vec2(1.0, -1.0) * 0.28 * CS;
    v_n = normalize(E.xyy * field(v_wp + E.xyy).x + E.yyx * field(v_wp + E.yyx).x + E.yxy * field(v_wp + E.yxy).x + E.xxx * field(v_wp + E.xxx).x); vec3 n_big = v_n;      // (of the grid's rock alone, without the chips)
    if (rock > 0.02 && fpx < 0.35 && !lazy && DBG != 4) { vec3 g = e.xyy * fine_k(v_wp + e.xyy, rock, fpx, cliff) + e.yyx * fine_k(v_wp + e.yyx, rock, fpx, cliff) + e.yxy * fine_k(v_wp + e.yxy, rock, fpx, cliff) + e.xxx * fine_k(v_wp + e.xxx, rock, fpx, cliff); g /= 4.0 * e.x * e.x; v_n = normalize(v_n - (g - v_n * dot(g, v_n)) * mix(1.15, 0.60, smoothstep(0.8, 2.6, top_ - v_wp.y - 0.5))); }
    if (rock < 0.12) {                                          // where there is no rock: the mesh's own normal (terrain.vert: the slope over 2 m to each side), so that the light does not change at a tile's edge
        vec4 h = vec4(base(v_wp.xz + vec2(2.0, 0.0)), base(v_wp.xz - vec2(2.0, 0.0)), base(v_wp.xz + vec2(0.0, 2.0)), base(v_wp.xz - vec2(0.0, 2.0)));
        v_n = normalize(mix(normalize(vec3(h.y - h.x, 4.0, h.w - h.z)), v_n, smoothstep(0.0, 0.12, rock)));
    }
    v_view = ro - v_wp; v_pr = vec4(0.0); v_uv = v_wp.xz / 32.0; v_cs = cloud_shadow(v_wp, sd.cl, sd.cl2);
    { float len = length(v_view), a = sd.reach.w * (v_wp.y - ro.y), k = exp(-sd.reach.w * ro.y); v_fog = 1.0 - exp(-len * sd.reach.z * (abs(a) < 1e-3 ? k : k * (1.0 - exp(-a)) / a)); }
    vec4 cp = sd.vp * vec4(wl > 0.0 && CAVE_ ? ro + rd * wl : v_wp + rd * (CAVE_ && v_wp.y > base(v_wp.xz) - 9.6 ? filled ? 1.6 : 0.9 : 0.0), 1.0); gl_FragDepth = cp.z / cp.w;      // (where the hill's own grid has the gallery too, that one is seen: this one's coarser floor stood up to a foot before it here and there, as black slivers)
    // the sun's shadow and the hollows' shade, from the same field
    float sun = 1.0, hol = 0.0; vec3 Ls = -l.sun_dir.xyz, sp = v_wp + n_big * (0.30 * CS - clamp(field(v_wp).x, -0.12, 0.15));      // (from the grid's own surface: from the chips' one, every pixel began at another depth, and a low sun dotted the whole wall)
    const float cr_ = distance(v_wp.xz, sd.cen.xy), cd_ = sd.cen.w - v_wp.y; const bool cenote_ = sd.cen2.z > 0.5 && cr_ < sd.cen2.y + 4.0;
    const float shaft_ = cenote_ ? smoothstep(1.5, 4.0, cd_) * (1.0 - smoothstep(3.0, 4.5, cr_ - sd.cen.z)) * max(1.0 - smoothstep(0.6, 1.4, cr_ - sd.cen.z), 1.0 - smoothstep(0.45, 0.70, v_n.y)) * smoothstep(-0.60, -0.15, v_n.y) : 0.0;      // (not the roof's underside: it sees the water, not the sky. In a cenote's shaft the hole alone says where the sun comes in: the hill's grid does not know the shaft's depth and shaded all of its part)
    if (lazy || DBG == 3) sun = 0.0; else if (dot(v_n, Ls) > 0.0 && shaft_ < 1.0) {
        float s = 0.12 * CS;
        const int far_ = CAVE_ ? 26 : 12;
        for (int i = 0; i < far_; i++) {
            float d = field(sp + Ls * s).x;
            sun = min(sun, 0.5 + 0.5 * d * 22.0 / s);
            if (sun <= 0.0 || s > 14.0 * CS) break;
            s += clamp(d, 0.14 * CS, 3.0 * CS);
        }
        sun = smoothstep(0.0, 1.0, clamp(sun, 0.0, 1.0));
        if (CAVE_) { vec3 q = sp + Ls * s; if (q.y < base(q.xz) - 1.5) sun = 0.0; }
        else if (sun > 0.0 && top_ - v_wp.y > 2.0) { vec3 q = sp + Ls * s; if (q.y < top(q.xz) - 0.6) sun = 0.0; }      // (its way ended under the roof)
    }
    sun = mix(sun, dot(v_n, Ls) > 0.0 && !lazy && DBG != 3 ? 1.0 : 0.0, shaft_);
    float net_ = 0.0; if (cenote_ && cd_ > 1.5) { sun *= mix(1.0, cen_sun(cen_at(v_wp)), smoothstep(1.5, 4.0, cd_)) * (v_wp.y < sd.cen2.x ? 0.45 + 1.9 * ripple(v_wp.xz * 1.1) : 1.0); net_ = v_wp.y > sd.cen2.x ? ripple(v_wp.xz * 0.9 + v_wp.y * 0.7) * exp(-(v_wp.y - sd.cen2.x) * 0.22) * smoothstep(0.12, 0.4, -l.sun_dir.y) : 0.0; }
    for (int i = 1; i <= 3; i++) { float s = 0.24 * CS * float(i * i); hol += max(s - field(v_wp + v_n * s).x, 0.0) / s * 0.32; }
    if (side_) { hol = 0.0; if (dot(v_n, Ls) > 0.0) sun = 1.0; }
    hol = clamp(1.0 - hol, 0.0, 1.0); hol = 0.16 + 0.84 * hol * hol;
    float hol_ = hol, deep = smoothstep(0.8, 2.6, top_ - v_wp.y - 0.5); if (CAVE_) deep = 1.0;      // (all that the deep caves' grid draws is under the land, the bed under the hole too)
    if (cenote_) { float in_ = (1.0 - smoothstep(3.0, 4.5, cr_ - sd.cen.z)) * max(1.0 - smoothstep(0.6, 1.4, cr_ - sd.cen.z), 1.0 - smoothstep(0.45, 0.70, v_n.y)), dc_ = smoothstep(0.6, 5.5, cd_ + 1.6 * (vnoise(v_wp.xz * 0.9 + v_wp.y * 0.5) - 0.5)); deep = CAVE_ ? mix(1.0, dc_, in_) : max(deep, dc_ * in_); }      // (a cenote's shaft is drawn by two grids: both go from the hill's stone to the cave's by the depth under its rim. By their own depths a line cut the wall in two)
    g_wrap = 0.55 * deep;
    if (deep > 0.0 && dot(v_n, Ls) <= 0.0) sun = mix(sun, 0.0, deep);      // (a bump may look at the sun where its wall does not)
    if (deep > 0.0) {                                           // under a roof of rock: as much of the sky as comes in through the mouths. A few feelers along the rock's inside, the ones that get out from under it count
        float seen = 0.0, all_ = 0.0;
        for (int i = 0; i < (lazy || DBG == 2 ? 0 : 8); i++) {
            float a = 0.785398 * float(i) + 0.3; vec3 d = normalize(vec3(cos(a), i % 2 == 0 ? 0.16 : CAVE_ || i % 4 == 1 ? 2.0 : 0.5, sin(a)) + 0.35 * v_n); float w = max(dot(d, v_n) * 0.8 + 0.35, 0.0), s = 0.4, wide = 1.0; all_ += w; if (w < 0.03) continue;
            for (int j = 0; j < 9; j++) { vec3 q = v_wp + v_n * 0.3 + d * s; float f = field(q).x; if (f_low < 0.0 && !CAVE_) { wide *= cenote_ ? 1.0 : 0.25; break; }      // (into a cenote's shaft: that is open to the sky. Its upper wall, which this grid has, was much darker than the lower one of the caves' own grid)
                wide = min(wide, max(f, 0.0) / (0.10 * s + 0.12)); if (f < 0.02 || wide * w < 0.02) { wide = 0.0; break; } if (f_top < q.y) break; s += clamp(f, 0.35, 2.6 * CS); if (j == 8) wide *= 0.25; }
            seen += w * wide / (1.0 + 0.012 * s * s);
        }
        float dim_ = cenote_ ? mix(0.24, 0.035, smoothstep(2.5, 6.5, cd_)) : CAVE_ ? 0.035 : mix(0.24, 0.035, smoothstep(4.5, 9.0, top_ - v_wp.y));      // (a crack in a sunny cliff is dark, not black: the rock beside it shines into it)
        hol *= mix(1.0, lazy ? 0.30 : dim_ + (1.0 - dim_) * seen / max(all_, 0.1), deep);      // (lazy: what little of it is seen after all is dim, not black)
        if (!CAVE_ && !cenote_) hol = max(hol, 0.20 * (1.0 - smoothstep(4.0, 9.0, top_ - v_wp.y)));      // (a gully in a crag is dark brown by day, not a black hole)
    }
#else
    const float rock = 0.0, sun = 1.0, hol = 1.0;
#endif
#ifndef SDF_MARCH
    o_alb.b = 250.0 / 255.0;      // (says that it is the ground itself, below)
    if (v_wp.y < vt.sea.x && dot(v_view, v_view) < vt.sea.y * vt.sea.y) {                    // under the water, which works its bed out for itself (water_px.glsl) and lets nothing through. All but a line behind a bank here and there, where it finds no surface: so a plain colour, not none
        float in_, s_; vec3 a = level_of(5, in_, s_).rgb, n = normalize(v_n); o_col = vec4(l.counts.z == 20 ? vec3(0.0) : hdr_enc(a * (l.sun_rgb.rgb * max(dot(n, -l.sun_dir.xyz), 0.0) * v_cs * s_ + sh_irr(n) * 0.9) * l.sh[1].w), 1.0); return;
    }
#endif
#ifdef SDF_MARCH
    if (l.counts.z == 20 || l.counts.z == 21) { o_col = l.counts.z == 20 ? vec4(0.25, 1.0, 0.0, 1.0) : vec4(0.8); return; }
#else
    if (l.counts.z == 20) { o_col = view_say(); return; }
    if (l.counts.z == 21) { vec3 n = cross(dFdx(v_wp), dFdy(v_wp)); n = n.y < 0.0 ? -n : n; o_col = vec4(vec3(0.45 + 0.55 * max(dot(normalize(n + vec3(0.0, 1e-9, 0.0)), vec3(0.35, 0.60, 0.72)), 0.0)), 1.0); return; }
#endif      // (src/view.c)
    if (l.counts.z == 9) { o_col = vec4(0.5, 0.5, 0.5, 1.0); return; }        // debug view: a flat colour (what the geometry alone costs)
#ifndef SDF_MARCH
    if (vt.sea.z > 0.5) { o_col = vec4(0.4, 0.4, 0.4, 1.0); return; }      // (a flat colour: what the ground's shape alone costs. `ab N 1048576`)
#endif
    vec3 n = normalize(v_n);
#ifndef SDF_MARCH
    if (vt.lv[0].w > 0.5) { vec2 k = (texture(s_land, v_wp.xz / 4096.0 + 0.5).rg - 0.50196) * 2.0079; n = normalize(vec3(k.x, sqrt(max(1.0 - dot(k, k), 0.02)), k.y)); }
#endif
    // the level from the footprint of a pixel on the ground (0.5 m texels at level 0, doubling), blended with the next one
    // (the narrow side of the pixel's footprint picks the level, so a grazing view of the ground is not smeared: the anisotropic sampler covers the long side, up to 4 to 1)
#ifdef SDF_MARCH
    // (a pixel's neighbour may belong to another grid, or to none: what lies between the two says nothing about this one's size on the ground. The ray itself does: where the next ones meet the same plane)
    bool bare_ = deep > 0.999;                                  // under a roof everything that grows or lies on a hill is left out: it is not worked out either
    float rn = min(dot(rd, n), -0.06); vec3 WX = rx * t - rd * (dot(rx, n) * t / rn), WY = ry * t - rd * (dot(ry, n) * t / rn); g_x = WX.xz; g_y = WY.xz;
#else
    const bool bare_ = false; vec3 WX = dFdx(v_wp), WY = dFdy(v_wp);
#endif
    float fa = length(WX.xz), fb = length(WY.xz);
    float fp = max(min(fa, fb), max(fa, fb) * 0.25);
    float lod = clamp(log2(max(fp, 1e-3) * float(textureSize(s_vt, 0).x) / 256.0), 0.0, 5.0);
    if (l.counts.z == 22) { o_col = vec4(clamp(log2(max(fp, 1e-4) * float(textureSize(s_vt, 0).x) / 256.0) / 8.0 + 0.5, 0.0, 1.0), 0.0, 0.0, 1.0); return; }      // (how many of the finest level's texels in a pixel: src/view.c)
    int i0 = int(floor(lod));
    float f = lod - float(i0), in0, in1, s0, s1;
    if (bare_) i0 = 4;
    vec4 m1 = level_of(min(i0 + 1, 5), in1, s1), m0; if (bare_) { m0 = m1; in0 = in1; s0 = s1; } else m0 = level_of(i0, in0, s0);
    if (in1 < 0.999 && min(i0 + 1, 5) < 5) {                                    // the next level does not cover this point: a steep face far away picks a fine level by its narrow footprint, but its distance is past that level's window (and the next one's), and the clamped edge texel smeared down the face as stripes. Go up the levels until one covers it (the whole-world level always does)
        vec4 acc = m1 * in1;
        float rem = 1.0 - in1;
        for (int k = min(i0 + 2, 5); k <= 5 && rem > 0.001; k++) {
            float ik, sk;
            vec4 tk = level_of(k, ik, sk);
            float w = k == 5 ? rem : rem * ik;
            acc += tk * w;
            rem -= w;
        }
        m1 = acc;
        s1 = m1.a;
    }
    float wf = (1.0 - f) * in0;
    vec4 m = mix(m1, m0, wf);
    float skyv = mix(in1 < 0.999 ? sky_level(5) : sky_level(min(i0 + 1, 5)), sky_level(i0), wf);
    float shade = bare_ ? 1.0 : GROUND_SHADE, sh = mix(s1, s0, wf) * v_cs * shade * sun;
#ifdef SDF_MARCH
    if (cenote_) { sh = mix(sh, v_cs * sun, shaft_); skyv = mix(skyv, mix(0.75, 0.22, smoothstep(2.0, 11.0, cd_)), shaft_); }      // (the baked shade is that of the land over the hole)
#endif
    if (l.counts.z == 7) { o_col = vec4(vec3(clamp((sh - 0.5) * 2.0, 0.0, 1.0)), 1.0); return; }                            // debug view: the sun shadow, stretched
    vec3 alb = m.rgb;
    if (l.counts.z == 3) { o_col = vec4(pow(clamp(m.rgb, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); return; }      // debug view: the virtual texture's albedo alone
    if (l.counts.z == 5) { o_col = vec4(texture(s_g, vec3(v_wp.xz * 0.5, 0.0)).rgb, 1.0); return; }       // debug view: the grass layer, filtered, 2 m per repeat (0.5 grey expected)
    // the fine structure: the same rules as the bake (height and slope pick the material), each material's detail texture modulates the base colour and bumps the normal.
    // rock is sampled from three sides (triplanar), the others from above
    float grazed = smoothstep(1.58, 1.67, m.g / max(m.r, 1e-3)) * smoothstep(0.03, 0.05, m.g), y = v_wp.y, erg = smoothstep(2.6, 2.95, m.r / max(m.b, 1e-3)) * smoothstep(1.52, 1.70, m.r / max(m.g, 1e-3)) * smoothstep(0.24, 0.32, m.r), lee = 1.0 - n.y, dry_ = max(erg, l.vol.z < 0.0 ? (1.0 - smoothstep(1.10, 1.30, distance(v_wp.xz, l.vol.xy) / -l.vol.z)) * smoothstep(0.27, 0.33, m.r) : 0.0), ergo = l.vol.z < 0.0 ? 1.0 - smoothstep(1.15, 1.45, distance(v_wp.xz, l.vol.xy) / -l.vol.z) : 0.0, slope = mix((1.0 - n.y) * (1.0 - 0.80 * grazed), 0.44 * smoothstep(0.190, 0.255, lee), dry_);      // (erg: the sea of sand, by its colour too: no rock there, however steep)
    //      // (grazed: the green hills, by their colour (vt_bake.frag): no rock comes through, however steep)
    float s_gr = (1.0 - dry_) * smoothstep(-0.9, 0.7, y + green_bank(v_wp.xz)), s_rk = max(smoothstep(0.18, 0.40, slope), rock);
    float s_sn = smoothstep(l.sky_h.w, l.sky_h.w + 20.0, y) * (1.0 - smoothstep(0.25, 0.5, slope));
    float ash = l.vol.z > 0.0 ? 1.0 - smoothstep(0.74, 0.90, distance(v_wp.xz, l.vol.xy) / l.vol.z) : 0.0; s_sn *= (1.0 - ash) * (1.0 - ergo);      // (warm ground)
    float s_ly = 0.0;
    if (LYING > 0.0) { s_ly = (smoothstep(1.02 - LYING * 1.05, 1.22 - LYING * 1.05, 0.55 * vnoise(v_wp.xz * 0.35) + 0.45 * vnoise(v_wp.xz * 1.9) + 0.25 * open_sky(v_wp)) * (1.0 - smoothstep(0.22, 0.45, slope)) * smoothstep(0.1, 0.8, y - WATER_Y + FROZEN)); s_sn = max(s_sn, s_ly); }      // (it comes in patches, last under the trees)
    float w_rock = s_rk * (1.0 - s_sn), w_snow = s_sn;
    float w_grass = (1.0 - s_rk) * (1.0 - s_sn) * s_gr, w_sand = (1.0 - s_rk) * (1.0 - s_sn) * (1.0 - s_gr);
#ifdef SDF_MARCH
    vec3 tw = pow(abs(mix(n, n_big, rock)), vec3(4.0)); slope = mix(slope, mix((1.0 - n_big.y) * (1.0 - 0.80 * grazed), 0.44 * smoothstep(0.190, 0.255, 1.0 - n_big.y), dry_), 0.35 * rock);      // (from the big shape: the three sides know different noises. Turned by each chip they drew lines round it, as in agate)
#else
    vec3 tw = pow(abs(n), vec3(4.0));
#endif
    tw = max(tw / (tw.x + tw.y + tw.z) - 0.02, 0.0); tw /= tw.x + tw.y + tw.z;      // (a side that counts for a fiftieth is not looked at: on most faces that is two of the three)
    vec3 wx = WX, wy = WY;
    // steep faces: the virtual texture is painted from above, so a cliff takes one texel's colour all the way down (vertical bands). There the colour comes from the same rules as the bake, from the pixel's own normal and height,
    // with noise from three sides instead (the sizes fade with the pixel's footprint)
    // (the steepness the projection really stretches over: the geometry's own, since a coarse chunk's smooth normals say less than its triangles do)
    float slope_g = mix((1.0 - abs(normalize(cross(WX, WY)).y)) * (1.0 - 0.80 * grazed), 0.44 * smoothstep(0.190, 0.255, 1.0 - abs(normalize(cross(WX, WY)).y)), dry_);
    float steep = max(smoothstep(0.12, 0.34, max(slope, slope_g)), rock), rock_h = 0.0, rough_h = 0.0;
    if (bare_) { float nf = tnoise(v_wp + 29.0, tw, 0.7), nm = tnoise(v_wp + 11.0, tw, 0.17); alb = vec3(0.150) * (0.55 + 0.35 * nm + 0.55 * nf); rock_h = (nf - 0.5) * 0.25 + (nm - 0.5) * 0.5; float ng = tnoise(v_wp + 53.0, tw, 3.1), nh = tnoise(v_wp + 71.0, tw, 8.3), v1 = 1.0 - smoothstep(0.08, 0.22, fp), v2 = 1.0 - smoothstep(0.03, 0.09, fp); alb *= (1.0 + v1 * 0.8 * (ng - 0.5)) * (1.0 + v2 * 0.7 * (nh - 0.5)) * mix(vec3(1.0), vec3(0.80, 0.86, 0.92), smoothstep(0.45, 0.65, nm)); rough_h = v1 * 0.040 * (abs(2.0 * ng - 1.0) - 0.5); }
    else if (steep > 0.01) {
        float fb = 1.0 - smoothstep(0.3, 1.0, fp), fm = 1.0 - smoothstep(1.2, 4.0, fp);
        float nb = tnoise(v_wp, tw, 0.025), nm = fm > 0.0 ? mix(0.5, tnoise(v_wp + 11.0, tw, 0.17), fm) : 0.5, nf = fb > 0.0 ? mix(0.5, tnoise(v_wp + 29.0, tw, 0.7), fb) : 0.5;      // (what is finer than a pixel is not worked out at all: a mountain a kilometre away took as long as the ground at one's feet)
        // crags: ridges and gullies of several sizes, longer down the slope than across it, with a faint lie of the beds; darker in the hollows, pale and worn on the edges
        vec3 sp = vec3(v_wp.x, v_wp.y * 0.45, v_wp.z) + (tnoise(v_wp + 3.0, tw, 0.045) - 0.5) * vec3(26.0, 8.0, 26.0);
        // (creases where the noise crosses its middle: plates of rock with dark, wandering cracks between them)
        float r1 = clamp(abs(2.0 * rnoise(sp + (nm - 0.5) * vec3(9.0, 5.0, -9.0), tw, 0.085) - 1.0) * 3.2, 0.0, 1.0), r2 = fm <= 0.0 ? 0.7 : clamp(abs(2.0 * rnoise(sp + 17.0 + (vec3(nm, nf, nm) - 0.5) * vec3(11.0, 4.0, -11.0), tw, 0.24) - 1.0) * 3.0, 0.0, 1.0), r3 = fb <= 0.0 ? 0.7 : clamp(abs(2.0 * rnoise(v_wp + 5.0 + (vec3(nf, nm, nf) - 0.5) * vec3(3.0, 5.0, -3.0), tw, 0.75) - 1.0) * 2.8, 0.0, 1.0);
        float crag = r1 * 0.42 + mix(0.7, r2, fm) * 0.34 + mix(0.7, r3, fb) * 0.24;
        float bed = vnoise(vec2((v_wp.y + (nb - 0.5) * 14.0 + v_wp.x * 0.10) * 0.55, nb * 3.0 + 8.0));
        float hollow = smoothstep(0.25, 0.80, crag);
        vec3 c_rock = mix(vec3(0.195, 0.182, 0.166), vec3(0.235, 0.198, 0.158), nb) * mix(0.95, 0.46 + 0.72 * hollow, 0.35 + 0.65 * smoothstep(0.35, 0.65, tnoise(v_wp + 41.0, tw, 0.06))) * (0.78 + 0.44 * nf) * (0.84 + 0.32 * bed) * (0.9 + 0.35 * smoothstep(0.86, 1.0, crag));
        c_rock = mix(c_rock, vec3(0.13, 0.14, 0.075), smoothstep(0.55, 0.75, nm * 0.5 + nb * 0.6) * 0.45 * fm * (1.0 - smoothstep(40.0, 60.0, y)));      // (lichen and moss)
        // the relief for the bump: its slope is taken from one pixel to the next, in blocks of 2 x 2, so a crack narrower than a few pixels would light up as bricks. Each size leaves before that (its colour stays)
        float f3 = max(length(wx), length(wy));
        // (measured from its own middle, and brought in by the smooth slope: or the place where rock begins is a step in it, which shows on even ground as a row of dots)
        // the same beds as the near rock has (src/ground.c), the thick ones: each leans out over the next and shades it, cut by upright joints; and gullies down the face. They are what is left of a rock wall from further off
        float far_h = 0.0, led = 1.0, shelf = 0.0; {
            float nB = n3(v_wp * 0.025), nM = n3(v_wp * 0.17 + 3.0);      // (noise that knows all three directions: blended from three sides it changed by metres wherever the slope turned, and the beds ran round every bump like the lines on a map)
            float bx = v_wp.y + 0.20 * v_wp.x + 0.09 * v_wp.z + (nB - 0.5) * 16.0 + (nM - 0.5) * 1.6, ax = v_wp.x * 0.8 - v_wp.z * 0.6 + (nM - 0.5) * 7.0, 
#ifdef SDF_MARCH
                wb = max(abs(WX.y + 0.20 * WX.x + 0.09 * WX.z), abs(WY.y + 0.20 * WY.x + 0.09 * WY.z)), wa = max(abs(WX.x * 0.8 - WX.z * 0.6), abs(WY.x * 0.8 - WY.z * 0.6));
#else
                wb = 1.15 * max(abs(WX.y + 0.20 * WX.x + 0.09 * WX.z), abs(WY.y + 0.20 * WY.x + 0.09 * WY.z)), wa = 1.15 * max(abs(WX.x * 0.8 - WX.z * 0.6), abs(WY.x * 0.8 - WY.z * 0.6));
#endif
            wb = wb < 50.0 ? wb : 50.0; wa = wa < 50.0 ? wa : 50.0;
            if (wb < 4.41 || wa < 5.0) {
            float fq = ax / 23.0 + (n3(v_wp * 0.05 + 90.0) - 0.5) * 1.6, fc = floor(fq); bx += (hf(fc + 5000.0) - 0.5) * 11.0 + 2.4 * sin(bx * 0.23) + 0.7 * sin(bx * 0.71 + 2.0);      // (faults: from one block to the next the beds do not go on; and no two are as thick)
            float jd = min(fract(fq), 1.0 - fract(fq)); { led *= 1.0 - 0.40 * (1.0 - smoothstep(0.0, 0.025 + wa / 23.0, jd)) * (1.0 - smoothstep(1.5, 5.0, wa)); }
            float amt = smoothstep(0.16, 0.36, slope) * mix(0.58, 1.0, smoothstep(0.34, 0.54, tnoise(v_wp + 71.0, tw, 0.014))) * mix(1.0, 0.22 + 0.90 * smoothstep(0.30, 0.62, 0.6 * nf + 0.4 * r2), fb);      // (from near by a bed's edge is broken: it comes and goes. As one even line it looked drawn with a pen)
            for (int k = 0; k < 2; k++) {
                float P = k == 0 ? 10.5 : 3.3; if (wb > 0.42 * P) continue; float row = floor(bx / P), w = amt * (1.0 - smoothstep(0.14, 0.42, wb / P)) * smoothstep(0.05, 0.65, hf(row + fc * 31.0 + float(k) * 77.0)) * smoothstep(0.18, 0.42, 0.5 * nm + 0.5 * tnoise(v_wp + float(k) * 50.0, tw, 0.075)), q = ax / (P * 1.7) + hf(row + float(k) * 300.0) * 3.0, jf = fract(q), lift = hf(floor(q) + row * 7.0 + 90.0);
                float f = fract(bx / P), cr = (1.0 - smoothstep(0.0, 0.05 + wa / P, min(jf, 1.0 - jf))) * (1.0 - smoothstep(0.2, 0.6, wa / P));
                led *= (1.0 - w * (0.30 + 0.45 * lift) * (1.0 - smoothstep(0.03, 0.30, f))) * (1.0 + w * 0.22 * smoothstep(0.72, 0.95, f)) * (1.0 - 0.45 * w * cr) * (1.0 + w * 0.40 * (lift - 0.5));
                shelf = max(shelf, w * smoothstep(0.80, 0.95, f + 0.25 * (nf - 0.5)) * smoothstep(0.35, 0.60, lift + 0.4 * (nm - 0.5)));      // (the top of a bed: earth stays there)
                far_h += (1.0 - smoothstep(0.07, 0.24, wb / P)) * w * P * 0.15 * (0.5 - 0.5 * cos(6.2832 * f * (0.35 + 0.65 * f))) * smoothstep(0.0, 0.10, jd);      // (without steps: a slope is read from one pixel to the next, and a step there is a black dot)
            }
            }
            for (int k = 0; k < 2; k++) {                       // split rock (after llm-arzgebirg-1's crags.c), in two sizes: layers of uneven thickness, cut into blocks; some have come off further than others, and each is a flat face of its own light. Dark below a layer's edge, pale along its top
                float P = k == 0 ? 2.45 : 0.85; if (wb > 0.27 * P || slope < 0.24) continue;
                float sw = (1.0 - smoothstep(0.07, 0.27, wb / P)) * (1.0 - smoothstep(0.10, 0.36, wa / (1.6 * P))) * smoothstep(0.24, 0.46, slope), u = bx / P + 0.55 * (n3(v_wp * 0.31 / P + 17.0) - 0.5) + float(k) * 0.37, row = floor(u), f = u - row, hr = hf(row * 1.7 + 11.0 + float(k) * 170.0), jw = P * (1.3 + 1.6 * hr), q = ax / jw + hr * 5.0, c = hf(floor(q) + row * 13.0 + 400.0), jf = fract(q), aw = wb / P, aj = wa / jw;
                float under_ = 1.0 - smoothstep(0.0, 0.18 + aw, f), top2 = smoothstep(0.82 - aw, 0.97, f), jn = 1.0 - smoothstep(0.0, 0.035 + aj, min(jf, 1.0 - jf)), on = smoothstep(0.30, 0.52, 0.6 * nm + 0.4 * tnoise(v_wp + 63.0 + float(k) * 9.0, tw, 0.11));
                led *= mix(1.0, (0.62 + 0.80 * c) * (1.0 - 0.60 * under_ * smoothstep(0.10, 0.5, hr)) * (1.0 + 0.30 * top2) * (1.0 - 0.50 * jn * step(0.35, c)), sw * (0.40 + 0.60 * on) * (k == 0 ? 0.9 : 0.75));
            }
            float gw = 1.0 - smoothstep(1.4, 4.5, f3);
            if (gw > 0.0) { float gl = smoothstep(0.0, 0.42, abs(2.0 * rnoise(vec3(v_wp.x, v_wp.y * 0.22, v_wp.z) + (nb - 0.5) * vec3(40.0, 0.0, 40.0), tw, 0.040) - 1.0)); led *= mix(1.0, 0.66 + 0.40 * gl, gw); far_h += (gl - 0.8) * 3.6 * gw; }
        }
        c_rock *= led;
        if (fb > 0.0) {                                         // grain, and chips with a light and a dark side: a face without them is a painted pillow
            float g1 = mix(0.5, tnoise(v_wp + 9.0, tw, 1.9), 1.0 - smoothstep(0.14, 0.50, fp)), g2 = mix(0.5, tnoise(v_wp + 33.0, tw, 4.9), 1.0 - smoothstep(0.05, 0.20, fp)), chip = smoothstep(0.42, 0.58, tnoise(v_wp * vec3(1.0, 1.9, 1.0) + 57.0, tw, 0.9));
            c_rock *= mix(1.0, (0.66 + 0.68 * g1) * (0.76 + 0.48 * g2) * (0.84 + 0.30 * chip), fb);
        }
#ifndef SDF_MARCH
        { float wf = smoothstep(0.80, 0.98, textureLod(s_land, v_wp.xz / 4096.0 + 0.5, 0.0).b + 0.05 * (nf - 0.5)); c_rock = mix(c_rock, vec3(0.105, 0.135, 0.060), 0.55 * smoothstep(0.02, 0.35, wf) * (1.0 - smoothstep(0.45, 0.85, wf)) * smoothstep(0.35, 0.60, nm)) * mix(1.0, 0.24, wf); }      // (beside a waterfall: dark and wet, moss where only the mist comes)
#endif
        // what water has done to it: dark runs below the ledges where it seeps, ochre ones where it brings iron, pale faces where a slab has come off not long ago
        float wall = smoothstep(0.40, 0.75, slope);
        if (wall > 0.0) { float across = v_wp.x * 0.8 - v_wp.z * 0.6, far1 = 1.0 - smoothstep(0.5, 1.8, fp), run = (far1 > 0.0 ? mix(0.5, vnoise(vec2(across * 0.55 + 3.0 * nm, v_wp.y * 0.045 + 7.0)), far1) : 0.5) * 0.6 + vnoise(vec2(across * 0.13, v_wp.y * 0.02 + 40.0)) * 0.4;
            if (ergo > 0.0) { float v1 = vnoise(vec2(across * 0.34 + 2.0 * nm, v_wp.y * 0.020 + 3.0)), v2 = far1 > 0.0 ? mix(0.5, vnoise(vec2(across * 1.3 + 2.0 * nf, v_wp.y * 0.05)), far1) : 0.5; c_rock = mix(c_rock, vec3(0.088, 0.085, 0.092) * (0.7 + 0.6 * nf), ergo * wall * 0.72 * smoothstep(0.54, 0.72, 0.68 * v1 + 0.32 * v2)); }      // (the desert's varnish: black curtains down the faces)
            c_rock *= 1.0 - 0.52 * wall * smoothstep(0.52, 0.70, run); c_rock = mix(c_rock, c_rock * vec3(1.22, 1.0, 0.76), wall * 0.6 * smoothstep(0.60, 0.72, vnoise(vec2(across * 0.21 + 60.0, v_wp.y * 0.03))));
            float slab = smoothstep(0.66, 0.70, vnoise(vec2(across * 0.075 + 9.0, v_wp.y * 0.11) + (nm - 0.5) * 0.9)); c_rock = mix(c_rock, vec3(0.300, 0.272, 0.232) * (0.8 + 0.4 * nf) * (0.6 + 0.4 * led), 0.34 * wall * slab); }
        rock_h = (far_h * smoothstep(0.02, 0.10, fp) + (r1 - 0.8) * 0.62 * (1.0 - smoothstep(0.60, 1.8, f3)) + (r2 - 0.8) * 0.37 * (1.0 - smoothstep(0.20, 0.60, f3)) + (r3 - 0.8) * 0.26 * (1.0 - smoothstep(0.04, 0.16, f3)) + (nf - 0.5) * 0.25 * (1.0 - smoothstep(0.12, 0.35, f3)) + (nm - 0.5) * 0.9 * (1.0 - smoothstep(0.8, 2.2, f3))) * max(smoothstep(0.12, 0.34, slope), rock);
        c_rock = mix(c_rock, dot(c_rock, vec3(0.34, 0.42, 0.24)) * vec3(1.95, 0.93, 0.58), ergo);      // (the desert's is red sandstone)
        vec3 c_snow = vec3(0.88, 0.90, 0.93) * (0.92 + 0.12 * nm);
        vec3 c_grass = mix(vec3(0.060, 0.098, 0.028), vec3(0.125, 0.130, 0.044), nb) * (0.78 + 0.44 * nm);
        if (l.sky_h.w > 300.0) c_grass = mix(vec3(0.17, 0.15, 0.065), vec3(0.24, 0.20, 0.08), nb) * (0.78 + 0.44 * nm);      // a painted world (its snow line is out of reach: tools/scotland.py): the steep grass is the moor's straw, not green (the painted colour itself is not used here: it is stretched down the slope, which shows as stripes)
        c_grass = mix(c_grass, m.rgb * (0.78 + 0.44 * nm), l.vol.w);
        c_grass = mix(c_grass, vec3(0.440, 0.228, 0.118) * (0.85 + 0.3 * nm), ergo);      // (and sand lies on its ledges, not turf)
        c_rock = mix(c_rock, c_grass * mix(0.85, 1.0, ergo), 0.85 * shelf * fm * (1.0 - smoothstep(70.0, 110.0, y)) * (1.0 - 0.8 * rock));
        vec3 c_sand = vec3(0.40, 0.34, 0.22) * (0.85 + 0.3 * nm);
        c_sand = mix(c_sand, c_grass, ergo); float scree = 0.0;
#ifndef SDF_MARCH
        {   // the broken stone that lies below a wall: where the ground 16 m further up is much steeper than here. In tongues down the slope, coarse at their foot
            vec2 dn = v_n.xz / max(length(v_n.xz), 1e-3), k2 = (texture(s_land, (v_wp.xz - dn * 16.0) / 4096.0 + 0.5).rg - 0.50196) * 2.0079; float up_s = 1.0 - sqrt(max(1.0 - dot(k2, k2), 0.0)), al = dot(v_wp.xz, vec2(-dn.y, dn.x));
            float tongue = vnoise(vec2(al * 0.11 + 4.0, dot(v_wp.xz, dn) * 0.012)) * 0.65 + nm * 0.35;
            scree = smoothstep(0.22, 0.42, up_s) * smoothstep(0.035, 0.10, slope) * (1.0 - smoothstep(0.26, 0.40, slope)) * smoothstep(0.40, 0.56, tongue) * (1.0 - s_sn) * (l.sky_h.w > 300.0 ? 0.0 : 1.0) * (1.0 - ergo);
        }
#endif
        float mossy = smoothstep(0.80, 0.93, n.y + (nf - 0.5) * 0.35) * smoothstep(0.35, 0.6, nm + 0.1);
        float rk2 = max(smoothstep(0.16, 0.42, slope + (nm - 0.5) * 0.26 + (nf - 0.5) * 0.20), rock) * (1.0 - 0.75 * mossy * rock), wr2 = rk2 * (1.0 - s_sn), wg2 = (1.0 - rk2) * (1.0 - s_sn) * s_gr, ws2 = (1.0 - rk2) * (1.0 - s_sn) * (1.0 - s_gr);      // (grass and rock meet in ledges and tufts, not in a soft blur)
        float scrub = smoothstep(0.52, 0.70, nm * 0.6 + nf * 0.4) * fm * (1.0 - ergo);
        c_grass = mix(c_grass, vec3(0.046, 0.058, 0.022), scrub * 0.65);
        float sn2 = mix(s_sn, smoothstep(0.32, 0.68, s_sn + ((nf - 0.5) * 0.70 + (nm - 0.5) * 0.45 + (led - 1.0) * 0.45 * smoothstep(0.30, 0.70, rk2)) * smoothstep(0.0, 0.12, s_sn) * (1.0 - smoothstep(0.88, 1.0, s_sn))), 1.0 - rock);      // (snow ends in patches and on ledges, not in a mist)
        wr2 = rk2 * (1.0 - sn2); wg2 = (1.0 - rk2) * (1.0 - sn2) * s_gr; ws2 = (1.0 - rk2) * (1.0 - sn2) * (1.0 - s_gr);
        vec3 proc = (wr2 * c_rock + sn2 * c_snow + wg2 * c_grass + ws2 * c_sand) / max(wr2 + sn2 + wg2 + ws2, 1e-3);
        if (scree > 0.01) { float g1 = mix(0.5, tnoise(v_wp + 9.0, tw, 1.9), 1.0 - smoothstep(0.12, 0.45, fp)), g2 = mix(0.5, tnoise(v_wp + 33.0, tw, 4.7), 1.0 - smoothstep(0.05, 0.18, fp)); proc = mix(proc, mix(vec3(0.150, 0.143, 0.132), vec3(0.290, 0.272, 0.245), 0.55 * g1 + 0.45 * g2) * (0.80 + 0.40 * nf), scree); rock_h = mix(rock_h, (g1 - 0.5) * 0.30 + (g2 - 0.5) * 0.10, scree * (1.0 - smoothstep(0.10, 0.40, f3))); }
        if (ash > 0.0) proc = mix(proc, m.rgb * mix(1.0, led, rk2) * (0.75 + 0.5 * nf), ash);
        alb = mix(alb, proc, steep);
    }
    // what the ground is made of where no grass covers it, each known by its colour (vt_bake.frag): the floor of a wood, soil, a trodden way, the gravel of a river. Squares baked from library/scene/ground.c2 (after Miriquidi's materials.c)
    float rg = m.r / max(m.g, 1e-3), gb = m.g / max(m.b, 1e-3), more_h = 0.0;
    float trod = (1.0 - dry_) * (1.0 - s_rk) * smoothstep(1.10, 1.14, rg) * (1.0 - smoothstep(1.185, 1.22, rg)) * smoothstep(1.11, 1.16, gb) * (1.0 - smoothstep(1.32, 1.42, gb));      // a path (vt_bake.frag paints it a grey that no grass takes for its own: here it gets its earth back)
    float grav = (1.0 - s_rk) * (1.0 - s_sn) * smoothstep(1.035, 1.045, rg) * (1.0 - smoothstep(1.058, 1.075, rg)) * smoothstep(1.075, 1.09, gb) * (1.0 - smoothstep(1.115, 1.135, gb));      // the gravel of a river (by its tone)
    float lit_ = (1.0 - dry_) * smoothstep(1.18, 1.42, rg) * (1.0 - smoothstep(1.06, 1.12, gb) * (1.0 - smoothstep(1.24, 1.38, gb))) * (1.0 - s_rk) * (1.0 - s_sn) * (1.0 - trod);      // (not the mud of a pond, whose tone lies between)
    float bald = (1.0 - s_rk) * (1.0 - s_sn) * s_gr * smoothstep(0.92, 1.00, rg) * (1.0 - smoothstep(1.55, 1.85, gb)) * smoothstep(1.05, 1.09, gb) * (1.0 - grav) * smoothstep(1.2, 2.2, y - WATER_Y) * (1.0 - smoothstep(1.005, 1.018, rg) * (1.0 - smoothstep(1.045, 1.060, rg)) * smoothstep(1.215, 1.235, gb) * (1.0 - smoothstep(1.290, 1.320, gb)));      // (trodden or dug, and half grown over again; not a paved yard)
#ifndef FAR_GROUND
    if (max(lit_, max(bald, max(trod, grav))) > 0.02 && fp < 0.30 && rock < 0.5 && l.sky_h.w < 300.0) {
        float tr_ = max(trod, bald), woods = tr_ > lit_ || grav > lit_ ? 0.0 : 1.0 - smoothstep(0.80, 0.95, open_sky(v_wp)), kind_ = tr_ > lit_ && tr_ > grav ? 6.0 : grav > lit_ ? 7.0 : woods > 0.5 ? 4.0 : 5.0, size = kind_ == 5.0 ? 1.9 : kind_ == 6.0 ? 2.3 : 1.7, w = max(lit_, max(tr_, grav)) * (1.0 - smoothstep(0.12, 0.30, fp));
        vec4 q = textureGrad(s_g, vec3((v_wp.xz + 0.30 * vec2(vnoise(v_wp.xz * 0.7), vnoise(v_wp.xz * 0.7 + 30.0))) / size, kind_), wx.xz / size, wy.xz / size);
        vec3 k3 = q.rgb * 3.0; if (kind_ == 4.0) { float b = vnoise(v_wp.xz * 6.1 + 31.7), c = mix(vnoise(v_wp.xz * 21.0 + 7.1), 0.62, smoothstep(0.035, 0.11, max(fa, fb))); alb = mix(alb, mix(alb * (0.55 + 0.75 * b), vec3(0.20, 0.125, 0.060) * (0.6 + 0.7 * b), smoothstep(0.66, 0.78, c) * 0.8), w); }      // (some leaves still tan, most dark)
        alb *= mix(vec3(1.0), k3, w * (kind_ == 7.0 ? 0.8 : 1.0)); more_h = (q.a - 0.5) * 0.12 * w * (kind_ == 5.0 ? 0.55 : 0.45) * (1.0 - smoothstep(0.03, 0.10, fp));
    }
#endif
    // the woods past the last tree that is drawn: their colour, a rough dark green, on the ground itself
    float wfar = smoothstep(l.can1.w > 0.0 ? 330.0 : 1e8, 470.0, length(v_view)) * smoothstep(0.5, 3.0, y) * (1.0 - smoothstep(42.0, 50.0, y)) * (1.0 - smoothstep(0.22, 0.34, slope));
    wfar *= (1.0 - dry_) * (1.0 - smoothstep(0.60, 0.72, alb.b / max(alb.g, 1e-4)));                  // (not on ash, nor on heather)
    if (wfar > 0.01 && l.sky_h.w < 300.0) {
        float wd = wood_at(v_wp.xz), tr = vnoise(v_wp.xz * 0.16);
        wd = smoothstep(0.50, 0.57, wd + (tr - 0.5) * 0.05);
        alb = mix(alb, vec3(0.030, 0.044, 0.016) * (0.55 + 0.9 * tr), wd * wfar);
    }
    const vec4 NONE = vec4(1.0, 1.0, 1.0, 0.5);                                  // (no modulation, mid height)
    float dw = 1.0 - smoothstep(2.5, 3.8, lod);                                  // (past ~4 m per pixel the detail textures are averaged away by their mips anyway: no taps, and the cost goes)
    if (l.counts.z == 10) dw = 1.0;                                              // (the timing switch: the detail taps everywhere, as before the fade)
    bool dtl = dw > 0.001;
    vec4 dg = dtl && w_grass > 0.01 ? detail(0.0, v_wp.xz, wx.xz, wy.xz, 1.6, 1.0, true) : NONE;
    vec4 ds = dtl && w_sand > 0.01 ? detail(2.0, v_wp.xz, wx.xz, wy.xz, 1.2, 1.0, true) : NONE;
    vec4 dn = dtl && w_snow > 0.01 ? detail(3.0, v_wp.xz, wx.xz, wy.xz, 2.5, 1.0, true) : NONE;
    vec4 dr = NONE;
    if (dtl && w_rock > 0.01) {                                                         // triplanar, each side only where it counts
        dr = vec4(0.0);
        if (tw.y > 0.02) dr += tw.y * detail(1.0, v_wp.xz, wx.xz, wy.xz, 4.5, 4.0, false);
        if (tw.x > 0.02) dr += tw.x * detail(1.0, v_wp.zy, wx.zy, wy.zy, 4.5, 4.0, false);
        if (tw.z > 0.02) dr += tw.z * detail(1.0, v_wp.xy, wx.xy, wy.xy, 4.5, 4.0, false);
        dr /= max(tw.x * float(tw.x > 0.02) + tw.y * float(tw.y > 0.02) + tw.z * float(tw.z > 0.02), 1e-3);
    }
    // each material's own contrast (the mip chain flattens the texture with distance: a strong start leaves something at the pixel sizes of 320 x 240; rock aliases, so it gets less)
    vec3 mod3 = w_grass * (1.0 + (dg.rgb - 1.0) * 1.15) + w_sand * (1.0 + (ds.rgb - 1.0) * mix(2.4, 0.7, erg)) + w_snow * (1.0 + (dn.rgb - 1.0) * 1.8) + w_rock * (1.0 + (dr.rgb - 1.0) * 0.7);
    mod3 /= max(w_grass + w_sand + w_snow + w_rock, 1e-3);
    mod3 = mix(vec3(1.0), mod3, dw);
    if (l.counts.z == 4) { o_col = vec4(vec3(mod3 * 0.5), 1.0); return; }                       // debug view: the detail modulation alone (0.5 grey: none)
    alb *= max(mod3, 0.15);
    float hh = w_grass * (dg.a - 0.5) * 0.007 + w_sand * (ds.a - 0.5) * 0.005 + w_snow * (dn.a - 0.5) * 0.010 + w_rock * (dr.a - 0.5) * 0.1;      // metres (from their middles, so that one can take over from another without a step)
    hh *= dw; hh += rough_h + more_h;
    if (ergo > 0.0) alb = mix(alb, dot(alb, vec3(0.34, 0.42, 0.24)) * vec3(1.95, 0.93, 0.58), ergo * max(smoothstep(0.14, 0.27, lee), smoothstep(0.1, 0.4, rock)) * (1.0 - smoothstep(1.45, 1.65, alb.r / max(alb.g, 1e-3))));      // (no grey or green stone in the hollows of the red rock)
    float bare2_ = erg * (1.0 - s_rk) * (1.0 - smoothstep(0.02, 0.10, steep * s_rk)); if (bare2_ > 0.01) {                                           // wind on sand. Ripples a hand wide, longer waves of coarse grains in the valleys; on the lee side none: there the sand comes down in tongues. And the sand that the wind carries, in veils close over the ground
        const vec3 W_ = WIND; const vec2 wd = vec2(0.940, 0.342), wp_ = vec2(-wd.y, wd.x); float a_ = dot(v_wp.xz, wd), b_ = dot(v_wp.xz, wp_), steep_ = smoothstep(0.105, 0.140, lee), r_ = 0.0;
        const float fr_ = 1.3 * max(abs(dot(WX.xz, wd)), abs(dot(WY.xz, wd))); float k1 = 1.0 - smoothstep(0.022, 0.050, fr_), k2 = 1.0 - smoothstep(0.20, 0.50, fr_);      // (fr_: what a pixel covers across the ripples: seen from low they would stand there as large false rings)
       
        if (k2 > 0.0 && steep_ < 1.0) {
            float n_ = vnoise(v_wp.xz * 0.55 + 3.0), m_ = vnoise(vec2(a_ * 1.9, b_ * 0.8) + 9.0);
            const float kind_ = vnoise(v_wp.xz * 0.021 + 33.0), fork_ = smoothstep(0.50, 0.62, kind_) * (1.0 - steep_), k3 = 1.0 - smoothstep(0.07, 0.17, fr_);      // where the wind turns: deep ripples as wide as a foot, that part and meet again. Two trains of waves, a little askew: where they cancel each other a crest ends or forks
            if (fork_ * k3 > 0.0) { float w_ = 0.55 * vnoise(v_wp.xz * 0.9) + 0.16 * vnoise(v_wp.xz * 3.1 + 7.0), p1_ = (a_ + w_) / 0.40, p2_ = (a_ * 0.968 + b_ * 0.250 + w_ * 0.7 + 0.35 * m_) / 0.43, q_ = cos(6.2831853 * p1_) + cos(6.2831853 * p2_), h_ = smoothstep(-1.60, 0.70, q_), m2_ = bare2_ * fork_ * k3; hh += m2_ * 0.024 * (h_ + 0.12 * q_); alb *= 1.0 + m2_ * 0.20 * (h_ - 0.72); }
            k1 *= 1.0 - 0.85 * fork_;
            if (k1 > 0.0) { float u = (a_ + 0.16 * n_ + 0.055 * m_ + 0.020 * b_) / 0.125 + 0.35 * vnoise(vec2(a_ * 0.9, b_ * 2.1)), f = fract(u), q = f < 0.68 ? f / 0.68 : (1.0 - f) / 0.32; q = smoothstep(0.0, 1.0, q); r_ = q - 0.5; hh += bare2_ * k1 * (1.0 - steep_) * 0.0125 * (0.55 + 0.9 * n_) * q; }
            float u2 = (a_ + 1.3 * vnoise(v_wp.xz * 0.16) + 0.35 * n_) / 1.35, f2 = fract(u2), q2 = f2 < 0.66 ? f2 / 0.66 : (1.0 - f2) / 0.34, big_ = smoothstep(0.38, 0.66, vnoise(v_wp.xz * 0.045 + 60.0)) * (1.0 - smoothstep(0.02, 0.07, lee)); q2 = smoothstep(0.0, 1.0, q2);
            hh += bare2_ * k2 * big_ * 0.050 * q2; alb *= 1.0 + bare2_ * (1.0 - steep_) * (k1 * 0.16 * r_ + k2 * big_ * 0.14 * (q2 - 0.5));
        }
        if (steep_ > 0.0) { float kt = 1.0 - smoothstep(0.25, 1.2, fp), bw_ = b_ + 1.6 * (vnoise(v_wp.xz * 0.11 + 21.0) - 0.5), t_ = vnoise(vec2(bw_ * 0.9, a_ * 0.07) + 5.0), t2 = vnoise(vec2(bw_ * 3.1, a_ * 0.16));      // (down the slope: a lee side always falls the way the wind blows. Taken from each pixel's own slope, a quarter of a degree moved the pattern by metres, so far from the world's middle: lines with bends, and a moire)
            alb *= 1.0 + bare2_ * steep_ * kt * (0.16 * (t_ - 0.5) + 0.10 * (t2 - 0.5)); hh += bare2_ * steep_ * kt * 0.05 * smoothstep(0.45, 0.60, t_) * (1.0 - smoothstep(0.03, 0.12, fp)); }
        if (fp < 0.016 && steep_ < 0.5) for (int f_ = 0; f_ < 2; f_++) {      // who has been here: lizards, two rows of feet and the line of a tail, and beetles, two dotted rows. Each goes along a strip of its own, here and there, until the wind has filled it
            const float big = f_ == 0 ? 1.0 : 0.30; const vec2 D_ = f_ == 0 ? vec2(0.52, 0.854) : vec2(0.906, -0.423); float al = dot(v_wp.xz, D_), ac_ = dot(v_wp.xz, vec2(-D_.y, D_.x)) + 1.1 * vnoise(vec2(al * 0.22, 5.0 + 9.0 * float(f_))) + 0.30 * vnoise(vec2(al * 0.9, 31.0)), W_0 = f_ == 0 ? 7.3 : 3.1, id_ = floor(ac_ / W_0), y_ = ac_ - (id_ + 0.25 + 0.5 * vnoise(vec2(id_ * 7.7 + 0.5, 7.0 + float(f_)))) * W_0;
            float on_ = smoothstep(0.56, 0.66, vnoise(vec2(al * 0.085 + 17.0 * id_, 3.0 + id_ * 1.7))) * (1.0 - smoothstep(0.006 * big + 0.002, 0.014 * big + 0.003, fp)); if (on_ <= 0.0 || abs(y_) > 0.10 * big) continue;
            float st_ = al / (0.085 * big) + (y_ > 0.0 ? 0.5 : 0.0), u_ = (fract(st_) - 0.5) * 0.085 * big, v_ = abs(y_) - 0.040 * big, pit = 1.0 - smoothstep(0.006 * big, 0.016 * big, length(vec2(u_ * 0.7, v_))), tail = f_ == 0 ? 0.6 * (1.0 - smoothstep(0.002, 0.007, abs(y_ - 0.008 * sin(al * 21.0)))) : 0.0; pit = max(pit, tail) * on_ * bare2_ * (1.0 - steep_);
            hh -= 0.0075 * big * pit; alb *= 1.0 - 0.20 * pit; }
        float gust = smoothstep(0.25, 0.9, W_.z) * bare2_ * (1.0 - steep_); if (gust > 0.0 && fp < 1.5) { float T_ = l.sun_rgb.w, s_ = a_ - 5.2 * T_, v1_ = vnoise(vec2(s_ * 0.16, b_ * 0.95 + 0.6 * sin(s_ * 0.11))), v2_ = vnoise(vec2(s_ * 0.45 + 9.0, b_ * 2.6)), on_ = smoothstep(0.50, 0.75, vnoise(vec2((a_ - 3.4 * T_) * 0.028, b_ * 0.05) + 4.0)); alb = mix(alb, vec3(0.52, 0.325, 0.195), 0.42 * gust * on_ * smoothstep(0.52, 0.86, 0.65 * v1_ + 0.35 * v2_)); }
    }
    float la = length(wx), lb = length(wy);
    hh += (1.0 - 0.75 * rock) * mix(1.0, smoothstep(0.16, 0.50, min(la, lb) / max(max(la, lb), 1e-6)), smoothstep(0.08, 0.25, fp)) * rock_h * smoothstep(0.17, 0.35, slope) * min(1.0, 1.2 / max(fp, 0.05)) * smoothstep(0.03, 0.15, fp) * 0.60;
    // (where the land folds sharply the noise changes from one of its three sides to the next within a few pixels: a step in the relief that is not there. It drew rows of teeth along every sharp gully)
#ifdef SDF_MARCH
    float fold = 1.0;
#else
    float turn = max(length(dFdx(tw)) / max(la, 1e-3), length(dFdy(tw)) / max(lb, 1e-3)), fold = mix(1.0, 1.0 - 0.92 * smoothstep(0.03, 0.13, turn), max(smoothstep(0.05, 0.15, fp), 1.0 - smoothstep(0.0, 0.1, rock)));
#endif
#ifdef SDF_MARCH
    vec3 n_was = n;
    fold *= 1.0 - 0.94 * smoothstep(0.03, 0.25, rock);          // (the near rock has its chips for that, with slopes of their own. Read from pixel to pixel, whose depths differ by a chip, this drew a chequered pattern under a low sun)
#endif
    n = normalize(mix(n, bump(n, hh, WX, WY), smoothstep(0.03, 0.16 + 0.30 * steep * smoothstep(0.1, 0.4, fp), dot(n, normalize(v_view))) * (1.0 - 0.8 * smoothstep(1.5, 5.0, max(length(wx), length(wy)))) * fold));      // (nor where the ground is seen from the side: rows of dots along ridges)
#ifdef SDF_MARCH
    if (!(dot(n, n) > 0.5 && dot(n, n) < 1.5)) n = n_was;       // (a neighbour that was thrown away has no values at all on some GPUs, and one that is not a number makes this pixel black: written so that such a one fails the test)
#endif
    alb *= mix(vec3(1.0), vec3(1.03, 0.95, 0.81), trod);
#ifndef FAR_GROUND
    if (trod > 0.02 && fp < 0.30) {                             // what feet and wheels have made of it: hard and pale where it is dry, dark in the low places that stay damp, crumbs and grit, uneven
        vec2 q = v_wp.xz; float n1 = 1.0 - smoothstep(0.05, 0.14, fp), a = vnoise(q * 0.55 + 3.0), b = vnoise(q * 2.9 + 11.0), c = vnoise(q * 9.0), damp = smoothstep(0.50, 0.66, a * 0.65 + b * 0.35);
        alb *= mix(vec3(1.0), (0.80 + 0.40 * b) * (1.0 + n1 * 0.30 * (c - 0.5)) * mix(vec3(1.06, 1.05, 1.02), vec3(0.60, 0.56, 0.52), damp), trod);
        n = normalize(n - vec3(vnoise(q * 9.0 + vec2(0.35, 0.0)) - c, 0.0, vnoise(q * 9.0 + vec2(0.0, 0.35)) - c) * 0.34 * n1 * trod);
    }
#endif
    float dk_ = min(0.0040 / max(m.g, 0.02), 0.12);           // (a dark colour is kept in few steps: its tone is known less well. Wet mud was taken for sand, and gravel and leaves lay on it)
    float clay = (1.0 - s_rk) * (1.0 - s_sn) * smoothstep(1.215 - dk_, 1.227 - dk_, rg) * (1.0 - smoothstep(1.245 + dk_, 1.257 + dk_, rg)) * smoothstep(1.150 - dk_, 1.165 - dk_, gb) * (1.0 - smoothstep(1.190 + dk_, 1.205 + dk_, gb));      // dried mud by a pond (known by its colour, as the paths are): plates that curl up a little, cracks between them
#ifdef FAR_GROUND
    alb *= mix(vec3(1.0), vec3(0.97, 0.93, 0.79), clay);
#else
    if (clay > 0.01) {
        float dryd = smoothstep(0.10, 0.19, m.g) * clay, cr = 0.0; vec2 tilt = vec2(0.0), q0 = v_wp.xz + (vec2(vnoise(v_wp.xz * 1.7), vnoise(v_wp.xz * 1.7 + 40.0)) - 0.5) * 0.35;
        for (int k = 0; k < 2; k++) {
            float f = k == 0 ? 2.3 : 6.1; vec2 q = q0 * f + float(k) * 17.0, i = floor(q), o1 = vec2(0.0); float d1 = 9.0, d2 = 9.0;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { vec2 c = i + vec2(a, b), o = c + 0.5 + 0.8 * (vec2(vnoise(c * 7.31 + 0.5), vnoise(c * 5.77 + 31.5)) - 0.5) - q; float d = dot(o, o); if (d < d1) { d2 = d1; d1 = d; o1 = o; } else d2 = min(d2, d); }
            float wd = (sqrt(d2) - sqrt(d1)) / f, wide = k == 0 ? 0.030 : 0.010, vis = min(1.0, 1.6 * wide / max(fp, 1e-3)); cr = max(cr, (1.0 - smoothstep(wide * 0.4, wide + fp, wd)) * vis * (k == 0 ? 0.80 : 0.55)); tilt += o1 / f * vis * (k == 0 ? 0.35 : 0.5);
        }
        alb *= mix(vec3(1.0), vec3(0.97, 0.93, 0.79), clay) * (1.0 - cr * dryd); n = normalize(n + vec3(tilt.x, 0.0, tilt.y) * dryd * (1.0 - cr));
    }
#endif
    float cob = (1.0 - s_rk) * (1.0 - s_sn) * smoothstep(1.005, 1.018, rg) * (1.0 - smoothstep(1.045, 1.060, rg)) * smoothstep(1.215, 1.235, gb) * (1.0 - smoothstep(1.290, 1.320, gb)) * (1.0 - smoothstep(0.05, 0.16, fp));
#ifndef FAR_GROUND
    if (cob > 0.01) {                                           // a paved yard (vt_bake.frag): round stones as big as a fist, set close, worn smooth on top, dirt and moss between them
        vec2 q = v_wp.xz * 5.4 + 0.35 * vec2(vnoise(v_wp.xz * 0.9), vnoise(v_wp.xz * 0.9 + 30.0)), i = floor(q), o1 = vec2(0.0), c1 = i; float d1 = 9.0, d2 = 9.0;
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { vec2 c = i + vec2(a, b), o = c + 0.5 + 0.62 * (vec2(vnoise(c * 7.31 + 0.5), vnoise(c * 5.77 + 31.5)) - 0.5) - q; float d = dot(o, o); if (d < d1) { d2 = d1; d1 = d; o1 = o; c1 = c; } else d2 = min(d2, d); }
        float e = sqrt(d2) - sqrt(d1), fw = fp * 5.4, face_ = smoothstep(0.02, 0.24 + fw, e), see = 1.0 - smoothstep(0.20, 0.55, fw), own = vnoise(c1 * 3.7 + 0.5);
        vec3 st = mix(vec3(0.150, 0.142, 0.130), vec3(0.275, 0.252, 0.218), own) * (0.85 + 0.3 * vnoise(v_wp.xz * 40.0)), dirt = mix(vec3(0.075, 0.060, 0.045), vec3(0.048, 0.066, 0.024), smoothstep(0.5, 0.7, vnoise(v_wp.xz * 0.7 + 5.0)));
        alb = mix(alb, mix(vec3(0.190, 0.174, 0.150), mix(dirt, st, face_), see) * (0.75 + 0.5 * vnoise(v_wp.xz * 0.45)), cob); n = normalize(n - vec3(o1.x, 0.0, o1.y) * 0.75 * cob * see * smoothstep(0.35, 0.0, e));
    }
#endif
    // the floor of the woods: last year's leaves, big ones on top of small and rotted ones, moss in cushions between them (the bake paints it brown: no other ground is as red)
    float duff = (1.0 - dry_) * (1.0 - s_rk) * (1.0 - s_sn) * smoothstep(1.24, 1.38, rg) * smoothstep(1.42, 1.60, gb) * (1.0 - smoothstep(0.030, 0.075, fp)) * (1.0 - FROZEN) * (rock < 0.3 ? 1.0 : 0.0) * (1.0 - clay);
#ifndef FAR_GROUND
    if (duff > 0.01) {
        vec4 u = fallen(v_wp.xz + 3.0, 15.0), v = fallen(v_wp.xz, 9.0); float thick = vnoise(v_wp.xz * 0.8 + 7.0), many = smoothstep(0.22, 0.50, thick), keep = v.z > 0.0 && fract(v.z * 7.3) < 0.25 + 0.6 * many ? 1.0 : 0.0; vec4 t_ = mix(u, v, keep);
        vec3 lc = t_.z < 0.0 ? vec3(0.030, 0.021, 0.013) : mix(mix(vec3(0.060, 0.036, 0.019), vec3(0.150, 0.088, 0.040), fract(t_.z * 3.0)), vec3(0.225, 0.135, 0.055), step(0.80, t_.z)) * (0.72 + 0.55 * smoothstep(0.0, 0.16, t_.w)) * mix(0.62, 1.0, keep);
        float mo = smoothstep(0.60, 0.72, 0.65 * vnoise(v_wp.xz * 1.1 + 31.0) + 0.35 * vnoise(v_wp.xz * 4.3)); lc = mix(lc, vec3(0.050, 0.082, 0.018) * (0.6 + 0.8 * vnoise(v_wp.xz * 55.0)), mo * (keep > 0.5 && t_.z > 0.6 ? 0.0 : 0.92));
        alb = mix(alb, lc, 0.88 * duff); n = normalize(n + vec3(t_.x, 0.0, t_.y) * 0.55 * duff * (1.0 - 0.8 * mo) * (t_.z < 0.0 ? 0.0 : 1.0));
    }
#endif
    // the stones: gravel in bands along the water, more at the foot of a slope, a few on the floor of the woods and between the grass
#ifndef FAR_GROUND
    if (fp < 0.09 && rock < 0.3 && l.sky_h.w < 300.0) {
        float beach = (1.0 - dry_) * (1.0 - s_gr) * smoothstep(WATER_Y - 0.3, WATER_Y + 0.1, y), band = smoothstep(0.50, 0.68, vnoise(vec2(y * 2.2, 3.0) + v_wp.xz * 0.05) * 0.55 + vnoise(v_wp.xz * 0.23 + 9.0) * 0.45), foot = (1.0 - dry_) * smoothstep(0.035, 0.12, slope_g) * (1.0 - smoothstep(0.22, 0.34, slope_g));
        float many = (beach * (0.10 + 0.80 * band) + foot * 0.40 * smoothstep(0.35, 0.65, vnoise(v_wp.xz * 0.31 + 40.0)) + s_gr * 0.05 + 0.38 * trod + 0.95 * grav * (1.0 - smoothstep(WATER_Y + 40.0, WATER_Y + 60.0, y))) * (1.0 - clay) * (1.0 - s_sn) * (1.0 - smoothstep(0.045, 0.09, fp)) * (1.0 - smoothstep(0.34, 0.48, slope_g));      // (none on a wall: seen from above they are round, down a wall each was a spindle as long as a man)
        vec2 toward = -l.sun_dir.xz / max(-l.sun_dir.y, 0.35);
        for (int k = 0; k < 2; k++) {
            float f = k == 0 ? 9.0 : 2.1, d = many * (k == 0 ? 1.0 : 0.30), w = 1.0 - smoothstep(0.25, 0.60, fp * f);
            if (d * w < 0.01) continue;
            vec4 st = stones(v_wp.xz, f, d, fp, toward);
            if (st.w <= 0.0) { alb *= 1.0 + st.w * w * (0.35 + 0.65 * sh); continue; }
            vec3 sc = mix(mix(vec3(0.115, 0.115, 0.108), vec3(0.330, 0.315, 0.280), st.w), vec3(0.210, 0.155, 0.110), step(0.85, fract(st.w * 13.0))) * (0.80 + 0.40 * vnoise(v_wp.xz * 60.0 / max(1.0, fp * 60.0)));
            sc = mix(sc, vec3(0.080, 0.100, 0.035), s_gr * 0.6 * smoothstep(0.4, 0.7, fract(st.w * 5.0)));      // (moss)
            sc = mix(sc, dot(sc, vec3(0.34, 0.42, 0.24)) * vec3(1.95, 0.93, 0.58), ergo); alb = mix(alb, sc, st.z * w); n = normalize(n + vec3(st.x, 0.0, st.y) * st.z * w);
        }
    }
#endif
    float rough = mix(mix(mix(0.95, 0.88, s_gr), 0.80, s_rk), 0.55, s_sn);       // from the same rules as the bake's materials
    float shore_ = y - WATER_Y > 0.5 ? 0.0 : (1.0 - s_sn) * (1.0 - s_rk) * (1.0 - smoothstep(0.10, 0.34, y - WATER_Y + (vnoise(v_wp.xz * 0.55 + 12.0) - 0.5) * 0.16 + (vnoise(v_wp.xz * 2.1) - 0.5) * 0.04)) * step(WATER_Y - 0.6, y);      // the sand that the waves have just been over: dark, and it shines
float by_ = 1.0;
#ifndef FAR_GROUND
    if (shore_ > 0.0 && max(abs(v_wp.x), abs(v_wp.z)) < 2040.0) { float o_ = 0.0; for (int i = 0; i < 8; i++) { float a_ = 0.7854 * float(i); vec4 m_ = textureLod(s_shore, (v_wp.xz + vec2(cos(a_), sin(a_)) * (i % 2 == 0 ? 5.0 : 10.0)) / 4096.0 + 0.5, 0.0); o_ = max(o_, m_.r > 0.0 ? m_.a : 0.0); } by_ = smoothstep(0.25, 0.60, o_); shore_ *= by_; }      // (only by the water: a hollow further inland that happens to lie as low shone white in the sun)
#endif
    float film = 0.0;                                           // (a skin of water that still runs back)
#ifndef FAR_GROUND
    if (l.surf.w > 0.0 && s_rk < 0.5 && y - WATER_Y > -0.5 && y - WATER_Y < 1.6 && max(abs(v_wp.x), abs(v_wp.z)) < 2040.0) {      // how long ago the last wave was here: the same train as in water_px.glsl (train_h)
        vec4 m = textureLod(s_shore, v_wp.xz / 4096.0 + 0.5, 0.0); float H0 = 1.6 * min(l.surf.x, 2.5) * mix(0.03, 1.0, max(m.b, textureLod(s_shore, (v_wp.xz - l.surf.yz * 9.0) / 4096.0 + 0.5, 0.0).b)) * 0.9, A = 0.24 * min(H0, 1.2) * (0.50 + 1.0 * vnoise(v_wp.xz * 0.16 + vec2(l.sun_rgb.w * 0.03, 7.0))) + 0.10 * min(H0, 2.0), up = y - WATER_Y - (l.surf.w - 100.0) + 0.05 * (vnoise(v_wp.xz * 0.9 + 3.0) - 0.5) + 0.02 * (vnoise(v_wp.xz * 3.1) - 0.5);
        { float ny_ = clamp(normalize(v_n).y, 0.2, 1.0); A = min(A, 0.03 + 3.2 * sqrt(1.0 - ny_ * ny_) / ny_) * smoothstep(-8.0, -4.0, m.r) * by_; }      // (a wave runs three metres up a beach, not fifteen: on ground nearly level its wet edge wandered far inland and drew islands)
        if (A > 0.03 && up < A) {
            float th = 1.396 * (l.sun_rgb.w - m.g) - dot(v_wp.xz, l.surf.yz) * 1.396 / 7.02 + (vnoise(v_wp.xz * 0.06) - 0.5) * 1.6 - 0.9, q = clamp(up / A, 0.0, 1.0), at_ = 0.42 + 0.53 * pow(1.0 - q, 0.588) - 0.33; float since = fract(th / 6.2831853 - at_) * 4.5008;      // (it stands at this height acos later than at its highest)
            { float ln = smoothstep(0.86, 0.96, q) * (1.0 - smoothstep(0.985, 1.0, up / A)) * exp(-since * 0.35) * smoothstep(0.35, 0.60, vnoise(v_wp.xz * 11.0) * 0.6 + vnoise(v_wp.xz * 3.0) * 0.4); alb = mix(alb, vec3(0.80, 0.82, 0.83), 0.75 * ln * (1.0 - smoothstep(0.02, 0.14, fp))); }      // (the line of foam that a wave leaves where it turned)
            film = exp(-since * 0.45) * smoothstep(1.0, 0.85, q); shore_ = max(shore_, (1.0 - s_sn) * (1.0 - s_rk) * (0.72 + 0.28 * exp(-since * 0.4)) * smoothstep(1.02, 0.90, q));
        }
    }
#endif
    if (shore_ > 0.0) { alb *= mix(1.0, 0.52, shore_); rough = mix(rough, 0.30, shore_ * shore_); n = normalize(mix(n, normalize(v_n), 0.7 * shore_)); }
    if (film > 0.0) { rough = mix(rough, 0.07, film); n = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.75 * film)); alb *= 1.0 - 0.12 * film; }
    if (s_ly > 0.0) alb = mix(alb, vec3(0.84, 0.87, 0.91) * (0.94 + 0.10 * vnoise(v_wp.xz * 0.8)), s_ly);
    if (FROST > 0.0) alb = mix(alb, vec3(0.68, 0.73, 0.80), FROST * (0.30 + 0.45 * vnoise(v_wp.xz * 2.3) * vnoise(v_wp.xz * 0.6 + 4.0) * 2.0) * smoothstep(0.5, 0.95, n.y) * open_sky(v_wp) * smoothstep(0.1, 0.8, y - WATER_Y + FROZEN));
#ifdef SDF_MARCH
    if (deep > 0.0) {                                           // under a roof nothing has ever grown and no rain has washed: bare stone in warm beds, clay on the floor, moss only where daylight falls (near a mouth or under a hole: a wide hall is open too, but dark)
        float up_ = smoothstep(0.55, 0.9, n.y), bed_ = 0.5 * vnoise(vec2(v_wp.y * 1.1 + 1.6 * vnoise(v_wp.xz * 0.21), 7.0)) + 0.5 * vnoise(vec2(v_wp.y * 3.7 + 2.0 * vnoise(v_wp.xz * 0.35 + 9.0), 19.0)), g_ = clamp(dot(alb, vec3(0.3, 0.5, 0.2)) * 7.0, 0.55, 1.45);
        vec3 st_ = mix(vec3(0.150, 0.132, 0.112), vec3(0.265, 0.215, 0.155), smoothstep(0.3, 0.7, bed_)); st_ = mix(st_, vec3(0.155, 0.118, 0.080), 0.8 * up_); st_ = mix(st_, vec3(0.045, 0.075, 0.020), (sd.cen2.z > 0.5 && v_wp.y < sd.cen2.x + 0.1 ? 0.0 : 1.0) * up_ * smoothstep(0.16, 0.45, hol) * (cenote_ ? 1.0 : CAVE_ ? 0.0 : 1.0 - smoothstep(3.0, 8.0, top_ - v_wp.y)) * smoothstep(0.35, 0.65, vnoise(v_wp.xz * 1.1 + 3.0)));
        g_ = mix(g_, 0.95, shaft_);
        st_ = mix(st_, dot(st_, vec3(0.34, 0.42, 0.24)) * vec3(1.95, 0.93, 0.58), ergo); alb = mix(alb, st_ * g_, deep); rough = mix(rough, 0.55, deep * (1.0 - up_));
    }
#endif
    float puddle = film * 0.65, pool = 0.0;
    if (max(abs(v_wp.x), abs(v_wp.z)) > 1000.0 && y > WATER_Y - 0.5 && y < WATER_Y + 2.2) {      // rock that the tide covers twice a day: dark and slippery, green low down, and where it is flat the sea stays behind in its hollows
        float up_ = y - WATER_Y + 0.35 * (vnoise(v_wp.xz * 0.7 + 5.0) - 0.5), tr = s_rk * (1.0 - s_sn) * (1.0 - smoothstep(0.75, 1.30, up_));
        alb *= mix(1.0, 0.50, tr); alb = mix(alb, vec3(0.045, 0.060, 0.018), 0.65 * tr * (1.0 - smoothstep(0.10, 0.55, up_)) * smoothstep(0.35, 0.65, vnoise(v_wp.xz * 1.3 + 21.0))); rough = mix(rough, 0.38, tr);
        pool = s_rk * smoothstep(0.86, 0.95, normalize(v_n).y) * smoothstep(0.60, 0.65, 0.6 * vnoise(v_wp.xz * 0.8 + 3.0) + 0.4 * vnoise(v_wp.xz * 2.3)) * (1.0 - smoothstep(1.5, 1.9, up_)) * (1.0 - FROZEN);
#ifdef SDF_MARCH
        if (sd.cen2.w > 0.5) pool *= 0.0;                       // (where there are real ones)
#endif
        alb = mix(alb, vec3(0.030, 0.050, 0.042), 0.80 * pool); rough = mix(rough, 0.06, pool); n = normalize(mix(n, vec3(0.0, 1.0, 0.0), pool)); puddle = pool;
    }
#ifdef SDF_MARCH
    const float wet_ = WET * (1.0 - smoothstep(0.0, 0.6, deep)) * smoothstep(-0.35, 0.05, v_n.y);      // (no rain under a roof of rock, nor on what hangs over: there grey patches of sky stood on the ceilings)
#else
    const float wet_ = WET;
#endif
    if (wet_ > 0.0) {                                            // wet: water fills the pores, so the ground is darker and shines; in the hollows of flat ground it stands
        float hollow = 0.62 * vnoise(v_wp.xz * 0.23 + 3.0) + 0.38 * vnoise(v_wp.xz * 0.9), dry_ = s_sn;
        { float bare_ = max(1.0 - w_grass, smoothstep(1.03, 1.14, rg)), lo_ = 0.86 - (0.24 + 0.13 * bare_) * wet_; hollow = mix(hollow, 0.45 * hollow + 0.33 * vnoise(v_wp.xz * 0.62 + 40.0) + 0.22 * vnoise(v_wp.xz * 2.1 + 7.0), bare_ * 0.7);      // (on trodden ground, in ruts and yards, more of them and smaller; as it dries they shrink from their edge)
        puddle = max(puddle, smoothstep(lo_, lo_ + 0.05 + 0.07 * bare_, hollow) * smoothstep(0.045 + 0.05 * bare_, 0.012 + 0.02 * bare_, slope_g) * (1.0 - dry_) * (0.4 + 0.6 * bare_) * smoothstep(0.35, 0.75, wet_) * (1.0 - max(erg, ergo * smoothstep(1.7, 2.4, m.r / max(m.b, 1e-3))))); }      // (sand drinks it: none on the dunes, only on the clay of the pan)
        alb *= mix(1.0, mix(0.72, 0.52, max(w_sand, 1.0 - s_gr)), wet_ * (1.0 - dry_)); alb = mix(alb, alb * vec3(0.55, 0.52, 0.48), puddle);
        rough = mix(rough, 0.42, wet_ * 0.75 * (1.0 - dry_)); rough = mix(rough, 0.08, puddle);
        n = normalize(mix(n, vec3(0.0, 1.0, 0.0), puddle));
#ifndef FAR_GROUND
        if (puddle > 0.0 && l.sun_dir.w > 0.0) n = normalize(n + vec3(rain_rings(v_wp.xz, l.sun_rgb.w, l.sun_dir.w), 0.0).xzy * 0.35 * puddle * smoothstep(0.10, 0.02, fp));
#endif
    }
#ifndef SDF_MARCH
    for (int i = 0; i < 4; i++) if (l.mouth[i].w > 0.0) { vec3 e = (v_wp - l.mouth[i].xyz) / (l.mouth[i].w * vec3(1.5, 1.0, 1.5)); if (dot(e, e) > 2.3) continue; float q = length(e) + 0.55 * (vnoise(v_wp.xz * 0.9 + v_wp.y * 0.7) - 0.5) + 0.25 * (vnoise(v_wp.zx * 2.6 - v_wp.y * 1.9) - 0.5); alb *= mix(0.10, 1.0, smoothstep(0.45, 1.10, q)); }      // (past the near rock there is no cave to look into: its mouth is a dark place)
#endif
    if (AUTUMN > 0.0) alb = mix(alb, dot(alb, vec3(0.3, 0.5, 0.2)) * vec3(1.55, 1.05, 0.42), AUTUMN * w_grass * 0.55);
    if (l.counts.z == 6) { o_col = vec4(n * 0.5 + 0.5, 1.0); return; }                       // debug view: the normal after the bump
    if (l.counts.z == 1) { o_col = vec4(pow(clamp(alb, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); return; }      // debug view: the albedo alone
    if (l.counts.z == 2) alb = vec3(0.25);                                                                  // debug view: the lighting alone (white albedo)

    vec3 V = normalize(v_view), L = -l.sun_dir.xyz, H = normalize(V + L);
    float ndl = max(dot(n, L), 0.0), ndv = max(dot(n, V), 1e-3), ndh = max(dot(n, H), 0.0), vdh = max(dot(V, H), 0.0);
    if (l.counts.z == 8) { o_col = vec4(vec3(ndl), 1.0); return; }                            // debug view: n.l
    float a = rough * rough, a2 = a * a;
    float dd = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / (3.14159265 * dd * dd);                                      // GGX
    float k = a * 0.5;
    float G = (ndl / (ndl * (1.0 - k) + k)) * (ndv / (ndv * (1.0 - k) + k));    // Smith-Schlick
    // the ground between blades of grass: they take most of the sun, more the lower it stands over the slope, and half of the sky. (Where grass grows: the same rules as in grass.comp)
    float turf = 0.0;
    if (vt.lv[0].w > 0.0) {
        float gr = smoothstep(0.05, 0.22, (m.g - max(m.r, m.b)) / (m.g + 0.02)), ym = max(m.r, m.g), dry2 = smoothstep(0.30, 0.48, (ym - m.b) / (ym + 0.02)) * smoothstep(0.03, 0.08, dot(m.rgb, vec3(0.3, 0.5, 0.2))) * smoothstep(3.0, 8.0, y);
        turf = max(gr, dry2) * smoothstep(0.68, 0.84, normalize(v_n).y) * (1.0 - 0.80 * smoothstep(1.18, 1.42, m.r / max(m.g, 1e-3))) * (1.0 - rock) * (1.0 - s_sn) * (1.0 - smoothstep(0.35 * vt.lv[0].w, 0.85 * vt.lv[0].w, length(v_view)));
        if (max(gr, dry2) < 0.55) turf *= 0.35;
        sh *= exp(-turf * (0.42 / (max(dot(normalize(v_n), L), 0.0) + 0.05) - 0.18)); skyv *= 1.0 - 0.55 * turf;
    }
    vec3 F0 = vec3(0.04);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - vdh, 5.0);
    vec3 spec = D * G * F / max(4.0 * ndl * ndv, 1e-3);
    vec3 direct = (alb / 3.14159265 * (1.0 - F) + spec) * l.sun_rgb.rgb * ndl * 3.14159265 * sh;

    // the model on the ground: its bounds stand in for it. The sun's shadow is a ray against the box (soft where it only grazes a corner), and the sky is
    // blocked a little near it, which grounds it. (A hollow model's shadow is the whole box's: close enough from a distance.)
    float occ = 1.0;
    vec3 bleed = vec3(0.0);
    if (vt.lv[6].w > 0.5) {
        vec3 o = v_wp + n * 0.05, inv = 1.0 / (L + vec3(1e-5));
        vec3 t0 = (vt.lv[6].xyz - o) * inv, t1 = (vt.lv[7].xyz - o) * inv;
        vec3 ta = min(t0, t1), tb = max(t0, t1);
        float tn = max(max(ta.x, ta.y), ta.z), tf = min(min(tb.x, tb.y), tb.z);
        float hit = tf > 0.0 ? smoothstep(0.0, 1.2, tf - max(tn, 0.0)) : 0.0;
        if (vt.lv[5].w < 1.5) direct *= 1.0 - hit;                     // (once the model's real shadow is in the ground's material the box stands in no more)
        float d = length(max(max(vt.lv[6].xyz - v_wp, v_wp - vt.lv[7].xyz), 0.0));
        occ = 1.0 - 0.5 * exp(-d / 3.0);
        // colour bleeding: the model's walls light the ground beside it with their own colour (west half's colour on its west side, east half's on the east)
        float pe = vt.lv[6].w - 1.0, pw = vt.lv[7].w;
        vec3 te = vec3(mod(pe, 64.0), mod(floor(pe / 64.0), 64.0), floor(pe / 4096.0)) / 63.0;
        vec3 tw = vec3(mod(pw, 64.0), mod(floor(pw / 64.0), 64.0), floor(pw / 4096.0)) / 63.0;
        vec2 ctr = 0.5 * (vt.lv[6].xz + vt.lv[7].xz), half_ext = 0.5 * (vt.lv[7].xz - vt.lv[6].xz);
        vec3 tint = mix(tw, te, smoothstep(-1.0, 1.0, (v_wp.x - ctr.x) / max(half_ext.x, 1.0)));
        bleed = tint * l.sun_rgb.rgb * 0.3 * exp(-d / 9.0) * (0.5 + 0.5 * n.y);
    }
    vec3 hemi = sh_irr(n);
    vec4 pr = v_pr;                                             // the room's light stays in the room (by the vertex it reached metres past the walls: a glow along their foot at night)
    pr.w *= smoothstep(0.3, 0.7, min(min(v_wp.x - vt.lv[6].x, vt.lv[7].x - v_wp.x), min(v_wp.z - vt.lv[6].z, vt.lv[7].z - v_wp.z)));
    hemi = mix(hemi, pr.rgb, pr.w);                                         // inside the probe volume (and its margin) the room's own light replaces the hemisphere
    bleed *= 1.0 - 0.7 * pr.w;                                                // (the probes carry the walls' colour there already)
    skyv = mix(skyv, 1.0, pr.w);                                               // (inside the probe volume the probes know better)
    float open_ = bare_ ? 1.0 : leaf_open(v_wp + n * 0.8, n, canopy_sky(s_can, v_wp, l.can0, l.can1));
#ifdef SDF_MARCH
    open_ = mix(open_, 1.0, shaft_);
#endif
    skyv *= mix(0.27 + 0.20 * BARE, 1.0, open_);                                               // (under a crown there is less sky too, and what comes through is green)
    hemi *= mix(through(vec3(0.95, 1.0, 0.62)), vec3(1.0), open_);
    skyv *= hol;
    vec3 amb = alb * (hemi * occ * skyv + bleed + (bare_ ? vec3(0.0) : leaf_glow(v_wp + n * 0.8)) * l.sun_rgb.rgb * (occ * mix(s1, s0, wf) * v_cs) + through(vec3(0.85, 1.0, 0.45)) * l.sun_rgb.rgb * (0.018 * l.sun_dir.y * l.sun_dir.y * mix(s1, s0, wf) * v_cs * (1.0 - shade) * (1.0 - open_)));
#ifdef SDF_MARCH
    if (!CAVE_) amb += alb * vec3(0.22, 0.21, 0.195) * l.sun_rgb.rgb * (0.55 * max(-l.sun_dir.y, 0.0) * (1.0 - sun) * (1.0 - 0.7 * skyv) * v_cs * (1.0 - smoothstep(3.0, 8.0, top_ - v_wp.y)));      // (the sunny rock across a gully shines into its shade: it was a black hole by day)
#endif
    vec3 Fr = F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - ndv, 5.0);
    amb += Fr * sh_irr(reflect(-V, n)) * (1.0 - rough) * 0.5 * skyv;                   // the sky's specular, as blurred as the harmonics are (a prefiltered sky cube would sharpen it)
    if (wet_ > 0.0 || puddle > 0.0) { vec3 Rw = reflect(-V, n); Rw.y = abs(Rw.y); float Fw = 0.02 + 0.98 * pow(1.0 - ndv, 5.0); Fw = mix(Fw, min(Fw, 0.30), max(pool, 1.0 - puddle));      // (wet stone is rough: no white rim round every rock)
        amb = mix(amb, amb * (1.0 - Fw) + mix(sky_to(Rw), vec3(l.sh[3].w, l.sh[4].w, l.sh[5].w), l.sh[2].w) * Fw * skyv, max(puddle, 0.22 * wet_ * (1.0 - s_sn))); }      // (the sky, or the clouds that cover it, in the water)

    vec3 col = direct + amb + 
#ifdef SDF_MARCH
        (DBG == 5 ? vec3(0.0) : lamps(v_wp, n, alb));
#else
        lamps(v_wp, n, alb);
#endif
#ifdef SDF_MARCH
    if (deep > 0.0) for (int i = 0; i < l.counts.x && i < 16; i++) { vec3 d = l.lp[i].xyz - v_wp; float r2 = dot(d, d); if (r2 < 200.0) col += alb * l.lc[i].rgb * deep * hol_ * 0.34 / (3.0 + r2) * (1.0 - r2 / 200.0); }      // (in a gallery a fire's light comes back from the walls)
#endif
#ifdef SDF_MARCH
    if (wl > 0.0) {                                             // still water, clear and dark: the bed fades within a few metres, the roof and the fires stand in it upside down
        vec3 wp = ro + rd * wl, wn = vec3(vnoise(wp.xz * 1.9) - vnoise(wp.xz * 1.9 + vec2(0.35, 0.0)), 34.0, vnoise(wp.xz * 1.9 + 7.0) - vnoise(wp.xz * 1.9 + vec2(7.0, 7.35))), wr, rc = vec3(0.0); float ring_ = 0.0; for (int i = 0; i < 6; i++) if (sd.jump[i].w > 0.0) { vec2 e_ = wp.xz - sd.jump[i].xy; float d_ = length(e_) + 0.02, a_ = sd.jump[i].z, q_ = d_ - 1.5 * a_; if (abs(q_) < 1.6) { ring_ = 1.0; wn.xz += e_ / d_ * (sd.jump[i].w * 24.0 * exp(-0.28 * a_ - q_ * q_ * 2.2) / (1.0 + 0.12 * d_) * sin(q_ * 10.0)); } }      // (who jumped in, or wades)
        wn = normalize(wn); wr = reflect(rd, wn); wr.y = abs(wr.y);
        float s_ = 0.15, w_ = t - wl; bool got = false;
        bool rp_ = !CAVE_; for (int i = 0; i < (rp_ ? 12 : 40) && s_ < 45.0; i++) { float d = field(wp + wr * s_).x; if (d < 0.03 + 0.004 * s_) { got = true; break; } s_ += clamp(d * 0.95, 0.06, 6.0); }
        if (got) {
            vec3 rp = wp + wr * s_; vec2 E_ = vec2(0.5, -0.5); vec3 rn = normalize(E_.xyy * field(rp + E_.xyy).x + E_.yyx * field(rp + E_.yyx).x + E_.yxy * field(rp + E_.yxy).x + E_.xxx * field(rp + E_.xxx).x);
            vec3 ra = mix(vec3(0.150, 0.132, 0.112), vec3(0.265, 0.215, 0.155), smoothstep(0.3, 0.7, 0.5 * vnoise(vec2(rp.y * 1.1 + 1.6 * vnoise(rp.xz * 0.21), 7.0)) + 0.5 * vnoise(vec2(rp.y * 3.7 + 2.0 * vnoise(rp.xz * 0.35 + 9.0), 19.0))));
            rc = lamps(rp + rn * 0.1, rn, ra) + ra * sh_irr(rn) * 0.05;
            for (int i = 0; i < l.counts.x && i < 16; i++) { vec3 d = l.lp[i].xyz - rp; float r2 = dot(d, d); if (r2 < 200.0) rc += ra * l.lc[i].rgb * 0.25 / (3.0 + r2) * (1.0 - r2 / 200.0); }
        }
        for (int i = 0; i < l.counts.x && i < 16; i++) { vec3 d = l.lp[i].xyz - wp; float L_ = length(d); rc += l.lc[i].rgb * 9.0 * exp(-(1.0 - dot(d / L_, wr)) * L_ * L_ * 9.0) / (1.0 + 0.02 * L_ * L_); }      // (the flames themselves)
        float F_ = 0.02 + 0.98 * pow(1.0 - clamp(-rd.y, 0.0, 1.0), 5.0);
        bool cen_ = sd.cen2.z > 0.5 && distance(wp.xz, sd.cen.xy) < sd.cen2.y + 6.0; if (!got) rc = cen_ || rp_ ? sky_to(wr) : vec3(0.0);
        vec3 dim = cen_ ? vec3(0.42, 0.095, 0.070) : rp_ ? vec3(0.70, 0.24, 0.20) : vec3(0.62, 0.30, 0.26), own = cen_ ? (1.0 - exp(-w_ * 0.16)) * vec3(0.0012, 0.0100, 0.0130) * l.sun_rgb.rgb * (0.15 + max(-l.sun_dir.y, 0.0)) : vec3(0.0004, 0.0012, 0.0013);
        if (cen_) {      // the net of light that the ripples gather hangs in the first metres of the water: bright where the sun comes in, and hardly there in the shade round it
            vec2 q_ = wp.xz + rd.xz / max(-rd.y, 0.15) * min(w_, 1.3) * 0.75; float s2_ = cen_sun(cen_at(wp)), net2_ = ripple(q_ * 0.95) + 0.6 * ripple(q_.yx * 1.9 + 5.0); own += vec3(0.010, 0.080, 0.088) * l.sun_rgb.rgb * net2_ * (0.05 + 0.95 * s2_) * smoothstep(0.12, 0.4, -l.sun_dir.y) * smoothstep(0.3, 1.5, w_) * (1.0 - smoothstep(25.0, 60.0, wl)); }
        ring_ = clamp(dot(wn.xz, normalize(rd.xz + 1e-4)) * 4.0, -0.8, 1.6) * step(0.001, ring_);      // (a ring gathers and spreads what is seen of the bed)
        col = mix(col * exp(-w_ * dim) * (1.0 + ring_) + own, rc, F_);
    }
#endif
#ifdef SDF_MARCH
    if (!(dot(col, vec3(1.0)) >= 0.0 && dot(col, vec3(1.0)) < 1e6)) col = 0.15 * sh_irr(vec3(0.0, 1.0, 0.0));
    if (sd.cen2.z > 0.5) { col += alb * net_ * l.sun_rgb.rgb * 0.05; col += cen_air(ro, rd, t, wl, fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + 0.618 * sd.cam.w)); }
#endif
    col *= l.sh[1].w;                                           // the eye adaptation (src/gpu.c r__adapt): 1 outdoors, more in the dark
    // the fog fades to the sky itself (the colour the frame is cleared to: src/gpu.c): the far terrain meets the sky with no seam
    vec3 SKY = air_haze(sky_to(normalize(vec3(-v_view.x, 0.0, -v_view.z) + vec3(1e-6))), l.ambient_rgb.rgb, l.air1) * l.sh[1].w;      // (the haze is the sky at the horizon in this direction: far terrain meets the sky with no seam)
    vec3 fog_t = pow(vec3(1.0 - v_fog), vec3(1.0 - 0.45 * l.sky_g.z, 1.0, 1.0 + 0.9 * l.sky_g.z));      // the transmittance per channel: blue goes first (the look's haze_tint), so near haze is blue and far haze pale
    o_col = vec4(hdr_enc(mix(SKY, col, fog_t)), 1.0);              // (light, exposed: the film curve comes last, in grade.frag)
    // no albedo for the TAA to divide by, as for the leaves: it blends the light over the frames and takes the albedo from this one alone, so whatever is finer than a pixel in the ground's colour (old leaves, gravel) flickered
    // (its blue says that it is ground: what looks through the water takes the mesh for nothing, and the near rock only where it stands clear of the bed, under.frag. The water knows its bed better)
#ifdef SDF_MARCH
    o_alb = vec4(1.0, 1.0, 245.0 / 255.0, 1.0);
#else
    o_alb = vec4(1.0, 1.0, 250.0 / 255.0, 1.0);
#endif
}
