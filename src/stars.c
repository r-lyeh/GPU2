// stars.c: the real stars, only when they are asked for (r_night.real, `--real-stars`, the ticket command `stars 1`). The sky of night.glsl is invented, as our world is; this is for those who want the one outside.
// assets/stars.bin (see assets/stars.txt: Bright Star Catalogue) goes into a small picture: each face of a cube in ST_N x ST_N cells, in each cell its brightest star. A pixel then looks at one cell, as it does for the invented ones.
#define ST_N 64
static void st__from_1450(float v[3]) {        // precession, 1450 to 2000: the Milky Way is drawn where it is in 2000
    const float k = 5.5f * 0.01745329f, a = 0.6406161f * k, b = 0.5567530f * k; float c = cosf(a), s = sinf(a), x = c * v[0] - s * v[1], y = s * v[0] + c * v[1], z = v[2]; c = cosf(b); s = sinf(b);      // (the angles over a century, in degrees)
    const float X = c * x - s * z, Z = s * x + c * z; c = cosf(a); s = sinf(a); v[0] = c * X - s * y; v[1] = s * X + c * y; v[2] = Z;
}
static bool st_load(R *r) {
    size_t size = 0; uint8_t *d = (uint8_t *)SDL_LoadFile("assets/stars.bin", &size); if (!d) { SDL_Log("gpu2: no assets/stars.bin: the stars stay invented"); return false; }
    enum { W = ST_N * 6 }; float (*px)[4] = (float (*)[4])SDL_calloc(W * ST_N, sizeof *px); int n = 0, seen = 0; if (!px) { SDL_free(d); return false; }
    for (size_t i = 0; i + 8 <= size; i += 8) {      // (the brightest first)
        uint16_t q[4]; memcpy(q, d + i, 8); const float bv = (float)q[3] / 65535.0f * 5.0f - 0.5f; if (bv > 2.25f) continue;      // (a planet: it wanders, and stood there on one night only)
        const float ra = (float)q[0] / 65535.0f * 6.2831853f, de = ((float)q[1] / 65535.0f - 0.5f) * 3.1415927f; float v[3] = { cosf(de) * cosf(ra), cosf(de) * sinf(ra), sinf(de) }; st__from_1450(v); n++;
        const float ax = fabsf(v[0]), ay = fabsf(v[1]), az = fabsf(v[2]); const int f = ax > ay && ax > az ? 0 : ay > az ? 1 : 2; const float m = v[f], u0 = (f == 0 ? v[1] : f == 1 ? v[2] : v[0]) / fabsf(m), u1 = (f == 0 ? v[2] : f == 1 ? v[0] : v[1]) / fabsf(m);      // (the same faces as night.glsl's star_layer)
        const float gx = (u0 * 0.5f + 0.5f) * ST_N, gy = (u1 * 0.5f + 0.5f) * ST_N; const int cx = SDL_clamp((int)gx, 0, ST_N - 1), cy = SDL_clamp((int)gy, 0, ST_N - 1); float *o = px[cy * W + (f * 2 + (m > 0.0f)) * ST_N + cx]; if (o[2] > 0.0f) continue;
        o[0] = SDL_clamp(gx - (float)cx, 0.12f, 0.88f); o[1] = SDL_clamp(gy - (float)cy, 0.12f, 0.88f); o[2] = powf(10.0f, -0.4f * ((float)q[2] / 65535.0f * 12.0f - 5.0f)); o[3] = SDL_clamp((bv + 0.3f) / 2.0f, 0.0f, 1.0f); seen++;      // (kept a little off the cell's edge, or it would be cut there)
    }
    SDL_free(d); SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_2D; ti.format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.width = W; ti.height = ST_N; ti.layer_count_or_depth = 1; ti.num_levels = 1; ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = W * ST_N * 16; r->stars = SDL_CreateGPUTexture(r->dev, &ti); SDL_GPUTransferBuffer *tb = r->stars ? SDL_CreateGPUTransferBuffer(r->dev, &bi) : NULL; void *p = tb ? SDL_MapGPUTransferBuffer(r->dev, tb, false) : NULL;
    if (p) {
        memcpy(p, px, bi.size); SDL_UnmapGPUTransferBuffer(r->dev, tb); SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(r->dev); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); SDL_GPUTextureTransferInfo s; SDL_GPUTextureRegion g; SDL_zero(s); SDL_zero(g);
        s.transfer_buffer = tb; s.pixels_per_row = W; s.rows_per_layer = ST_N; g.texture = r->stars; g.w = W; g.h = ST_N; g.d = 1; SDL_UploadToGPUTexture(cp, &s, &g, false); SDL_EndGPUCopyPass(cp); SDL_SubmitGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(r->dev, tb); SDL_free(px); SDL_Log("gpu2: the real stars: %d, %d of them in the picture", n, seen); return p != NULL;
}
