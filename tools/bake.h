// bake.h: which files in assets/ are made by recipes, and whether they still are what the recipes would make. Shared by the baker (tools/bake.c) and the game (src/bake.c, which looks at every start).
// The version of a recipe is a sum over its text and that of all it imports, without comments, spaces and line ends: a comment changes nothing. assets/baked.txt and baked_here.txt keep, for each file, the version that made it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define BK_RULES 1                      // (one more when the baker itself makes other files of the same recipes)
#define BK_LIST "assets/baked.txt"           // of the texts: they are in git, and so is this
#define BK_MADE "assets/baked_here.txt"      // of the rest: not in git, as they are not (each computer makes its own)
static const struct { const char *name, *recipe, *out; int pack, how; const char *what; } BK[] = {      // how: 1: a text, which people change by hand: such a one is never written over unasked. 2: only made when somebody wants it
    { "flora",  "library/scene/flora.c2",  "assets/flora.bin",  1, 0, "trees, plants, ruins, castles, all that stands on the land" },
    { "ground", "library/scene/ground.c2", "assets/ground.bin", 1, 0, "forest floor, soil, road and pebbles, for the land" },
    { "caustics", "library/scene/caustics.c2", "assets/caustics.bin", 1, 0, "the net of light under water" },
    { "lace", "library/scene/lace.c2", "assets/lace.bin", 1, 0, "the net that foam wears down to" },
    { "sounds", "library/scene/sounds.c2", "assets/sounds.bin", 1, 0, "the 67 sounds" },
    { "corner", "library/scene/corner.c2", "assets/corner.glb", 0, 2, "a street corner (a model to look at, made when asked for)" },
    { "world",  "library/world/valley.c2", "assets/world.txt",  0, 1, "the valley (a text)" },
    { "lake",   "library/world/lake.c2",   "assets/lake.txt",   0, 1, "the lake (a text)" },
    { "north",  "library/world/north.c2",  "assets/north.txt",  0, 1, "the moor (a text)" } };
enum { BK_N = sizeof BK / sizeof *BK, BK_FILES = 256 };
enum { BK_FRESH, BK_MISSING, BK_OLD, BK_FOREIGN, BK_BY_HAND, BK_NO_RECIPE };      // as it should be; not there; the recipe has changed since; not the file that was baked, or nobody knows who made it; its recipe has changed but so has the text, by hand; no recipe here
static const char *const BK_WHY[] = { "up to date", "missing", "its recipe has changed", "not the file that was baked", "its recipe has changed, but so has the file, by hand", "no recipe here" };

typedef unsigned long long bk_sum;
static bk_sum bk_add(bk_sum h, unsigned char c) { return (h ^ c) * 1099511628211ull; }
static char *bk_text(const char *p, long *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); const long l = ftell(f); fseek(f, 0, SEEK_SET); char *d = l >= 0 ? (char *)malloc((size_t)l + 1) : NULL;
    if (d && fread(d, 1, (size_t)l, f) != (size_t)l) { free(d); d = NULL; } fclose(f); if (d) { d[l] = 0; if (n) *n = l; } return d;
}
static int bk_there(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
typedef struct BkSeen { char p[BK_FILES][160]; int n; } BkSeen;
static bk_sum bk_walk(BkSeen *s, const char *path, bk_sum h) {      // the file and, where it names them, those it imports, each once
    for (int i = 0; i < s->n; i++) if (!strcmp(s->p[i], path)) return h; if (s->n >= BK_FILES || strlen(path) > 159) return h; strcpy(s->p[s->n++], path);
    char *t = bk_text(path, NULL); if (!t) return bk_add(h, 1); int gap = 0; char last = '\n';
    for (const char *q = t; *q;) {
        if (q[0] == '/' && q[1] == '/') { while (*q && *q != '\n') q++; continue; }
        if (q[0] == '/' && q[1] == '*') { for (q += 2; *q && !(q[0] == '*' && q[1] == '/'); q++) {} if (*q) q += 2; gap = 1; continue; }
        if (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') { gap = 1; if (*q == '\n') last = '\n'; q++; continue; }
        if (gap) { h = bk_add(h, ' '); gap = 0; }
        if (*q == '#' && last == '\n') {                    // #import "core/kit", #include "../x.h": what cannot be found belongs to the compiler (runtime, <math.h>)
            const char *e = q + strcspn(q, "\n"), *a = (const char *)memchr(q, '"', (size_t)(e - q)), *b = a ? (const char *)memchr(a + 1, '"', (size_t)(e - a - 1)) : NULL;
            if (b && b - a - 1 < 100 && (!strncmp(q + 1, "import", 6) || !strncmp(q + 1, "include", 7) || !strncmp(q + 1, "embed", 5))) {
                char name[104], to[300]; memcpy(name, a + 1, (size_t)(b - a - 1)); name[b - a - 1] = 0; const char *cut = strrchr(path, '/'); const int dir = cut ? (int)(cut - path + 1) : 0; int found = 0;
                for (int k = 0; k < 4 && !found; k++) { snprintf(to, sizeof to, k < 2 ? "%.*s%s%s" : "%.*slibrary/%s%s", k < 2 ? dir : 0, path, name, k & 1 ? "" : ".c2"); found = bk_there(to); }
                if (found && strlen(to) < 160) h = bk_walk(s, to, h); }
        }
        last = *q;
        if (*q == '"' || *q == '\'') { const char k = *q; h = bk_add(h, (unsigned char)*q++); while (*q && *q != k && *q != '\n') { if (*q == '\\' && q[1]) h = bk_add(h, (unsigned char)*q++); h = bk_add(h, (unsigned char)*q++); } if (*q == k) h = bk_add(h, (unsigned char)*q++); continue; }
        h = bk_add(h, (unsigned char)*q++);
    }
    free(t); return h;
}
static bk_sum bk_version(int k) { if (!bk_there(BK[k].recipe)) return 0; BkSeen *s = (BkSeen *)calloc(1, sizeof *s); if (!s) return 0; bk_sum h = bk_walk(s, BK[k].recipe, 14695981039346656037ull + BK_RULES); free(s); return h ? h : 1; }
static bk_sum bk_content(const char *p) { long n = 0; char *t = bk_text(p, &n); if (!t) return 0; bk_sum h = 14695981039346656037ull; for (long i = 0; i < n; i++) if (t[i] != '\r') h = bk_add(h, (unsigned char)t[i]); free(t); return h ? h : 1; }      // (of a text: git may change its line ends)
static long bk_size(const char *p) { FILE *f = fopen(p, "rb"); if (!f) return -1; fseek(f, 0, SEEK_END); const long n = ftell(f); fclose(f); return n; }

typedef struct BkRow { bk_sum version, content; long size; } BkRow;      // version 0: not in the list
static void bk_read(BkRow r[BK_N]) {
    memset(r, 0, BK_N * sizeof *r); char l[300], name[40];
    for (int e = 0; e < 2; e++) { FILE *f = fopen(e ? BK_MADE : BK_LIST, "rb"); if (!f) continue;
    while (fgets(l, sizeof l, f)) { BkRow q = { 0 }; if (l[0] == '#' || sscanf(l, "%39s %llx %ld %llx", name, &q.version, &q.size, &q.content) != 4) continue; for (int k = 0; k < BK_N; k++) if (!strcmp(name, BK[k].name) && e == (BK[k].how != 1)) r[k] = q; }
    fclose(f); }
}
static int bk_look(int k, const BkRow *r) {
    const bk_sum v = bk_version(k); const long n = bk_size(BK[k].out); if (!v) return BK_NO_RECIPE; if (n <= 0) return BK_MISSING;
    if (BK[k].how == 1) return r->version == v ? BK_FRESH : r->version && bk_content(BK[k].out) == r->content ? BK_OLD : BK_BY_HAND;
    return r->version != v ? r->version ? BK_OLD : BK_FOREIGN : r->size != n ? BK_FOREIGN : BK_FRESH;
}
