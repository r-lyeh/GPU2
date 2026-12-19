// bake.c: makes the files in assets/ anew from the recipes in library/, when somebody asks for it (gpu2 --bake [NAME..]). The game itself runs no recipe: it only reads what lies in assets/.
// The compiler of the recipes is inside (3rd/c2/c2.h and MIR), so nothing has to be installed. src/bake.c builds this program the first time, into .build/, and again when one of its parts is newer:
//   cc -O2 -DNDEBUG -fno-tree-sra -DC2_RPMALLOC tools/bake.c 3rd/c2/3rd/mir.c 3rd/c2/3rd/mir-gen.c 3rd/c2/3rd/c2-rpmalloc.c -lm -ldl -lpthread -o .build/bake      (Windows: tools/bake.bat)
// A new file takes the old one's place only when its recipe has run to the end; one that comes out the same is left alone.
#define C2_IMPLEMENTATION
#include "../3rd/c2/c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "deflate.h"
#include "bake.h"
#ifdef _WIN32
// (<windows.h> cannot come after c2.h: both have a TokenType. c2.h has Sleep)
__declspec(dllimport) int __stdcall CreateDirectoryA(const char *, void *); __declspec(dllimport) void *__stdcall CreateFileA(const char *, unsigned long, unsigned long, void *, unsigned long, unsigned long, void *); __declspec(dllimport) unsigned long __stdcall GetLastError(void);
#else
int flock(int, int); int mkdir(const char *, unsigned);      // (<fcntl.h> after c2.h: two of its declarations do not agree)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#include "../3rd/stb/stb_image.h"

static unsigned char *load(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); const long l = ftell(f); fseek(f, 0, SEEK_SET); unsigned char *d = (unsigned char *)malloc((size_t)l + 1);
    if (d && fread(d, 1, (size_t)l, f) != (size_t)l) { free(d); d = NULL; }
    fclose(f); *n = (size_t)l; return d;
}
static double now(void) { struct timespec t; timespec_get(&t, TIME_UTC); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
// what made it, for the next look: the version is the one the recipe had before it ran
static void record(int k, bk_sum version) {
    BkRow r[BK_N]; bk_read(r); r[k].version = version; r[k].size = bk_size(BK[k].out); r[k].content = BK[k].how == 1 ? bk_content(BK[k].out) : 0;
    const int text = BK[k].how == 1; const char *list = text ? BK_LIST : BK_MADE, *tmp = text ? BK_LIST ".new" : BK_MADE ".new"; FILE *f = fopen(tmp, "wb"); if (!f) return;
    fprintf(f, "# what made the %s here: name, version of its recipe, size, sum of a text. Written by gpu2 --bake; gpu2 looks at every start and bakes again what is missing or old\n", text ? "texts" : "files");
    for (int i = 0; i < BK_N; i++) if (r[i].version && (BK[i].how == 1) == text) fprintf(f, "%s %016llx %ld %016llx\n", BK[i].name, r[i].version, r[i].size, r[i].content); fclose(f); remove(list); rename(tmp, list);
}
static int bake(int k) {
    const bk_sum version = bk_version(k);
    const double t0 = now(); char tmp[96]; snprintf(tmp, sizeof tmp, "%s.new", BK[k].out);
    printf("%-7s %s -> %s\n", BK[k].name, BK[k].recipe, BK[k].out); fflush(stdout);
    C2 *c = C2_new(); C2_include_dir(c, "library"); C2_include_dir(c, "3rd/c2"); C2_set_opt_level(c, 3); C2_rpmalloc(c, 1);      // (rpmalloc: the recipes run on every thread there is, and all of them allocate)
    const char *err = C2_compile_file(c, BK[k].recipe); if (*err) { fprintf(stderr, "%s\n", err); C2_delete(c); return 1; }
    char *av[3] = { (char *)BK[k].recipe, tmp, NULL }; const int rc = C2_run_main(c, 2, av); fflush(stdout); C2_delete(c);
    size_t n = 0, on = 0; unsigned char *d = rc ? NULL : load(tmp, &n);
    if (!d || !n) { fprintf(stderr, "%s: the recipe failed (%d): %s stays as it was\n", BK[k].name, rc, BK[k].out); free(d); remove(tmp); return 1; }
    unsigned char *o = load(BK[k].out, &on); size_t file = on;       // (what is in them is compared, not how it was packed)
    if (o && on > 8 && !memcmp(o, "FLRZ", 4)) { unsigned size; memcpy(&size, o + 4, 4); int got = 0; char *u = stbi_zlib_decode_malloc_guesssize((const char *)o + 8, (int)on - 8, (int)size, &got); free(o); o = (unsigned char *)u; on = u ? (size_t)got : 0; }
    const int same = o && on == n && !memcmp(d, o, n); free(o); if (same) remove(tmp);
    if (!same && BK[k].pack) {                           // = tools/pack.py: "FLRZ", the size, then zlib
        size_t zn = 0; unsigned char *z = n < 0x7fffffff ? df_zlib(d, n, &zn, host_omp_run) : NULL; FILE *f = z ? fopen(tmp, "wb") : NULL; const unsigned size = (unsigned)n;
        int ok = f && fwrite("FLRZ", 1, 4, f) == 4 && fwrite(&size, 1, 4, f) == 4 && fwrite(z, 1, zn, f) == zn; if (f && fclose(f)) ok = 0;
        free(z); if (!ok) { free(d); fprintf(stderr, "%s: could not write %s\n", BK[k].name, tmp); remove(tmp); return 1; }
        file = zn + 8;
    } else if (!same) file = n;
    free(d);
    if (!same) { remove(BK[k].out); if (rename(tmp, BK[k].out)) { fprintf(stderr, "%s: could not put %s in its place (is the game open?): the new one is %s\n", BK[k].name, BK[k].out, tmp); return 1; } }
    record(k, version);
    printf("%-7s %s, %.1f MB, %.1f s\n\n", BK[k].name, same ? "the same as before" : "done", (double)file / 1e6, now() - t0); fflush(stdout); return 0;
}
// only one bakes at a time: a window and the ticket server may start together
#define LOCK ".build/bake.lock"
static void lock_(void) {      // (the system's own lock: it goes when this program ends, however it ends)
#ifdef _WIN32
    CreateDirectoryA(".build", NULL);
    for (int said = 0; CreateFileA(LOCK, 0x40000000ul, 0, NULL, 4, 0x04000080ul, NULL) == (void *)(size_t)-1; Sleep(500)) { const unsigned long e = GetLastError(); if (e != 32 && e != 5) return; if (!said) { printf("somebody else is baking: waiting\n"); fflush(stdout); said = 1; } }
#else
    mkdir(".build", 0777); FILE *q = fopen(LOCK, "ab"); if (!q) return; const int f = fileno(q); if (flock(f, 2 | 4)) { printf("somebody else is baking: waiting\n"); fflush(stdout); flock(f, 2); }
#endif
}
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);      // (gpu2 reads along and draws a bar: "[12/319] ..." is how far a recipe is)
    int bad = 0, all = argc < 2, needed = 0;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "list")) {
        printf("gpu2 --bake [NAME..]: the files in assets/ anew from their recipes; all of them without a name (a text that was changed by hand only by its name).\n\n"); BkRow r[BK_N]; bk_read(r);
        for (int j = 0; j < BK_N; j++) printf("  %-8s %-20s %s: %s\n", BK[j].name, BK[j].out, BK[j].what, BK_WHY[bk_look(j, &r[j])]); printf("  worlds   the last three together\n  needed   (before names) only those that are missing or old\n"); return 0; }
    lock_();
    for (int i = 1; i < argc; i++) {
        int k = 0; while (k < BK_N && strcmp(argv[i], BK[k].name)) k++;
        if (!strcmp(argv[i], "worlds")) { for (int j = 0; j < BK_N; j++) if (BK[j].how == 1) bad += bake(j); }
        else if (!strcmp(argv[i], "all")) all = 1;
        else if (!strcmp(argv[i], "needed")) { needed = 1; if (i == argc - 1) all = 1; }
        else if (k == BK_N) { fprintf(stderr, "gpu2 --bake: %s? (gpu2 --bake list)\n", argv[i]); bad++; }
        else { BkRow r[BK_N]; bk_read(r); if (needed && bk_look(k, &r[k]) == BK_FRESH) printf("%-7s is up to date already\n", BK[k].name); else bad += bake(k); }
    }
    if (all) for (int k = 0; k < BK_N; k++) {
        BkRow r[BK_N]; bk_read(r); const int s = bk_look(k, &r[k]); if (s == BK_NO_RECIPE || (needed && (s == BK_FRESH || s == BK_BY_HAND || BK[k].how == 2))) continue;
        if (BK[k].how == 1 && s != BK_MISSING && bk_content(BK[k].out) != r[k].content) { printf("%-7s %s was changed by hand: it stays (gpu2 --bake %s makes it anew)\n", BK[k].name, BK[k].out, BK[k].name); continue; }
        bad += bake(k);
    }
    if (bad) fprintf(stderr, "%d of them failed\n", bad);
    return bad != 0;
}
