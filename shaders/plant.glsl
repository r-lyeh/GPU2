// plant.glsl: the ground under a plant and the land's shadow on it (plant.comp once for a plant, tree_vs.glsl at each vertex where that will not do). Needs the block v and the textures
vec4 lod_at(sampler2DArray s, vec2 xz) {
    for (int i = 0; i < 6; i++) {
        vec2 uv = (xz - v.lv[i].xy) * v.lv[i].z + 0.5;
        if (max(abs(uv.x - 0.5), abs(uv.y - 0.5)) < 0.4 || i == 5) return textureLod(s, vec3(uv, float(i)), 0.0);
    }
    return vec4(0.2, 0.3, 0.1, 1.0);
}
float height(vec2 xz) { return v.hp.x + v.hp.y * textureLod(s_hm, (xz + 0.5 * v.hp.z) / v.hp.z, 0.0).r; }
// the near ground is rock with ledges (src/ground.c), not the mesh: how high it is over that at a place (x), how much of it is bare rock (y)
vec2 ledge(vec2 xz) {
    if (v.ring_dt.z < 4.0) return vec2(0.0);
    float d = length(xz - v.cam.xz), R = max(v.outer.y, v.ring_dt.z), w = 1.0 - smoothstep(0.70 * R, 0.97 * R, d);
    if (w <= 0.0) return vec2(0.0);
    vec4 b = d < 0.90 * v.ring_dt.z || v.outer.y <= 0.0 ? textureLod(s_base, xz * v.ring_dt.y, 0.0) : textureLod(s_base2, xz * v.outer.x, 0.0);      // (past the finest grid the next one: the range slider)
    float h0 = height(xz), sh = b.a > 2.0 ? b.a / 64.0 : 0.0, tol = 0.35 + 0.4 * (abs(height(xz + vec2(1.0, 0.0)) - h0) + abs(height(xz + vec2(0.0, 1.0)) - h0));      // (over a gallery a column stands sh lower: src/ground.c)
    return abs(b.x + b.y + sh - h0) > tol ? vec2(0.0) : vec2(clamp(b.b, -1.0, 3.5), sh > 0.0 ? 0.0 : b.a) * w;      // (a tile that still holds another place: a cow in the meadow rose as high as that one's cliff)
}
// the ground as its mesh has it near the camera: flat triangles with corners 2 m apart (terrain.vert), not the curve that the texture's filter makes of them: in a hollow that lies lower, and what stood on it was buried
float mesh_h(vec2 xz) {
    vec2 q = xz * 0.5, c = floor(q) * 2.0, f = fract(q); float a = height(c), b = height(c + vec2(2.0, 0.0)), d = height(c + vec2(0.0, 2.0)), e = height(c + 2.0);
    return f.x + f.y < 1.0 ? a + (b - a) * f.x + (d - a) * f.y : e + (d - e) * (1.0 - f.x) + (b - e) * (1.0 - f.y);
}
// the land's shadow on a point above the ground: the ground knows only its own, but where the sun's ray through the point comes down it is the same ray (a crown stands in the sun while its foot is in a mountain's shadow)
float land_sun(vec3 P, float ground, float foot) {
    vec3 L = -normalize(v.sunv.xyz);
    if (L.y < 0.03) return foot;
    vec2 k = L.xz / L.y;
    float h = max(P.y - ground, 0.0), m = 80.0 / max(length(k), 0.01);      // (looked for no further than 80 m away)
    h = clamp(P.y - height(P.xz - k * min(h, m)), 0.0, m);
    float a = lod_at(s_vt, P.xz - k * h).a;
    h = clamp(P.y - height(P.xz - k * h), 0.0, m);
    return min(a, lod_at(s_vt, P.xz - k * h).a);        // (on a slope steeper than the sun is high the search does not settle: a thing is in the sun only when both looks say so)
}
// of one tree's mesh more trees: x: how wide this one is, y: -1: it is its mirror image. By where it stands, so its shadow (treeshadow.vert) knows as well
vec2 vary(vec2 at) { float h = fract(dot(at, vec2(3.2713, 1.8791))); return vec2(0.86 + 0.30 * h, fract(h * 17.0) < 0.5 ? -1.0 : 1.0); }
