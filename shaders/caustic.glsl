// caustic.glsl: the net of light on the bed, as rays that were followed through small waves (library/scene/caustics.c2, assets/caustics.bin): how much light falls at p (tiles), 1 on the mean.
// The film lies in the chance numbers' texture (s_rnd, from layer 3 on), nine frames to a layer, each with its first row and column once more at its end
float caustic_at(vec2 p, float fr) {
    float n = mod(fr, 72.0), c = mod(n, 9.0); vec2 x = fract(p) * 128.0 - 0.5; x += step(x, vec2(0.0)) * 128.0; vec2 i = min(floor(x), 127.0), f = x - i; vec4 q = textureGather(s_rnd, vec3((vec2(mod(c, 3.0), floor(c / 3.0)) * 129.0 + i + 1.0) / 512.0, 3.0 + floor(n / 9.0)));
    return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y) * (255.0 / 32.0);
}
float caustic(vec2 p, float t) {
    float a = t * 11.0, f = floor(a); vec2 q = p + 0.16 * vec2(sin(p.y * 1.37 + 1.0), sin(p.x * 1.71)) + 0.10 * sin(p.yx * 0.43 + 2.0);      // (pushed about a little: the square would be seen to repeat)
    return mix(caustic_at(q, f), caustic_at(q, f + 1.0), a - f);
}
