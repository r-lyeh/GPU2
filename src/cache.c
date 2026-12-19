// cache.c: what a generator has made, kept on the disk (part of gpu.c). A file is
//   .cache/v1/GENERATOR-VERSION/WORLD/0f/0f372abc739ac001.EXT
// so all of an old format, of an old generator or of a world can be thrown away as one folder. The name is a hash of everything the thing was made from: change that, and it is looked for under
// another name. So nothing old is ever taken for new, and nobody has to say what has changed. All of .cache can be deleted at any time.
// Another format of these files: CC_FORMAT. A generator that makes something else from the same input: its own number (GD_GEN in ground.c).
#define CC_FORMAT "v1"
#define CC_ROOT ".cache"
#define CC_MB 512                       // the most it holds, unless --cache says otherwise; 0: none
extern unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);      // (stb_image_write.h, further down in gpu.c)
static struct { int mb; char world[48]; SDL_AtomicInt hit, made, bad, tmp; SDL_Thread *th; SDL_AtomicInt quit; } cc = { .mb = CC_MB };

static uint64_t cc_hash(uint64_t h, const void *p, size_t n) {      // (start with 0; FNV's way, eight bytes at a time and stirred)
    const uint8_t *b = (const uint8_t *)p; h ^= 0xcbf29ce484222325ull + n;
    for (; n >= 8; n -= 8, b += 8) { uint64_t v; memcpy(&v, b, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    uint64_t v = 0; memcpy(&v, b, n); h = (h ^ v) * 0x9E3779B97F4A7C15ull; return h ^ (h >> 32);
}
static void cc_path(char *o, size_t n, const char *gen, uint64_t key, const char *ext) {
    SDL_snprintf(o, n, CC_ROOT "/" CC_FORMAT "/%s/%s/%02x/%016llx.%s", gen, cc.world, (unsigned)(key >> 56), (unsigned long long)key, ext);
}
// a file: "GPU2", how much it is unpacked, a hash of that, 8 bytes for the generator's own use, then a zlib stream. What is packed are 16-bit values: each less the one before, the low bytes first and then the high ones
typedef struct CcHead { char tag[4]; uint32_t size; uint64_t sum; uint32_t own[2]; } CcHead;
static bool cc_load(const char *gen, uint64_t key, const char *ext, uint16_t *out, size_t n, uint32_t own[2]) {      // n: values
    if (cc.mb <= 0) return false;
    char p[256]; cc_path(p, sizeof p, gen, key, ext); size_t size = 0; uint8_t *f = (uint8_t *)SDL_LoadFile(p, &size); if (!f) return false;
    CcHead h; bool ok = size > sizeof h; uint8_t *t = NULL;
    if (ok) { memcpy(&h, f, sizeof h); ok = !memcmp(h.tag, "GPU2", 4) && h.size == n * 2 && (t = (uint8_t *)SDL_malloc(n * 2)) != NULL; }
    if (ok) ok = stbi_zlib_decode_buffer((char *)t, (int)(n * 2), (const char *)f + sizeof h, (int)(size - sizeof h)) == (int)(n * 2);
    if (ok) { uint16_t was = 0; for (size_t i = 0; i < n; i++) out[i] = was = (uint16_t)(was + (uint16_t)(t[i] | t[n + i] << 8)); ok = cc_hash(0, out, n * 2) == h.sum; }
    if (ok) { own[0] = h.own[0]; own[1] = h.own[1]; SDL_AddAtomicInt(&cc.hit, 1); } else SDL_AddAtomicInt(&cc.bad, 1);      // (half a file, or not one of ours: it is made again and written over)
    SDL_free(t); SDL_free(f); return ok;
}
static void cc_save(const char *gen, uint64_t key, const char *ext, const uint16_t *v, size_t n, const uint32_t own[2]) {
    if (cc.mb <= 0) return;
    uint8_t *t = (uint8_t *)SDL_malloc(n * 2); if (!t) return;
    uint16_t was = 0; for (size_t i = 0; i < n; i++) { const uint16_t d = (uint16_t)(v[i] - was); was = v[i]; t[i] = (uint8_t)d; t[n + i] = (uint8_t)(d >> 8); }
    int zn = 0; uint8_t *z = stbi_zlib_compress(t, (int)(n * 2), &zn, 5); SDL_free(t); if (!z) return;
    CcHead h = { { 'G', 'P', 'U', '2' }, (uint32_t)(n * 2), cc_hash(0, v, n * 2), { own[0], own[1] } };
    uint8_t *f = (uint8_t *)SDL_malloc(sizeof h + (size_t)zn);
    if (f) {
        memcpy(f, &h, sizeof h); memcpy(f + sizeof h, z, (size_t)zn);
        char p[256], q[300]; cc_path(p, sizeof p, gen, key, ext); char *cut = SDL_strrchr(p, '/'); *cut = 0; SDL_CreateDirectory(p); *cut = '/';      // (the folders above it too)
        SDL_snprintf(q, sizeof q, "%s.%llx-%d.tmp", p, (unsigned long long)SDL_GetPerformanceCounter(), SDL_AddAtomicInt(&cc.tmp, 1));      // under another name first: a file is there as a whole or not at all, and two programs may write the same one
        if (SDL_SaveFile(q, f, sizeof h + (size_t)zn)) { if (SDL_RenamePath(q, p)) SDL_AddAtomicInt(&cc.made, 1); else SDL_RemovePath(q); } else SDL_RemovePath(q);
        SDL_free(f);
    }
    free(z);                                                    // (= STBIW_FREE)
}
// at the start, by a thread: more than it may hold? Then the files written longest ago go, down to four fifths of that
typedef struct CcFile { Sint64 t; Uint64 size; char *path; } CcFile;
static int SDLCALL cc__older(const void *a, const void *b) { const Sint64 x = ((const CcFile *)a)->t, y = ((const CcFile *)b)->t; return x < y ? -1 : x > y; }
static int cc__trim(void *u) {
    (void)u; SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    int n = 0, k = 0; char **g = SDL_GlobDirectory(CC_ROOT, NULL, 0, &n); if (!g) return 0;
    CcFile *f = (CcFile *)SDL_calloc((size_t)n + 1, sizeof *f); Uint64 sum = 0; const Uint64 most = (Uint64)cc.mb << 20;
    for (int i = 0; f && i < n && !SDL_GetAtomicInt(&cc.quit); i++) {
        char p[400]; SDL_snprintf(p, sizeof p, CC_ROOT "/%s", g[i]); SDL_PathInfo in; if (!SDL_GetPathInfo(p, &in) || in.type != SDL_PATHTYPE_FILE) continue;
        f[k].t = in.modify_time; f[k].size = in.size; f[k].path = g[i]; sum += in.size; k++;
    }
    if (f && sum > most) {
        SDL_qsort(f, (size_t)k, sizeof *f, cc__older); int gone = 0;
        for (; gone < k && sum > most / 5 * 4 && !SDL_GetAtomicInt(&cc.quit); gone++) { char p[400]; SDL_snprintf(p, sizeof p, CC_ROOT "/%s", f[gone].path); if (SDL_RemovePath(p)) sum -= f[gone].size; }
        SDL_Log("gpu2: " CC_ROOT " was full (%d MB): %d old files deleted", cc.mb, gone);
    }
    SDL_free(f); SDL_free(g); return 0;
}
static int cc_drop(const char *gen) {      // all that a generator has here, of every world
    char d[200], p[500]; SDL_snprintf(d, sizeof d, CC_ROOT "/" CC_FORMAT "/%s", gen); int n = 0, k = 0; char **g = SDL_GlobDirectory(d, NULL, 0, &n);
    for (int i = 0; g && i < n; i++) { SDL_snprintf(p, sizeof p, "%s/%s", d, g[i]); SDL_PathInfo in; if (SDL_GetPathInfo(p, &in) && in.type == SDL_PATHTYPE_FILE && SDL_RemovePath(p)) k++; }
    SDL_free(g); return k;
}
static void cc_start(const char *world, int mb) {      // world: the path of its description; its name alone counts. mb: 0 for the usual, below 0 for none
    const char *a = world ? world : "", *s = SDL_strrchr(a, '/'), *b = SDL_strrchr(a, '\\'); if (b > s || !s) s = b ? b : s; if (s) a = s + 1;
    int n = 0; for (; a[n] && a[n] != '.' && n < (int)sizeof cc.world - 1; n++) cc.world[n] = SDL_isalnum((unsigned char)a[n]) || a[n] == '-' ? a[n] : '_'; cc.world[n] = 0; if (!n) SDL_strlcpy(cc.world, "land", sizeof cc.world);
    cc.mb = mb < 0 ? 0 : mb ? mb : CC_MB; if (cc.mb > 0 && !cc.th) { SDL_SetAtomicInt(&cc.quit, 0); cc.th = SDL_CreateThread(cc__trim, "cache", NULL); }
}
static void cc_stop(void) { if (cc.th) { SDL_SetAtomicInt(&cc.quit, 1); SDL_WaitThread(cc.th, NULL); cc.th = NULL; } }
