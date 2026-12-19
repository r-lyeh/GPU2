// mcp.c: gpu2 --mcp (part of demo.c). An MCP server on stdin and stdout, for Claude and its like: a thin front of the ticket channel (src/serve.c). A tool's call becomes a ticket, the ticket's log and pictures come back.
// It draws nothing and has no window; it stays while the program is built anew and started again. What it may do is the list of serve.c and no more: nothing goes through a shell but Make.bat (or make).
//   To install it: gpu2.mcpb, docs/MCP.md. By hand, in Claude Desktop, Settings, Developer, Edit config:   { "mcpServers": { "gpu2": { "command": "C:\\prj\\gpu2\\gpu2.exe", "args": ["--mcp"] } } }
// The window that somebody plays in can be looked at (`live`), not steered.
#ifdef _WIN32
#include <fcntl.h>
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif
#include "../3rd/stb/stb_image.h"
#define MC_WAIT 45.0                                            // (s) longer than that a call does not wait: the job goes on, and `job` asks for it
typedef struct McText { char *p; size_t n, cap; } McText;
static void mc_put(McText *t, const char *s, size_t n) { if (t->n + n + 1 > t->cap) { t->cap = 2 * t->cap + n + 256; t->p = (char *)SDL_realloc(t->p, t->cap); } memcpy(t->p + t->n, s, n); t->n += n; t->p[t->n] = 0; }
static void mc_add(McText *t, const char *fmt, ...) { char b[1200]; va_list ap; va_start(ap, fmt); const int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap); if (n > 0) mc_put(t, b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1); }
static void mc_quote(McText *t, const char *s) {                // as a string of JSON
    mc_put(t, "\"", 1); for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { char e[2] = { '\\', *s }; mc_put(t, e, 2); } else if (c == '\n') mc_put(t, "\\n", 2); else if (c < 32) { char e[8]; snprintf(e, sizeof e, "\\u%04x", c); mc_put(t, e, 6); } else mc_put(t, s, 1); } mc_put(t, "\"", 1);
}
// JSON, read in place: a value is a pointer to where it begins
static const char *js_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char *js_past(const char *p) {                     // behind the value that begins here
    p = js_ws(p); if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; return *p ? p + 1 : p; }
    if (*p == '{' || *p == '[') { int d = 0; for (; *p; p++) { if (*p == '"') { p = js_past(p) - 1; continue; } if (*p == '{' || *p == '[') d++; else if ((*p == '}' || *p == ']') && --d == 0) return p + 1; } return p; }
    while (*p && !strchr(",]} \t\r\n", *p)) p++; return p;
}
static const char *js_get(const char *o, const char *key) {
    if (!o) return NULL; o = js_ws(o); if (*o != '{') return NULL; const size_t l = strlen(key); for (o = js_ws(o + 1); *o == '"';) { const char *k = o + 1, *e = js_past(o); const bool is = (size_t)(e - 1 - k) == l && !memcmp(k, key, l); o = js_ws(e); if (*o != ':') return NULL; o = js_ws(o + 1); if (is) return o; o = js_ws(js_past(o)); if (*o != ',') return NULL; o = js_ws(o + 1); }
    return NULL;
}
static bool js_str(const char *v, char *out, size_t n) {
    if (n) out[0] = 0; if (!v || *v != '"' || !n) return false; size_t m = 0; for (v++; *v && *v != '"' && m + 5 < n; v++) {
        if (*v != '\\') { out[m++] = *v; continue; } v++;
        if (*v == 'n') out[m++] = '\n'; else if (*v == 't') out[m++] = '\t'; else if (*v == 'r') { } else if (*v == 'u') { unsigned u = 0; if (sscanf(v + 1, "%4x", &u) != 1) break; for (int i = 0; i < 4 && v[1]; i++) v++; if (u < 0x80) out[m++] = (char)u; else if (u < 0x800) { out[m++] = (char)(0xC0 | (u >> 6)); out[m++] = (char)(0x80 | (u & 63)); } else { out[m++] = (char)(0xE0 | (u >> 12)); out[m++] = (char)(0x80 | ((u >> 6) & 63)); out[m++] = (char)(0x80 | (u & 63)); } }
        else if (*v) out[m++] = *v; else break; }
    out[m] = 0; return true;
}
static double js_num(const char *v, double other) { return v && (*v == '-' || (*v >= '0' && *v <= '9')) ? atof(v) : other; }

static double mc_age(const char *path) { SDL_PathInfo pi; return SDL_GetPathInfo(path, &pi) ? srv_now() - (double)pi.modify_time * 1e-9 : 1e9; }
static bool mc_there(const char *path) { return SDL_GetPathInfo(path, NULL); }
static void mc_words(McText *a, const char *s) { mc_add(a, "%s{\"type\":\"text\",\"text\":", a->n ? "," : ""); mc_quote(a, s); mc_put(a, "}", 1); }
static bool mc_picture(McText *a, const char *png) {            // a png on the disk, handed over as webp: a tenth of the letters
    size_t n = 0; void *d = SDL_LoadFile(png, &n); if (!d) return false; int w = 0, h = 0, c = 0; uint8_t *px = stbi_load_from_memory((const uint8_t *)d, (int)n, &w, &h, &c, 3); SDL_free(d); if (!px) return false;
    const bool ok = wb_save("out/mcp.webp", px, w, h, 90); stbi_image_free(px); d = ok ? SDL_LoadFile("out/mcp.webp", &n) : NULL; SDL_RemovePath("out/mcp.webp"); if (!d) return false;
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; const uint8_t *q = (const uint8_t *)d; mc_add(a, "%s{\"type\":\"image\",\"mimeType\":\"image/webp\",\"data\":\"", a->n ? "," : "");
    for (size_t i = 0; i < n; i += 3) { const uint32_t v = (uint32_t)q[i] << 16 | (uint32_t)(i + 1 < n ? q[i + 1] : 0) << 8 | (i + 2 < n ? q[i + 2] : 0); const char e[4] = { B[v >> 18], B[v >> 12 & 63], i + 1 < n ? B[v >> 6 & 63] : '=', i + 2 < n ? B[v & 63] : '=' }; mc_put(a, e, 4); }
    mc_put(a, "\"}", 2); SDL_free(d); return true;
}
static SDL_EnumerationResult SDLCALL mc_ls1(void *u, const char *dir, const char *name) { (void)dir; char (*o)[64] = (char (*)[64])u; const size_t l = strlen(name); if (l > 4 && l < 64 && !strcmp(name + l - 4, ".png")) for (int i = 0; i < 12; i++) if (!o[i][0]) { SDL_strlcpy(o[i], name, 64); break; } return SDL_ENUM_CONTINUE; }
// the ticket NAME: true when it is finished, and what it has brought
static bool mc_fetch(McText *a, const char *name, bool *bad) {
    char p[200]; snprintf(p, sizeof p, "out/%s.crashed", name); if (mc_there(p)) { mc_words(a, "the renderer crashed in this job (out/NAME.crashed); it is started again for the next one"); *bad = true; return true; }
    snprintf(p, sizeof p, "out/%s", name); if (!mc_there(p)) return false; SDL_Delay(30);
    snprintf(p, sizeof p, "out/%s/log.txt", name); size_t n = 0; char *log = (char *)SDL_LoadFile(p, &n); mc_words(a, log ? log : "no log"); if (log && (strstr(log, "ticket ends: ") || strstr(log, "FAILED"))) *bad = true;
    if (log && strstr(log, "FAILED")) { snprintf(p, sizeof p, "out/%s/build.log", name); char *b = (char *)SDL_LoadFile(p, &n); if (b) { mc_words(a, n > 6000 ? b + n - 6000 : b); SDL_free(b); } } SDL_free(log);
    char ls[12][64]; memset(ls, 0, sizeof ls); snprintf(p, sizeof p, "out/%s", name); SDL_EnumerateDirectory(p, mc_ls1, ls); for (int i = 0; i < 12 && ls[i][0]; i++) for (int k = i + 1; k < 12 && ls[k][0]; k++) if (strcmp(ls[k], ls[i]) < 0) { char t[64]; memcpy(t, ls[i], 64); memcpy(ls[i], ls[k], 64); memcpy(ls[k], t, 64); }
    for (int i = 0; i < 12 && ls[i][0]; i++) { snprintf(p, sizeof p, "out/%s/%s", name, ls[i]); mc_picture(a, p); } return true;
}
// ---- the renderer of the tickets, kept by this program itself: it is started when a call comes and none is there, built anew when a ticket says so, and leaves by itself after twenty minutes without one.
// No console and no batch file to keep open. (tools/host.bat does the same for who works without Claude; whoever is there first serves)
#ifdef _WIN32
#define MC_EXE "gpu2.exe"
#define MC_MAKE "cmd.exe", "/s", "/c", ".\\Make.bat > out\\build.log 2>&1"
#define MC_RUN "gpu2.exe"
#else
#define MC_EXE "gpu2"
#define MC_MAKE "/bin/sh", "-c", "make > out/build.log 2>&1"
#define MC_RUN "./gpu2"
#endif
static SDL_AtomicInt mc_keeps, mc_over; static SDL_Mutex *mc_mu; static SDL_Process *mc_kid; static const char *volatile mc_does = "starting";
static bool mc_child(const char *const *run) {                  // runs it to its end, unseen and with nothing of this program's input and output
    const SDL_PropertiesID o = SDL_CreateProperties(); SDL_SetPointerProperty(o, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)run);
    SDL_SetNumberProperty(o, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL); SDL_SetNumberProperty(o, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL); SDL_SetNumberProperty(o, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
#ifdef _WIN32
    SDL_SetBooleanProperty(o, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);      // (no console of its own. SDL tells no exit code then: the renderer writes it into out/serve.left)
#endif
    SDL_LockMutex(mc_mu); SDL_Process *p = SDL_GetAtomicInt(&mc_over) ? NULL : SDL_CreateProcessWithProperties(o); mc_kid = p; SDL_UnlockMutex(mc_mu); SDL_DestroyProperties(o); if (!p) return false;
    for (int code; !SDL_WaitProcess(p, false, &code); ) SDL_Delay(100);
    SDL_LockMutex(mc_mu); mc_kid = NULL; SDL_DestroyProcess(p); SDL_UnlockMutex(mc_mu); return true;
}
static SDL_EnumerationResult SDLCALL mc_crashed(void *u, const char *dir, const char *name) { (void)u; const size_t l = strlen(name); if (l > 4 && l < 90 && !strcmp(name + l - 4, ".run")) { char a[300], b[300]; snprintf(a, sizeof a, "%s%s", dir, name); snprintf(b, sizeof b, "%s%.*s.crashed", dir, (int)l - 4, name); SDL_RemovePath(b); SDL_RenamePath(a, b); } return SDL_ENUM_CONTINUE; }
static int SDLCALL mc_keep(void *u) {
    (void)u; int crashes = 0; bool build = mc_there("out/build.ask") || !mc_there(MC_EXE);
    while (!SDL_GetAtomicInt(&mc_over)) {
        if (build) {
            mc_does = "building"; const bool asked = mc_there("out/build.ask"); char old[40] = ""; SDL_RemovePath("out/build_status.txt");
            for (int i = 0; i < 9 && mc_there(MC_EXE); i++) { snprintf(old, sizeof old, "gpu2_old%d.exe", i); SDL_RemovePath(old); if (mc_there(old)) continue; if (!SDL_RenamePath(MC_EXE, old)) old[0] = 0; break; }      // (somebody may have a window of it open: it goes on under the other name)
            const char *const run[] = { MC_MAKE, NULL }; mc_child(run); SDL_SaveFile("out/build.mine", "1", 1); const bool ok = mc_there(MC_EXE); if (!ok && old[0]) SDL_RenamePath(old, MC_EXE); else if (old[0]) SDL_RemovePath(old);
            if (asked) SDL_SaveFile("out/build_status.txt", ok ? "0" : "1", 1); SDL_RemovePath("out/build.ask"); build = false; if (!mc_there(MC_EXE)) break;
        }
        mc_does = "starting, or at work"; SDL_RemovePath("out/serve.left"); const Uint64 t0 = SDL_GetTicks(); const char *const run[] = { MC_RUN, "--serve", "--headless", "--idle", "1200", NULL }; if (!mc_child(run) || SDL_GetAtomicInt(&mc_over)) break;
        size_t n = 0; char *q = (char *)SDL_LoadFile("out/serve.left", &n); const int code = q ? atoi(q) : -1; SDL_free(q); if (code == 0) break; build = code == 4; if (code == 3 || code == 4) continue;
        SDL_EnumerateDirectory("out", mc_crashed, NULL); SDL_RemovePath("out/serve.alive"); SDL_RemovePath("out/build_status.txt"); crashes = SDL_GetTicks() - t0 < 30000 ? crashes + 1 : 1; if (crashes > 2) break; SDL_Delay(500);      // (three times at once: not again until the next call)
    }
    SDL_SetAtomicInt(&mc_keeps, 0); return 0;
}
static void mc_need(void) {                                     // somebody waits for a picture: is anybody there to make it?
    static Uint64 at; const Uint64 now = SDL_GetTicks(); if (SDL_GetAtomicInt(&mc_keeps) || (at && now - at < 2000) || mc_age("out/serve.alive") < 12.0 || (mc_age("out/build.log") < 180.0 && mc_age("out/build.log") < mc_age("out/build.mine"))) return;      // (the last: a build that is not ours, so tools/host.bat may be at it)
    at = now; if (!mc_mu) mc_mu = SDL_CreateMutex(); SDL_SetAtomicInt(&mc_keeps, 1); SDL_Thread *th = SDL_CreateThread(mc_keep, "renderer", NULL); if (th) SDL_DetachThread(th); else SDL_SetAtomicInt(&mc_keeps, 0);
}
static void mc_leave(void) {                                    // Claude has gone: so does the renderer
    SDL_SetAtomicInt(&mc_over, 1); if (!mc_mu) return; SDL_LockMutex(mc_mu); if (mc_kid) { SDL_KillProcess(mc_kid, true); SDL_RemovePath("out/serve.alive"); } SDL_UnlockMutex(mc_mu); for (int i = 0; i < 20 && SDL_GetAtomicInt(&mc_keeps); i++) SDL_Delay(100);
}
static bool mc_wait(McText *a, const char *name, double secs, bool *bad) {
    const Uint64 t0 = SDL_GetTicks(); while ((double)(SDL_GetTicks() - t0) < secs * 1000.0) { if (mc_fetch(a, name, bad)) return true; mc_need(); SDL_Delay(60); }
    char m[400], p[200]; snprintf(p, sizeof p, "out/%s.txt", name); const bool waits = mc_there(p); snprintf(m, sizeof m, "not finished yet: job \"%s\" %s. Ask with the tool `job`.", name, waits ? "waits for the renderer (it may be starting, or busy with another ticket)" : "runs"); mc_words(a, m); return false;
}
static bool mc_ticket(McText *a, const char *lines, double secs, bool *bad) {
    static int count; char name[48], tmp[80], p[80]; SDL_CreateDirectory("out"); snprintf(name, sizeof name, "mcp_%llx_%d", (unsigned long long)(srv_now() * 10.0) & 0xffffffffull, ++count); snprintf(tmp, sizeof tmp, "out/%s.new", name); snprintf(p, sizeof p, "out/%s.txt", name);
    if (!SDL_SaveFile(tmp, lines, strlen(lines)) || !SDL_RenamePath(tmp, p)) { mc_words(a, "cannot write into out/"); *bad = true; return true; }
    mc_need();
    return mc_wait(a, name, secs, bad);
}
// where to look from, in what weather: the lines of a ticket
static bool mc_view(McText *t, const char *arg, McText *a) {
    static const struct { const char *name, *lines; } W[] = {
        { "dry", "weather 0 9 0 0 0 0\nclouds 1 0.38\n" }, { "clear", "weather 0 9 0 0 0 0\nclouds 1 0.10\n" }, { "rain", "weather 0 9 1 1 0 0\nclouds 1 0.62\n" }, { "hail", "weather 0 9 0.45 0.8 0 0 0 0 0 0 0 0 0 0 0 0 1\nclouds 1 0.62\n" }, { "snow", "weather 0 9 0 0 0.35 1\nclouds 1 0.62\n" }, { "mist", "weather 0.8 9 0 0 0 0 0 0 0 0 0 0.9\n" }, { "fog", "weather 0.45 24 0 0 0 0\n" }, { "sandstorm", "weather 0 9 0 0 0 0\nsand 1\nwind 20 1.9\n" }, { "haze", "weather 0 9 0 0.15 0 0\nhaze 1\n" },
        { "dew", "weather 0 9 0 0 0 0 0 0 0 1\n" }, { "frost", "weather 0 9 0 0 0 0 0 0 0 0 0 0 1\n" }, { "autumn", "" }, { "winter", "weather 0 9 0 0 0 1 1 1 0 0 1\n" }, { "spring", "" }, { "storm", "wind 45 2.6\nweather 0 9 0.85 1.0 0 0\nclouds 1 0.90\nwater 1 -2 2.0 1\nstorm 1 1 1 1\n" } };
    char s[200]; const double wide = js_num(js_get(arg, "width"), 480); mc_add(t, "size 0 0\nquality %d\nslack 0 0 %d\n", (int)js_num(js_get(arg, "quality"), 9), (int)(wide < 160 ? 160 : wide > 960 ? 960 : wide)); double day = 191.0;
    mc_add(t, "wind 40 0.6\nwater 1 -2 0.7 1\nstorm 1 1 1 1\n%s", W[0].lines);      // (the renderer keeps what the ticket before has left)
    if (js_str(js_get(arg, "weather"), s, sizeof s) && s[0]) { size_t i = 0; while (i < sizeof W / sizeof W[0] && strcmp(W[i].name, s)) i++; if (i == sizeof W / sizeof W[0]) { McText m = { 0 }; mc_add(&m, "no such weather: %s. There are:", s); for (i = 0; i < sizeof W / sizeof W[0]; i++) mc_add(&m, " %s", W[i].name); mc_words(a, m.p); SDL_free(m.p); return false; } mc_add(t, "%s", W[i].lines); day = !strcmp(s, "autumn") ? 290.0 : !strcmp(s, "winter") ? 20.0 : !strcmp(s, "spring") ? 115.0 : day; }
    mc_add(t, "pass 0 %.0f %.3f\n", js_num(js_get(arg, "day"), day), js_num(js_get(arg, "hour"), 9.25));      // (the season follows from the day)
    if (js_str(js_get(arg, "place"), s, sizeof s) && s[0]) { if (strchr(s, '\n')) return false; mc_add(t, "anchor %s\n", s); }
    const char *c = js_get(arg, "cam"); if (c && *c == '[') { double v[5] = { 0 }; int n = 0; for (c = js_ws(c + 1); *c && *c != ']' && n < 5; c = js_ws(c)) { v[n++] = js_num(c, 0); c = js_ws(js_past(c)); if (*c == ',') c++; } if (n != 5) { mc_words(a, "cam needs five numbers: x, y, z, yaw, pitch"); return false; } mc_add(t, "cam %.3f %.3f %.3f %.4f %.4f\n", v[0], v[1], v[2], v[3], v[4]); }
    if (js_str(js_get(arg, "lines"), s, sizeof s) && s[0]) mc_add(t, "%s\n", s);
    return true;
}
static void mc_live(McText *a, bool *bad) {                     // the window that somebody plays in answers in demo.c (mc_answer)
    SDL_RemovePath("out/live.png"); SDL_RemovePath("out/live.meta"); SDL_SaveFile("out/live.ask", "?", 1); size_t n = 0; char *m = NULL;
    for (int i = 0; i < 60; i++) { SDL_Delay(50); if (mc_there("out/live.meta") && mc_there("out/live.png")) { SDL_Delay(80); m = (char *)SDL_LoadFile("out/live.meta", &n); break; } }
    if (!m) { SDL_RemovePath("out/live.ask"); mc_words(a, "no window of gpu2 is open (or it is a version from before --mcp)"); *bad = true; return; }
    mc_words(a, m); SDL_free(m); mc_picture(a, "out/live.png");
}
#define MC_LOOK "\"place\":{\"type\":\"string\",\"description\":\"a named place: lake, forest, beach, church, icecave, aqueduct, market, storm .. (the tool places lists them)\"},\"cam\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"instead of a place: x, y, z, yaw, pitch (metres, radians), as live and every log give them\"},\"day\":{\"type\":\"number\",\"description\":\"days since 1 January (191: 10 July)\"},\"hour\":{\"type\":\"number\",\"description\":\"0 to 24\"},\"weather\":{\"type\":\"string\",\"description\":\"dry clear rain hail snow mist fog haze dew frost autumn winter spring storm\"},\"quality\":{\"type\":\"number\",\"description\":\"1 to 9, 9 when left out\"},\"width\":{\"type\":\"number\",\"description\":\"the picture's width, 160 to 960, 480 when left out\"},\"lines\":{\"type\":\"string\",\"description\":\"more lines of the ticket language before the picture\"}"
static const char MC_TOOLS[] =
    "[{\"name\":\"see\",\"description\":\"A picture of the world from a place or a camera, at an hour, in a weather. Rendered apart: nobody's window moves.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{" MC_LOOK "}}},"
    "{\"name\":\"live\",\"description\":\"What the person sees in their own window of gpu2 right now: the picture, the camera, the settings, the speed. It only looks.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"measure\",\"description\":\"How long the GPU takes for a view (ms: best, median, worst, and by pass). With bits: the same view with and without a part (ab), in turns.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{\"frames\":{\"type\":\"number\",\"description\":\"90 when left out, 240 at most\"},\"bits\":{\"type\":\"number\",\"description\":\"tune bits: 65536 water, 262144 plants, 131072 models, 4096 grass, 16384 near rock\"}," MC_LOOK "}}},"
    "{\"name\":\"run\",\"description\":\"Runs lines of the ticket language, one command a line (the tool help lists them), and gives back the log and the pictures of every shot NAME. Longer than 45 s: ask with job.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"lines\":{\"type\":\"string\"}},\"required\":[\"lines\"]}},"
    "{\"name\":\"job\",\"description\":\"A job that was not finished when its call came back: waits up to 45 s more and gives its log and pictures. cancel: takes it back when it has not begun.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"cancel\":{\"type\":\"boolean\"}},\"required\":[\"name\"]}},"
    "{\"name\":\"build\",\"description\":\"Builds gpu2 from its sources and starts the renderer again; the compiler's words when it fails.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"places\",\"description\":\"The named places and their cameras.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"state\",\"description\":\"Is the renderer there, what is it doing, and the last lines of its log.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"help\",\"description\":\"The commands of the ticket language, for run.\",\"annotations\":{\"readOnlyHint\":true},\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}]";
static void mc_call(McText *a, const char *name, const char *arg, bool *bad) {
    McText t = { 0 };
    if (!strcmp(name, "see")) { if (mc_view(&t, arg, a)) { mc_add(&t, "settle 30\nshot see\n"); mc_ticket(a, t.p, MC_WAIT, bad); } else *bad = true; }
    else if (!strcmp(name, "measure")) { if (mc_view(&t, arg, a)) { const int n = (int)js_num(js_get(arg, "frames"), 90), b = (int)js_num(js_get(arg, "bits"), 0); if (b) mc_add(&t, "settle 30\nab %d %d\n", n > 240 ? 240 : n, b); else mc_add(&t, "settle 30\nbench %d\n", n > 240 ? 240 : n); mc_ticket(a, t.p, MC_WAIT, bad); } else *bad = true; }
    else if (!strcmp(name, "live")) mc_live(a, bad);
    else if (!strcmp(name, "run")) { static char s[65536]; if (js_str(js_get(arg, "lines"), s, sizeof s) && s[0]) { mc_add(&t, "%s", ""); mc_put(&t, s, strlen(s)); mc_put(&t, "\n", 1); mc_ticket(a, t.p, MC_WAIT, bad); } else { mc_words(a, "run needs lines"); *bad = true; } }
    else if (!strcmp(name, "build")) mc_ticket(a, "build\nlog built\n", MC_WAIT, bad);
    else if (!strcmp(name, "places")) mc_ticket(a, "anchors\n", MC_WAIT, bad);
    else if (!strcmp(name, "job")) { char j[60], p[90]; if (!js_str(js_get(arg, "name"), j, sizeof j) || !srv_name_ok(j, strlen(j))) { mc_words(a, "no such job"); *bad = true; } else { const char *c = js_get(arg, "cancel"); snprintf(p, sizeof p, "out/%s.txt", j); if (c && *c == 't') { const bool ok = mc_there(p) && SDL_RemovePath(p); mc_words(a, ok ? "taken back" : "too late: it runs, or is done"); *bad = !ok; } else mc_wait(a, j, MC_WAIT, bad); } }
    else if (!strcmp(name, "state")) { size_t n = 0; char *g = (char *)SDL_LoadFile("out/gpu2.log", &n); const double al = mc_age("out/serve.alive"), lo = mc_age("out/gpu2.log"); mc_add(&t, "gpu2 --mcp of %s %s\nthe renderer of the tickets: %s\n", __DATE__, __TIME__, al < 12.0 ? "there, waiting or at work" : SDL_GetAtomicInt(&mc_keeps) ? mc_does : lo < 60.0 ? "at work" : "not running (the next call starts it)"); if (g) { const char *q = g + n; int l = 0; while (q > g && l < 13) if (*--q == '\n') l++; mc_put(&t, q, strlen(q)); SDL_free(g); } mc_words(a, t.p); }
    else if (!strcmp(name, "help")) { size_t n = 0; char *g = (char *)SDL_LoadFile("src/serve.c", &n); if (!g) { mc_words(a, "src/serve.c is not here: its first lines are the list"); *bad = true; } else { char *e = strstr(g, "\n#define"); if (e) *e = 0; mc_words(a, g); SDL_free(g); } }
    else { mc_words(a, "no such tool"); *bad = true; }
    SDL_free(t.p);
}
static int mc_run(void) {
    const char *base = SDL_GetBasePath(); if (base) {
#ifdef _WIN32
        _chdir(base); _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
        // a program that runs cannot be written over, and this one runs for days: it goes on under another name, and a copy takes its place for the next build
        for (int i = 0; i < 9; i++) { char to[40]; snprintf(to, sizeof to, "gpu2_mcp%d.exe", i); SDL_RemovePath(to); if (mc_there(to)) continue; if (SDL_RenamePath("gpu2.exe", to)) SDL_CopyFile(to, "gpu2.exe"); break; }
#else
        if (chdir(base)) { }
#endif
    }
    McText in = { 0 }; for (int c; (c = fgetc(stdin)) != EOF;) {
        if (c != '\n') { const char ch = (char)c; mc_put(&in, &ch, 1); continue; } if (!in.n) continue;
        const char *q = in.p, *id = js_get(q, "id"); char m[64]; js_str(js_get(q, "method"), m, sizeof m); McText o = { 0 }, a = { 0 };
        if (id) {                                               // (without one it is only news, and wants no answer)
            mc_add(&o, "{\"jsonrpc\":\"2.0\",\"id\":"); mc_put(&o, id, (size_t)(js_past(id) - id));
            if (!strcmp(m, "initialize")) { char v[40]; if (!js_str(js_get(js_get(q, "params"), "protocolVersion"), v, sizeof v)) SDL_strlcpy(v, "2025-06-18", sizeof v); mc_add(&o, ",\"result\":{\"protocolVersion\":"); mc_quote(&o, v); mc_add(&o, ",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"gpu2\",\"version\":\"1\"},\"instructions\":\"gpu2 is a renderer of a medieval landscape. see makes a picture; live shows what the person sees; run takes the ticket language (help). Do not measure in the mornings: the machine is busy then.\"}"); }
            else if (!strcmp(m, "ping")) mc_add(&o, ",\"result\":{}");
            else if (!strcmp(m, "tools/list")) { mc_add(&o, ",\"result\":{\"tools\":"); mc_put(&o, MC_TOOLS, sizeof MC_TOOLS - 1); mc_put(&o, "}", 1); }
            else if (!strcmp(m, "tools/call")) { const char *p = js_get(q, "params"); char n[40]; bool bad = false; js_str(js_get(p, "name"), n, sizeof n); mc_call(&a, n, js_get(p, "arguments"), &bad); mc_add(&o, ",\"result\":{\"content\":["); if (a.p) mc_put(&o, a.p, a.n); mc_add(&o, "],\"isError\":%s}", bad ? "true" : "false"); }
            else mc_add(&o, ",\"error\":{\"code\":-32601,\"message\":\"no such method\"}");
            mc_put(&o, "}\n", 2); fwrite(o.p, 1, o.n, stdout); fflush(stdout);
        }
        SDL_free(o.p); SDL_free(a.p); in.n = 0;
    }
    mc_leave(); SDL_free(in.p); return 0;
}
// the window's side of `live`: looked for a few times a second
static bool mc_asked(void) { static Uint64 at; const Uint64 now = SDL_GetTicks(); if (now - at < 200) return false; at = now; return mc_there("out/live.ask") && SDL_RemovePath("out/live.ask"); }
// the renderer's: a sign of life
// (with its own number in it. Two of them, each with a tools/host.bat of its own, took the same tickets: one came back from a build and went on with what the other had begun. The one that comes second waits, and leaves when the first is still there)
static int mc_alive(void) {      // 0: another one serves, wait; 1: it is I; -1: it goes on serving: leave
    static Uint64 at; static char me[24]; static Uint64 first; static bool mine; const Uint64 now = SDL_GetTicks(); if (at && now - at < (mine ? 3000u : 500u)) return mine; at = now ? now : 1; if (!me[0]) { snprintf(me, sizeof me, "%08x", (unsigned)(SDL_GetPerformanceCounter() * 2654435761u) ^ (unsigned)(SDL_GetTicksNS() >> 7) ^ (unsigned)(uintptr_t)me); first = at; }
    size_t n = 0; char *q = mc_age("out/serve.alive") < 9.0 ? (char *)SDL_LoadFile("out/serve.alive", &n) : NULL; const bool other = q && n && strcmp(q, me); SDL_free(q); if (other && !mine) return now - first > 15000 ? -1 : 0; if (other) { mine = false; first = now; return 0; }
    mine = true; SDL_SaveFile("out/serve.alive", me, strlen(me)); return 1;
}
