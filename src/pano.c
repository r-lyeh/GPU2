// pano.c: the round picture of what stands far off, for the water's mirror (part of gpu.c; shaders/pano.glsl says how it lies). A lake mirrors what stands above the picture: when one looks down at the water, last frame's picture
// has no mountain, and a rough walk over the height map drew one. So whatever a frame shows from 20 m on is kept here, all the way round, with its distance. It stands at one place; when the camera has gone two metres it is made anew
// there from itself. In a new light, a new season or another place it is thrown away
#define PN_W 1536
#define PN_H 384
typedef struct Pano { SDL_GPUTexture *t[2]; SDL_GPUGraphicsPipeline *pipe; bool bad, have; int cur; SDL_GPUSampler *smp; float at[3], sun[3], sky[4]; } Pano;
static Pano pn;
static void pn_free(R *r) { for (int i = 0; i < 2; i++) if (pn.t[i]) SDL_ReleaseGPUTexture(r->dev, pn.t[i]); if (pn.pipe) SDL_ReleaseGPUGraphicsPipeline(r->dev, pn.pipe); if (pn.smp) SDL_ReleaseGPUSampler(r->dev, pn.smp); memset(&pn, 0, sizeof pn); }
// which columns the last frame can fill: c0 .. c1 (c1 may be past the end: it goes round)
static bool pn_columns(const float vp[16], int *c0, int *c1) {
    mat4 q; memcpy(q.m, vp, sizeof q.m); q = m4_inverse(q); float mid = 0.0f, lo = 0.0f, hi = 0.0f, top = -1.0f; bool all = false;
    for (int i = -1; i < 9; i++) {
        const float x = i < 0 ? 0.0f : (float)(i % 3 - 1), y = i < 0 ? 0.0f : (float)(i / 3 - 1); float a[4], b[4]; for (int c = 0; c < 4; c++) { a[c] = q.m[c] * x + q.m[4 + c] * y + q.m[12 + c]; b[c] = a[c] + q.m[8 + c]; }      // (on the near plane, on the far one)
        float d[3], l = 0.0f; for (int c = 0; c < 3; c++) { d[c] = b[c] / b[3] - a[c] / a[3]; l += d[c] * d[c]; } l = sqrtf(l) + 1e-9f; const float e = d[1] / l, z = atan2f(d[0], d[2]); top = fmaxf(top, e); if (fabsf(e) > 0.80f) all = true;
        if (i < 0) mid = z; else { float w = z - mid; w -= 6.2831853f * floorf(w / 6.2831853f + 0.5f); lo = fminf(lo, w); hi = fmaxf(hi, w); }
    }
    if (top < -0.07f) return false;                             // (nothing but the ground)
    if (all || hi - lo > 3.6f) { *c0 = 0; *c1 = PN_W; return true; }
    int n0 = (int)floorf(((mid + lo) / 6.2831853f + 0.5f) * PN_W) - 3, n1 = (int)ceilf(((mid + hi) / 6.2831853f + 0.5f) * PN_W) + 3; while (n0 < 0) { n0 += PN_W; n1 += PN_W; } while (n0 >= PN_W) { n0 -= PN_W; n1 -= PN_W; } *c0 = n0; *c1 = n1; return true;
}
// a pass is not open. last: 1 / the exposure of the last frame. True: there is a round picture
static bool pn_step(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v, float last, bool seen) {
#if R_HAVE_SHADERS
    if (!pn.pipe && !pn.bad) {
        SDL_GPUShader *vs = r__shader(r->dev, SDL_GPU_SHADERSTAGE_VERTEX, taa_vert_spv, sizeof taa_vert_spv, taa_vert_msl, sizeof taa_vert_msl, 0, 0), *fs = r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, pano_frag_spv, sizeof pano_frag_spv, pano_frag_msl, sizeof pano_frag_msl, 1, 3);
        SDL_GPUColorTargetDescription ct; SDL_zero(ct); ct.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; SDL_GPUGraphicsPipelineCreateInfo pi; SDL_zero(pi); pi.vertex_shader = vs; pi.fragment_shader = fs; pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST; pi.target_info.color_target_descriptions = &ct; pi.target_info.num_color_targets = 1;
        if (vs && fs) pn.pipe = SDL_CreateGPUGraphicsPipeline(r->dev, &pi); if (vs) SDL_ReleaseGPUShader(r->dev, vs); if (fs) SDL_ReleaseGPUShader(r->dev, fs);
        SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_2D; ti.format = ct.format; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET; ti.width = PN_W; ti.height = PN_H; ti.layer_count_or_depth = 1; ti.num_levels = 1;
        for (int i = 0; i < 2; i++) pn.t[i] = SDL_CreateGPUTexture(r->dev, &ti); { SDL_GPUSamplerCreateInfo s; SDL_zero(s); s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR; s.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT; s.address_mode_v = s.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE; pn.smp = SDL_CreateGPUSampler(r->dev, &s); }
        pn.bad = !pn.pipe || !pn.smp || !pn.t[0] || !pn.t[1];
    }
    if (pn.bad || !pn.pipe) return false;
    const r_weather *w = &r->weather; const float sky[4] = { w->lying + w->bare, w->autumn + w->bloom, w->rain + w->fog, r->clouds.coverage }; const float *e = r->prev_eye;
    const float gone = pn.have ? sqrtf((e[0] - pn.at[0]) * (e[0] - pn.at[0]) + (e[1] - pn.at[1]) * (e[1] - pn.at[1]) + (e[2] - pn.at[2]) * (e[2] - pn.at[2])) : 0.0f; float turn = 0.0f, other = 0.0f;
    for (int c = 0; c < 3; c++) turn += pn.sun[c] * r->sky_sun[c]; turn /= sqrtf((pn.sun[0] * pn.sun[0] + pn.sun[1] * pn.sun[1] + pn.sun[2] * pn.sun[2]) * (r->sky_sun[0] * r->sky_sun[0] + r->sky_sun[1] * r->sky_sun[1] + r->sky_sun[2] * r->sky_sun[2])) + 1e-9f; for (int c = 0; c < 4; c++) other = fmaxf(other, fabsf(sky[c] - pn.sky[c]));
    bool clear = !pn.have || gone > 60.0f || turn < 0.990f || other > 0.30f; int c0 = 0, c1 = PN_W;
    if (clear && !seen) return pn.have = false;
    const bool move = !clear && gone > 2.0f; const bool see = seen && pn_columns(r->prev_vp, &c0, &c1); if (!clear && !move && !see) return true;
    struct { float pvp[16], at[4], old[4], n[4]; } u; memcpy(u.pvp, r->prev_vp, sizeof u.pvp); memcpy(u.old, pn.at, 12); u.old[3] = move ? 1.0f : 0.0f;
    if (clear) { memcpy(pn.sun, r->sky_sun, sizeof pn.sun); memcpy(pn.sky, sky, sizeof pn.sky); } if (clear || move) { memcpy(pn.at, e, sizeof pn.at); pn.cur ^= 1; }
    memcpy(u.at, pn.at, 12); u.at[3] = last; const bool sized = r->hist_w > 0 && r->hist_w <= r->tx_w && r->hist_h <= r->tx_h; u.n[0] = (float)(sized ? r->hist_w : r->rt_w); u.n[1] = (float)(sized ? r->hist_h : r->rt_h); u.n[2] = see ? 1.0f : 0.0f; u.n[3] = 0.0f;
    SDL_GPUColorTargetInfo t; SDL_zero(t); t.texture = pn.t[pn.cur]; t.load_op = clear ? SDL_GPU_LOADOP_CLEAR : move ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_LOAD; t.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *p = r__begin(r, cmd, 5, &t, 1, NULL); SDL_BindGPUGraphicsPipeline(p, pn.pipe); (void)v;
    const SDL_GPUTextureSamplerBinding sb[3] = { { r->hist[r->hist_cur], r->smp_lin }, { r->ill[r->hist_cur], r->smp_near }, { pn.t[pn.cur ^ 1], pn.smp } }; SDL_BindGPUFragmentSamplers(p, 0, sb, 3); SDL_PushGPUFragmentUniformData(cmd, 0, &u, sizeof u);
    if (move) { c0 = 0; c1 = PN_W; }
    if (c1 > c0) { const SDL_Rect a = { c0, 0, (c1 < PN_W ? c1 : PN_W) - c0, PN_H }, b = { 0, 0, c1 - PN_W < c0 ? c1 - PN_W : c0, PN_H }; SDL_SetGPUScissor(p, &a); SDL_DrawGPUPrimitives(p, 3, 1, 0, 0); if (b.w > 0) { SDL_SetGPUScissor(p, &b); SDL_DrawGPUPrimitives(p, 3, 1, 0, 0); } }
    SDL_EndGPURenderPass(p); return pn.have = true;
#else
    (void)r; (void)cmd; (void)v; (void)last; (void)seen; return false;
#endif
}
