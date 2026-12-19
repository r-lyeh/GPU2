// screen.glsl: the pictures that a frame is drawn into can be larger than what is drawn: then only their upper left corner is in use, and the size can change by a pixel from frame to frame without new pictures (r__ensure_target in
// src/gpu.c). uv: 0..1 over what is drawn, n: its size in pixels. What lies beyond the edge is the edge's own pixel, as at the edge of a picture
vec2 scr_uv(vec2 uv, vec2 n, ivec2 ts) { return clamp(uv * n, vec2(0.5), n - 0.5) / vec2(ts); }
vec2 scr_uv4(vec2 uv, vec2 n, ivec2 ts) { return clamp(uv * n, vec2(1.0), n - 1.0) / vec2(ts); }      // (for textureGather, at the corner between four pixels)
#define SCR(s, uv, n) texture(s, scr_uv(uv, n, textureSize(s, 0)))
#define SCR0(s, uv, n) textureLod(s, scr_uv(uv, n, textureSize(s, 0)), 0.0)
#define SCR4(s, uv, n, c) textureGather(s, scr_uv4(uv, n, textureSize(s, 0)), c)
