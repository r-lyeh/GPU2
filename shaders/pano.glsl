// pano.glsl: the round picture of what stands far off, for the water's mirror: every direction from a little below the horizon to 66 degrees up, seen from one place. src/pano.c keeps it: whatever the camera has seen is put
// into it, so that the lake still mirrors the mountain when one looks down at it. rgb: its light, a: how far away it is (m; 6e4: the sky, 0: never seen)
const float PN_LO = -0.07, PN_HI = 1.15;
vec2 pn_uv(vec3 d) { return vec2(atan(d.x, d.z) / 6.2831853 + 0.5, (asin(clamp(d.y, -1.0, 1.0)) - PN_LO) / (PN_HI - PN_LO)); }
vec3 pn_dir(vec2 uv) { float a = (uv.x - 0.5) * 6.2831853, e = PN_LO + uv.y * (PN_HI - PN_LO); return vec3(sin(a) * cos(e), sin(e), cos(a) * cos(e)); }
// what is seen from p in the direction d, in a picture that was made from O. a: how far from O (0: not known)
vec4 pn_look(sampler2D s, vec3 p, vec3 d, vec3 O) {
    const vec2 N = vec2(textureSize(s, 0)); vec3 m = p - O, q = d; float far = 0.0, b = dot(m, d), c = dot(m, m); vec2 uv = vec2(0.0);
    for (int i = 0; i < 4; i++) {                       // (the picture is right for its own place only: from another one, a thing at that distance stands in another direction)
        uv = pn_uv(q); if (uv.y < 0.0 || uv.y >= 1.0) return vec4(0.0);
        far = texelFetch(s, ivec2(uv * N) % ivec2(N), 0).a; if (far <= 0.0) return vec4(0.0);
        if (far > 5e4) { q = d; uv = pn_uv(d); break; }
        float r = b * b - c + far * far; if (r <= 0.0) return vec4(0.0);
        q = (m + d * (sqrt(r) - b)) / far;
    }
    if (far < 5e4) uv = pn_uv(q);
    uv.y = clamp(uv.y, 0.5 / N.y, 1.0 - 0.5 / N.y); vec4 g = textureGather(s, uv, 3);
    vec3 col = min(min(g.x, g.y), min(g.z, g.w)) > 0.0 ? textureLod(s, uv, 0.0).rgb : texelFetch(s, ivec2(uv * N) % ivec2(N), 0).rgb;
    return vec4(col, far);
}
