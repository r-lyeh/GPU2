// small.c: everything small that moves (part of gpu.c): falling leaves, pollen, fireflies, butterflies, birds, rain, snow. shaders/small.vert says where each one is, from its number and the time.
// What there is depends on the hour and the weather (the world's state) and on r_life (what the game wants). How many are drawn, and down to which size in pixels, is the planner's dial `decor`.
typedef struct SmBlock { float vp[16], cam[4], rt[4], up[4], sun[4], sunc[4], amb[4], box[4], wind[4], hp[4], can0[4], can1[4], room[12][4]; } SmBlock;      // room: the rooms around the camera (sm_rooms), two rows each
static float sw_height(const R *r, float x, float z);      // src/sea.c
static void fr_draw(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const SmBlock *b, float decor, float sun_y);      // src/fire.c
enum { SM_LEAF, SM_POLLEN, SM_FIREFLY, SM_BUTTERFLY, SM_BIRD, SM_RAIN, SM_SNOW, SM_GNAT, SM_BAT, SM_DRAGONFLY, SM_DUCK, SM_KINDS };
static SDL_GPUGraphicsPipeline *sm_pipe_of(R *r, SDL_GPUShader *vs, SDL_GPUShader *fs) {
    SDL_GPUGraphicsPipeline *p = NULL;
    SDL_GPUColorTargetDescription ct[2]; SDL_zero(ct);
    ct[0].format = R_SCENE_FMT; ct[1].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    for (int i = 0; i < 2; i++) {                               // (the colours come multiplied by their alpha: one state for what covers and for what glows)
        SDL_GPUColorTargetBlendState *b = &ct[i].blend_state;
        b->enable_blend = true; b->color_blend_op = b->alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        b->src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE; b->dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b->src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO; b->dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    }
    SDL_GPUGraphicsPipelineCreateInfo pi; SDL_zero(pi);
    pi.vertex_shader = vs; pi.fragment_shader = fs; pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.depth_stencil_state.enable_depth_test = true; pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    pi.target_info.color_target_descriptions = ct; pi.target_info.num_color_targets = 2; pi.target_info.has_depth_stencil_target = true; pi.target_info.depth_stencil_format = r->depth_fmt;
    if (vs && fs) p = SDL_CreateGPUGraphicsPipeline(r->dev, &pi);
    if (vs) SDL_ReleaseGPUShader(r->dev, vs);
    if (fs) SDL_ReleaseGPUShader(r->dev, fs);
    return p;
}

static SDL_GPUGraphicsPipeline *sm_pipe(R *r, int sock) {      // sock: 1 what sits on the grass (sock.vert), 2 the webs in the bushes (web.vert)
    SDL_GPUGraphicsPipeline *p = NULL;
#if R_HAVE_SHADERS
    SDL_GPUShader *vs = sock == 2 ? r__shader(r->dev, SDL_GPU_SHADERSTAGE_VERTEX, web_vert_spv, sizeof web_vert_spv, web_vert_msl, sizeof web_vert_msl, 2, 0) : sock ? r__shader_buf(r->dev, sock_vert_spv, sizeof sock_vert_spv, sock_vert_msl, sizeof sock_vert_msl, 1, 1) : r__shader(r->dev, SDL_GPU_SHADERSTAGE_VERTEX, small_vert_spv, sizeof small_vert_spv, small_vert_msl, sizeof small_vert_msl, 1, 3);
    SDL_GPUShader *fs = sock ? r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, sock_frag_spv, sizeof sock_frag_spv, sock_frag_msl, sizeof sock_frag_msl, 1, 1) : r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, small_frag_spv, sizeof small_frag_spv, small_frag_msl, sizeof small_frag_msl, 0, 0);
    p = sm_pipe_of(r, vs, fs);
#endif
    if (!p) SDL_Log("gpu2: no small things (%s)", SDL_GetError());
    return p;
}
static SDL_GPUGraphicsPipeline *sm_spray_pipe(R *r) {
    SDL_GPUGraphicsPipeline *p = NULL;
#if R_HAVE_SHADERS
    SDL_GPUShader *vs = r__shader(r->dev, SDL_GPU_SHADERSTAGE_VERTEX, spray_vert_spv, sizeof spray_vert_spv, spray_vert_msl, sizeof spray_vert_msl, 2, 2);
    SDL_GPUShader *fs = r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, spray_frag_spv, sizeof spray_frag_spv, spray_frag_msl, sizeof spray_frag_msl, 1, 0);
    p = sm_pipe_of(r, vs, fs);
#endif
    return p;
}
// the nearest falls' spray, after all that is solid. b: the block of the small things
static void sm_spray(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const SmBlock *b) {
    River *v = r->river; float burst[64][8]; const float fw[2] = { b->rt[2], -b->rt[0] }; const float fine = fminf(fmaxf(r->plan.water, 0.0f), 1.0f); int nb = sw_bursts(r, b->cam, burst, 8 + (int)(16.0f * fine)); nb += sw_torn(r, b->cam, fw, burst + nb, 8 + (int)(22.0f * fine));
    if (!v || (!v->nfall && !nb) || (r->weather.ice > 0.8f && !nb)) return;
    if (!v->spray && !v->spray_bad) { v->spray = r__pipe(r, P_SPRAY); v->spray_bad = !v->spray; }
    if (!v->spray) return;
    float near[8][8]; float d2[8]; int n = 0;
    for (int i = 0; i < v->nfall && r->weather.ice <= 0.8f; i++) {
        const float *f = v->fall[i], dx = f[0] - b->cam[0], dy = f[1] - b->cam[1], dz = f[2] - b->cam[2], R_ = 28.0f + 16.0f * f[3], dd = dx * dx + dy * dy + dz * dz; int k; float d = dd;
        if (d > R_ * R_) continue;
        d /= f[3] * f[3];                                        // (the ones that look the biggest)
        if (n < 8) k = n++; else { k = 0; for (int j = 1; j < 8; j++) if (d2[j] > d2[k]) k = j; if (d2[k] < d) continue; }
        d2[k] = d; memcpy(near[k], f, 32);
    }
    if (!n && !nb) return;
    SDL_GPUTextureSamplerBinding vs[2] = { { r->hm, r->smp_lin }, { fl__canopy_tex(r) ? fl__canopy_tex(r) : r->hm, r->smp_lin } };
    SDL_BindGPUGraphicsPipeline(pass, v->spray);
    SDL_BindGPUVertexSamplers(pass, 0, vs, 2);
    SDL_PushGPUVertexUniformData(cmd, 0, b, sizeof *b);
    SDL_PushGPUFragmentUniformData(cmd, 0, b->sun, 16);
    if (n) { SDL_PushGPUVertexUniformData(cmd, 1, near, sizeof near); SDL_DrawGPUPrimitives(pass, 3, (Uint32)n * 56, 0, 0); }
    for (int i = 0; i < nb; i += 8) { const int k = nb - i < 8 ? nb - i : 8; memset(near, 0, sizeof near); memcpy(near, burst[i], (size_t)k * 32); SDL_PushGPUVertexUniformData(cmd, 1, near, sizeof near); SDL_DrawGPUPrimitives(pass, 3, (Uint32)k * 56, 0, 0); }      // the sea against the rocks (src/sea.c)
}
// where the birds that swim are: 12 families in a square of 240 m round the eye, each with its place (x, z), the height of its water, and what it is + a hundredth of how far it wanders (m): 0 none, 1 ducks, 2 a pair
// of swans, 3 gulls on the sea, 4 gulls that stand on the beach. Ducks and swans keep to the lakes, ducks to the green ponds as well; the sea is the gulls'
static void sm_families(const R *r, const float cam[3], float o[12][4]) {
    const float l = r->water.level, t = r__secs(r); memset(o, 0, 12 * sizeof *o); if (!r->water.on) return; const Shore *s = r->shore; const bool map = s && s->have && s->cpu && !r->hm_stream;
    for (int k = 0; k < 12; k++) {
        const uint32_t h = vg_hash((uint32_t)k * 313u + 3u); float x = vg_h01(h) * 240.0f, z = vg_h01(h + 1u) * 240.0f; x -= floorf((x - cam[0]) / 240.0f + 0.5f) * 240.0f; z -= floorf((z - cam[2]) / 240.0f + 0.5f) * 240.0f;
        float m[4] = { 0 }, sea = 0.0f; if (map) sw_shore(s, x, z, m, &sea); const float g = geo_terrain_height(x, z); o[k][0] = x; o[k][1] = z; o[k][2] = l;
        if (g < l - 1.2f) { if (sea > 0.5f) { o[k][2] = sw_height(r, x, z); o[k][3] = 3.02f; } else o[k][3] = k % 3 == 0 ? 2.09f : 1.09f; }
        else if (map && sea > 0.5f && g > l + 0.45f && g < l + 2.2f && m[0] > -45.0f && fabsf(geo_terrain_height(x + 4.0f, z) - g) + fabsf(geo_terrain_height(x, z + 4.0f) - g) < 0.9f) o[k][3] = 4.03f;
    }
    for (int i = 0, k = 11; i < geo_pond_count() && k > 5; i++) { const GeoPond *p = geo_pond_get(i); if ((p->kind != GEO_POND_GREEN && geo_erg_at(p->x, p->z) < 0.5f) || p->r < 3.5f || hypotf(p->x - cam[0], p->z - cam[2]) > 170.0f) continue; o[k][0] = p->x; o[k][1] = p->z; o[k][2] = p->y; o[k][3] = 1.0f + 0.01f * fminf(fmaxf(0.55f * p->r - 1.6f, 0.4f), 8.0f); k--; }
    (void)t;
}
// one bird's place: = shaders/small.vert
static bool sm_swims(const float f[4], int i, float t, float *x, float *z, bool *swan) {
    const int kind = (int)f[3]; if (!kind || kind == 4) return false; *swan = kind == 2; if (*swan && i % 5 > 1) return false; const float R_ = (f[3] - (float)kind) * 100.0f; const uint32_t h = vg_hash((uint32_t)i * 0x9E3779B1u + 10u * 7919u), fh = vg_hash((uint32_t)(i / 5) * 313u + 3u);
    const float r1 = vg_h01(h + 1u), r2 = vg_h01(h + 2u), r3 = vg_h01(h + 3u), a = t * 0.022f * (1.0f + vg_h01(fh + 2u)) + vg_h01(fh + 3u) * 6.2832f, b = t * 0.09f + r1 * 40.0f, w = *swan ? 2.6f : fminf(5.0f, 0.7f * R_ + 1.2f), m = *swan ? 0.5f : fminf(0.8f, 0.12f * R_ + 0.1f);
    *x = f[0] + cosf(a) * R_ + (r2 - 0.5f) * w + sinf(b) * m; *z = f[1] + sinf(a) * R_ + (r3 - 0.5f) * w + cosf(b * 0.8f) * m; return true;
}
// the rooms of the nearest buildings one can walk into: a leaf, a butterfly or the rain has no business there (small.vert). Two rows each: the middle (x, z) and the turn, half the sizes and the heights
static void sm_rooms(const R *r, SmBlock *b) {
    const Flora *f = r->flora; float d[6]; int n = 0; if (!f) return;
    for (int i = 0; i < wy_nthing; i++) {
        const WyThing *t = &wy_thing[i]; const int id = f->thing[t->name]; if (id < 0 || f->room[id][1] <= f->room[id][0]) continue;
        const float *q = f->room[id], S = t->scale, dx = t->x - b->cam[0], dz = t->z - b->cam[2], dd = dx * dx + dz * dz; if (dd > 120.0f * 120.0f || (n == 6 && dd >= d[5])) continue;
        int k = n < 6 ? n++ : 5; for (; k > 0 && d[k - 1] > dd; k--) { d[k] = d[k - 1]; memcpy(b->room[k * 2], b->room[k * 2 - 2], 32); }
        const float c = cosf(t->yaw), s = sinf(t->yaw), mx = 0.5f * (q[0] + q[1]) * S, mz = 0.5f * (q[4] + q[5]) * S; float *o = b->room[k * 2]; d[k] = dd;
        o[0] = t->x + mx * c - mz * s; o[1] = t->z + mx * s + mz * c; o[2] = c; o[3] = s; o[4] = 0.5f * (q[1] - q[0]) * S; o[5] = 0.5f * (q[5] - q[4]) * S; o[6] = t->y + q[2] * S; o[7] = t->y + q[3] * S;
    }
}
static float fr_lit[12][5]; static int fr_nlit;      // the nearest lit windows: the middle, and outward (x, z). src/fire.c finds them
// bees round the straw hives by day, moths round the fires by night: the nearest few places of each
static void sm_swarms(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const SmBlock *b0, float much, float sun_y) {
    const float day = r__sstep(0.10f, 0.28f, sun_y), dark = 1.0f - r__sstep(-0.10f, 0.0f, sun_y); if (much < 0.05f || fmaxf(day, dark) < 0.05f) return;
    int n = 0; for (int i = 0; i < wy_nthing && n < 4; i++) {
        const WyThing *t = &wy_thing[i]; const bool bees = t->name == WT_HIVES; if (!bees && t->name != WT_BRAZIER && t->name != WT_FIRE) continue; const float k = bees ? day : dark; if (k < 0.05f) continue;
        const float up = bees ? 0.62f : t->name == WT_BRAZIER ? 1.5f : 0.7f, dx = t->x - b0->cam[0], dy = t->y + up - b0->cam[1], dz = t->z - b0->cam[2]; if (dx * dx + dy * dy + dz * dz > 26.0f * 26.0f) continue; n++;
        SmBlock b = *b0; const int count = (int)((bees ? 70.0f : 18.0f) * much * k + 0.5f); if (count < 1) continue;
        b.sun[3] = 12.0f; b.amb[3] = (float)count; b.box[0] = b.box[2] = 1.0f; b.box[1] = bees ? 0.0f : 1.0f; b.box[3] = bees ? 0.007f : 0.019f; b.can0[0] = t->x; b.can0[1] = t->y + up; b.can0[2] = t->z; b.can0[3] = bees ? 5.0f : 0.8f;
        SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b); SDL_DrawGPUPrimitives(pass, 6, (Uint32)count, 0, 0); r->st.small += count;
    }
    for (int i = 0; i < fr_nlit && dark > 0.05f; i++) {      // and before the lit windows, on the outside
        const float *o = fr_lit[i], dx = o[0] - b0->cam[0], dy = o[1] - b0->cam[1], dz = o[2] - b0->cam[2]; const int count = (int)((7.0f + 7.0f * fabsf(sinf(o[0] * 3.7f + o[2]))) * much * dark + 0.5f); if (count < 1 || dx * dx + dy * dy + dz * dz > 26.0f * 26.0f) continue;
        SmBlock b = *b0; b.sun[3] = 12.0f; b.amb[3] = (float)count; b.box[0] = o[3]; b.box[1] = 2.0f; b.box[2] = o[4]; b.box[3] = 0.021f; memcpy(b.can0, o, 12); b.can0[3] = 0.55f;
        SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b); SDL_DrawGPUPrimitives(pass, 6, (Uint32)count, 0, 0); r->st.small += count;
    }
}
static float sm_flowers(const R *r, float decor) { return r->sockp && decor > 0.02f && !(r->dbg & 48) && !r->hm_stream ? (4.0f + 8.0f * decor) * sqrtf(fmaxf((float)r->rt_h / 240.0f, 1.0f)) : 0.0f; }      // how near (m) the flowers have petals
static void sm_draw(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const r_view *v, const float *vp, const mat4 *inv, const LtFrame *lf, float sun_y, float decor, bool grass) {
    const r_weather *w = &r->weather; const r_life *q = &r->life;
    if (!r->smallp || r->hm_stream) return;
    SmBlock b; memset(&b, 0, sizeof b);
    memcpy(b.vp, vp, sizeof b.vp);
    float t = r__secs(r), ray[3][3];
    for (int k = 0; k < 3; k++) {                               // the camera's axes, from the rays through the middle, right and up of the picture
        float x = k == 1 ? 1.0f : 0.0f, y = k == 2 ? 1.0f : 0.0f, h[4], n = 0.0f;
        for (int c = 0; c < 4; c++) h[c] = inv->m[c] * x + inv->m[4 + c] * y + inv->m[8 + c] + inv->m[12 + c];
        for (int c = 0; c < 3; c++) { ray[k][c] = h[c] / h[3] - v->cam_pos[c]; n += ray[k][c] * ray[k][c]; }
        (void)n;
    }
    vec3 f = v3(ray[0][0], ray[0][1], ray[0][2]), rt = v3_sub(v3(ray[1][0], ray[1][1], ray[1][2]), f), up = v3_sub(v3(ray[2][0], ray[2][1], ray[2][2]), f);
    float fl = v3_len(f), th = v3_len(up) / fl; rt = v3_norm(rt); up = v3_norm(up);
    b.cam[0] = v->cam_pos[0]; b.cam[1] = v->cam_pos[1]; b.cam[2] = v->cam_pos[2]; b.cam[3] = t;
    b.rt[0] = rt.x; b.rt[1] = rt.y; b.rt[2] = rt.z; b.rt[3] = 0.5f * (float)r->rt_h / th;
    b.up[0] = up.x; b.up[1] = up.y; b.up[2] = up.z; b.up[3] = decor > 0.7f ? 1.3f : decor > 0.4f ? 2.2f : 3.5f;
    for (int c = 0; c < 3; c++) { b.sun[c] = -lf->sun_dir[c]; b.sunc[c] = lf->sun_rgb[c]; b.amb[c] = lf->ambient_rgb[c] * 1.6f; }
    b.sunc[3] = lf->sh[1][3];
    { const float k = r__storm(r), g = 0.30f * b.sunc[0] + 0.50f * b.sunc[1] + 0.20f * b.sunc[2]; for (int c = 0; c < 3; c++) b.sunc[c] = (b.sunc[c] + (g - b.sunc[c]) * k) * (1.0f - 0.65f * k); }      // (in a gale there is no sun to shine through the rain and the spray: they were golden streaks, and a white glare along the horizon)
    const float wd = r->veg.wind_deg * 0.0174532925f; b.wind[0] = cosf(wd); b.wind[1] = sinf(wd); b.wind[2] = 0.3f + r->veg.wind_strength; b.wind[3] = w->autumn;
    b.hp[0] = GEO_HMIN; b.hp[1] = GEO_HRANGE; b.hp[2] = GEO_WINDOW; b.hp[3] = r->water.on ? r->water.level : -1e6f;
    memcpy(b.can0, lf->can0, sizeof b.can0); memcpy(b.can1, lf->can1, sizeof b.can1);
    sm_rooms(r, &b);
    const float dry = 1.0f - fminf(1.0f, 3.0f * fmaxf(w->rain, w->snow)), day = r__sstep(0.02f, 0.15f, sun_y), dark = 1.0f - r__sstep(-0.14f, -0.05f, sun_y), warm = 1.0f - r__sstep(0.3f, 0.6f, w->autumn);
    // the kinds: how many at most, half their size (m), the box, and how much of them there is now
    const struct { int most; float size, x, y; float now; } K[SM_KINDS] = {
        { 1600, 0.045f, 28.0f, 14.0f, q->leaves * (0.10f + 0.90f * w->autumn) * (1.0f - 0.97f * w->bare) * (0.4f + 0.6f * fminf(r->veg.wind_strength, 1.5f)) },
        { 900, 0.0030f, 12.0f, 8.0f, q->pollen * dry * warm * (day + 0.3f * dark) },
        { 1100, 0.012f, 70.0f, 1.0f, q->fireflies * dry * dark * warm },
        { 120, 0.034f, 34.0f, 1.0f, q->butterflies * dry * r__sstep(0.12f, 0.3f, sun_y) * warm },
        { 84, 0.30f, 900.0f, 1.0f, q->birds * dry * day * (1.0f - 0.9f * r->sand_now) },
        { 2000, 0.004f, 12.0f, 8.0f, w->rain },
        { 3600, 0.012f, 12.0f, 9.0f, w->snow },
        { 640, 0.0022f, 60.0f, 1.0f, q->insects * dry * warm * r__sstep(-0.02f, 0.06f, sun_y) * (1.0f - r__sstep(0.35f, 0.6f, sun_y)) * (1.0f - w->bare) },
        { 9, 0.15f, 80.0f, 1.0f, q->birds * dry * warm * r__sstep(-0.32f, -0.22f, sun_y) * (1.0f - r__sstep(-0.02f, 0.05f, sun_y)) },
        { 90, 0.040f, 44.0f, 1.0f, q->pond * dry * r__sstep(0.15f, 0.3f, sun_y) * warm * (w->ice > 0.1f ? 0.0f : 1.0f) },
        { 60, 0.30f, 240.0f, 1.0f, q->pond * (w->ice > 0.1f ? 0.0f : 1.0f) },
    };
    static float reach; const float want_ = (float)r->rt_h / 240.0f; if (reach <= 0.0f || want_ > reach * 1.3f || want_ < reach / 1.3f) reach = want_;      // (more lines: things are seen from further, so the boxes grow. Not with each step of the planner: where a thing is depends on its box, and all of them jumped at once. The fireflies, which one watches, keep theirs for good)
    SDL_BindGPUGraphicsPipeline(pass, r->smallp);
    SDL_GPUTextureSamplerBinding vs[3] = { { r->hm, r->smp_lin }, { fl__canopy_tex(r) ? fl__canopy_tex(r) : r->hm, r->smp_lin }, { wm_tex(r), r->smp_lin } };
    SDL_BindGPUVertexSamplers(pass, 0, vs, 3);
    r->st.small = 0;
    b.sun[3] = 0.0f; if (!(r->dbg & 67108864)) fr_draw(r, cmd, pass, &b, decor, sun_y);
    #define SM_ROWS(KIND, COUNT, VERTS) { c.sun[3] = (float)(KIND); c.amb[3] = (float)(COUNT); SDL_PushGPUVertexUniformData(cmd, 0, &c, sizeof c); SDL_DrawGPUPrimitives(pass, VERTS, (Uint32)(COUNT), 0, 0); r->st.small += (COUNT); }
    if (decor < 0.02f) return;
    SDL_BindGPUGraphicsPipeline(pass, r->smallp); SDL_BindGPUVertexSamplers(pass, 0, vs, 3);
    int cave = -1; for (int i = 0; i < wo_nhall; i++) if (hypotf(wo_hall[i][0] - v->cam_pos[0], wo_hall[i][1] - v->cam_pos[2]) < wo_hall[i][3] + 9.0f && v->cam_pos[1] < wo_hall[i][2] + wo_hall[i][4]) cave = i;      // (in a deep cave: nothing falls or flies but the bats, by day too)
    for (int k = 0; k < SM_KINDS; k++) {
        if (cave >= 0 && k != SM_BAT) continue;
        if ((k == SM_FIREFLY || k == SM_BUTTERFLY || k == 0 || k == 7 || k == 9) && geo_erg_at(v->cam_pos[0], v->cam_pos[2]) > 0.5f) continue;      // (not in the desert)
        float g = k == SM_FIREFLY ? 1.3f : k == SM_BIRD || k == SM_RAIN || k == SM_SNOW || k >= SM_BAT ? 1.0f : 1.0f + 0.6f * (fminf(reach, 4.5f) - 1.0f), n = (float)K[k].most * K[k].now * (k == SM_BIRD || k == SM_BAT || k == SM_DUCK ? 1.0f : k == SM_FIREFLY ? fmaxf(decor, 0.6f) : decor) * g * g;
        if (cave >= 0) n = 16.0f * q->birds;
        int count = (int)(n + 0.5f); if (count < 1) continue;
        b.sun[3] = (float)k; b.amb[3] = (float)count;
        b.box[0] = b.box[2] = K[k].x * g; b.box[1] = K[k].y; b.box[3] = K[k].size; if (cave >= 0) { const float *h = wo_hall[cave]; b.box[1] = h[4]; b.can0[0] = h[0]; b.can0[1] = h[1]; b.can0[2] = h[2]; b.can0[3] = h[3]; b.sunc[0] = b.sunc[1] = b.sunc[2] = 0.05f; b.amb[0] = 0.12f; b.amb[1] = 0.07f; b.amb[2] = 0.04f; }
        float rooms[12][4]; if (k == SM_DUCK) { memcpy(rooms, b.room, sizeof rooms); sm_families(r, b.cam, b.room); }
        SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b); if (k == SM_DUCK) memcpy(b.room, rooms, sizeof rooms);
        SDL_DrawGPUPrimitives(pass, k == SM_BUTTERFLY || k == SM_BIRD || k == SM_BAT || k == SM_DRAGONFLY ? 12 : 6, (Uint32)count, 0, 0);
        r->st.small += count;
    }
    if (cave >= 0) return;
    if (wy_hamlet[3] > 0.5f && K[SM_BAT].now > 0.05f && hypotf(wy_hamlet[0] - b.cam[0], wy_hamlet[1] - b.cam[2]) < 170.0f) {      // they live under the roofs: most of them hunt over the hamlet, whoever looks and from where
        SmBlock c = b; c.box[1] = 1.3f; c.box[3] = 0.20f; c.can0[0] = wy_hamlet[0]; c.can0[1] = wy_hamlet[1]; c.can0[2] = 0.0f; c.can0[3] = 38.0f; SM_ROWS(SM_BAT, (int)(30.0f * K[SM_BAT].now * (0.4f + 0.6f * decor) + 0.5f), 12)
    }
    for (int at = 0; at >= 0;) { SmBlock c = b; const int n = rook_rows(&at, c.room); if (n) { c.box[0] = c.box[2] = 400.0f; c.box[1] = 1.0f; c.box[3] = 0.44f; SM_ROWS(23, n, 12) } }      // the rooks that have gone up (src/rook.c)
    sm_swarms(r, cmd, pass, &b, decor * q->insects * dry * warm * (1.0f - w->bare), sun_y);
    if (r->water.on && w->ice < 0.1f) {                         // what floats on the brooks and lakes (src/boat.c)
        fb_step(r, b.cam, fminf(r->frame_dt, 0.05f)); for (int k = 0; k < (decor > 0.6f ? FB_MAX : 12); k += 12) { SmBlock c = b; const int n = fb_rows(b.cam, k, c.room); if (!n) continue; c.box[0] = c.box[2] = 80.0f; c.box[1] = 1.0f; c.box[3] = 0.05f; SM_ROWS(14, n, 6) }
    }
    if (w->rain > 0.03f && !(r__storm(r) > 0.3f && geo_terrain_height(b.cam[0], b.cam[2]) < r->water.level - 4.0f)) {      // each drop that lands throws up a little crown: far more of them than of the drops, nobody counts
        SmBlock c = b; c.box[1] = 1.0f; c.box[3] = 0.02f;
        for (int k = 0; k < 2; k++) {
            const float side = k ? 9.0f : 22.0f; c.box[0] = c.box[2] = side;
            for (int i = 0; i < 48; i++) { const float x = b.cam[0] + side * ((float)(i % 8) / 7.0f - 0.5f), z = b.cam[2] + side * ((float)(i / 8) / 5.0f - 0.5f); c.room[i / 4][i % 4] = !r->water.on || geo_terrain_height(x, z) > r->water.level + 3.0f ? -1e3f : sw_height(r, x, z); }      // (how high the water stands round the camera)
            SM_ROWS(16, (int)((k ? 2600.0f : 2400.0f) * fminf(w->rain, 1.0f) * decor) + 1, 6)
        }
    }
    if (w->hail > 0.02f) { SmBlock c = b; c.box[0] = c.box[2] = 17.0f; c.box[1] = 1.0f; c.box[3] = 0.007f; SM_ROWS(21, (int)(3400.0f * w->hail * decor) + 1, 6) }      // hail: down, up again, and there it lies for a moment
    {   // the fluff of dandelions and, in June, of the poplars, on the wind of a dry day
        const float da = r->night.date, much = da > 0.01f ? 0.35f * r__sstep(110.0f, 130.0f, da) * (1.0f - r__sstep(250.0f, 270.0f, da)) + 0.65f * r__sstep(125.0f, 140.0f, da) * (1.0f - r__sstep(185.0f, 215.0f, da)) : 0.5f * warm, n = 420.0f * q->pollen * dry * day * much * (1.0f - r__sstep(1.3f, 2.2f, r->veg.wind_strength)) * decor;
        if (n >= 1.0f && geo_erg_at(v->cam_pos[0], v->cam_pos[2]) < 0.5f) { SmBlock c = b; c.box[0] = c.box[2] = 26.0f; c.box[1] = 9.0f; c.box[3] = 0.013f; SM_ROWS(22, (int)n, 6) } }
    { const float drip = fmaxf(fminf(w->rain * 1.6f, 1.0f), 0.30f * r__sstep(0.45f, 0.95f, w->wet)) * (w->snow > 0.1f ? 0.0f : 1.0f); if (drip > 0.03f) { SmBlock c = b; const int n = ev_rows(b.cam, c.room); if (n) { c.box[0] = c.box[2] = 80.0f; c.box[1] = drip; c.box[3] = 0.02f; SM_ROWS(17, n * 30, 6) } c.box[0] = c.box[2] = 18.0f; c.box[1] = drip; c.box[3] = 0.02f; SM_ROWS(20, (int)(1500.0f * drip * decor * (1.0f - 0.8f * w->bare)) + 1, 6) } }      // the eaves drip, for a good while after the rain too
    if (r__dived(r, v)) { SmBlock c = b; c.box[0] = c.box[1] = c.box[2] = 9.0f; c.box[3] = 0.0045f; SM_ROWS(18, (int)(520.0f * decor) + 1, 6) c.box[0] = c.box[2] = 22.0f; c.box[3] = 0.011f; SM_ROWS(19, (int)(420.0f * decor) + 1, 6) }      // under water: specks that hang in it, bubbles
    {   // the smallest animals (src/crit.c)
        SmBlock c = b; const int n = cr_rows(r, b.cam, r->frame_dt, q->pond * dry * warm * day * (w->ice > 0.1f || w->lying > 0.1f ? 0.0f : 1.0f), c.room);
        if (n) { c.sun[3] = 13.0f; c.amb[3] = (float)n; c.box[0] = c.box[2] = 80.0f; c.box[1] = 1.0f; c.box[3] = 0.06f; SDL_PushGPUVertexUniformData(cmd, 0, &c, sizeof c); SDL_DrawGPUPrimitives(pass, 12, (Uint32)n, 0, 0); r->st.small += n; }
    }
    b.sun[3] = 0.0f; sm_spray(r, cmd, pass, &b);
    // what sits on the grass: its own list of tufts, drawn once more
    b.box[0] = fmaxf(r__dew(r), 0.7f * w->frost) * (1.0f - fminf(1.0f, 2.0f * w->lying)); b.box[1] = q->insects * dry * warm * r__sstep(0.08f, 0.25f, sun_y) * (1.0f - w->bare); b.box[2] = r->veg.grass_height * (1.0f - 0.65f * w->lying); b.box[3] = (3.0f + 9.0f * decor) * sqrtf(fmaxf(reach, 1.0f));
    b.sun[3] = sm_flowers(r, decor); b.amb[3] = w->lying > 0.3f || w->bare > 0.7f ? 0.0f : 1.0f; b.box[3] = fmaxf(b.box[3], b.sun[3]);
    if (grass && r->sockp) {
        SDL_GPUTextureSamplerBinding cb = { fl__canopy_tex(r) ? fl__canopy_tex(r) : r->hm, r->smp_lin };
        SDL_BindGPUGraphicsPipeline(pass, r->sockp);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &r->grass_b, 1);
        SDL_BindGPUFragmentSamplers(pass, 0, &cb, 1);
        b.room[0][0] = (float)(r->gr_tufts + r->gr_cards);      // (where the near ones are listed once more: grass.comp. Before, each of the 50 000 in view was asked nine times how far away it is)
        SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b);
        SDL_PushGPUFragmentUniformData(cmd, 0, b.can0, 32);
        SDL_DrawGPUPrimitivesIndirect(pass, r->grass_args, 32, 1);
    }
    if (r->webp && r->flora && r->flora->nweb && decor > 0.3f && w->lying < 0.3f) {
        SDL_GPUTextureSamplerBinding cb = { fl__canopy_tex(r), r->smp_lin };
        SDL_BindGPUGraphicsPipeline(pass, r->webp);
        SDL_BindGPUFragmentSamplers(pass, 0, &cb, 1);
        b.box[0] = fmaxf(b.box[0], 0.5f * w->wet); b.box[1] = fminf(w->haze, 1.0f);
        SDL_PushGPUVertexUniformData(cmd, 0, &b, sizeof b);
        SDL_PushGPUVertexUniformData(cmd, 1, r->flora->web, sizeof r->flora->web);
        SDL_PushGPUFragmentUniformData(cmd, 0, b.can0, 32);
        SDL_DrawGPUPrimitives(pass, 3, (Uint32)r->flora->nweb, 0, 0);
    }
}
