// keep.c: the land, kept on the disk (part of gpu.c). The courses of the rivers, the heights, the caves, and all that people have built and walked: some seconds of work that comes out the same each time.
// What is kept are the variables it all lives in, as they are (geo_land_each in terrain.c, and the list below), and the height map. The name of the file is a hash of what the land is made from: the world's
// description, the map of the rain, and the build of the program. So whatever is changed, in the world or in the code, the land is made anew, and the file of before is thrown away
#define KP_GEN "land-1"
bool geo_land_each(bool in, void (*f)(void *u, void *p, size_t n), void *u); const char *geo_build(void);
static struct { SDL_Thread *th; uint16_t *v; size_t n; uint64_t key; } kp;
static void kp_hash(void *u, void *p, size_t n) { uint64_t *h = (uint64_t *)u; *h = cc_hash(*h, p, n); }
static void kp_size(void *u, void *p, size_t n) { (void)p; *(size_t *)u += (n + 1) & ~(size_t)1; }
static void kp_put(void *u, void *p, size_t n) { uint8_t **a = (uint8_t **)u; memcpy(*a, p, n); *a += (n + 1) & ~(size_t)1; }
static void kp_get(void *u, void *p, size_t n) { uint8_t **a = (uint8_t **)u; memcpy(p, *a, n); *a += (n + 1) & ~(size_t)1; }
static bool kp_each(void (*f)(void *u, void *p, size_t n), void *u) {
    if (!wy_damp) wy_damp = (uint8_t *)SDL_calloc((size_t)WY * WY, 1);
    if (!wy_damp || !geo_land_each(false, f, u)) return false;
#define V(x) f(u, (void *)&(x), sizeof (x))
    V(wo); V(wo_nshaft); V(wo_shaft); V(wo_ncen); V(wo_cen); V(wo_lake); V(wo_nhall); V(wo_hall); V(wo_cave_at); V(wo_nmouth); V(wo_mouth); V(pl_all); V(pl_court);
    V(wy_nthing); V(wy_thing); V(wy_nfield); V(wy_field); V(wy_farm); V(wy_hamlet); V(wy_bridge); V(wy_old); V(wy_oldw); V(wy_nfort); V(wy_fort); V(wy_light); V(wy_ntower); V(wy_tower); V(wy_pier); V(wy_shelf); V(wy_npool); V(wy_pool);
    V(wy_hammer); V(wy_mill); V(wy_crypt); V(wy_paddock); V(wy_nwall); V(wy_wall); V(wy_ngarden); V(wy_garden); V(wy_parcel); V(wy_pc); V(wy_nreaped); V(wy_reaped); V(wy_down); V(wy_nburg); V(wy_burg);
#undef V
    f(u, wy_damp, (size_t)WY * WY); return true;
}
static uint64_t kp_key(void) {
    uint64_t h = 0; const char *a = geo_build(), *b = __DATE__ " " __TIME__; h = cc_hash(h, a, strlen(a)); h = cc_hash(h, b, strlen(b)); geo_land_each(true, kp_hash, &h);
#define V(x) h = cc_hash(h, &(x), sizeof (x))
    V(wo); V(wo_box); V(wo_arch); V(pl_n); h = cc_hash(h, pl_all, (size_t)pl_n * sizeof *pl_all); V(fl_nstand); h = cc_hash(h, fl_stands, (size_t)fl_nstand * sizeof *fl_stands); V(fl_oldw);
#undef V
    return r__ero ? cc_hash(h, r__ero, r__ero_n) : h;
}
static uint16_t *kp_load(uint64_t key) {               // the height map, and all the variables as they were
    size_t n = (size_t)GEO_HM * GEO_HM * 2; const size_t map = n; uint32_t own[2]; if (cc.mb <= 0 || !kp_each(kp_size, &n)) return NULL;
    const Uint64 t0 = SDL_GetTicks(); uint16_t *v = (uint16_t *)SDL_malloc(n), *px = (uint16_t *)SDL_malloc(map); const bool ok = v && px && cc_load(KP_GEN, key, "land", v, n / 2, own);
    if (ok) { memcpy(px, v, map); uint8_t *a = (uint8_t *)v + map; kp_each(kp_get, &a); geo_set_damp(wy_damp, WY); SDL_Log("gpu2: the land: from the disk, %d things, in %llu ms", wy_nthing, (unsigned long long)(SDL_GetTicks() - t0)); } else { SDL_free(px); px = NULL; }
    SDL_free(v); return px;
}
static int SDLCALL kp_write(void *arg) { (void)arg; SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); char g[80]; SDL_snprintf(g, sizeof g, KP_GEN "/%s", cc.world); cc_drop(g); const uint32_t own[2] = { 0, 0 }; cc_save(KP_GEN, kp.key, "land", kp.v, kp.n, own); SDL_free(kp.v); kp.v = NULL; return 0; }
static void kp_stop(void) { if (kp.th) SDL_WaitThread(kp.th, NULL); kp.th = NULL; }
static void kp_save(uint64_t key, const uint16_t *px) {      // (packed and written by a thread of its own)
    kp_stop(); size_t n = (size_t)GEO_HM * GEO_HM * 2; const size_t map = n; if (cc.mb <= 0 || !px || !kp_each(kp_size, &n) || !(kp.v = (uint16_t *)SDL_calloc(n, 1))) return;
    memcpy(kp.v, px, map); uint8_t *a = (uint8_t *)kp.v + map; kp_each(kp_put, &a); kp.n = n / 2; kp.key = key; kp.th = SDL_CreateThread(kp_write, "land kept", NULL); if (!kp.th) kp_write(NULL);
}
