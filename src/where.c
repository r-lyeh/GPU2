// where.c: what is where, in one coarse map of the whole world (part of gpu.c): made once, by a thread of its own, after the land, the ways and the buildings stand. A byte each, 2 m apart:
//   over: how high one has to fly there to be clear of all that stands near (quarters of a metre over the ground). It comes down from every roof, tower and wood at a slope that a bird can climb, so whoever keeps to it
//         rises in time and never jumps    top: how high what is built stands right there    food: grass with flowers in it    wet: still and running water that has a level of its own: its kind * 32 + its depth (eighths of a metre)
// The shader of the small things reads it (small.vert), the small animals do (crit.c), and any rule of the world may: wm_at.
#define WM_N 2048
#define WM_GEN 4
#define WM_C (GEO_WINDOW / WM_N)
#define WM_CLIMB 0.62f                  // metres up for each metre on
enum { WM_DRY, WM_BROOK, WM_CLEAR, WM_MUD, WM_GREEN, WM_PEAT, WM_HOT, WM_LAVA };
typedef struct { uint8_t over, top, food, wet; } WmCell;
static struct { WmCell *m; SDL_GPUTexture *tex, *none; SDL_Thread *th; SDL_AtomicInt done; const Flora *f; float ms; bool tried; } wm;
static WmCell wm_at(float x, float z) { static const WmCell O; const int a = (int)floorf((x + 0.5f * GEO_WINDOW) / WM_C), b = (int)floorf((z + 0.5f * GEO_WINDOW) / WM_C); return !wm.m || !SDL_GetAtomicInt(&wm.done) || a < 0 || b < 0 || a >= WM_N || b >= WM_N ? O : wm.m[b * WM_N + a]; }
static float wm_x(int i) { return ((float)i + 0.5f) * WM_C - 0.5f * GEO_WINDOW; }
static uint8_t wm_q(float v) { return (uint8_t)fminf(fmaxf(v * 4.0f + 0.5f, 0.0f), 255.0f); }
static void wm_tri(float *h, const float a[3], const float b[3], const float c[3]) {      // the highest of a triangle over each square that it touches
    const float *p[3] = { a, b, c }; const float e = fmaxf(fmaxf(hypotf(b[0] - a[0], b[2] - a[2]), hypotf(c[0] - a[0], c[2] - a[2])), hypotf(c[0] - b[0], c[2] - b[2])); const int n = 1 + (int)(e / (0.7f * WM_C)); (void)p;
    for (int i = 0; i <= n; i++) for (int j = 0; i + j <= n; j++) { const float u = (float)i / (float)n, v = (float)j / (float)n, x = a[0] + u * (b[0] - a[0]) + v * (c[0] - a[0]), y = a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]), z = a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2]);
        const int X = (int)floorf((x + 0.5f * GEO_WINDOW) / WM_C), Z = (int)floorf((z + 0.5f * GEO_WINDOW) / WM_C); if (X >= 0 && Z >= 0 && X < WM_N && Z < WM_N && y > h[Z * WM_N + X]) h[Z * WM_N + X] = y; }
}
static void ev_find(const Flora *f); static struct { float s[28][6]; int n; } ev[WT_NAMES];
static bool wm_mouth(float x, float g, float z) {      // there is air right under the ground: a cave comes out here
    if (!geo_cave_count() || geo_cave_dist(x, z, NULL) > 4.0f) return false; for (int k = 0; k < 3; k++) { const float p[3] = { x, g - 0.3f - 1.0f * (float)k, z }; if (gd_air(p) < 0.4f) return true; } return false;
}
static int SDLCALL wm_make(void *u) {
    (void)u; SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); const Uint64 t0 = SDL_GetTicksNS(); const Flora *f = wm.f; float *h = (float *)SDL_malloc((size_t)WM_N * WM_N * 4); WmCell *m = (WmCell *)SDL_calloc((size_t)WM_N * WM_N, sizeof *m);
    if (!h || !m) { SDL_free(h); SDL_free(m); return 0; }
    if (f) { ev_find(f); int k = 0; for (int i = 0; i < WT_NAMES; i++) k += ev[i].n; SDL_Log("gpu2: %d eaves that drip", k); }                                      // (the eaves, for the rain: boat.c)
    // made before? (the key: the land every 16 m, what stands on it, the shapes of that, the waters)
    uint64_t key = WM_GEN; for (int i = 0; i < wy_nthing; i++) if (wy_thing[i].name != WT_BOAT) key = cc_hash(key, &wy_thing[i], sizeof *wy_thing);
    uint32_t own[2] = { 0, 0 };
    { static float g[256]; for (int b = 0; b < 256; b++) { for (int a = 0; a < 256; a++) g[a] = geo_terrain_height(((float)a + 0.5f) * 16.0f - 2048.0f, ((float)b + 0.5f) * 16.0f - 2048.0f); key = cc_hash(key, g, sizeof g); } }
    for (int i = 0; f && i < f->np; i++) if (f->col[i].n) key = cc_hash(key, f->col[i].tri, (size_t)f->col[i].n * 36); for (int k = 0; k < geo_pond_count(); k++) { const GeoPond *p = geo_pond_get(k); const float v[6] = { p->x, p->z, p->r, p->y, (float)p->kind, p->k }; key = cc_hash(key, v, sizeof v); }
    { const GeoRiverPt *q = geo_river_points(); for (int k = 0; k < geo_river_count(); k++) { const float v[4] = { q[k].x, q[k].z, q[k].y, q[k].w }; key = cc_hash(key, v, sizeof v); } }
    if (cc_load("where-1", key, "map", (uint16_t *)m, (size_t)WM_N * WM_N * 2, own)) { SDL_free(h); wm.m = m; SDL_SetAtomicInt(&wm.done, 1); SDL_Log("gpu2: what is where: from the disk, %.0f ms", (double)(SDL_GetTicksNS() - t0) * 1e-6); return 0; }
    for (int i = 0; i < WM_N * WM_N; i++) h[i] = -1e9f;
    for (int i = 0; f && i < wy_nthing; i++) {                      // what is built, by its triangles
        const WyThing *t = &wy_thing[i]; const int id = f->thing[t->name]; if (id < 0 || !f->col[id].n || wt_soft(t->name) || t->name == WT_BOAT) continue; const FlCol *c = &f->col[id]; const float cy = cosf(t->yaw), sy = sinf(t->yaw), S = t->scale;
        for (int k = 0; k < c->n; k++) { float w[3][3]; for (int e = 0; e < 3; e++) { const float *q = &c->tri[k * 9 + e * 3]; w[e][0] = t->x + S * (q[0] * cy - q[2] * sy); w[e][1] = t->y + S * (q[1] + q[0] * t->tilt / S); w[e][2] = t->z + S * (q[0] * sy + q[2] * cy); } wm_tri(h, w[0], w[1], w[2]); }
    }
    for (int i = 0; f && i < wy_nthing; i++) if (wy_thing[i].name == WT_SAILS) {      // (the sails turn: all of their circle)
        const WyThing *t = &wy_thing[i]; for (int k = 0; k < 64; k++) { const float a = 0.0981748f * (float)k, x = t->x + 7.0f * cosf(a) * cosf(t->yaw), z = t->z + 7.0f * cosf(a) * sinf(t->yaw); const int X = (int)((x + 0.5f * GEO_WINDOW) / WM_C), Z = (int)((z + 0.5f * GEO_WINDOW) / WM_C); if (X >= 0 && Z >= 0 && X < WM_N && Z < WM_N) h[Z * WM_N + X] = fmaxf(h[Z * WM_N + X], t->y + 7.0f * fabsf(sinf(a))); } }
    // the ground every 4 m: is there wood, is there grass to flower
    static float wood[2][WM_N / 4 + 2]; const float wl = -2.0f;
    for (int b = 0; b < WM_N; b++) {
        const float z = wm_x(b);
        if (b % 4 == 0) for (int k = 0; k < 2; k++) { if (!k && b) { memcpy(wood[0], wood[1], sizeof wood[0]); continue; } for (int a = 0; a < WM_N / 4 + 2; a++) { const float x = ((float)a * 4.0f) * WM_C - 0.5f * GEO_WINDOW, q = ((float)(b + 4 * k)) * WM_C - 0.5f * GEO_WINDOW; wood[k][a] = fl_wood(x, q); } }
        const float fz = ((float)(b % 4) + 0.5f) / 4.0f; float g1 = geo_terrain_height(wm_x(0), z); const float *paved = NULL;
        for (int a = 0; a < WM_N; a++) {
            const int i = b * WM_N + a; const float x = wm_x(a); if (a % 32 == 0) { paved = NULL; for (int e = 0; e < wy_nfort; e++) if (fabsf(wy_fort[e][0] - x - 32.0f) < 64.0f && fabsf(wy_fort[e][1] - z) < 32.0f) paved = wy_fort[e]; } const float g = g1, fx = ((float)(a % 4) + 0.5f) / 4.0f; const int q = a / 4; g1 = geo_terrain_height(x + WM_C, z);
            const float w = (wood[0][q] * (1.0f - fx) + wood[0][q + 1] * fx) * (1.0f - fz) + (wood[1][q] * (1.0f - fx) + wood[1][q + 1] * fx) * fz, up = g - wl;
            float top = h[i] > -1e8f ? fmaxf(h[i] - fmaxf(g, wl), 0.0f) : 0.0f; if (top < 0.6f && (wo_open(x, z, 1.5f) || wm_mouth(x, g, z))) top = 0.6f;      // (over a cave's mouth the rain finds no ground: its splashes hung in the air)
            m[i].top = wm_q(top); h[i] = fmaxf(top, up > 2.4f && g < 64.0f ? 17.0f * vg_smooth(0.50f, 0.57f, w) : 0.0f);
            if (up > 0.8f && up < 95.0f && geo_erg_at(x, z) < 0.1f && w < 0.55f && top < 0.3f && !(paved && hypotf(x - paved[0], z - paved[1]) < 27.0f) && fabsf(g1 - g) < 0.42f * WM_C) m[i].food = (uint8_t)(255.0f * (0.15f + 0.85f * vg_smooth(0.36f, 0.66f, vg_vnoise(x * 0.031f, z * 0.031f, 88u))) * (1.0f - vg_smooth(0.49f, 0.55f, w)) * (1.0f - vg_smooth(60.0f, 95.0f, up)));
        }
    }
    // roads feed nobody
    for (int k = 0; k < geo_way_count(GEO_ROAD); k++) { const GeoWayPt *p = &geo_way_points(GEO_ROAD)[k]; const int X = (int)((p->x + 0.5f * GEO_WINDOW) / WM_C), Z = (int)((p->z + 0.5f * GEO_WINDOW) / WM_C); for (int e = 0; e < 4; e++) { const int A = X + (e & 1), B = Z + (e >> 1); if (A >= 0 && B >= 0 && A < WM_N && B < WM_N) m[B * WM_N + A].food = 0; } }
    // the waters with a level of their own
    #define WM_WET(KIND, Y) { const float d_ = (Y) - geo_terrain_height(x, z); if (d_ > 0.02f) { m[i].wet = (uint8_t)((KIND) * 32 + (int)fminf(d_ * 8.0f + 0.5f, 31.0f)); m[i].food = 0; } }
    for (int k = 0; k < geo_pond_count(); k++) { const GeoPond *p = geo_pond_get(k); static const uint8_t KIND[8] = { 0, WM_CLEAR, WM_MUD, WM_GREEN, WM_LAVA, WM_HOT, WM_PEAT, WM_CLEAR }; const int R = (int)(1.6f * p->r / WM_C) + 2, X = (int)((p->x + 0.5f * GEO_WINDOW) / WM_C), Z = (int)((p->z + 0.5f * GEO_WINDOW) / WM_C); if (p->kind < 1 || p->kind > 7) continue;
        for (int b = Z - R; b <= Z + R; b++) for (int a = X - R; a <= X + R; a++) { if (a < 0 || b < 0 || a >= WM_N || b >= WM_N) continue; const int i = b * WM_N + a; const float x = wm_x(a), z = wm_x(b); if (geo_pond_dist(x, z, NULL) < 0.0f) WM_WET(KIND[p->kind], p->y) } }
    { const GeoRiverPt *q = geo_river_points(); for (int k = 0; k < geo_river_count(); k++) { const GeoRiverPt *p = &q[k]; if (p->pond) continue; const int R = (int)(p->w / WM_C) + 1, X = (int)((p->x + 0.5f * GEO_WINDOW) / WM_C), Z = (int)((p->z + 0.5f * GEO_WINDOW) / WM_C);
        for (int b = Z - R; b <= Z + R; b++) for (int a = X - R; a <= X + R; a++) { if (a < 0 || b < 0 || a >= WM_N || b >= WM_N) continue; const int i = b * WM_N + a; const float x = wm_x(a), z = wm_x(b), dx = x - p->x, dz = z - p->z; if (dx * dx + dz * dz < p->w * p->w) WM_WET(p->lava ? WM_LAVA : WM_BROOK, p->y) } } }
    // down from every top at a slope that a bird can climb: once from the upper left, once back
    const float s = WM_CLIMB * WM_C, d = s * 1.41421f; float most = 0.0f;
    for (int b = 0; b < WM_N; b++) for (int a = 0; a < WM_N; a++) { float *q = &h[b * WM_N + a], v = *q; if (a) v = fmaxf(v, q[-1] - s); if (b) { v = fmaxf(v, q[-WM_N] - s); if (a) v = fmaxf(v, q[-WM_N - 1] - d); if (a < WM_N - 1) v = fmaxf(v, q[-WM_N + 1] - d); } *q = v; }
    for (int b = WM_N - 1; b >= 0; b--) for (int a = WM_N - 1; a >= 0; a--) { float *q = &h[b * WM_N + a], v = *q; if (a < WM_N - 1) v = fmaxf(v, q[1] - s); if (b < WM_N - 1) { v = fmaxf(v, q[WM_N] - s); if (a) v = fmaxf(v, q[WM_N - 1] - d); if (a < WM_N - 1) v = fmaxf(v, q[WM_N + 1] - d); } *q = v; m[b * WM_N + a].over = wm_q(v); most = fmaxf(most, v); }
    cc_save("where-1", key, "map", (const uint16_t *)m, (size_t)WM_N * WM_N * 2, own);      // (whoever changes what is made here writes where-2)
    SDL_free(h); wm.m = m; wm.ms = (float)((double)(SDL_GetTicksNS() - t0) * 1e-6); SDL_SetAtomicInt(&wm.done, 1); SDL_Log("gpu2: what is where: %.0f ms, the highest %.0f m", (double)wm.ms, (double)most); return 0;
}
static SDL_GPUTexture *wm_put(R *r, SDL_GPUCommandBuffer *cmd, const void *px, int n) {
    SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_2D; ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.width = ti.height = (Uint32)n; ti.layer_count_or_depth = 1; ti.num_levels = 1; ti.sample_count = SDL_GPU_SAMPLECOUNT_1; SDL_GPUTexture *t = SDL_CreateGPUTexture(r->dev, &ti);
    SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = (Uint32)(n * n * 4); SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(r->dev, &bi); void *q = tb ? SDL_MapGPUTransferBuffer(r->dev, tb, false) : NULL;
    if (!t || !q) { if (t) SDL_ReleaseGPUTexture(r->dev, t); if (tb) SDL_ReleaseGPUTransferBuffer(r->dev, tb); return NULL; }
    memcpy(q, px, (size_t)n * (size_t)n * 4); SDL_UnmapGPUTransferBuffer(r->dev, tb); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); SDL_GPUTextureTransferInfo s; SDL_GPUTextureRegion d; SDL_zero(s); SDL_zero(d); s.transfer_buffer = tb; s.pixels_per_row = s.rows_per_layer = (Uint32)n; d.texture = t; d.w = d.h = (Uint32)n; d.d = 1; SDL_UploadToGPUTexture(cp, &s, &d, false); SDL_EndGPUCopyPass(cp); SDL_ReleaseGPUTransferBuffer(r->dev, tb); return t;
}
// once a frame, before the passes. wait: the picture is a ticket's: it does not start without the map
static void wm_step(R *r, SDL_GPUCommandBuffer *cmd, bool wait) {
    if (!wm.none) { static const uint32_t O; wm.none = wm_put(r, cmd, &O, 1); }
    if (r->hm_stream || !r->smallp) return;
    if (!wm.tried) { wm.tried = true; wm.f = r->flora; wm.th = SDL_CreateThread(wm_make, "where", NULL); }
    if (wait && wm.th) { SDL_WaitThread(wm.th, NULL); wm.th = NULL; }
    if (!wm.tex && wm.m && SDL_GetAtomicInt(&wm.done)) wm.tex = wm_put(r, cmd, wm.m, WM_N);
}
static SDL_GPUTexture *wm_tex(const R *r) { return wm.tex ? wm.tex : wm.none ? wm.none : r->hm; }
static void wm_free(R *r) { if (wm.th) SDL_WaitThread(wm.th, NULL); if (wm.tex) SDL_ReleaseGPUTexture(r->dev, wm.tex); if (wm.none) SDL_ReleaseGPUTexture(r->dev, wm.none); SDL_free(wm.m); memset(&wm, 0, sizeof wm); }
