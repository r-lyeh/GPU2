// sprite.c: flat pictures that stand in the world (part of gpu.c): characters drawn from eight sides for a 2d game, say. r_sprite queues one for the next frame. It turns round its upright line to the eye, its shadow to
// the sun; it hides behind grass and walls. A test for game2: nothing here is made for thousands of them.
#define SP_MAX 2048
#define SP_IMAGES 256
typedef struct SpInst { float at[4], uv[4], tint[4], x[4], was[4]; } SpInst;
static struct { SDL_GPUGraphicsPipeline *pipe, *shade; SDL_GPUBuffer *vb; SDL_GPUTransferBuffer *tb; SDL_GPUTexture *img[SP_IMAGES]; int w[SP_IMAGES], h[SP_IMAGES], nimg, n, nlast, runs, run_img[SP_MAX], run_at[SP_MAX + 1]; bool bad; float plain; float last[SP_MAX][3]; int test, test_img; float test_run, test_at[4]; double test_t; SpInst q[SP_MAX]; int im[SP_MAX]; } sp_;

int r_sprite_image(R *r, int image, const uint8_t *px, int w, int h) {
    if (!px || w < 1 || h < 1 || image >= sp_.nimg) return -1; if (image < 0) { if (sp_.nimg >= SP_IMAGES) return -1; image = sp_.nimg; } SDL_GPUDevice *dev = r->dev;
    if (sp_.img[image] && (sp_.w[image] != w || sp_.h[image] != h)) { SDL_ReleaseGPUTexture(dev, sp_.img[image]); sp_.img[image] = NULL; }
    if (!sp_.img[image]) { SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB; ti.width = (Uint32)w; ti.height = (Uint32)h; ti.layer_count_or_depth = ti.num_levels = 1; sp_.img[image] = SDL_CreateGPUTexture(dev, &ti); }
    SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = (Uint32)(w * h * 4); SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(dev, &bi); void *m = tb && sp_.img[image] ? SDL_MapGPUTransferBuffer(dev, tb, false) : NULL;
    if (!m) { if (tb) SDL_ReleaseGPUTransferBuffer(dev, tb); return -1; } memcpy(m, px, bi.size); SDL_UnmapGPUTransferBuffer(dev, tb);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); SDL_GPUTextureTransferInfo s; SDL_GPUTextureRegion d; SDL_zero(s); SDL_zero(d);
    s.transfer_buffer = tb; s.pixels_per_row = (Uint32)w; s.rows_per_layer = (Uint32)h; d.texture = sp_.img[image]; d.w = (Uint32)w; d.h = (Uint32)h; d.d = 1; SDL_UploadToGPUTexture(cp, &s, &d, true); SDL_EndGPUCopyPass(cp); SDL_SubmitGPUCommandBuffer(cmd); SDL_ReleaseGPUTransferBuffer(dev, tb);
    sp_.w[image] = w; sp_.h[image] = h; if (image == sp_.nimg) sp_.nimg++; return image;
}
void r_sprite_plain(R *r, float k) { (void)r; sp_.plain = fminf(fmaxf(k, 0.0f), 1.0f) - 0.5f; }      // (kept as the way from its usual half)
void r_sprite(R *r, int image, const float at[3], float height, const float uv[4], const float tint[4]) {
    if (image < 0 || image >= sp_.nimg || sp_.n >= SP_MAX) return; SpInst *o = &sp_.q[sp_.n]; memcpy(o->at, at, 12); o->at[3] = height; memcpy(o->uv, uv, 16); for (int i = 0; i < 4; i++) o->tint[i] = tint ? tint[i] : 1.0f;
    o->x[0] = height * fabsf(uv[2] - uv[0]) * (float)sp_.w[image] / fmaxf(fabsf(uv[3] - uv[1]) * (float)sp_.h[image], 1e-3f); o->x[2] = o->x[3] = 0.0f;
    if (sp_.n && fabsf(o->at[0] - o[-1].at[0]) + fabsf(o->at[2] - o[-1].at[2]) < 0.01f) o->x[2] = o[-1].x[2] + 0.012f;      // (the head over the body: the later one is in front)
    static float was[SP_MAX][4]; float *c = was[sp_.n], roof = 1e9f; const float p[3] = { at[0], at[1], at[2] }; const bool near_ = c[3] > 0.0f && fabsf(c[0] - at[0]) + fabsf(c[1] - at[1]) + fabsf(c[2] - at[2]) < 0.7f; o->x[1] = near_ ? c[3] : 1.0f;      // (looked for again when it has gone a step: 0.1 ms each)
    if (r->flora && !near_) { wk_floor(r->flora, p, at[1] + 0.6f, at[1] + 1.8f, &roof); if (roof < at[1] + 14.0f) o->x[1] = 0.10f; memcpy(c, at, 12); c[3] = o->x[1]; }      // (under a roof: hardly any sky)
    sp_.im[sp_.n++] = image;
}
// the test: ticket `sprites N [RUN]`: little people of our own, 24 x 32, four steps each, round the place in front of the camera
static void sp_person(uint8_t *px, int W, int X, int step, uint32_t coat, uint32_t hair) {
    static const int L[4] = { 0, 2, 0, -2 }; for (int y = 0; y < 32; y++) for (int x = 0; x < 24; x++) { uint32_t c = 0; const int dx = x - 12, ly = y - 24, s = L[step], up = step & 1;
        if (y >= 3 - up + 1 && y < 13 && dx * dx + (y - 8) * (y - 8) < 27) c = y < 7 || (abs(dx) > 3 && y < 10) ? hair : 0xe8b890; if (y == 9 && (dx == -2 || dx == 1)) c = 0x302020;
        if (y >= 13 && y < 24 && abs(dx) < 4 + (y - 13) / 5) c = y == 20 ? 0x503018 : (dx < -2 ? coat - 0x101010 : coat); if (y >= 14 && y < 21 && (dx == -5 - (y > 17) || dx == 5 + (y > 17))) c = y > 18 ? 0xe8b890 : coat - 0x181818;
        if (ly >= 0 && ly < 8) { const int a = -2 + s * ly / 8, b = 2 - s * ly / 8; if (abs(dx - a) < 2) c = ly > 5 ? 0x382818 : 0x605040; if (abs(dx - b) < 2) c = ly > 5 ? 0x382818 : 0x706050; }
        uint8_t *o = px + (y * W + X + x) * 4; o[0] = (uint8_t)(c >> 16); o[1] = (uint8_t)(c >> 8); o[2] = (uint8_t)c; o[3] = c ? 255 : 0; }
}
void r_sprite_test(R *r, int n, float run) {
    if (n && !sp_.test_img) { static const uint32_t C[6][2] = { { 0xb03830, 0x503018 }, { 0x3868b0, 0xd0a040 }, { 0x488840, 0x302018 }, { 0xc0a050, 0x803818 }, { 0x805090, 0x181818 }, { 0xc8c0b0, 0x909090 } };
        static uint8_t px[32 * 6 * 96 * 4]; for (int k = 0; k < 6; k++) for (int s = 0; s < 4; s++) sp_person(px + k * 32 * 96 * 4, 96, s * 24, s, C[k][0], C[k][1]); sp_.test_img = r_sprite_image(r, -1, px, 96, 192) + 1; }
    sp_.test = n; sp_.test_run = run; sp_.test_at[3] = 0.0f; sp_.test_t = 0.0;
}
static void sp_play(R *r, const r_view *v) {
    if (!sp_.test || !sp_.test_img || !r->flora) return; const float *m = v->view_proj; float fx = m[3], fz = m[11]; const float l = fmaxf(sqrtf(fx * fx + fz * fz), 1e-3f); fx /= l; fz /= l;      // (the bottom row of the matrix: where the eye looks)
    if (sp_.test_at[3] < 0.5f) { sp_.test_at[0] = v->cam_pos[0]; sp_.test_at[1] = v->cam_pos[1]; sp_.test_at[2] = v->cam_pos[2]; sp_.test_at[3] = 1.0f; }
    static float dir[2]; if (sp_.test_t == 0.0) { dir[0] = fx; dir[1] = fz; } sp_.test_t += 1.0 / 60.0; const float t = (float)sp_.test_t; fx = dir[0]; fz = dir[1];
    for (int i = 0; i < sp_.test; i++) {
        const float a = (float)i * 2.39996f, d = 4.0f + 0.62f * (float)i / fmaxf(1.0f, (float)sp_.test / 24.0f), go = sp_.test_run > 0.0f ? fmodf(t * sp_.test_run + (float)i * 1.7f, 10.0f) - 5.0f : 0.0f, s = (sinf(a) * 0.42f * d) + go; float p[3] = { sp_.test_at[0] + fx * d - fz * s, sp_.test_at[1], sp_.test_at[2] + fz * d + fx * s }, roof = 1e9f;
        static float fl[SP_MAX][3]; float *g = fl[i & (SP_MAX - 1)]; if (sp_.test_t < 0.02 || fabsf(g[0] - p[0]) + fabsf(g[1] - p[2]) > 0.7f) { g[0] = p[0]; g[1] = p[2]; g[2] = wk_floor(r->flora, p, sp_.test_at[1] - 0.3f, sp_.test_at[1], &roof); } p[1] = fmaxf(geo_terrain_height(p[0], p[2]), g[2]); const int step = sp_.test_run > 0.0f ? (int)(t * 7.0f + (float)i) & 3 : 0, k = i % 6; float u0 = (float)step * 0.25f, u1 = u0 + 0.25f; const float uv[4] = { u0, (float)k / 6.0f, u1, (float)(k + 1) / 6.0f };
        r_sprite(r, sp_.test_img - 1, p, 1.75f, uv, NULL);
    }
}
static SDL_GPUGraphicsPipeline *sp_make(R *r, bool shade) {
    SDL_GPUGraphicsPipeline *p = NULL;
#if R_HAVE_SHADERS
    SDL_GPUDevice *dev = r->dev; SDL_GPUShader *vs = shade ? r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, spriteshadow_vert_spv, sizeof spriteshadow_vert_spv, spriteshadow_vert_msl, sizeof spriteshadow_vert_msl, 1, 0) : r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, sprite_vert_spv, sizeof sprite_vert_spv, sprite_vert_msl, sizeof sprite_vert_msl, 1, 0);
    SDL_GPUShader *fs = shade ? r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, spriteshadow_frag_spv, sizeof spriteshadow_frag_spv, spriteshadow_frag_msl, sizeof spriteshadow_frag_msl, 0, 1) : r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, sprite_frag_spv, sizeof sprite_frag_spv, sprite_frag_msl, sizeof sprite_frag_msl, 3, 3);
    if (vs && fs) {
        SDL_GPUColorTargetDescription ct[2]; SDL_zero(ct); ct[0].format = shade ? SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT : R_SCENE_FMT; ct[1].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        if (shade) { SDL_GPUColorTargetBlendState *b = &ct[0].blend_state; b->enable_blend = true; b->src_color_blendfactor = b->dst_color_blendfactor = b->src_alpha_blendfactor = b->dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE; b->color_blend_op = b->alpha_blend_op = SDL_GPU_BLENDOP_MAX; }
        const SDL_GPUVertexBufferDescription vb = { .slot = 0, .pitch = sizeof(SpInst), .input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE }; SDL_GPUVertexAttribute at[5]; for (Uint32 i = 0; i < 5; i++) at[i] = (SDL_GPUVertexAttribute){ i, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, i * 16 };
        SDL_GPUGraphicsPipelineCreateInfo pi; SDL_zero(pi); pi.vertex_shader = vs; pi.fragment_shader = fs; pi.vertex_input_state = (SDL_GPUVertexInputState){ &vb, 1, at, 5 }; pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST; pi.target_info.color_target_descriptions = ct; pi.target_info.num_color_targets = shade ? 1 : 2;
        if (!shade) { pi.depth_stencil_state.enable_depth_test = pi.depth_stencil_state.enable_depth_write = true; pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS; pi.target_info.has_depth_stencil_target = true; pi.target_info.depth_stencil_format = r->depth_fmt; }
        p = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }
    if (vs) SDL_ReleaseGPUShader(dev, vs); if (fs) SDL_ReleaseGPUShader(dev, fs);
#endif
    if (!p) SDL_Log("gpu2: no sprites: %s", SDL_GetError()); return p;
}
// before the passes: what was queued goes to the GPU, picture by picture. Returns a number that differs when any has moved (the map of the shade is drawn again then)
static void sp_send(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v) {
    sp_play(r, v); sp_.runs = 0; if (!sp_.n || sp_.bad) { sp_.n = sp_.nlast = 0; return; }
    if (!sp_.pipe) { sp_.pipe = sp_make(r, false); sp_.shade = sp_make(r, true); SDL_GPUBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX; bi.size = sizeof sp_.q; sp_.vb = SDL_CreateGPUBuffer(r->dev, &bi); SDL_GPUTransferBufferCreateInfo ti; SDL_zero(ti); ti.size = bi.size; sp_.tb = SDL_CreateGPUTransferBuffer(r->dev, &ti); sp_.bad = !sp_.pipe || !sp_.shade || !sp_.vb || !sp_.tb; if (sp_.bad) { sp_.n = 0; return; } }
    const int n = sp_.n; SpInst *o = (SpInst *)SDL_MapGPUTransferBuffer(r->dev, sp_.tb, true); if (!o) { sp_.n = 0; return; }
    for (int i = 0; i < n; i++) { SpInst *q = &sp_.q[i]; const float *w = sp_.last[i]; const bool same = i < sp_.nlast && fabsf(w[0] - q->at[0]) + fabsf(w[1] - q->at[1]) + fabsf(w[2] - q->at[2]) < 2.0f; memcpy(q->was, same ? w : q->at, 12); q->was[3] = 0.0f; }      // (known by its place in the queue: whoever sends them in the same order gets the right way they moved)
    int at = 0; for (int k = 0; k < sp_.nimg; k++) { const int a = at; for (int i = 0; i < n; i++) if (sp_.im[i] == k) o[at++] = sp_.q[i]; if (at > a) { sp_.run_img[sp_.runs] = k; sp_.run_at[sp_.runs++] = a; } } sp_.run_at[sp_.runs] = at;
    for (int i = 0; i < n; i++) memcpy(sp_.last[i], sp_.q[i].at, 12); sp_.nlast = n; SDL_UnmapGPUTransferBuffer(r->dev, sp_.tb);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); const SDL_GPUTransferBufferLocation s = { sp_.tb, 0 }; const SDL_GPUBufferRegion d = { sp_.vb, 0, (Uint32)n * sizeof(SpInst) }; SDL_UploadToGPUBuffer(cp, &s, &d, true); SDL_EndGPUCopyPass(cp); sp_.n = 0;
}
static float sp_key(void) { float k = (float)sp_.nlast * 0.37f; if (sp_.runs) for (int i = 0; i < sp_.nlast; i++) k = fmodf(k * 1.31f + sp_.q[i].at[0] * 7.1f + sp_.q[i].at[2] * 3.3f + sp_.q[i].uv[0] * 5.7f + sp_.q[i].uv[1] * 2.3f, 977.0f); return k; }
static void sp_runs(R *r, SDL_GPURenderPass *pass, SDL_GPUTextureSamplerBinding *b, Uint32 nb) {
    const SDL_GPUBufferBinding vb = { sp_.vb, 0 }; SDL_BindGPUVertexBuffers(pass, 0, &vb, 1); for (int k = 0; k < sp_.runs; k++) { b[0] = (SDL_GPUTextureSamplerBinding){ sp_.img[sp_.run_img[k]], r->smp_near }; SDL_BindGPUFragmentSamplers(pass, 0, b, nb); SDL_DrawGPUPrimitives(pass, 6, (Uint32)(sp_.run_at[k + 1] - sp_.run_at[k]), 0, (Uint32)sp_.run_at[k]); } }
static void sp_shade(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const Flora *f) {
    if (!sp_.runs) return; struct { float c0[4], c1[4], dir[4]; } u; memcpy(u.c0, f->can0, 16); memcpy(u.c1, f->can1, 16); u.dir[0] = 1.0f / (f->cm * 0.125f); u.dir[1] = u.dir[2] = u.dir[3] = 0.0f; SDL_GPUViewport vp = { (float)f->csz, 0.0f, (float)f->csz, (float)f->csz, 0.0f, 1.0f }; SDL_Rect sc = { f->csz, 0, f->csz, f->csz };
    SDL_BindGPUGraphicsPipeline(pass, sp_.shade); SDL_SetGPUViewport(pass, &vp); SDL_SetGPUScissor(pass, &sc); SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u); SDL_GPUTextureSamplerBinding b[1]; sp_runs(r, pass, b, 1);
}
static void sp_draw(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const r_view *v, const float *jvp, const void *lf, Uint32 lfn, const void *pl, Uint32 pln) {
    if (!sp_.runs) return; struct { float vp[16], cam[4], fog[4], cl[4], cl2[4], pvp[16], nvp[16]; } u; memcpy(u.vp, jvp, 64); memcpy(u.cam, v->cam_pos, 12); u.cam[3] = 1.0f / r->look.fog_distance; u.fog[0] = r->look.fog_falloff; u.fog[1] = u.fog[2] = u.fog[3] = 0.0f; memcpy(u.cl, r->cl, 16); memcpy(u.cl2, r->cl2, 16); memcpy(u.pvp, r->prev_vp, 64); memcpy(u.nvp, v->view_proj, 64);
    float eye[4] = { v->cam_pos[0], v->cam_pos[1], v->cam_pos[2], 0.5f + sp_.plain }; SDL_BindGPUGraphicsPipeline(pass, sp_.pipe); SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u); SDL_PushGPUFragmentUniformData(cmd, 0, lf, lfn); SDL_PushGPUFragmentUniformData(cmd, 1, pl, pln); SDL_PushGPUFragmentUniformData(cmd, 2, eye, sizeof eye);
    SDL_GPUTexture *c = fl__canopy_tex(r); SDL_GPUTextureSamplerBinding b[3] = { { 0 }, { c ? c : r->hm, r->smp_lin }, { r->pls, r->smp_sm } }; sp_runs(r, pass, b, 3);
}
static void sp_free(SDL_GPUDevice *dev) { for (int i = 0; i < sp_.nimg; i++) if (sp_.img[i]) SDL_ReleaseGPUTexture(dev, sp_.img[i]); if (sp_.pipe) SDL_ReleaseGPUGraphicsPipeline(dev, sp_.pipe); if (sp_.shade) SDL_ReleaseGPUGraphicsPipeline(dev, sp_.shade); if (sp_.vb) SDL_ReleaseGPUBuffer(dev, sp_.vb); if (sp_.tb) SDL_ReleaseGPUTransferBuffer(dev, sp_.tb); memset(&sp_, 0, sizeof sp_); }
