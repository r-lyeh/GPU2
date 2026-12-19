// shaft.glsl: the air of the woods: what shaft.comp works out and taa.frag looks up share
#define SHAFT_Z 20.0
#define SHAFT_POW 1.6
// the air under the trees: damp and full of dust, it shows the sun where it comes through the crowns (shafts) and stays dark where it does not. A short walk from the eye through the canopy map.
// What it adds is light alone: the haze of the open land is in the shaders already
uint whash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float wh01(uint x) { return float(whash(x) & 0xffffffu) / 16777216.0; }
uint wih(ivec2 c, uint salt) { return whash(uint(c.x) * 0x9E3779B1u ^ whash(uint(c.y) + salt * 0x85ebca6bu)); }
float wnoise(vec2 p, uint s) { p += float(s) * 17.0; vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f); vec4 q = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 0.0)); return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y); }
float wood_at(vec2 p) { vec2 q = p / 8.0 + 256.0 - 0.5, i = floor(q), f = q - i; vec4 g = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 2.0)); return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y); }      // 0.7 * wnoise(p * 0.0065, 7) + 0.3 * wnoise(p * 0.021, 17), as fl_wood in src/flora.c has it
bool g_air = false;                                     // the ray crosses air that glows (the woods', the mist): known by where it goes, not by how much this frame's few steps found
float in_wood(vec2 p) { return smoothstep(0.49, 0.57, wood_at(p)); }      // (fl_wood in src/flora.c)
// (the model stands in a clearing that src/flora.c keeps free of trees: the woods' noise alone does not know it)
float wood_air(vec2 p) { vec2 q = max(t.mlo.xz - 22.0 - p, p - t.mhi.xz - vec2(22.0, 30.0)); return in_wood(p) * (t.mlo.w > 0.5 ? smoothstep(0.0, 12.0, max(q.x, q.y)) : 1.0); }
float damp_at(vec2 p) { vec2 q = p / 8.0 + 256.0 - 0.5, i = floor(q), f = q - i; if (any(lessThan(i, vec2(1.0))) || any(greaterThan(i, vec2(509.0)))) return 0.0; vec4 g = textureGather(s_rnd, vec3((i + 1.0) / 512.0, 11.0)); return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y); }      // how near a lake or a brook is (sh_damp in src/shore.c)
float outside(vec2 p) { vec2 q = max(t.mlo.xz - p, p - t.mhi.xz); return t.mlo.w > 0.5 ? smoothstep(1.0, 9.0, max(q.x, q.y)) : 1.0; }
