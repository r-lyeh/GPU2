// bake.c: the files in assets/ and their recipes in library/ (part of demo.c). `gpu2 --bake [NAME..]` makes them anew; at every start bk_start looks whether one is missing or its recipe has changed since it was made
// (tools/bake.h: versions, assets/baked*.txt), and has those made first. The work is done by a program of its own, tools/bake.c, with the compiler of the recipes inside: it is built the first time, and again when one of its parts is newer.
#include "../tools/bake.h"
static bool bk_serves;                                          // (the ticket server gives its sign of life while it waits)
static SDL_GPUDevice *bk_dev; static SDL_Window *bk_win;          // where it is shown: the loading screen of demo.c (start_gpu), the same that tells of the shaders
static char bk_say[64]; static float bk_done, bk_part, bk_all;    // seconds of work: behind us, of what is being made, in all. As they were on one computer: only their shares matter
static struct { int at, of; char what[60]; Uint64 t0; } bk_now;
static float bk_cost(int k) { static const struct { const char *name; float s; } C[] = { { "flora", 30.0f }, { "ground", 1.0f }, { "caustics", 4.4f }, { "lace", 2.3f }, { "sounds", 2.4f }, { "corner", 3.7f } }; for (int i = 0; i < 6; i++) if (!strcmp(C[i].name, BK[k].name)) return C[i].s; return 0.1f; }
static void bk_hear(char *l) {      // a line of a recipe: "[12/319] oak a  9.1 m high .."
    int a, b, n = 0; char *q = strchr(l, '['); if (!q || sscanf(q, "[%d/%d]%n", &a, &b, &n) != 2 || !n || b < 1) return; bk_now.at = a; bk_now.of = b; q += n; while (*q == ' ') q++;
    char *e = strstr(q, "  "), *comma = strchr(q, ','); if (comma && (!e || comma < e)) e = comma; for (char *d = q; *d; d++) if (*d >= '0' && *d <= '9') { if (!e || d < e) e = d; break; } size_t m = e ? (size_t)(e - q) : strlen(q); while (m && q[m - 1] == ' ') m--; if (m > 40) m = 40; memcpy(bk_now.what, q, m); bk_now.what[m] = 0;      // (its name alone)
}
static int bk_pump(void) {      // 0: go on. 1: somebody wants to start without it, 2: or not at all
    if (bk_serves) mc_alive();
    if (!bk_dev) return 0;
    SDL_PumpEvents(); if (SDL_HasEvent(SDL_EVENT_QUIT)) return 2; int out = 0; for (SDL_Event e; SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN) > 0;) if (e.key.key == SDLK_ESCAPE) out = 1;
    static Uint64 last; const Uint64 t = SDL_GetTicks(); if (t - last < 100 && last) return out; last = t;
    const float s = (float)(t - bk_now.t0) * 1e-3f, f = bk_now.of ? (float)bk_now.at / (float)bk_now.of : 1.0f - expf(-s / fmaxf(bk_part, 0.1f)), bar = (bk_done + bk_part * fminf(f, 1.0f)) / fmaxf(bk_all, 0.1f); start_bar = fmaxf(start_bar, bar);      // (never back)
    if (bk_now.of) snprintf(start_more, sizeof start_more, "%s  %d of %d", bk_now.what, bk_now.at, bk_now.of); else snprintf(start_more, sizeof start_more, "%.0f s", (double)s);
    snprintf(start_hint, sizeof start_hint, "Esc: start without it"); start_gpu(bk_dev, bk_win, bk_say); return out;
}
static int bk_run(const char *const *args, bool listen) {      // to its end. listen: its lines are read (and passed on) for the bar. -1: somebody did not want to wait
    SDL_PropertiesID o = SDL_CreateProperties(); SDL_SetPointerProperty(o, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args); if (listen) { SDL_SetNumberProperty(o, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP); SDL_SetBooleanProperty(o, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true); }
    SDL_Process *q = SDL_CreateProcessWithProperties(o); SDL_DestroyProperties(o); if (!q) { SDL_Log("gpu2: %s: %s", args[0], SDL_GetError()); return 1; }
    SDL_IOStream *in = listen ? SDL_GetProcessOutput(q) : NULL; char l[400]; int n = 0, rc = 1, stop = 0; bk_now.t0 = SDL_GetTicks();
    for (bool over = false; !over && !stop;) {
        over = SDL_WaitProcess(q, false, &rc); char d[2048]; size_t got; while (in && (got = SDL_ReadIO(in, d, sizeof d)) > 0) { fwrite(d, 1, got, stdout); for (size_t i = 0; i < got; i++) if (d[i] == '\n' || d[i] == '\r') { l[n] = 0; if (n) { bk_hear(l); if (strstr(l, "error") || !strncmp(l, "time:", 5)) SDL_Log("  %s", l); } n = 0; } else if (n < 399) l[n++] = d[i]; }
        stop = bk_pump(); if (!over && !stop) SDL_Delay(20);
    }
    if (listen) fflush(stdout); if (stop) { SDL_KillProcess(q, true); SDL_WaitProcess(q, true, &rc); } SDL_DestroyProcess(q); if (stop == 2) start_pump(); return stop ? -1 : rc;      // (start_pump leaves the program)
}
#ifdef _WIN32
static const char *const BK_EXE = ".build/bake.exe", *const BK_RUN = ".build\\bake.exe"; static const char *const BK_MAKE[] = { "cmd.exe", "/c", "tools\\bake.bat > .build\\bake.log 2>&1", NULL };
#else
static const char *const BK_EXE = ".build/bake", *const BK_RUN = ".build/bake"; static const char *const BK_MAKE[] = { "/bin/sh", "-c", "mkdir -p .build && cc -O2 -w -DNDEBUG -fno-tree-sra -DC2_RPMALLOC tools/bake.c 3rd/c2/3rd/mir.c 3rd/c2/3rd/mir-gen.c 3rd/c2/3rd/c2-rpmalloc.c -lm -ldl -lpthread -o .build/bake > .build/bake.log 2>&1", NULL };
#endif
static int bk_missing;      // (a part of the baker that is not here)
static bool bk_old_baker(void) {
    static const char *const PART[] = { "tools/bake.c", "tools/bake.h", "tools/deflate.h", "3rd/c2/c2.h", "3rd/c2/3rd/mir.c", "3rd/c2/3rd/mir.h", "3rd/c2/3rd/mir-gen.c", "3rd/c2/3rd/c2-rpmalloc.c" }; SDL_PathInfo e, p; const bool have = SDL_GetPathInfo(BK_EXE, &e); bool old = !have; bk_missing = 0;
    for (int i = 0; i < 8; i++) { if (!SDL_GetPathInfo(PART[i], &p)) { if (have) continue; SDL_Log("gpu2: no baker, and %s is not here to build it (start gpu2 in its own folder)", PART[i]); bk_missing = 1; return true; } if (have && p.modify_time > e.modify_time) old = true; } return old;
}
static int bk_baker(void) {      // the baker, built when it must be. 0: it is there
    if (!bk_old_baker()) return 0; if (bk_missing) return 1; SDL_Log("gpu2: building the baker (a minute or two, only when it has changed)"); snprintf(bk_say, sizeof bk_say, "building the baker, only this once"); SDL_CreateDirectory(".build");
    const int rc = bk_run(BK_MAKE, false); if (rc > 0) {      // (what the compiler said)
        SDL_Log("gpu2: could not build the baker (.build/bake.log):"); size_t n = 0; char *t = (char *)SDL_LoadFile(".build/bake.log", &n); int said = 0; for (char *l = t, *e; l && *l && said < 6; l = e) { e = l + strcspn(l, "\r\n"); const char c = *e; *e = 0; if (strstr(l, "error") || strstr(l, "no Visual")) { SDL_Log("  %.300s", l); said++; } if (c) e++; } SDL_free(t); }
    return rc;
}
#define BK_GAVE_UP ".build/bake_failed.txt"      // a recipe that did not run is not tried again at every start, only when it has changed
static int bk_command(int argc, char **argv, int at) {
    const char *a[24] = { BK_RUN }; int n = 1; for (int i = at + 1; i < argc && n < 22; i++) { const size_t l = strspn(argv[i], "abcdefghijklmnopqrstuvwxyz"); if (!l || argv[i][l] || l > 20) { printf("gpu2 --bake: %s? (gpu2 --bake list)\n", argv[i]); return 1; } a[n++] = argv[i]; }
    SDL_RemovePath(BK_GAVE_UP); const int rc = bk_baker(); if (rc) return 1; fflush(stdout); return bk_run(a, false) != 0;
}
static bool bk_gave_up(int k, bk_sum v, bool set) {
    char l[80]; snprintf(l, sizeof l, "%s %016llx\n", BK[k].name, v); size_t n = 0; char *t = (char *)SDL_LoadFile(BK_GAVE_UP, &n); const bool is = t && strstr(t, l); SDL_free(t);
    if (set && !is) { FILE *f = fopen(BK_GAVE_UP, "ab"); if (f) { fputs(l, f); fclose(f); } } return is;
}
static SDL_GPUDevice *bk_start(bool serves, SDL_Window *win, bool debug, int argc, char **argv) {      // the device that it was shown with, for r_create (NULL: nothing to make, or no window)
    const Uint64 t0 = SDL_GetTicksNS(); BkRow r[BK_N]; bk_read(r); int todo[BK_N], n = 0;
    for (int k = 0; k < BK_N; k++) {
        if (BK[k].how == 2) { bool asked = false; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], BK[k].out)) asked = true; if (!asked) continue; }
        const int s = bk_look(k, &r[k]); if (s == BK_FRESH || s == BK_NO_RECIPE) continue;
        if (s == BK_BY_HAND) { if (r[k].version) SDL_Log("gpu2: %s: %s. It stays (gpu2 --bake %s makes it anew)", BK[k].out, BK_WHY[s], BK[k].name); continue; }
        if (bk_gave_up(k, bk_version(k), false)) { SDL_Log("gpu2: %s: %s, but this recipe has failed before (gpu2 --bake %s tries again)", BK[k].out, BK_WHY[s], BK[k].name); continue; }
        SDL_Log("gpu2: %s: %s: it is made anew", BK[k].out, BK_WHY[s]); todo[n++] = k; bk_all += bk_cost(k);
    }
    if (!n) { const double ms = (double)(SDL_GetTicksNS() - t0) * 1e-6; if (ms > 60.0) SDL_Log("gpu2: assets/ looked through in %.0f ms", ms); return NULL; }
    bk_serves = serves; if (win) { bk_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, debug, NULL); if (bk_dev && !SDL_ClaimWindowForGPUDevice(bk_dev, win)) { SDL_DestroyGPUDevice(bk_dev); bk_dev = NULL; } bk_win = win; start_bar = 0.0f; }
    int rc = 0; if (bk_old_baker()) { bk_part = 75.0f; bk_all += bk_part; rc = bk_baker(); bk_done += bk_part; } if (rc > 0) for (int i = 0; i < n; i++) bk_gave_up(todo[i], bk_version(todo[i]), true);      // (no compiler here, for one: not at every start)
    for (int i = 0; i < n && !rc; i++) {
        const int k = todo[i]; if (n > 1) snprintf(bk_say, sizeof bk_say, "making %s, %d of %d files", BK[k].out, i + 1, n); else snprintf(bk_say, sizeof bk_say, "making %s", BK[k].out);
        SDL_zero(bk_now); bk_part = bk_cost(k); const bk_sum v = bk_version(k); const char *const a[] = { BK_RUN, "needed", BK[k].name, NULL }; const Uint64 t = SDL_GetTicks(); rc = bk_run(a, true); bk_done += bk_part;
        if (rc > 0) { SDL_Log("gpu2: %s could not be made%s", BK[k].out, bk_there(BK[k].out) ? ": the old one stays" : ""); bk_gave_up(k, v, true); rc = 0; } else if (!rc) SDL_Log("gpu2: %s made in %.1f s", BK[k].out, (double)(SDL_GetTicks() - t) * 1e-3);
    }
    if (rc < 0) SDL_Log("gpu2: not waited for: it starts with what there is"); start_bar = -1.0f; start_more[0] = start_hint[0] = 0; return bk_dev;
}
