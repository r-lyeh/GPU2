// serve.c: the command channel (gpu2.exe --serve). A ticket is a text file out/<NAME>.txt, one command per line ('#' starts a comment). The renderer picks it up
// (once the file has stopped changing), runs it frame by frame, and writes everything into out/temp/<NAME>/ (the shots, log.txt). When the ticket is finished that
// folder is renamed to out/<NAME>/, which is the signal that the contents are ready, and the ticket file becomes out/<NAME>.done.
//
// The commands (a fixed list, nothing is ever run through a shell; `gpu2 --mcp` or `tools/host.bat` keep it running: they do build and restart):
//   cam X Y Z YAW PITCH       put the camera there (radians, yaw 0 looks down -z; the log lines are in the same units)
//   look X Y Z                aim the camera at a point from where it is
//   anchor NAME               a named place (see `anchors`): box box_inside box_low meadow meadow_close sand sand_close rock rock_close peak vista
//   anchors                   log the anchors and their camera
//   mode M                    the debug view: a number (a sum of masks), a name from the list in demo.c (modes[]), names joined with + , or `all` (0)
//   quality N|auto            hold every scalability dial at step 1 (lowest) .. 9 (ceiling), or `auto` (a ticket always ends on auto)
//   dial NAME X               one of the planner's dials alone (veg, ground, decor, under, air, geom, res, boost, ao, detail, probes, pages) to X, 0..1: what is it worth? After `quality 1..9`, which sets them all
//   clock FPS                 the wind, water, clouds and eye move by 1/FPS a frame, however slow the machine is (0: real time; a ticket starts and ends with that)
//   pace X                    after each settling frame the GPU rests X times as long as the frame took (1; 0: full speed)
//   bench [N]                 time N frames (60, 240 at most) at full speed and log the best, the median and the worst: a busy or hot machine shows as a wide spread, and the best is what the frame costs
//   fly NAME X Y Z YAW PITCH FRAMES [EVERY]   move the camera there in FRAMES frames and shoot every EVERY-th on the way (NAME_000.png ..): what pops, flickers or trails shows from one to the next
//   settle N                  render N more frames before the next shot (a shot already waits for what the last cam/anchor/mode needs)
//   wait N                    render N frames
//   wait_light                wait until the planner has been at 100% for a second (25 s at most)
//   shot NAME                 write out/temp/<NAME of the ticket>/NAME.png and a line with the numbers into log.txt
//   sweep [anchors] [modes]   a shot of every named anchor (default all) in every named mode (default all) as <anchor>_<NN>_<mode>.png
//   readme                    the readme's picture, docs/README.webp: a matrix of the same places (rows) at different hours, weathers and seasons (columns). About two minutes
//   readme2                   its other picture, docs/README2.webp: the lake from over the box, 1920 x 1080, without limits, leaf map (`readme` makes this one too, last)
//   readme1                   only the box anchor as it is now -> docs/README.webp
//   sky HR HG HB ZR ZG ZB     the sky's horizon and zenith colours (0..1, at full day; the fog is the horizon colour), `sky default` restores them
//   suncol LR LG LB HR HG HB AR AG AB   the sun's colour near the horizon (L) and high up (H), and the ambient (A), at full day (defaults 1.45 .55 .25  1.1 .98 .82  .18 .22 .30)
//   fog METRES                the distance at which the fog is 63% (default 4000)
//   snow METRES               where the snow starts on the gentler ground (default 55, full 20 m higher; the Scotland world uses 400)
//   daycurve DF DT WF WT AF AT AMIN SF ST SMIN   the sun's height curves (smoothsteps from F to T; 1 = overhead, 0 = horizon): sun fades in DF..DT, warm to white WF..WT, ambient AF..AT
//                             (night level AMIN), sky and fog SF..ST (night level SMIN). Defaults -.03 .18  .05 .55  -.15 .35 .22  -.2 .3 .10
//   paint PATH                a painted map over the terrain: a square RGBA .png (rgb: albedo, a: how much replaces the rules) covering the whole world; `paint none` removes it
//   painttiles DIR            streamed paint: DIR holds overview.png and the tiles t_<i>_<j>.png (see tools/paint_tiles.py); `painttiles none` removes it
//   decal X Z HALFW HALFL ANGLE R G B OPACITY SOFT   a soft-edged rectangle painted into the ground (centre in world x, z; angle in degrees; colour 0..1; SOFT: the edge in metres); up to 16
//   decals clear              removes the decals
//   sun AZIMUTH ELEVATION     move the sun (degrees; azimuth 0 = from +z, 90 = from +x; elevation 0 = horizon): shadows, probes and the sky follow
//   tour N | tour stop        starts the Space tour at step N (0 first), the camera and scene follow it by themselves; `tour stop` ends it
//   light X Y Z INTENSITY RADIUS [R G B [DX DY DZ CONE_DEG]]   a point light (up to 16 in all; a few units of intensity is a lamp; R G B default warm); with DX DY DZ CONE_DEG a spot light (points along D, half angle CONE_DEG); with W H (metres) a rectangular area light facing D (CONE_DEG is then ignored, give 0)
//   ref NAME [RAYS]           NAME.png: the same view path-traced on the CPU (src/ref.c; RAYS a pixel, 64 by default; seconds), in the same size and grade as a shot. After a `shot` from the same
//                             camera and mode the log says how much light the shot has against it. `mode view_ambient` traces the indirect light alone. No plants, water or clouds in it (`clouds 0`)
//   what M                    what stands within M metres of the camera
//   stats                     log the planner's numbers
//   rocks DENSITY             rocks scattered over the terrain by the GPU: 0 none, 1 the default, 2 twice as many
//   aomode 0|1                ambient occlusion: 1 GTAO (the default), 0 the older hemisphere samples
//   gpucull 0|1               the props' clusters culled on the CPU (0: frustum and cone) or on the GPU (1, the default: also hidden ones, from a depth pyramid)
//   rename FROM TO            rename a file of this ticket's folder (both names relative to it: letters, digits, _ - . and /); a TO that starts with docs/ moves it into the project's docs/ folder
//   log TEXT                  a line into log.txt
//   heightmap PATH            restarts with the terrain's heights from a square grayscale .png (16-bit is best), `none` for the built-in noise, `default` for assets/heightmap.png when there is one
//   model PATH                restarts with another glTF (a relative .gltf / .glb / .obj path, `none`, or `default`)
//   build                     exits so that gpu2 --mcp or tools/host.bat rebuilds, then goes on with the lines after it; build.log lands in the folder, and a failed build ends the ticket
//   restart                   exits so that gpu2 --mcp or tools/host.bat starts it again, then goes on with the lines after it
//   quit                      finishes the ticket and exits for good
#define SRV_MAXL 8192
#define SRV_LEN  160

typedef struct DbgMode { int mask; const char *name; } DbgMode;

typedef struct SrvCtx {
    R *r;
    vec3 *pos;
    float *yaw, *pitch;
    const Anchor *anchors;
    int nanch;
    const DbgMode *modes;
    int nmodes;
    int *dbg;                                       // the user's own debug mask (put back when the ticket ends)
    bool *run;
    const r_stats *stats;
    const char *model;                              // the model's path, for the shot's hidden text
    int *tour_req;              // the demo's Space tour: a ticket sets it to the step + 1 to start there, or -1 to end the tour
} SrvCtx;
#ifdef _WIN32
static const char srv_exe_end[] = ".exe";
#else
static const char srv_exe_end[] = "";
#endif
static void shot_meta(char *out, size_t n, R *r, vec3 pos, float yaw, float pitch, int dbg, const Anchor *an, int nan, const char *model);      // (demo.c)

typedef struct Srv {
    bool active;
    char name[64], dir[96], run_file[96];
    char (*lines)[SRV_LEN];
    int n, pc;
    int wait, settle;                               // frames to wait; frames a shot still has to wait for the last move
    float pace;                                     // how long the GPU rests after each settling frame, in frame times (ticket `pace`; 0: never)
    float fly[5]; int fly_i;                        // `fly`: the camera it left from, and the frames flown
    float bench[7][240]; int bench_i;               // `bench`: the total and the passes of each frame so far
    bool wait_light;
    int light_frames;
    uint64_t light_t0;
    double t_start;                                 // wall clock (seconds) when the ticket was picked up; kept in <folder>/start.txt so a restart in the middle does not lose it
    int mask;                                       // the debug view the ticket asked for
    int exit_code;                                  // -1: keep running
    int said;                                       // the last line whose start was told
    vec3 save_pos; float save_yaw, save_pitch;
    char seen[64]; Uint64 seen_size; SDL_Time seen_time; int seen_n, waiting;     // a pending ticket must have stopped changing
    bool walked;                        // the camera has gone on foot (walk): its near plane is nearer
} Srv;

static bool srv_name_ok(const char *s, size_t n) {
    if (n == 0 || n > 48) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}


static bool srv_path_ok(const char *p) {                                // relative, no .., plain characters
    size_t l = strlen(p);
    if (l == 0 || l > 90 || p[0] == '/' || p[0] == '.' || strstr(p, "..") || strstr(p, "//")) return false;
    for (size_t i = 0; i < l; i++) {
        char c = p[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/')) return false;
    }
    return true;
}

static bool srv_told; static char srv_job[80];                                // the ticket that runs (src/demo.c log_tee puts its name into every line)
// "gpu2: NAME: ..", in the terminal and in out/gpu2.log
static void srv_say(const Srv *s, const char *msg) { snprintf(srv_job, sizeof srv_job, "%s", s->name); SDL_Log("gpu2: %s", msg); }
static void srv_log(Srv *s, const char *fmt, ...) {
    char msg[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    srv_say(s, msg);
    char path[160];
    snprintf(path, sizeof path, "%s/log.txt", s->dir);
    FILE *f = fopen(path, "a");
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
}

static bool srv_read_lines(Srv *s, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    s->n = 0;
    char buf[512];
    while (fgets(buf, sizeof buf, f) && s->n < SRV_MAXL) {
        char *p = buf;
        while (*p == ' ' || *p == '\t') p++;
        size_t l = strlen(p);
        while (l > 0 && (p[l - 1] == '\n' || p[l - 1] == '\r' || p[l - 1] == ' ' || p[l - 1] == '\t')) p[--l] = 0;
        if (l == 0 || p[0] == '#') continue;
        snprintf(s->lines[s->n++], SRV_LEN, "%s", p);
    }
    fclose(f);
    s->pc = 0;
    return true;
}

static void srv_copy_file(const char *from, const char *to) {
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
    if (a && b) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
    }
    if (a) fclose(a);
    if (b) fclose(b);
}

static double srv_now(void) { SDL_Time t = 0; SDL_GetCurrentTime(&t); return (double)t * 1e-9; }
static void srv_clock(Srv *s, bool fresh) {                          // the ticket's start time: now, or what the first run left in its folder
    char p[200];
    snprintf(p, sizeof p, "%s/start.txt", s->dir);
    s->t_start = srv_now();
    if (fresh) { FILE *f = fopen(p, "wb"); if (f) { fprintf(f, "%.3f\n", s->t_start); fclose(f); } return; }
    FILE *f = fopen(p, "rb");
    double t;
    if (f) { if (fscanf(f, "%lf", &t) == 1 && t > 0.0) s->t_start = t; fclose(f); }
}

// the folder is ready: out/temp/NAME -> out/NAME (an older one with that name moves aside), the ticket file -> out/NAME.done, the user's camera and view back
static void srv_finish(Srv *s, SrvCtx *c, const char *why) {
    s->walked = false;
    srv_log(s, "%s %.1fs", why, srv_now() - s->t_start);                 // the last line of every ticket: how it ended, and the seconds it took (how long to wait for the next one)
    { char sp[200]; snprintf(sp, sizeof sp, "%s/start.txt", s->dir); SDL_RemovePath(sp); }
    r_set_quality(c->r, 0);
    char to[160], old[200], tick[160];
    snprintf(to, sizeof to, "out/%s", s->name);
    SDL_PathInfo pi;
    if (SDL_GetPathInfo(to, &pi)) { snprintf(old, sizeof old, "out/%s~%llu", s->name, (unsigned long long)SDL_GetTicks()); SDL_RenamePath(to, old); }
    if (!SDL_RenamePath(s->dir, to)) SDL_Log("gpu2: cannot rename %s to %s: %s", s->dir, to, SDL_GetError());
    snprintf(tick, sizeof tick, "out/%s.done", s->name);
    SDL_RemovePath(tick);
    SDL_RenamePath(s->run_file, tick);
    *c->pos = s->save_pos; *c->yaw = s->save_yaw; *c->pitch = s->save_pitch;
    r_set_debug(c->r, *c->dbg); r_set_view(c->r, 0); r_force_level(c->r, -1); tc_.want = false; r_set_lamp_far(c->r, 1.0f); { char t[600]; r_set_tune(c->r, 0, t, sizeof t); }
    r_set_clock(c->r, 0.0f);
    r_set_accumulate(c->r, false); r_set_ultra(c->r, false); r_set_size(c->r, 0, 0); r_wait_ground(c->r, false); r_set_ground(c->r, true, 0); r_set_rock_cell(c->r, 0.32f, false); r_set_sea(c->r, true);
    s->active = false; srv_job[0] = 0; srv_told = true; SDL_Log("gpu2: waiting for a ticket (out/NAME.txt)");
}

// out/temp/NAME/ and out/NAME.run exist; the lines are loaded: start running them
static void srv_begin(Srv *s, SrvCtx *c) {
    s->active = true;
    r_wait_ground(c->r, true);                      // (a picture must not depend on how fast the machine is)
    s->wait = 0; s->settle = 30; s->wait_light = false; s->mask = 0; s->pace = 1.0f; s->bench_i = 0; s->fly_i = 0; s->walked = false;
    s->save_pos = *c->pos; s->save_yaw = *c->yaw; s->save_pitch = *c->pitch;
    SDL_CreateDirectory(s->dir); s->said = -1;
}

// look for work: a ticket that a restart interrupted (out/*.run) first, then the oldest pending one (out/*.txt)
// the files in out/ itself. (SDL_GlobDirectory goes into every folder below, whatever the pattern: with some hundred old tickets and their pictures in there, four times a second, that alone kept a processor and the disk busy)
typedef struct SrvLs { char **g; int n, room; const char *end; } SrvLs;
static SDL_EnumerationResult SDLCALL srv_ls1(void *u, const char *dir, const char *name) {
    SrvLs *l = (SrvLs *)u; (void)dir; const size_t a = strlen(name), b = strlen(l->end); if (a <= b || strcmp(name + a - b, l->end)) return SDL_ENUM_CONTINUE;
    if (l->n + 1 >= l->room) { char **g = (char **)SDL_realloc(l->g, (size_t)(l->room = l->room ? 2 * l->room : 16) * sizeof *g); if (!g) return SDL_ENUM_FAILURE; l->g = g; } l->g[l->n++] = SDL_strdup(name); return SDL_ENUM_CONTINUE;
}
static char **srv_ls(const char *end, int *n) { SrvLs l = { NULL, 0, 0, end }; SDL_EnumerateDirectory("out", srv_ls1, &l); *n = l.n; return l.g; }
static void srv_ls_free(char **g, int n) { for (int i = 0; g && i < n; i++) SDL_free(g[i]); SDL_free(g); }
static void srv_poll(Srv *s, SrvCtx *c) {
    // nothing new in out/ since the last look (its own date says so): that is all there is to do. Every ten seconds it is looked through all the same
    { static SDL_Time was; static Uint64 at; SDL_PathInfo o; const Uint64 now = SDL_GetTicks(); if (at && !s->waiting && now - at < 10000 && SDL_GetPathInfo("out", &o) && o.modify_time == was) return; at = now ? now : 1; was = SDL_GetPathInfo("out", &o) ? o.modify_time : 0; }
    int n = 0;
    char **g = srv_ls(".run", &n);
    for (int i = 0; g && i < n; i++) {
        size_t l = strlen(g[i]);
        if (l < 5 || !srv_name_ok(g[i], l - 4)) continue;
        memcpy(s->name, g[i], l - 4); s->name[l - 4] = 0;
        snprintf(s->run_file, sizeof s->run_file, "out/%s.run", s->name);
        snprintf(s->dir, sizeof s->dir, "out/temp/%s", s->name);
        if (!srv_read_lines(s, s->run_file)) continue;
        srv_begin(s, c);
        srv_clock(s, false);
        srv_log(s, "resumed after a restart, %d lines left", s->n);
        SDL_PathInfo pi;
        if (SDL_GetPathInfo("out/build_status.txt", &pi)) {                 // tools/host.bat rebuilt: its result
            int code = 1;
            FILE *f = fopen("out/build_status.txt", "rb");
            if (f) { if (fscanf(f, "%d", &code) != 1) code = 1; fclose(f); }
            char to[160];
            snprintf(to, sizeof to, "%s/build.log", s->dir);
            srv_copy_file("out/build.log", to);
            SDL_RemovePath("out/build_status.txt"); SDL_RemovePath("out/build.ask");
            srv_log(s, "build %s (build.log)", code == 0 ? "ok" : "FAILED");
            if (code != 0) srv_finish(s, c, "ticket ends: the build failed");
        }
        srv_ls_free(g, n);
        return;
    }
    srv_ls_free(g, n);
    g = srv_ls(".txt", &n); s->waiting = n;
    const char *best = NULL; { static bool told; if (!told && !n && !srv_told) SDL_Log("gpu2: waiting for a ticket (out/NAME.txt)"); told = true; }
    for (int i = 0; g && i < n; i++) {
        size_t l = strlen(g[i]);
        if (l < 5 || !srv_name_ok(g[i], l - 4) || !strcmp(g[i], "build_status.txt")) continue;      // (tools/host.bat's, for the ticket that asked)
        if (!best || strcmp(g[i], best) < 0) best = g[i];
    }
    if (best) {
        char path[160];
        snprintf(path, sizeof path, "out/%s", best);
        SDL_PathInfo pi;
        if (SDL_GetPathInfo(path, &pi)) {
            if (strcmp(s->seen, best) == 0 && s->seen_size == pi.size && s->seen_time == pi.modify_time) s->seen_n++;
            else { snprintf(s->seen, sizeof s->seen, "%s", best); s->seen_size = pi.size; s->seen_time = pi.modify_time; s->seen_n = 0; }
            if (s->seen_n >= 2) {                                           // unchanged for two looks: written completely
                size_t l = strlen(best);
                memcpy(s->name, best, l - 4); s->name[l - 4] = 0;
                snprintf(s->run_file, sizeof s->run_file, "out/%s.run", s->name);
                snprintf(s->dir, sizeof s->dir, "out/temp/%s", s->name);
                s->seen[0] = 0; s->seen_n = 0;
                SDL_RemovePath(s->run_file);
                if (SDL_RenamePath(path, s->run_file) && srv_read_lines(s, s->run_file)) {
                    srv_begin(s, c);
                    srv_clock(s, true);
                    srv_log(s, "started, %d lines", s->n);
                }
            }
        }
    }
    srv_ls_free(g, n);
}

// the lines after the current one go back into the .run file (a restart is about to happen), then the program leaves with `code`
static void srv_leave(Srv *s, SrvCtx *c, int code) {
    FILE *f = fopen(s->run_file, "wb");
    if (f) { for (int i = s->pc; i < s->n; i++) fprintf(f, "%s\n", s->lines[i]); fclose(f); }
    s->exit_code = code;
    *c->run = false;
    s->active = false;                              // (not finished: the .run file and the folder stay for the next start)
}

static bool srv_insert(Srv *s, int at, const char *line) {
    if (s->n >= SRV_MAXL) return false;
    memmove(s->lines[at + 1], s->lines[at], (size_t)(s->n - at) * SRV_LEN);
    snprintf(s->lines[at], SRV_LEN, "%s", line);
    s->n++;
    return true;
}

static int srv_mode_mask(SrvCtx *c, char *arg, bool *ok) {          // a number, `all`, or names joined with +
    *ok = true;
    if (!*arg) { *ok = false; return 0; }
    if ((arg[0] >= '0' && arg[0] <= '9')) return atoi(arg);
    int mask = 0;
    char *p = arg;
    while (*p) {
        char *e = strchr(p, '+');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        bool found = false;
        if (l == 3 && !strncmp(p, "all", 3)) found = true;
        for (int i = 0; i < c->nmodes && !found; i++)
            if (strlen(c->modes[i].name) == l && !strncmp(c->modes[i].name, p, l)) { mask |= c->modes[i].mask; found = true; }
        if (!found) { *ok = false; return 0; }
        if (!e) break;
        p = e + 1;
    }
    return mask;
}

// ---- the readme's picture: rows of places, columns of states; one shot a cell into the ticket's folder, then all of them on one sheet
static const char *const MX_COL[][2] = {                                  // name, the lines that make it from a clear day
    { "DAY", "sun 60 40" },
    { "WIND", "sun 60 34|clouds 1 0.80|wind 40 2.4|water 1 -2 1.4 1" },
    { "SUNSET", "sun 298 5" },
    { "NIGHT", "sun 298 -22|night 1 13.5 1 1 3 3.5 3" },
    { "MIST", "sun 80 11|weather 0.45 24 0 0 0 0" },
    { "RAIN", "sun 60 34|weather 0 9 1 1 0 0 0" },
    { "SPRING", "sun 60 34|weather 0 9 0 0 0 0 0 0 1" },
    { "AUTUMN", "sun 60 28|weather 0 9 0 0 0 0 1" },
    { "WINTER", "sun 60 26|weather 0 9 0 0 0.35 1 0.6 1 0 0 1" },
};
static const char *const MX_ROW[][2] = { { "CORNELL BOX", "anchor box" }, { "LAKE", "anchor lake" }, { "BEACH", "anchor beach" }, { "SEA", "anchor opensea" }, { "GLADE", "anchor glade" }, { "RIVER", "anchor falls" }, { "CLIFF", "anchor cliff" }, { "BRIDGE", "anchor bridge" }, { "FOREST", "anchor forest" }, { "VALLEY", "anchor vista" }, { "DESERT", "anchor oasis" } };
#define MX_NC (int)(sizeof MX_COL / sizeof MX_COL[0])
#define MX_NR (int)(sizeof MX_ROW / sizeof MX_ROW[0])
#define MX_W 240                                                          // a cell, in pixels
#define MX_H 180
static void srv_put(Srv *s, int *at, const char *line) {
    if (s->n >= SRV_MAXL) return;
    memmove(s->lines[*at + 1], s->lines[*at], (size_t)(s->n - *at) * SRV_LEN);
    snprintf(s->lines[(*at)++], SRV_LEN, "%s", line); s->n++;
}
static void srv_matrix(Srv *s) {
    static const char *const CLEAN[] = { "weather 0 9 0 0 0 0 0", "night 1 10 1 1 3 3.5 1", "clouds 1 0.38", "wind 40 0.6", "water 1 -2 0.7 1" };
    int at = s->pc + 1; char b[160];
    srv_put(s, &at, "quality 9");
    for (int r = 0; r < MX_NR; r++) {
        srv_put(s, &at, MX_ROW[r][1]);
        for (int c = 0; c < MX_NC; c++) {
            for (int k = 0; k < 5; k++) srv_put(s, &at, CLEAN[k]);
            snprintf(b, sizeof b, "%s", MX_COL[c][1]);
            for (char *p = b, *q; p; p = q) { q = strchr(p, '|'); if (q) *q++ = 0; srv_put(s, &at, p); }
            srv_put(s, &at, "settle! 45");
            snprintf(b, sizeof b, "shot cell_%d_%d", r, c); srv_put(s, &at, b);
        }
    }
    for (int k = 0; k < 5; k++) srv_put(s, &at, CLEAN[k]);
    srv_put(s, &at, "sun 52 48"); srv_put(s, &at, "wait 2"); srv_put(s, &at, "collage"); srv_put(s, &at, "readme2");
}
static void srv_second(Srv *s) {      // the readme's other picture: one view, 1920 x 1080, without limits, 64 frames averaged
    static const char *const L[] = { "weather 0 9 0 0 0 0 0", "night 1 10 1 1 3 3.5 1", "clouds 1 0.38", "wind 40 0.6", "water 1 -2 0.7 1", "quality 9", "colour 125", "cam -119.39 35.89 109.80 1.0770 -0.3330", "sun 51.8 49.0", "leafmap 1", "settle! 90",
        "size 1920 1080", "ultra 1", "settle! 24", "average 1", "settle! 64", "readme2!", "average 0", "ultra 0", "size 0 0", "sun 52 48" };
    int at = s->pc + 1; for (int i = 0; i < (int)(sizeof L / sizeof L[0]); i++) srv_put(s, &at, L[i]);
}
static void mx_text(uint8_t *px, int W, int H, int x, int y, const char *t) {      // capitals of 5 x 7 dots, twice as large, with a dark edge
    static const uint8_t F[26][7] = { { 14, 17, 17, 31, 17, 17, 17 }, { 30, 17, 17, 30, 17, 17, 30 }, { 14, 17, 16, 16, 16, 17, 14 }, { 30, 17, 17, 17, 17, 17, 30 }, { 31, 16, 16, 30, 16, 16, 31 }, { 31, 16, 16, 30, 16, 16, 16 }, { 14, 17, 16, 23, 17, 17, 15 },
        { 17, 17, 17, 31, 17, 17, 17 }, { 14, 4, 4, 4, 4, 4, 14 }, { 7, 2, 2, 2, 2, 18, 12 }, { 17, 18, 20, 24, 20, 18, 17 }, { 16, 16, 16, 16, 16, 16, 31 }, { 17, 27, 21, 21, 17, 17, 17 }, { 17, 17, 25, 21, 19, 17, 17 }, { 14, 17, 17, 17, 17, 17, 14 },
        { 30, 17, 17, 30, 16, 16, 16 }, { 14, 17, 17, 17, 21, 18, 13 }, { 30, 17, 17, 30, 20, 18, 17 }, { 15, 16, 16, 14, 1, 1, 30 }, { 31, 4, 4, 4, 4, 4, 4 }, { 17, 17, 17, 17, 17, 17, 14 }, { 17, 17, 17, 17, 17, 10, 4 }, { 17, 17, 17, 21, 21, 21, 10 },
        { 17, 17, 10, 4, 10, 17, 17 }, { 17, 17, 17, 10, 4, 4, 4 }, { 31, 1, 2, 4, 8, 16, 31 } };
    for (int pass = 0; pass < 2; pass++) for (int i = 0; t[i]; i++) {
        if (t[i] < 'A' || t[i] > 'Z') continue;
        for (int b = 0; b < 7; b++) for (int a = 0; a < 5; a++) {
            if (!(F[t[i] - 'A'][b] >> (4 - a) & 1)) continue;
            for (int v = pass ? 0 : -1; v < (pass ? 2 : 3); v++) for (int u = pass ? 0 : -1; u < (pass ? 2 : 3); u++) {
                int X = x + i * 12 + a * 2 + u, Y = y + b * 2 + v;
                if (X >= 0 && Y >= 0 && X < W && Y < H) for (int c = 0; c < 3; c++) px[(Y * W + X) * 3 + c] = pass ? 245 : 16;
            }
        }
    }
}
static bool srv_collage(Srv *s) {
    const int G = 4, W = MX_NC * (MX_W + G) - G, H = MX_NR * (MX_H + G) - G; int got = 0;
    uint8_t *o = (uint8_t *)SDL_calloc((size_t)W * H, 3);
    if (!o) return false;
    memset(o, 255, (size_t)W * H * 3);
    for (int r = 0; r < MX_NR; r++) for (int c = 0; c < MX_NC; c++) {
        char path[200]; int w, h;
        snprintf(path, sizeof path, "%s/cell_%d_%d.png", s->dir, r, c);
        uint8_t *im = geo_load_image(path, &w, &h);
        if (!im) continue;
        got++;
        for (int y = 0; y < MX_H; y++) for (int x = 0; x < MX_W; x++) {      // (each pixel the mean of what it covers)
            int x0 = x * w / MX_W, x1 = (x + 1) * w / MX_W, y0 = y * h / MX_H, y1 = (y + 1) * h / MX_H, sum[3] = { 0, 0, 0 }, m = 0;
            for (int b = y0; b < y1; b++) for (int a = x0; a < x1; a++, m++) for (int k = 0; k < 3; k++) sum[k] += im[(b * w + a) * 4 + k];
            for (int k = 0; k < 3; k++) o[((r * (MX_H + G) + y) * W + c * (MX_W + G) + x) * 3 + k] = (uint8_t)(m ? sum[k] / m : 0);
        }
        SDL_free(im);
        SDL_RemovePath(path);
    }
    for (int c = 0; c < MX_NC; c++) mx_text(o, W, H, c * (MX_W + G) + 8, 8, MX_COL[c][0]);
    for (int r = 0; r < MX_NR; r++) mx_text(o, W, H, 8, r * (MX_H + G) + MX_H - 22, MX_ROW[r][0]);
    SDL_CreateDirectory("docs");
    const bool ok = got > 0 && wb_save("docs/README.webp", o, W, H, 93);
    SDL_free(o);
    return ok;
}
static void srv_shot(Srv *s, SrvCtx *c, const char *path, const char *label) {
    const r_stats *st = c->stats;
    char meta[1400];                                // every shot carries its camera and scene (tools/shotinfo.py reads it back)
    shot_meta(meta, sizeof meta, c->r, *c->pos, *c->yaw, *c->pitch, s->mask, c->anchors, c->nanch, c->model);
    r_screenshot_meta(c->r, path, meta);
    srv_log(s, "%s: mask %d, cam %.2f %.2f %.2f yaw %.4f pitch %.4f, gpu %.2f ms, cpu %.2f ms, level %d%%, internal %dx%d, model %d/%d tris, exposure %.2f", label, s->mask,
            c->pos->x, c->pos->y, c->pos->z, *c->yaw, *c->pitch, st->gpu_ms, st->cpu_ms, st->level, st->internal_w, st->internal_h, st->prop_tris, st->prop_tris_full, st->exposure);
}

// out/serve_state.cfg: what survives a restart (model=..., heightmap=...), one key per line; this sets one and keeps the others
#include "flight.c"
#include "stroll.c"
static void srv_state_set(const char *key, const char *val) {
    char keep[600] = "", ln[200];
    FILE *f = fopen("out/serve_state.cfg", "rb");
    size_t kl = strlen(key);
    while (f && fgets(ln, sizeof ln, f)) {
        if (!strncmp(ln, key, kl) && ln[kl] == '=') continue;
        if (strlen(keep) + strlen(ln) < sizeof keep) strcat(keep, ln);
    }
    if (f) fclose(f);
    f = fopen("out/serve_state.cfg", "wb");
    if (f) { fputs(keep, f); fprintf(f, "%s=%s\n", key, val); fclose(f); }
}

// one frame of the ticket: runs lines until one has to wait for frames
static void srv_step(Srv *s, SrvCtx *c) {
    if (!s->active) return;
    if (s->wait > 0) { s->wait--; return; }
    if (s->wait_light) {
        s->light_frames = c->stats->level >= 100 ? s->light_frames + 1 : 0;
        if (s->light_frames >= 60 || SDL_GetTicks() - s->light_t0 > 25000) { s->wait_light = false; srv_log(s, "wait_light: level %d%%", c->stats->level); }
        else return;
    }
    while (s->pc < s->n) {
        char line[SRV_LEN], cmd[32] = "", a1[SRV_LEN] = "";
        snprintf(line, sizeof line, "%s", s->lines[s->pc]);
        int got = sscanf(line, "%31s %159s", cmd, a1);
        if (got < 1) { s->pc++; continue; }
        if (s->said != s->pc) { char m[SRV_LEN + 32]; snprintf(m, sizeof m, "%d/%d %s", s->pc + 1, s->n, line); srv_say(s, m); s->said = s->pc; }      // (what it is at: in the terminal alone, not in the ticket's own log)
        const char *rest = line + strlen(cmd);
        while (*rest == ' ' || *rest == '\t') rest++;
        float v[6] = { 0 };
        if (!strcmp(cmd, "cam")) {
            if (sscanf(rest, "%f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4]) != 5) { srv_finish(s, c, "ticket ends: cam needs X Y Z YAW PITCH"); return; }
            { char y[32] = ""; if (sscanf(rest, "%*s %31s", y) == 1 && y[0] == '+') v[1] += geo_terrain_height(v[0], v[2]); }      // (cam X +H Z ..: H metres over the ground)
            *c->pos = v3(v[0], v[1], v[2]); *c->yaw = v[3]; *c->pitch = v[4]; s->walked = false;
            s->settle = 90;
        } else if (!strcmp(cmd, "fly")) {
            int n = 0, every = 0;
            if (sscanf(rest, "%*s %f %f %f %f %f %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &n, &every) < 6 || !srv_name_ok(a1, strlen(a1)) || n < 1 || n > 2000) { srv_finish(s, c, "ticket ends: fly needs NAME X Y Z YAW PITCH FRAMES [EVERY]"); return; }
            if (s->settle > 0) { s->settle--; return; }
            if (!s->fly_i) { s->fly[0] = c->pos->x; s->fly[1] = c->pos->y; s->fly[2] = c->pos->z; s->fly[3] = *c->yaw; s->fly[4] = *c->pitch; }
            if (++s->fly_i > n) { s->fly_i = 0; s->pc++; s->wait = 1; return; }
            float t = (float)s->fly_i / (float)n, q[5];
            for (int k = 0; k < 5; k++) q[k] = s->fly[k] + (v[k] - s->fly[k]) * t;
            *c->pos = v3(q[0], q[1], q[2]); *c->yaw = q[3]; *c->pitch = q[4];
            if (every > 0 && s->fly_i % every == 0) {
                char path[220];
                snprintf(path, sizeof path, "%s/%s_%03d.png", s->dir, a1, s->fly_i / every - 1);
                r_screenshot(c->r, path);
            }
            return;                                                         // (the same line again next frame)
        } else if (!strcmp(cmd, "at") || !strcmp(cmd, "go")) {          // at THING U V UP TU TV TUP: the camera in the frame of the first thing of that name (spaces as _), looking at the second place;  go U V SPEED: on foot towards a place in the frame of the last "at"
            static const WyThing *t; const bool at = cmd[0] == 'a'; if (at) { char nm[32]; SDL_strlcpy(nm, a1, sizeof nm); for (char *q = nm; *q; q++) if (*q == '_') *q = ' '; t = NULL; for (int i = 0; i < wy_nthing && !t; i++) if (!strcmp(WT_NAME[wy_thing[i].name], nm)) t = &wy_thing[i]; }
            if (!t || (at ? sscanf(rest, "%*s %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6 : sscanf(rest, "%f %f %f", &v[0], &v[1], &v[2]) != 3)) { srv_finish(s, c, "ticket ends: at needs THING U V UP TU TV TUP, and a thing that stands there; go needs U V SPEED after it"); return; }
            const float cy = cosf(t->yaw), sy = sinf(t->yaw), S = t->scale; if (at) { s->walked = false; *c->pos = v3(t->x + S * (v[0] * cy - v[1] * sy), t->y + S * v[2], t->z + S * (v[0] * sy + v[1] * cy)); look_yp(*c->pos, v3(t->x + S * (v[3] * cy - v[4] * sy), t->y + S * v[5], t->z + S * (v[3] * sy + v[4] * cy)), c->yaw, c->pitch); s->settle = 90; }
            else { const float X = t->x + S * (v[0] * cy - v[1] * sy), Z = t->z + S * (v[0] * sy + v[1] * cy); static Walk w; const float e[3] = { c->pos->x, c->pos->y, c->pos->z }; if (!s->walked || fabsf(e[0] - w.feet[0]) + fabsf(e[1] - w.eye) + fabsf(e[2] - w.feet[2]) > 0.01f) { wk_start(&w, e); wk_move(&w, c->r->flora, -1e9f, 0, 0, false, 0.01f); for (int i = 0; i < 90; i++) wk_move(&w, c->r->flora, -1e9f, 0, 0, false, 1.0f / 60.0f); } s->walked = true; float d = 0; int i = 0;
                for (; i < 1200; i++) { const float dx = X - w.feet[0], dz = Z - w.feet[2]; d = hypotf(dx, dz); if (d < 0.08f) break; const float k = fminf(v[2], d * 60.0f) / d; wk_move(&w, c->r->flora, c->r->water.on ? c->r->water.level : -1e9f, dx * k, dz * k, false, 1.0f / 60.0f); }
                *c->pos = v3(w.feet[0], w.eye, w.feet[2]); const float p[3] = { w.feet[0], w.feet[1], w.feet[2] }; float o[3]; wk_local(t, p, o); srv_log(s, "go: at %.2f %.2f, up %.2f, %s, %.2f m short, %.1f s", (double)o[0], (double)o[2], (double)o[1], w.ground ? w.thing ? "on something built" : "on the ground" : "in the air", (double)d, i / 60.0); }
        } else if (!strcmp(cmd, "tree")) {                              // tree NAME [METRES [UP [TURN]]]: before the nearest plant of that name (spaces as _) among those listed round the camera, looking at it at UP metres
            char nm[32]; SDL_strlcpy(nm, a1, sizeof nm); for (char *q = nm; *q; q++) if (*q == '_') *q = ' '; float d = 2.5f, up = 1.5f, an = 0.0f; sscanf(rest, "%*s %f %f %f", &d, &up, &an); const Flora *f = c->r->flora; const FlInst *t = NULL; float best = 1e9f;
            for (int i = 0; f && i < f->nall; i++) { const FlInst *q = &f->all[i]; const float e = hypotf(q->x - c->pos->x, q->z - c->pos->z); if (e < best && !strncmp(f->p[(int)q->id].name, nm, strlen(nm))) { best = e; t = q; } }
            if (!t) { srv_finish(s, c, "ticket ends: no such plant near here"); return; } const float X = t->x + d * sinf(an), Z = t->z + d * cosf(an); s->walked = false; *c->pos = v3(X, fmaxf(t->y + up, geo_terrain_height(X, Z) + 0.3f), Z); look_yp(*c->pos, v3(t->x, t->y + up, t->z), c->yaw, c->pitch); s->settle = 90; srv_log(s, "tree: %s at %.1f %.1f %.1f, %.0f m off", f->p[(int)t->id].name, (double)t->x, (double)t->y, (double)t->z, (double)best);
        } else if (!strcmp(cmd, "walk")) {                              // walk FORWARD SIDE SECONDS [jump]: on foot from where the camera is (metres a second), at once, 60 steps a second; says where that leads
            float fw, sd, sec; char how[8] = ""; if (sscanf(rest, "%f %f %f %7s", &fw, &sd, &sec, how) < 3 || sec < 0.0f || sec > 120.0f) { srv_finish(s, c, "ticket ends: walk needs FORWARD SIDE SECONDS [jump]"); return; }
            static Walk w; const float e[3] = { c->pos->x, c->pos->y, c->pos->z }; if (!s->walked || fabsf(e[0] - w.feet[0]) + fabsf(e[1] - w.eye) + fabsf(e[2] - w.feet[2]) > 0.01f) wk_start(&w, e); s->walked = true; const float y = *c->yaw; float top = w.feet[1];
            for (int i = 0; i < (int)(sec * 60.0f); i++) { wk_move(&w, c->r->flora, c->r->water.on ? c->r->water.level : -1e9f, fw * sinf(y) + sd * cosf(y), -fw * cosf(y) + sd * sinf(y), how[0] == 'j' && i % 60 == 0, 1.0f / 60.0f); top = fmaxf(top, w.feet[1]); }
            *c->pos = v3(w.feet[0], w.eye, w.feet[2]); srv_log(s, "walk: feet %.2f %.2f %.2f, highest %.2f, %s%s, land %.2f", (double)w.feet[0], (double)w.feet[1], (double)w.feet[2], (double)top, w.ground ? "standing" : "in the air", w.thing ? " on something built" : "", (double)geo_terrain_height(w.feet[0], w.feet[2]));
        } else if (!strcmp(cmd, "over")) {                              // over RADIUS: across each lying trunk within so many metres, at eight places from its root end to its tip: w: at a walk, j: with a jump, #: neither
            const Flora *f = c->r->flora; const float rad = (float)atof(a1);
            for (int i = 0; f && i < f->nall; i++) { const FlInst *t = &f->all[i]; if (!f->lies[(int)t->id] || hypotf(t->x - c->pos->x, t->z - c->pos->z) > rad) continue; const float cy = cosf(t->yaw), sy = sinf(t->yaw), R = f->p[(int)t->id].radius * t->scale; char out[9] = "########";
                for (int k = 0; k < 8; k++) for (int how = 0; how < 4 && out[k] == '#'; how++) { const float u = R * (((float)k + 0.5f) / 4.0f - 1.0f), side = how & 1 ? 1.0f : -1.0f, v = 1.6f * side, x = t->x + u * cy - v * sy, z = t->z + u * sy + v * cy, e[3] = { x, geo_terrain_height(x, z) + WK_EYE, z }; Walk w; wk_start(&w, e); w.feet[1] = e[1] - WK_EYE;
                    for (int n = 0; n < 75; n++) wk_step(&w, f, c->r->water.on ? c->r->water.level : -1e9f, side * 2.8f * sy, -side * 2.8f * cy, how > 1 && n == 15, 1.0f / 60.0f);
                    const float dx = w.feet[0] - t->x, dz = w.feet[2] - t->z, q = -dx * sy + dz * cy, p_ = dx * cy + dz * sy; if (q * side < -0.7f && fabsf(p_ - u) < 0.5f) out[k] = how > 1 ? 'j' : 'w'; }
                srv_log(s, "over: %s at %.1f %.1f, size %.2f: %s", f->p[(int)t->id].name, (double)t->x, (double)t->z, (double)t->scale, out); }
        } else if (!strcmp(cmd, "stuck")) {                             // stuck RADIUS WALKS [raw]: that many walks of 12 s from places round the camera, at a run and by chance; says where one cannot get away any more in any direction (raw: without the help that src/walk.c gives then)
            float rad = 60.0f; int n = 100; char how_[8] = ""; sscanf(rest, "%f %d %7s", &rad, &n, how_); const bool raw_ = how_[0] == 'r'; uint32_t q = 12345u; int bad = 0; const Flora *f = c->r->flora;
            #define SK_ ((float)((q = q * 1664525u + 1013904223u) >> 8) / 16777216.0f)
            for (int i = 0; i < n; i++) {
                const float a = SK_ * 6.2832f, d = rad * sqrtf(SK_), x = c->pos->x + d * cosf(a), z = c->pos->z + d * sinf(a), e[3] = { x, geo_terrain_height(x, z) + WK_EYE, z }; Walk w; wk_start(&w, e); float h = SK_ * 6.2832f;
                for (int t = 0; t < 24; t++) { const float at[2] = { w.feet[0], w.feet[2] }; h += (SK_ - 0.5f) * 2.5f; const float v = SK_ < 0.5f ? 7.0f : 2.8f; for (int k = 0; k < 35; k++) (raw_ ? wk_step : wk_move)(&w, f, wk_sea(c->r, &w), v * cosf(h), v * sinf(h), SK_ < 0.01f, 1.0f / 70.0f);
                    if (hypotf(w.feet[0] - at[0], w.feet[2] - at[1]) > 0.3f) continue;
                    if (!raw_) { const Walk was = w; for (int k = 0; k < 210; k++) wk_move(&w, f, wk_sea(c->r, &w), 2.8f * cosf(h), 2.8f * sinf(h), false, 1.0f / 70.0f); if (hypotf(w.feet[0] - was.feet[0], w.feet[2] - was.feet[2]) > 0.3f) continue; }
                    float most = 0.0f; for (int g = 0; g < 12; g++) { Walk o = w; for (int k = 0; k < 70; k++) wk_step(&o, f, wk_sea(c->r, &o), 2.8f * cosf((float)g * 0.5236f), 2.8f * sinf((float)g * 0.5236f), false, 1.0f / 70.0f); most = fmaxf(most, hypotf(o.feet[0] - w.feet[0], o.feet[2] - w.feet[2])); }
                    if (most < 0.5f) { bad++; srv_log(s, "stuck: feet %.2f %.2f %.2f (eye %.2f), the land %.2f, to walk on %.2f, %s%s%s%d, best way %.2f m", (double)w.feet[0], (double)w.feet[1], (double)w.feet[2], (double)w.eye, (double)geo_terrain_height(w.feet[0], w.feet[2]), (double)wk_land(w.feet), w.swim ? "swimming, " : "", w.ground ? "standing, " : "in the air, ", w.thing ? "on a thing, " : "", w.stuck, (double)most); break; }
                }
            }
            #undef SK_
            srv_log(s, "stuck: %d of %d walks", bad, n);
        } else if (!strcmp(cmd, "stroll")) {                            // stroll NAME FRAMES [SPEED]: along the road nearest to the camera, the way it looks, SPEED metres a second (2.8), 60 frames to each; the frames with something odd in them are kept (src/stroll.c)
            static Walk w; int n = 0; float sp = 2.8f; if (sscanf(rest, "%*s %d %f", &n, &sp) < 1 || !srv_name_ok(a1, strlen(a1)) || n < 20 || n > 40000) { srv_finish(s, c, "ticket ends: stroll needs NAME FRAMES [SPEED]"); return; }
            if (s->settle > 0) { s->settle--; return; }
            if (!s->fly_i) { st_free(); const float e[3] = { c->pos->x, c->pos->y, c->pos->z }; wk_start(&w, e); GeoWayPt p; if (geo_way_dist(e[0], e[2], GEO_ROAD, &p) < 1e8f) { w.feet[0] = p.x; w.feet[2] = p.z; w.feet[1] = fmaxf(w.feet[1], geo_terrain_height(p.x, p.z)); } for (int i = 0; i < 240; i++) wk_move(&w, c->r->flora, -1e9f, 0, 0, false, 1.0f / 60.0f); s->walked = true; }
            else if (s->fly_i > 1) { const float at[5] = { c->pos->x, c->pos->y, c->pos->z, *c->yaw, *c->pitch }; st_frame(c->r, at); }
            if (++s->fly_i > n || !st_step(&w, c->r, c->yaw, c->pitch, sp)) { st_write(s->dir, a1, s); st_free(); s->fly_i = 0; s->pc++; s->wait = 1; return; }
            *c->pos = v3(w.feet[0], w.eye, w.feet[2]); r_screenshot(c->r, "*");
            return;
        } else if (!strcmp(cmd, "look")) {
            if (sscanf(rest, "%f %f %f", &v[0], &v[1], &v[2]) != 3) { srv_finish(s, c, "ticket ends: look needs X Y Z"); return; }
            look_yp(*c->pos, v3(v[0], v[1], v[2]), c->yaw, c->pitch);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "anchor")) {
            int found = -1;
            for (int i = 0; i < c->nanch; i++) if (!strcmp(c->anchors[i].name, a1)) found = i;
            if (found < 0) { srv_log(s, "unknown anchor %s", a1); srv_finish(s, c, "ticket ends: unknown anchor"); return; }
            s->walked = false; *c->pos = c->anchors[found].pos; *c->yaw = c->anchors[found].yaw; *c->pitch = c->anchors[found].pitch;
            s->settle = 90;
        } else if (!strcmp(cmd, "anchors")) {
            for (int i = 0; i < c->nanch; i++) srv_log(s, "anchor %s: cam %.2f %.2f %.2f yaw %.4f pitch %.4f", c->anchors[i].name, c->anchors[i].pos.x, c->anchors[i].pos.y, c->anchors[i].pos.z, c->anchors[i].yaw, c->anchors[i].pitch);
        } else if (!strcmp(cmd, "mode")) {
            bool ok;
            int m = srv_mode_mask(c, a1, &ok);
            if (!ok) { srv_log(s, "unknown mode %s", a1); srv_finish(s, c, "ticket ends: unknown mode"); return; }
            s->mask = m;
            r_set_debug(c->r, m);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "sky")) {
            r_look lk = *r_get_look(c->r);
            if (!strcmp(a1, "default")) r_set_look(c->r, NULL);
            else if (sscanf(rest, "%f %f %f %f %f %f", &lk.horizon[0], &lk.horizon[1], &lk.horizon[2], &lk.zenith[0], &lk.zenith[1], &lk.zenith[2]) != 6) { srv_finish(s, c, "ticket ends: sky needs HR HG HB ZR ZG ZB (or default)"); return; }
            else { lk.air = 0.0f; r_set_look(c->r, &lk); }                  // (a painted sky)
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "paint")) {
            size_t l = strlen(a1);
            if (!strcmp(a1, "none")) r_set_paint(c->r, NULL, 0.0f);
            else if (l > 4 && srv_path_ok(a1) && !strchr(a1, ':') && !strcmp(a1 + l - 4, ".png")) r_set_paint(c->r, a1, 0.0f);
            else { srv_finish(s, c, "ticket ends: paint needs a relative .png path or none"); return; }
            if (s->settle < 150) s->settle = 150;
        } else if (!strcmp(cmd, "painttiles")) {
            if (!strcmp(a1, "none")) r_set_paint_tiles(c->r, NULL);
            else if (!srv_path_ok(a1) || strchr(a1, ':') || !r_set_paint_tiles(c->r, a1)) { srv_finish(s, c, "ticket ends: painttiles needs a relative folder with overview.png"); return; }
            if (s->settle < 200) s->settle = 200;
        } else if (!strcmp(cmd, "decals")) {
            r_clear_decals(c->r);
            if (s->settle < 90) s->settle = 90;
        } else if (!strcmp(cmd, "rocks")) {
            float d = 1.0f;
            if (sscanf(rest, "%f", &d) != 1) { srv_finish(s, c, "ticket ends: rocks DENSITY (0 none, 1 the default)"); return; }
            r_set_rocks(c->r, d);
        } else if (!strcmp(cmd, "aomode")) {
            int m = 1;
            if (sscanf(rest, "%d", &m) != 1) { srv_finish(s, c, "ticket ends: aomode 0|1"); return; }
            r_set_ao_mode(c->r, m);
        } else if (!strcmp(cmd, "gpucull")) {
            int on = 1;
            if (sscanf(rest, "%d", &on) != 1) { srv_finish(s, c, "ticket ends: gpucull 0|1"); return; }
            r_set_gpu_cull(c->r, on != 0);
            srv_log(s, "gpucull %d: the props are culled on the %s", on != 0, r_gpu_culling(c->r) ? "GPU (frustum, cone, occlusion)" : "CPU (frustum, cone)");
        } else if (!strcmp(cmd, "decal")) {
            float x, z, hw, hl, ang, col[3], op, soft;
            if (sscanf(rest, "%f %f %f %f %f %f %f %f %f %f", &x, &z, &hw, &hl, &ang, &col[0], &col[1], &col[2], &op, &soft) != 10) { srv_finish(s, c, "ticket ends: decal needs X Z HALFW HALFL ANGLE R G B OPACITY SOFT"); return; }
            if (!r_add_decal(c->r, x, z, hw, hl, ang, col, op, soft)) { srv_finish(s, c, "ticket ends: at most 16 decals"); return; }
            if (s->settle < 90) s->settle = 90;
        } else if (!strcmp(cmd, "veg") || !strcmp(cmd, "vegdist") || !strcmp(cmd, "vegdens") || !strcmp(cmd, "grassblades") || !strcmp(cmd, "grassradius") || !strcmp(cmd, "grasscards") || !strcmp(cmd, "grassfar") || !strcmp(cmd, "grasscull") || !strcmp(cmd, "vegglow") || !strcmp(cmd, "vegsize") || !strcmp(cmd, "wind") || !strcmp(cmd, "treeline")) {
            r_veg vg = *r_get_veg(c->r);
            bool ok = true;
            if (!strcmp(cmd, "veg")) { int g, b, t; ok = sscanf(rest, "%d %d %d", &g, &b, &t) == 3; vg.grass = g != 0; vg.bushes = b != 0; vg.trees = t != 0; }
            else if (!strcmp(cmd, "vegdist")) ok = sscanf(rest, "%f %f %f", &vg.grass_distance, &vg.bush_distance, &vg.tree_distance) == 3;
            else if (!strcmp(cmd, "vegdens")) ok = sscanf(rest, "%f %f %f", &vg.grass_density, &vg.bush_density, &vg.tree_density) == 3;
            else if (!strcmp(cmd, "vegglow")) ok = sscanf(rest, "%f", &vg.translucency) == 1;
            else if (!strcmp(cmd, "grasscull")) { int on = 1; ok = sscanf(rest, "%d", &on) == 1; vg.grass_cull_off = on == 0 ? 1 : on == 2 ? 2 : 0; }
            else if (!strcmp(cmd, "grassfar")) { int k; ok = sscanf(rest, "%d", &k) == 1; if (ok) r_set_grass_far(c->r, k != 0); }      // grassfar 0|1: the thinned cards past the third ring
            else if (!strcmp(cmd, "grasscards")) ok = sscanf(rest, "%d", &vg.grass_card_ring) == 1 && vg.grass_card_ring >= 0 && vg.grass_card_ring <= 4;
            else if (!strcmp(cmd, "grassblades") || !strcmp(cmd, "grassradius")) {            // 1 to 3 numbers: one per ring
                float q[3] = { 0, 0, 0 };
                int nq = sscanf(rest, "%f %f %f", &q[0], &q[1], &q[2]);
                ok = nq >= 1 && q[0] > 0.0f && (nq < 2 || q[1] > 0.0f) && (nq < 3 || q[2] > 0.0f);
                if (ok) {
                    bool bl = !strcmp(cmd, "grassblades");
                    for (int i = 0; i < nq; i++) { if (bl) vg.ring_blades[i] = q[i]; else vg.ring_radius[i] = q[i]; }
                    vg.grass_rings = nq;
                    if (!bl) vg.grass_distance = q[nq - 1];
                }
            }
            else if (!strcmp(cmd, "vegsize")) ok = sscanf(rest, "%f %f", &vg.grass_height, &vg.tree_size) == 2;
            else if (!strcmp(cmd, "treeline")) ok = sscanf(rest, "%f", &vg.treeline) == 1;
            else ok = sscanf(rest, "%f %f", &vg.wind_deg, &vg.wind_strength) == 2;
            if (!ok) { srv_finish(s, c, "ticket ends: veg G B T (0 or 1) | vegdist G B T (m) | vegdens G B T (0..1) | grassblades B1 [B2 B3] (blades per m2 in each grass ring) | grassradius R1 [R2 R3] (m, each ring's outer radius) | grasscards RING (the first ring made of cards, 0: none) | grasscull 0|1|2 (the grass outside the view: not made; 2: and the rings tinted red, green, blue) | vegglow S (light through the blades and leaves: 0 none, 1 default) | vegsize GRASS TREES | treeline M | wind DEG STRENGTH"); return; }
            r_set_veg(c->r, &vg);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "clouds")) {
            r_clouds cd = *r_get_clouds(c->r);
            int on;
            int got = sscanf(rest, "%d %f %f %f %f %f", &on, &cd.coverage, &cd.scale, &cd.height, &cd.speed, &cd.shadow);
            if (got < 1) { srv_finish(s, c, "ticket ends: clouds ON [COVERAGE SCALE HEIGHT SPEED SHADOW]"); return; }
            cd.on = on != 0;
            r_set_clouds(c->r, &cd);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "sea")) {                                  // sea 0|1: waves that know the shore (sea.frag), or the same waves everywhere (the mesh)
            r_set_sea(c->r, atoi(rest) != 0);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "colour")) {                               // colour PERCENT: the slider of that name
            ui_colour(c->r, fminf(fmaxf((float)atof(rest), 0.0f), 200.0f) * 0.01f);
            if (s->settle < 4) s->settle = 4;
        } else if (!strcmp(cmd, "weather")) {                              // weather FOG [TOP RAIN WET SNOW LYING [AUTUMN [BARE [BLOOM [DEW [ICE [TORN [FROST [RAINBOW [CLING [HAZE [HAIL]]]]]]]]]]]]: each 0..1, TOP in metres over the water (r_weather in gpu2.h)
            r_weather wx = *r_get_weather(c->r);
            wx.autumn = wx.bare = wx.bloom = wx.dew = wx.ice = wx.torn = wx.frost = wx.rainbow = wx.cling = wx.haze = wx.hail = 0.0f;                // (what is not given is none: a line says the whole weather)
            int got = sscanf(rest, "%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &wx.fog, &wx.fog_top, &wx.rain, &wx.wet, &wx.snow, &wx.lying, &wx.autumn, &wx.bare, &wx.bloom, &wx.dew, &wx.ice, &wx.torn, &wx.frost, &wx.rainbow, &wx.cling, &wx.haze, &wx.hail);
            if (got != 1 && got < 6) { srv_finish(s, c, "ticket ends: weather FOG [TOP RAIN WET SNOW LYING [AUTUMN [BARE [BLOOM [DEW [ICE [TORN [FROST [RAINBOW [CLING [HAZE [HAIL]]]]]]]]]]]]"); return; }
            r_set_weather(c->r, &wx);
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "life")) {                                 // life LEAVES POLLEN FIREFLIES BUTTERFLIES BIRDS [INSECTS [POND]]: how much of each (0 none, 1 normal, more: more)
            r_life lf = *r_get_life(c->r);
            if (sscanf(rest, "%f %f %f %f %f %f %f", &lf.leaves, &lf.pollen, &lf.fireflies, &lf.butterflies, &lf.birds, &lf.insects, &lf.pond) < 5) { srv_finish(s, c, "ticket ends: life LEAVES POLLEN FIREFLIES BUTTERFLIES BIRDS [INSECTS]"); return; }
            r_set_life(c->r, &lf);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "row")) {                                  // row GO TURN FRAMES: at the oars of the nearest boat (within 3 m) for so many frames; GO, TURN: -1..1. FRAMES 0: out of it (src/boat.c)
            float go = 0, tn = 0; int n = 0; if (sscanf(rest, "%f %f %d", &go, &tn, &n) < 3 || n < 0 || n > 6000) { srv_finish(s, c, "ticket ends: row needs GO TURN FRAMES"); return; }
            if (s->settle > 0) { s->settle--; return; } if (!n) bt_leave(); else { const float p[3] = { c->pos->x, c->pos->y, c->pos->z }; if (bt.row < 0 && !bt_take(p)) { srv_finish(s, c, "ticket ends: no boat near"); return; }
                bt.go = go; bt.turn = tn; float q[3], dy_ = 0, tp[2]; if (bt_seat(c->r, q, &dy_, tp)) { *c->pos = v3(q[0], q[1] + 0.86f, q[2]); *c->yaw += dy_; } if (s->fly_i++ < n) return; s->fly_i = 0; const Boat *b = &bt.b[bt.row]; srv_log(s, "row: at %.2f %.2f, yaw %.2f, %.2f m/s ahead, %.2f to the side, turns %.2f", (double)b->x, (double)b->z, (double)b->yaw, (double)b->v, (double)b->side, (double)b->w); }
        } else if (!strcmp(cmd, "who")) {                                  // who: the smallest animals that are awake round the camera, and what the map of the world says there (src/crit.c, src/where.c)
            if (s->settle > 0) { s->settle--; return; }
            static const char *const N[5] = { "", "frog", "crab", "lizard", "wagtail" }; const WmCell w = wm_at(c->pos->x, c->pos->z); srv_log(s, "who: clear above %.1f m, built %.1f m, food %d, water %d, %.1f m deep", w.over / 4.0, w.top / 4.0, w.food, w.wet >> 5, (w.wet & 31) / 8.0);
            for (int i = 0; i < cr.n; i++) { const Crit *q = &cr.c[i]; if (q->seen >= cr.frame - 1) srv_log(s, "who: %s at %.2f %.2f %.2f yaw %.2f act %d", N[q->kind], (double)q->x, (double)q->y, (double)q->z, (double)q->yaw, q->act); }
        } else if (!strcmp(cmd, "stars")) {                                // stars 0|1: the real stars in place of the invented ones (src/stars.c)
            r_night nt = *r_get_night(c->r); nt.real = atoi(a1) != 0; r_set_night(c->r, &nt); if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "night")) {                                // night ON [DAY [STARS MILKY METEORS MOON_SIZE MOON_LIGHT]]: the night sky; DAY: the moon's age (0 new, 14.8 full, -1 none)
            r_night nt = *r_get_night(c->r);
            int on;
            int got = sscanf(rest, "%d %f %f %f %f %f %f", &on, &nt.day, &nt.stars, &nt.milky, &nt.meteors, &nt.moon_size, &nt.moon_light);
            if (got < 1 || (got > 2 && got < 7)) { srv_finish(s, c, "ticket ends: night ON [DAY [STARS MILKY METEORS MOON_SIZE MOON_LIGHT]]"); return; }
            nt.on = on != 0;
            r_set_night(c->r, &nt);
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "water")) {
            r_water wt = *r_get_water(c->r);
            int on;
            int got = sscanf(rest, "%d %f %f %f %f %f %f", &on, &wt.level, &wt.waves, &wt.clarity, &wt.deep[0], &wt.deep[1], &wt.deep[2]);
            if (got < 1 || (got > 1 && got < 4) || (got > 4 && got < 7)) { srv_finish(s, c, "ticket ends: water ON [LEVEL WAVES CLARITY [R G B]]"); return; }
            wt.on = on != 0;
            r_set_water(c->r, &wt);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "goto")) {                                 // goto TEXT: where the key G would go
            go_find(c->anchors, c->nanch, rest); char o[300] = ""; for (int i = 0; i < go_.n; i++) { char t[60]; snprintf(t, sizeof t, "%s%s %d", i ? ", " : "", go_.hit[i].name, go_.hit[i].score); strcat(o, t); } srv_log(s, "goto %s: %s", rest, go_.n ? o : "nothing"); if (go_.n) { const GoHit h = go_.hit[0]; const vec3 was = *c->pos; bool ok = true; if (h.thing >= 0) ok = go_stand(c->r, h.thing, &was, c->pos, c->yaw, c->pitch); else for (int i = 0; i < c->nanch; i++) if (!strcmp(c->anchors[i].name, h.name)) { *c->pos = c->anchors[i].pos; *c->yaw = c->anchors[i].yaw; *c->pitch = c->anchors[i].pitch; } if (!ok) srv_log(s, "goto: no way there"); if (s->settle < 60) s->settle = 60; }
        } else if (!strcmp(cmd, "slack")) {                                // slack W H [WIDTH]: draws into a corner of larger pictures, and so many pixels wide: what the gliding size does (r_set_slack)
            int w = 0, h = 0, width = 0; if (sscanf(rest, "%d %d %d", &w, &h, &width) < 2) { srv_finish(s, c, "ticket ends: slack W H [WIDTH]"); return; } r_set_slack(c->r, w, h, width);
        } else if (!strcmp(cmd, "storm")) {                                  // storm SWELL CHOP FOAM SPRAY: the open sea, each against what the wind gives it (1)
            r_water wt = *r_get_water(c->r); if (sscanf(rest, "%f %f %f %f", &wt.swell, &wt.chop, &wt.foam, &wt.spray) != 4) { srv_finish(s, c, "ticket ends: storm SWELL CHOP FOAM SPRAY"); return; } r_set_water(c->r, &wt); if (s->settle < 12) s->settle = 12;
        } else if (!strcmp(cmd, "aa")) {                                   // aa NAME: off, fxaa, smaa, taa, taa+fxaa, taa+smaa or ssaa (r_set_aa)
            int k = 0; while (r_aa_name(k) && strcmp(r_aa_name(k), a1)) k++; if (!r_aa_name(k)) { srv_finish(s, c, "ticket ends: aa needs off, fxaa, smaa, taa, taa+fxaa, taa+smaa or ssaa"); return; } r_set_aa(c->r, k); if (s->settle < 12) s->settle = 12;
        } else if (!strcmp(cmd, "sprites")) {                              // sprites N [RUN [PLAIN]]: little people in front of the camera, standing, or running by at RUN metres a second (0: none)
            { int n_ = 0; float run_ = 0.0f; sscanf(rest, "%d %f", &n_, &run_); float pl_ = 0.5f; sscanf(rest, "%*d %*f %f", &pl_); r_sprite_plain(c->r, pl_); r_sprite_test(c->r, n_, run_); } if (s->settle < 6) s->settle = 6;
        } else if (!strcmp(cmd, "sand")) {                                // sand K: a sandstorm over the desert (r_weather.sand), 0..1; a wind to go with it: wind 20 1.9
            r_weather wx = *r_get_weather(c->r); wx.sand = (float)atof(a1); r_set_weather(c->r, &wx); if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "haze")) {                                // haze K: the damp that rises in columns (r_weather.haze), 0..1; the rest of the weather stays
            { r_weather wx = *r_get_weather(c->r); wx.haze = (float)atof(a1); r_set_weather(c->r, &wx); }
        } else if (!strcmp(cmd, "caustics")) {                             // caustics 0|1: the net of light on the bed: painted lines, or rays followed through waves
            r_set_caustics(c->r, atoi(a1) != 0);
        } else if (!strcmp(cmd, "level")) {                                // level L: every plant and building as its near mesh (0), its light one (1) or its picture (2); -1: as it should be
            r_force_level(c->r, atoi(a1)); if (s->settle < 3) s->settle = 3;
        } else if (!strcmp(cmd, "dither")) {                               // dither 0|1: half a colour step of noise over the finished picture
            r_set_dither(c->r, atoi(a1) != 0);
        } else if (!strcmp(cmd, "date")) {                                 // date DAY: days since 1 January, for the moon's and the planets' places (0: no date)
            r_night n = *r_get_night(c->r); n.date = (float)atof(a1); r_set_night(c->r, &n);
        } else if (!strcmp(cmd, "grade")) {
            r_grade gd = *r_get_grade(c->r);
            int on;
            int got = sscanf(rest, "%d %f %f %f %f %f %f %f %f %f", &on, &gd.exposure, &gd.contrast, &gd.saturation, &gd.bloom, &gd.vignette, &gd.warmth, &gd.adapt, &gd.film, &gd.grain);
            if (got < 1 || (got > 1 && got < 7)) { srv_finish(s, c, "ticket ends: grade ON [EXPOSURE CONTRAST SATURATION BLOOM VIGNETTE WARMTH [ADAPT [FILM GRAIN]]]"); return; }
            gd.on = on != 0;
            r_set_grade(c->r, &gd);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "lens")) {                                  // lens BLUR [SHUTTER [NOISE]]: 1 0.4 1 are the defaults, 0 0 0 none of it
            r_grade gd = *r_get_grade(c->r);
            if (sscanf(rest, "%f %f %f", &gd.dof, &gd.shutter, &gd.noise) < 1) { srv_finish(s, c, "ticket ends: lens BLUR [SHUTTER [NOISE]]"); return; }
            r_set_grade(c->r, &gd);
            if (s->settle < 10) s->settle = 10;
        } else if (!strcmp(cmd, "snow")) {                                  // snow METRES: where the snow starts (55: the default; the Scotland world has none below 400)
            r_look lk = *r_get_look(c->r);
            if (sscanf(rest, "%f", &lk.snow_line) != 1) { srv_finish(s, c, "ticket ends: snow needs METRES (the snow line)"); return; }
            r_set_look(c->r, &lk);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "atmo")) {
            r_look lk = *r_get_look(c->r);
            if (sscanf(rest, "%f %f %f", &lk.fog_falloff, &lk.haze_tint, &lk.sun_disc) != 3 || lk.fog_falloff < 0.0f) { srv_finish(s, c, "ticket ends: atmo needs FALLOFF (1/m, 0 or more) HAZE_TINT (0..1) SUN_DISC (size, 0 none)"); return; }
            r_set_look(c->r, &lk);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "air")) {                                  // air ON [HAZE [MIST [R G B]]]: the physical sky, its haze, the shafts under the trees, the sun above the air
            r_look lk = *r_get_look(c->r);
            int on = 1;
            int got = sscanf(rest, "%d %f %f %f %f %f", &on, &lk.haze, &lk.mist, &lk.sun_space[0], &lk.sun_space[1], &lk.sun_space[2]);
            if ((got != 1 && got != 2 && got != 3 && got != 6) || lk.haze < 0.0f) { srv_finish(s, c, "ticket ends: air ON [HAZE [MIST [R G B]]]"); return; }
            lk.air = on ? 1.0f : 0.0f;
            r_set_look(c->r, &lk);
            if (s->settle < 120) s->settle = 120;
        } else if (!strcmp(cmd, "fog")) {
            r_look lk = *r_get_look(c->r);
            if (sscanf(rest, "%f", &lk.fog_distance) != 1 || lk.fog_distance < 10.0f) { srv_finish(s, c, "ticket ends: fog needs a distance in metres (10 or more)"); return; }
            r_set_look(c->r, &lk);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "daycurve")) {
            r_look lk = *r_get_look(c->r);
            if (sscanf(rest, "%f %f %f %f %f %f %f %f %f %f", &lk.day[0], &lk.day[1], &lk.warm[0], &lk.warm[1], &lk.amb[0], &lk.amb[1], &lk.amb_min, &lk.sky[0], &lk.sky[1], &lk.sky_min) != 10) { srv_finish(s, c, "ticket ends: daycurve needs 10 numbers"); return; }
            r_set_look(c->r, &lk);
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "suncol")) {
            r_look lk = *r_get_look(c->r);
            if (sscanf(rest, "%f %f %f %f %f %f %f %f %f", &lk.sun_low[0], &lk.sun_low[1], &lk.sun_low[2], &lk.sun_high[0], &lk.sun_high[1], &lk.sun_high[2], &lk.ambient[0], &lk.ambient[1], &lk.ambient[2]) != 9) { srv_finish(s, c, "ticket ends: suncol needs 9 numbers: LR LG LB HR HG HB AR AG AB"); return; }
            r_set_look(c->r, &lk);
            if (s->settle < 120) s->settle = 120;
        } else if (!strcmp(cmd, "sun")) {
            float az = 52.0f, el = 48.0f;
            if (sscanf(rest, "%f %f", &az, &el) != 2) { srv_finish(s, c, "ticket ends: sun needs AZIMUTH ELEVATION in degrees"); return; }
            r_set_sun(c->r, az, el);
            if (s->settle < 120) s->settle = 120;
        } else if (!strcmp(cmd, "light")) {
            r_light lt = { { 0, 0, 0 }, 25.0f, { 1.0f, 0.72f, 0.42f }, 4.0f, { 0, -1, 0 }, 0.0f, { 0, 0 }, 0, 0.0f, 0.0f };
            if (sscanf(rest, "%f %f %f %f %f %f %f %f %f %f %f %f %f %f %d %f %f", &lt.pos[0], &lt.pos[1], &lt.pos[2], &lt.intensity, &lt.radius, &lt.rgb[0], &lt.rgb[1], &lt.rgb[2], &lt.dir[0], &lt.dir[1], &lt.dir[2], &lt.cone_deg, &lt.size[0], &lt.size[1], &lt.mode, &lt.rate, &lt.depth) < 5) { srv_finish(s, c, "ticket ends: light needs X Y Z INTENSITY RADIUS [R G B [DX DY DZ CONE_DEG [W H [MODE RATE DEPTH]]]]"); return; }
            srv_log(s, "light %d added", r_light_add(c->r, &lt));
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "quality")) {
            r_set_quality(c->r, !strcmp(a1, "auto") ? 0 : atoi(a1));
            if (s->settle < 90) s->settle = 90;
        } else if (!strcmp(cmd, "treeshadows")) {                           // treeshadows 0|1: the plants' own shapes in their shadow near the camera
            r_set_tree_shadows(c->r, atoi(a1) != 0);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "size")) {                                  // size W H: draw at this size inside, shots are written 1:1 (0: back to normal)
            int w = 0, h = 0; sscanf(rest, "%d %d", &w, &h);
            r_set_size(c->r, w, h);
            if (s->settle < 40) s->settle = 40;
        } else if (!strcmp(cmd, "animal")) {                                // animal X Z: the nearest deer, sheep or cow is put there
            float x = 0.0f, z = 0.0f; if (sscanf(rest, "%f %f", &x, &z) != 2 || !r_put_animal(c->r, x, z)) srv_log(s, "animal: none near");
            if (s->settle < 6) s->settle = 6;
        } else if (!strcmp(cmd, "ultra")) {                                 // ultra 0|1: no limit on the time a frame takes: everything as far as it can be seen
            r_set_ultra(c->r, atoi(a1) != 0);
            if (s->settle < 20) s->settle = 20;
        } else if (!strcmp(cmd, "foliage") || !strcmp(cmd, "trees_far")) {      // foliage F, trees_far F: how far grass and bushes, how far trees, against the planner's distances (0.25 .. 3)
            if (cmd[0] == 'f') r_set_foliage_far(c->r, (float)atof(a1)); else r_set_tree_far(c->r, (float)atof(a1)); if (s->settle < 12) s->settle = 12;
        } else if (!strcmp(cmd, "torch")) {                                 // torch 0|1: a torch in one's hand
            tc_.want = atoi(a1) != 0; if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "lamps")) {                                 // lamps F: how far off windows and fires light what is round them (0.25 .. 3)
            r_set_lamp_far(c->r, (float)atof(a1)); if (s->settle < 12) s->settle = 12;
        } else if (!strcmp(cmd, "range")) {                                 // range M: full detail to so many metres (43 .. 187)
            r_set_range(c->r, (float)atof(a1));
            if (s->settle < 60) s->settle = 60;
        } else if (!strcmp(cmd, "window")) {                                // window NAME SECONDS [ARGUMENTS]: the program with a real window on the screen, that long; what it says goes to NAME.log
            { int k = 0; char **l = SDL_GlobDirectory(SDL_GetBasePath(), "gpu_test_*", 0, &k); for (int i = 0; i < k; i++) { char q[600]; snprintf(q, sizeof q, "%s%s", SDL_GetBasePath(), l[i]); SDL_RemovePath(q); } SDL_free(l); }      // (copies that a hung window has left)
            char p[400], n[64] = "", more[8][32] = { { 0 } }; int secs = 10; const int got = sscanf(rest, "%63s %d %31s %31s %31s %31s", n, &secs, more[0], more[1], more[2], more[3]); if (secs < 3 || secs > 600) secs = 10;
            const char *arg[12]; char t[16]; int na = 0; snprintf(t, sizeof t, "%d", secs); arg[na++] = ""; arg[na++] = "--for"; arg[na++] = t; for (int i = 0; i < got - 2; i++) arg[na++] = more[i]; arg[na] = NULL;
            char exe[600]; snprintf(exe, sizeof exe, "%sgpu_test_%s%s", SDL_GetBasePath(), n, srv_exe_end); arg[0] = exe; char self[600]; snprintf(self, sizeof self, "%sgpu2%s", SDL_GetBasePath(), srv_exe_end);
            if (!srv_exe_end[0] || strstr(rest, "gpu2")) { snprintf(exe, sizeof exe, "%s", self); for (int i = 1; i < na; i++) if (!strcmp(arg[i], "gpu2")) arg[i] = ""; } else if (!SDL_CopyFile(self, exe)) { srv_log(s, "window: no copy (%s)", SDL_GetError()); s->pc++; continue; }                      // (an old copy still runs: never test that one)
            SDL_Process *pr = SDL_CreateProcess(arg, false); int code = -1; if (!pr) srv_log(s, "window: %s", SDL_GetError()); else { int left = (secs + 240) * 10;      /* (it may bake first) */ while (!SDL_WaitProcess(pr, false, &code) && left-- > 0) SDL_Delay(100); if (left <= 0) { SDL_KillProcess(pr, true); srv_log(s, "%s: it did not end by itself, killed", n); } SDL_DestroyProcess(pr); }
            snprintf(p, sizeof p, "%s/%s_%d.log", s->dir, n, s->pc); if (!SDL_CopyFile("out/window.log", p)) srv_log(s, "window: no log (%s)", SDL_GetError()); srv_log(s, "%s: ended with %d", n, code); if (strcmp(exe, self)) for (int i = 0; i < 50 && !SDL_RemovePath(exe); i++) SDL_Delay(100);
        } else if (!strcmp(cmd, "waitground")) {                            // waitground 0|1: 0: the near rock comes when it is ready, as in the window (a ticket waits for it, so that its pictures are always the same)
            r_wait_ground(c->r, atoi(rest) != 0);
        } else if (!strcmp(cmd, "map")) {                                    // map NAME [X Z METRES]: the land from above, 1024 x 1024: height and slope, woods, water, ways, what people have built
            char p[260]; float x = 0.0f, z = 0.0f, m = GEO_WORLD; sscanf(rest, "%*s %f %f %f", &x, &z, &m); snprintf(p, sizeof p, "%s/%s.png", s->dir, a1);
            if (!srv_name_ok(a1, strlen(a1)) || !wy_map(p, x, z, m)) srv_log(s, "map: could not be drawn");
        } else if (!strcmp(cmd, "leafmap")) {                               // leafmap 0|1: light between the trees by a grid of leaves (src/leaf.c)
            r_set_leaf_map(c->r, atoi(a1) != 0);
            if (s->settle < 30) s->settle = 30;
#if GPU2_SOUND
        } else if (!strcmp(cmd, "listen")) {                                // listen NAME [SECONDS]: what is heard here, as NAME.wav
            char p[400]; float n = 20.0f; sscanf(rest, "%*s %f", &n); if (!(n > 0.0f)) n = 20.0f; snprintf(p, sizeof p, "%s/%s.wav", s->dir, a1);
            if (!snd_listen(c->r, *c->pos, *c->yaw, n > 120.0f ? 120.0f : n, p)) srv_log(s, "listen: no sound could be written"); else srv_log(s, "%s: %.0f s of sound", a1, n);
#endif
        } else if (!strcmp(cmd, "average")) {                               // average 0|1: time stands still and the frames are averaged (as many as the next settle! says)
            r_set_accumulate(c->r, atoi(a1) != 0);
        } else if (!strcmp(cmd, "tune")) {                                  // tune N: parts of the frame left out, to time the rest (the bits: R.tune in src/gpu.c)
            if (s->settle > 0) { s->settle--; return; } char t[600]; r_set_tune(c->r, atoi(a1), t, sizeof t); srv_log(s, "%s", t); s->settle = 12;
        } else if (!strcmp(cmd, "view")) {                                  // view NAME: what the picture costs, instead of the picture (off, cost, overdraw, quads, triangles, lod, textures, programs, collision: src/view.c)
            int k = 0; while (r_view_name(k) && strcmp(r_view_name(k), a1)) k++; if (!r_view_name(k)) { srv_finish(s, c, "ticket ends: view needs off, cost, overdraw, quads, triangles, lod, textures, programs or collision"); return; }
            r_set_view(c->r, k); if (s->settle < 6) s->settle = 6;
        } else if (!strcmp(cmd, "mirror")) {                                // mirror 0|1: the water shows what the last frame saw around it
            r_set_mirror(c->r, atoi(a1) != 0);
        } else if (!strcmp(cmd, "rockcell")) {                              // rockcell M: the near rock's grid with cells of 0.32, 0.64 or 1.28 m; one: that cell for all of a wide range too, not 0.64 m past 43 m; rockcell alone: what its grids are and took
            if (a1[0]) { r_set_rock_cell(c->r, (float)atof(a1), strstr(rest, "one") != NULL); if (s->settle < 12) s->settle = 12; } else { if (s->settle > 0) { s->settle--; return; } char t[700]; r_rock_info(c->r, t, sizeof t); srv_log(s, "rock: %s", t); }
        } else if (!strcmp(cmd, "rockshapes")) {                            // rockshapes 0|1: the rock with its slabs, stacks, clefts and notches or without (`rockcell 0.64`, `settle 60`, `rockcell 0.32` makes it anew)
            if (a1[0]) gd_shapes = atoi(a1) != 0; else { if (s->settle > 0) { s->settle--; return; } static const char *const K[5] = { "cleft", "notch", "stack", "leaning slab", "slabs" };      // (alone: the nearest of each that were made, and which way is uphill)
                for (int k = 0; k < 5; k++) for (int t = 0; t < 2; t++) { static int last; int b = -1; float d = 1e9f; for (int i = 0; i < 512; i++) { if (!gd_seen_[i].what || strcmp(gd_seen_[i].what, K[k])) continue; const float e = hypotf(gd_seen_[i].p[0] - c->pos->x, gd_seen_[i].p[2] - c->pos->z); if (e < d && (!t || hypotf(gd_seen_[i].p[0] - gd_seen_[last].p[0], gd_seen_[i].p[2] - gd_seen_[last].p[2]) > 3.0f)) { d = e; b = i; } } last = b < 0 ? 0 : b; if (b >= 0) srv_log(s, "%s at %.1f %.1f %.1f, %.0f m off, uphill %.2f %.2f", K[k], (double)gd_seen_[b].p[0], (double)gd_seen_[b].p[1], (double)gd_seen_[b].p[2], (double)d, (double)gd_seen_[b].up[0], (double)gd_seen_[b].up[1]); } }
        } else if (!strcmp(cmd, "ground")) {                                // ground 0|1|2: the rocky ground near the camera as a distance field: off, on, on and showing its steps; 3 to 8: without its feelers, sun, chips, lamps, the hill's grid, the deep caves' grid (to time them)
            int on;
            if (sscanf(rest, "%d", &on) != 1 || on < 0 || on > 8) { srv_finish(s, c, "ticket ends: ground needs 0 to 8"); return; }
            r_set_ground(c->r, on != 0, on > 1 ? on - 1 : 0);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "settle!")) {                                // (settle! N: N frames, whatever the lines before asked for)
            if (r_get_ultra(c->r) && !r_ultra_ready(c->r)) return;          // (a picture without limits: first all of its rock)
            s->settle = atoi(rest);
        } else if (!strcmp(cmd, "pass")) {                                 // pass HOURS [DATE [HOUR]]: time goes on by itself for so long, weather and seasons too (src/day.c); DATE (days since 1 January) and HOUR first
            float h = 0.0f, d = -1.0f, o = -1.0f; if (sscanf(rest, "%f %f %f", &h, &d, &o) < 1) { srv_finish(s, c, "ticket ends: pass needs HOURS"); return; } if (d >= 0.0f) { dy.date = d; dy.az_off = 0.0f; } if (o >= 0.0f) { dy.hour = o; dy.az_off = 0.0f; }
            dy.begun = false; dy_pass(c->r, 0.0f, 0.0f); if (d >= 0.0f) dy_leaves(dy.date, &dy.w.autumn, &dy.w.bare, &dy.w.bloom); for (float t = 0.0f; t < h; t += 0.1f) dy_pass(c->r, fminf(0.1f, h - t), 0.0f); dy_show(c->r, NULL, true); { const r_weather *w = &dy.w; srv_log(s, "pass: %.1f h, date %.0f, %02d:%02d, %.0f degrees: rain %.2f snow %.2f lying %.2f wet %.2f mist %.2f dew %.2f frost %.2f ice %.2f autumn %.2f bare %.2f bloom %.2f wind %.2f clouds %.2f", dy.total, (double)dy.date, (int)dy.hour, (int)(dy.hour * 60.0f) % 60, (double)dy_warm(dy.total, dy.hour, dy.date), (double)w->rain, (double)w->snow, (double)w->lying, (double)w->wet, (double)w->fog, (double)w->dew, (double)w->frost, (double)w->ice, (double)w->autumn, (double)w->bare, (double)w->bloom, (double)dy.wind, (double)dy.clouds); }
        } else if (!strcmp(cmd, "settle")) {
            s->settle += atoi(a1);
        } else if (!strcmp(cmd, "wait")) {
            s->wait = atoi(a1);
            s->pc++;
            return;
        } else if (!strcmp(cmd, "wait_light")) {
            s->wait_light = true; s->light_frames = 0; s->light_t0 = SDL_GetTicks();
            s->pc++;
            return;
        } else if (!strcmp(cmd, "readme")) {
            srv_matrix(s);                                                  // (puts its lines after this one)
        } else if (!strcmp(cmd, "readme2")) {
            srv_second(s);
        } else if (!strcmp(cmd, "collage")) {
            if (!srv_collage(s)) { srv_finish(s, c, "ticket ends: the readme's picture could not be put together"); return; }
            srv_log(s, "docs/README.webp written");
        } else if (!strcmp(cmd, "shot") || !strcmp(cmd, "readme1") || !strcmp(cmd, "readme2!")) {
            const bool readme = cmd[0] == 'r', second = !strcmp(cmd, "readme2!");
            if (!readme && !srv_name_ok(a1, strlen(a1))) { srv_finish(s, c, "ticket ends: shot needs a name of letters, digits, _ and -"); return; }
            if (s->settle > 0) { s->settle--; return; }                     // (the same line again next frame)
            char path[200];
            if (readme) { SDL_CreateDirectory("docs"); snprintf(path, sizeof path, second ? "docs/README2.webp" : "docs/README.webp"); }
            else snprintf(path, sizeof path, "%s/%s.png", s->dir, a1);
            srv_shot(s, c, path, second ? "readme2" : readme ? "readme" : a1);
            s->pc++;
            s->wait = 1;                                                    // (the image is written by the next frame)
            return;
        } else if (!strcmp(cmd, "ref")) {
            int rays = 0;
            sscanf(rest, "%*s %d", &rays);
            if (!srv_name_ok(a1, strlen(a1))) { srv_finish(s, c, "ticket ends: ref NAME [RAYS]: a name of letters, digits, _ and -"); return; }
            if (s->settle > 0) { s->settle--; return; }
            char path[200], meta[1400], rep[500] = "";
            snprintf(path, sizeof path, "%s/%s.png", s->dir, a1);
            shot_meta(meta, sizeof meta, c->r, *c->pos, *c->yaw, *c->pitch, s->mask, c->anchors, c->nanch, c->model);
            if (!r_reference(c->r, path, meta, rays, rep, sizeof rep)) { srv_finish(s, c, "ticket ends: the reference could not be made"); return; }
            srv_log(s, "%s: reference, %s", a1, rep);
        } else if (!strcmp(cmd, "sweep")) {
            int sel_a[16], na = 0, sel_m[32], nm = 0;
            const char *p = rest;
            while (*p) {
                char tok[64];
                int k = 0;
                while (*p && *p != ' ' && *p != '\t' && k < 63) tok[k++] = *p++;
                tok[k] = 0;
                while (*p == ' ' || *p == '\t') p++;
                if (!k) break;
                bool hit = false;
                for (int i = 0; i < c->nanch && !hit; i++) if (!strcmp(c->anchors[i].name, tok) && na < 16) { sel_a[na++] = i; hit = true; }
                for (int i = 0; i < c->nmodes && !hit; i++) if (!strcmp(c->modes[i].name, tok) && nm < 32) { sel_m[nm++] = i; hit = true; }
                if (!hit) { srv_log(s, "sweep: %s is neither an anchor nor a mode", tok); srv_finish(s, c, "ticket ends: bad sweep"); return; }
            }
            if (!na) for (int i = 0; i < c->nanch && na < 16; i++) sel_a[na++] = i;
            if (!nm) for (int i = 0; i < c->nmodes && nm < 32; i++) sel_m[nm++] = i;
            int at = s->pc + 1;
            char gen[SRV_LEN];
            for (int i = 0; i < na; i++) {
                snprintf(gen, sizeof gen, "anchor %s", c->anchors[sel_a[i]].name);
                if (!srv_insert(s, at++, gen)) break;
                for (int j = 0; j < nm; j++) {
                    snprintf(gen, sizeof gen, "mode %s", c->modes[sel_m[j]].name);
                    if (!srv_insert(s, at++, gen)) break;
                    snprintf(gen, sizeof gen, "shot %s_%02d_%s", c->anchors[sel_a[i]].name, sel_m[j], c->modes[sel_m[j]].name);
                    if (!srv_insert(s, at++, gen)) break;
                }
            }
        } else if (!strcmp(cmd, "rename")) {
            char to[SRV_LEN] = "";
            if (sscanf(rest, "%159s %159s", a1, to) != 2 || !srv_path_ok(a1) || !srv_path_ok(to)) { srv_finish(s, c, "ticket ends: rename needs FROM TO, plain relative names"); return; }
            char pa[260], pb[260];
            snprintf(pa, sizeof pa, "%s/%s", s->dir, a1);
            if (!strncmp(to, "docs/", 5)) snprintf(pb, sizeof pb, "%s", to);
            else snprintf(pb, sizeof pb, "%s/%s", s->dir, to);
            char *slash = strrchr(pb, '/');
            if (slash) { *slash = 0; SDL_CreateDirectory(pb); *slash = '/'; }
            SDL_PathInfo pi;
            if (SDL_GetPathInfo(pb, &pi)) SDL_RemovePath(pb);                 // (a file that is already there is replaced)
            if (SDL_RenamePath(pa, pb)) srv_log(s, "rename %s -> %s", a1, to);
            else srv_log(s, "rename %s -> %s failed: %s", a1, to, SDL_GetError());
        } else if (!strcmp(cmd, "dial")) {
            float x = -1.0f;
            if (sscanf(rest, "%*s %f", &x) != 1 || !r_set_dial(c->r, a1, x)) { srv_finish(s, c, "ticket ends: dial needs veg|air|upscale|geom|res|boost|ao|detail|probes|pages and 0..1, after a quality of 1..9"); return; }
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "clock")) {
            r_set_clock(c->r, (float)atof(a1));
        } else if (!strcmp(cmd, "pace")) {
            s->pace = (float)atof(a1);
            if (!(s->pace >= 0.0f && s->pace <= 20.0f)) s->pace = 1.0f;
        } else if (!strcmp(cmd, "ab")) {                                    // ab N BITS [BITS2]: N pairs of frames, one with `tune BITS2` (0), the next with `tune BITS`: how warm the GPU is is the same for both
            if (s->settle > 0) { s->settle--; return; }
            int n = a1[0] ? atoi(a1) : 60, bits = 0, bits0 = 0, nn; n = n < 10 ? 10 : n > 120 ? 120 : n; sscanf(rest, "%d %d %d", &nn, &bits, &bits0); const r_stats *st = c->stats; char t[600];
            if (s->bench_i > 0) { const int k = s->bench_i - 1; s->bench[k & 1][k >> 1] = st->pass_ms[5]; s->bench[2 + (k & 1)][k >> 1] = st->pass_ms[7] + st->pass_ms[4]; s->bench[4 + (k & 1)][k >> 1] = st->gpu_ms; }      // (this frame's numbers are the last one's)
            if (s->bench_i < 2 * n) { r_set_tune(c->r, s->bench_i & 1 ? bits : bits0, t, sizeof t); s->bench_i++; return; }
            r_set_tune(c->r, bits0, t, sizeof t); s->bench_i = 0; float m[3], q[2][3], b[2][3];
            for (int k = 0; k < 3; k++) { float d[240]; for (int e = 0; e < 3; e++) { for (int i = 0; i < n; i++) { const float A = s->bench[k * 2][i], B = s->bench[k * 2 + 1][i], x = e == 0 ? A : e == 1 ? B : B - A; int j = i; for (; j > 0 && d[j - 1] > x; j--) d[j] = d[j - 1]; d[j] = x; } if (e < 2) { q[e][k] = d[n / 2]; b[e][k] = d[n / 10]; } else m[k] = d[n / 2]; } }
            srv_log(s, "ab %d (super %.3f, ao %.3f, post %.3f): tune %d against %d: main %.3f against %.3f (%+.3f, %+.1f%%), taa %.3f against %.3f, gpu %.3f against %.3f (%+.3f); best tenth: main %.3f against %.3f, gpu %.3f against %.3f", n, st->pass_ms[4], st->pass_ms[6], st->pass_ms[8] + st->pass_ms[9], bits, bits0, q[1][0], q[0][0], m[0], 100.0f * m[0] / fmaxf(q[0][0], 1e-3f), q[1][1], q[0][1], q[1][2], q[0][2], m[2], b[1][0], b[0][0], b[1][2], b[0][2]);
        } else if (!strcmp(cmd, "bench")) {
            if (s->settle > 0) { s->settle--; return; }
            int n = a1[0] ? atoi(a1) : 60;
            n = n < 5 ? 5 : n > 240 ? 240 : n;
            const r_stats *st = c->stats;
            if (s->bench_i <= n) {                                          // (the first frame's numbers are the one's before it)
                if (s->bench_i > 0) {
                    static const int P[5] = { 0, 1, 5, 6, 7 };              // VT bake, sun shadow, main, AO, TAA
                    s->bench[0][s->bench_i - 1] = st->gpu_ms; s->bench[1][s->bench_i - 1] = st->cpu_ms;
                    for (int k = 0; k < 5; k++) s->bench[2 + k][s->bench_i - 1] = st->pass_ms[P[k]];
                }
                s->bench_i++;
                return;
            }
            s->bench_i = 0;
            for (int k = 0; k < 7; k++) for (int i = 1; i < n; i++) { float x = s->bench[k][i]; int j = i; for (; j > 0 && s->bench[k][j - 1] > x; j--) s->bench[k][j] = s->bench[k][j - 1]; s->bench[k][j] = x; }
            const int lo = n / 20;                                          // (the best: one in twenty is better)
            srv_log(s, "bench %d: gpu best %.2f, median %.2f, worst %.2f ms; cpu %.2f, %.2f, %.2f; best of the passes: bake %.2f, sun %.2f, main %.2f, ao %.2f, taa %.2f", n, s->bench[0][lo], s->bench[0][n / 2], s->bench[0][n - 1],
                    s->bench[1][lo], s->bench[1][n / 2], s->bench[1][n - 1], s->bench[2][lo], s->bench[3][lo], s->bench[4][lo], s->bench[5][lo], s->bench[6][lo]);
        } else if (!strcmp(cmd, "what")) {                                  // what M: everything that stands within M metres of the camera, near to far
            const Flora *f = c->r->flora; const float m = a1[0] ? (float)atof(a1) : 5.0f; int n = 0; if (f) for (int i = 0; i < f->nall && n < 60; i++) { const FlInst *q = &f->all[i]; const float dx = q->x - c->pos->x, dz = q->z - c->pos->z, d = hypotf(dx, dz); if (d > m || (m > 5.0f && !strncmp(f->p[(int)q->id].name, "tuft", 4))) continue; n++; srv_log(s, "what: %.1f m, %s at %.2f %.2f %.2f (the land %.2f), turned %.2f, scale %.2f, need %.0f, rad %.2f", (double)d, f->p[(int)q->id].name, (double)q->x, (double)q->y, (double)q->z, (double)geo_terrain_height(q->x, q->z), (double)q->yaw, (double)q->scale, (double)q->need, (double)q->rad); }
            const float g_ = m > 5.0f ? m / 3.0f : 1.5f; for (int k = -3; k <= 3; k++) { char l[160]; int e = 0; for (int i = -3; i <= 3; i++) e += snprintf(l + e, sizeof l - (size_t)e, " %7.2f", (double)geo_terrain_height(c->pos->x + g_ * (float)i, c->pos->z + g_ * (float)k)); srv_log(s, "land:%s", l); }      // (the land round the camera, a third of M apart, x to the right, z down)
        } else if (!strcmp(cmd, "stats")) {
            const r_stats *st = c->stats;
            srv_log(s, "stats: %.0f fps, gpu %.2f ms%s (fence %.2f), cpu %.2f ms, level %d%%, internal %dx%d, %d chunks (%d hidden), model %d of %d triangles, %d rocks (%d triangles)", st->fps, st->gpu_ms, st->ts_valid ? " [timestamps]" : "", st->fence_ms, st->cpu_ms, st->level, st->internal_w, st->internal_h, st->chunks, st->occluded, st->prop_tris, st->prop_tris_full, st->rocks, st->rock_tris);
            if (st->ts_valid) srv_log(s, "passes (ms): bake %.2f, sun %.2f, point %.2f, probe capture %.2f, probe integrate %.2f, main %.2f, ao %.2f, taa %.2f, upscale %.2f",
                                      st->pass_ms[0], st->pass_ms[1], st->pass_ms[2], st->pass_ms[3], st->pass_ms[4], st->pass_ms[5], st->pass_ms[6], st->pass_ms[7], st->pass_ms[8]);
        } else if (!strcmp(cmd, "log")) {
            srv_log(s, "%s", rest);
        } else if (!strcmp(cmd, "heightmap")) {
            size_t l = strlen(a1);
            bool ok = !strcmp(a1, "none") || !strcmp(a1, "default");
            if (!ok && l > 4 && a1[0] != '/' && a1[0] != '\\' && !strstr(a1, "..") && !strchr(a1, ':') && !strcmp(a1 + l - 4, ".png")) ok = true;
            if (!ok) { srv_log(s, "heightmap: a relative .png path, `none` (the noise) or `default`: %s", a1); srv_finish(s, c, "ticket ends: bad heightmap"); return; }
            srv_state_set("heightmap", a1);
            srv_log(s, "heightmap %s: restarting", a1);
            s->pc++;
            srv_leave(s, c, 3);
            return;
        } else if (!strcmp(cmd, "model")) {
            bool ok = !strcmp(a1, "none") || !strcmp(a1, "default");
            size_t l = strlen(a1);
            if (!ok && l > 5 && a1[0] != '/' && a1[0] != '\\' && !strstr(a1, "..") && !strchr(a1, ':') && (!strcmp(a1 + l - 5, ".gltf") || !strcmp(a1 + l - 4, ".glb") || !strcmp(a1 + l - 4, ".obj"))) ok = true;
            if (!ok) { srv_log(s, "model: a relative .gltf, .glb or .obj path, `none` or `default`: %s", a1); srv_finish(s, c, "ticket ends: bad model"); return; }
            srv_state_set("model", a1);
            srv_log(s, "model %s: restarting", a1);
            s->pc++;
            srv_leave(s, c, 3);
            return;
        } else if (!strcmp(cmd, "flyover")) {                           // flyover: lists the legs of the tour (src/flight.c); flyover LEG PART: puts the camera at PART (0..1) of that leg's time
            if (!strcmp(a1, "fly")) {                      // flyover fly LEG [N]: flies N legs in real time and says how even the frames were: the time from each to the next, the CPU's work, the GPU's, and how even the camera's steps
                static struct { int n, legs; Smooth beat; double t0; float t, dt[20000], cpu[20000], step[20000], at[20000]; int leg[20000]; vec3 p; } g; Flight *f = &ft_; int leg = 0, legs = 1; sscanf(rest, "%*s %d %d", &leg, &legs); if (!f->n) ft_ring(f, c->r, c->anchors, c->nanch);
                if (s->settle > 0) { s->settle--; return; }
                if (!s->fly_i) { memset(&g, 0, sizeof g); f->to = leg % f->n; *c->pos = f->s[f->to].pos; *c->yaw = f->s[f->to].yaw; *c->pitch = f->s[f->to].pitch; s->fly_i = 1; s->settle = 90; g.legs = -1; return; }
                const double now = r__now(); const float dt = (float)(sm_step(&g.beat, now) * 0.001);
                if (g.legs >= 0 && g.n < 20000) { g.dt[g.n] = (float)(now - g.t0); g.cpu[g.n] = c->stats->cpu_ms; g.at[g.n] = g.t; g.leg[g.n] = f->to; g.step[g.n] = dt * 1000.0f; g.n++; }
                g.t0 = now; g.t += dt;
                if (g.legs < 0 || g.t >= f->T) { if (++g.legs >= legs || g.n >= 20000) {
                        static float q[20000]; double sum = 0.0, wob = 0.0, wob0 = 0.0; for (int i = 0; i < g.n; i++) { q[i] = g.dt[i]; sum += g.dt[i]; if (i) { wob += fabsf(g.step[i] - g.step[i - 1]); wob0 += fabsf(g.dt[i] - g.dt[i - 1]); } } for (int i = 1; i < g.n; i++) { const float v_ = q[i]; int k = i; for (; k > 0 && q[k - 1] > v_; k--) q[k] = q[k - 1]; q[k] = v_; }
                        const int n = g.n > 0 ? g.n : 1; const double mean = sum / n; srv_log(s, "flight: %d frames, %.2f ms in the mean (%.0f fps); half under %.2f, 99 of 100 under %.2f, longest %.2f ms; from frame to frame the time differs by %.2f ms, the camera's step by %.2f", g.n, mean, 1000.0 / mean, (double)q[n / 2], (double)q[n * 99 / 100], (double)q[n - 1], wob0 / n, wob / n);
                        for (int w = 0; w < 14; w++) { int b = 0; for (int i = 1; i < g.n; i++) if (g.dt[i] > g.dt[b]) b = i; if (g.dt[b] < 1.6 * mean) break; srv_log(s, "  %6.2f ms, %5.2f of them the CPU's, to %s after %.2f s", (double)g.dt[b], (double)g.cpu[b], f->s[g.leg[b]].name, (double)g.at[b]); g.dt[b] = 0.0f; }
                        s->fly_i = 0; f->on = false; s->pc++; return; }
                    f->to = (f->to + 1) % f->n; ft_leg(f, c->r->flora, *c->pos, *c->yaw, *c->pitch); g.t = 0.0f; g.t0 = r__now(); return; }
                ft_at(f, g.t, c->pos, c->yaw, c->pitch); return;
            }
            if (!strcmp(a1, "run")) {                      // flyover run [SECOND]: the speedrun in numbers, or the camera where it is after so long
                FtRun *t = &fr_; float sec = -1.0f, ro_; sscanf(rest, "%*s %f", &sec); if (!ft_.n) ft_ring(&ft_, c->r, c->anchors, c->nanch); if (!t->made) fr_make(t, c->r->flora, &ft_);
                if (sec >= 0.0f) { fr_at(t, sec, c->pos, c->yaw, c->pitch, &ro_); s->walked = false; s->settle = 60; s->pc++; return; }
                float slow = 1e9f, wy = 0.0f, pull = 0.0f, low = 1e9f, tall = 0.0f, off = 0.0f, hs = 0.0f, roll = 0.0f; int far_ = 0; for (int i = 0; i < t->n; i++) { const float h = t->p[i].y - ft_ground(t->p[i].x, t->p[i].z); slow = fminf(slow, t->v[i]); low = fminf(low, h); tall = fmaxf(tall, h); hs += h / (float)t->n; roll = fmaxf(roll, fabsf(t->roll[i])); }
                vec3 q, pq = { 0 }, pv = { 0 }; float y, p, y0 = 0.0f; for (int i = 0; i < (int)(t->T * 60.0f) + 60; i++) { fr_at(t, (float)i / 60.0f, &q, &y, &p, &ro_); const vec3 v = v3_scale(v3_sub(q, pq), 60.0f); if (i > 1) wy = fmaxf(wy, 60.0f * fabsf(ft_turn(y0, y))); if (i > 2) pull = fmaxf(pull, 60.0f * v3_len(v3_sub(v, pv))); pq = q; pv = v; y0 = y; }
                for (int i = 0; i < ft_.n; i++) { off = fmaxf(off, t->off[i]); far_ += t->off[i] > 30.0f; if (t->off[i] > 30.0f) srv_log(s, "  %s: %.0f m off the line", ft_.s[i].name, (double)t->off[i]); }
                srv_log(s, "speedrun: %d places, %.0f m in %.1f s, %.0f to %.0f m/s, turns %.0f deg/s, leans %.0f deg, pull %.0f m/s2, %.1f to %.0f m high (%.0f in the mean), farthest from a place %.0f m (%d over 30), walls touched %d", ft_.n, (double)t->len, (double)t->T, (double)slow, (double)t->top, (double)(wy * 57.3f), (double)(roll * 57.3f), (double)pull, (double)low, (double)tall, (double)hs, (double)off, far_, t->walls);
                s->pc++; return;
            }
            Flight *f = &ft_; int leg = 0; float k = 0.0f; if (!f->n) ft_ring(f, c->r, c->anchors, c->nanch); const int n = sscanf(rest, "%d %f", &leg, &k); float all = 0.0f, far_ = 0.0f;
            for (int i = 0; i < f->n; i++) { if (n >= 1 && i != leg % f->n) continue; const FtStop *a = &f->s[i]; f->to = (i + 1) % f->n; ft_leg(f, c->r->flora, a->pos, a->yaw, a->pitch); all += f->T + FT_PAUSE; far_ += f->len;
                if (n < 2) { float vy = 0.0f, vs = 0.0f, am = 0.0f, ta = 0.0f; int under = 0; const int wall = ft_walls(f, c->r->flora); for (int q = 2; q < f->np - 2; q++) under += f->p[q].y < ft_ground(f->p[q].x, f->p[q].z) + 0.3f; vec3 q = a->pos, pv = v3(0, 0, 0); float y0 = a->yaw; const float h = 1.0f / 60.0f; for (float tt = h; tt <= f->T; tt += h) { vec3 p; float y, pi_; ft_at(f, tt, &p, &y, &pi_); const vec3 v = v3_scale(v3_sub(p, q), 60.0f); vs = fmaxf(vs, v3_len(v)); if (tt > 2.0f * h) { const float g = 60.0f * v3_len(v3_sub(v, pv)); if (g > am) { am = g; ta = tt; } } vy = fmaxf(vy, 60.0f * fabsf(ft_turn(y0, y))); q = p; pv = v; y0 = y; }
                    srv_log(s, "leg %2d %-11s to %-11s %5.0f m %5.1f s, fastest %3.0f m/s, turns %3.0f deg/s, pull %3.0f m/s2 at %.1f, lowest %5.1f m, in the way %.1f, through walls %d, ground %d", i, a->name, f->s[f->to].name, (double)f->len, (double)f->T, (double)vs, (double)(vy * 57.3f), (double)am, (double)ta, (double)f->low, (double)f->hits, wall, under); } }
            if (n >= 2) { ft_at(f, k * f->T, c->pos, c->yaw, c->pitch); s->walked = false; s->settle = 60; } else srv_log(s, "flyover: %d places, %.0f m, %.0f s with the pauses", f->n, (double)far_, (double)all);
            if (n < 1 && f->n > 1) {                        // and once round as the window does it, from the start view: every place once, and at the end where the ring began
                vec3 p = c->anchors[0].pos, p0 = p; float y = c->anchors[0].yaw + 1.0f, pi_ = 0.0f, tt = 0.0f, gap = 0.0f; p.x += 40.0f; p.y += 25.0f; int got = 0, first = -1; bool seen[FT_STOPS] = { false }; int twice = 0; ft_begin(f, c->r, c->anchors, c->nanch); vec3 q = p;
                for (int i = 0; i < 60 * 3600 && got <= f->n; i++) { const char *g = ft_step(f, c->r, 1.0f / 60.0f, 1.0f, false, &p, &y, &pi_); tt += 1.0f / 60.0f; gap = fmaxf(gap, v3_len(v3_sub(p, q))); q = p; if (g) { if (first < 0) { first = f->to; p0 = p; } else if (got < f->n) twice += seen[f->to]; seen[f->to] = true; got++; } }
                srv_log(s, "once round: %d places in %.0f s, %d of them twice, back at %s, %.3f m from where it began, longest step %.2f m", got - 1, (double)tt, twice, f->s[f->to].name, (double)v3_len(v3_sub(p, p0)), (double)gap); }
            f->on = false;
        } else if (!strcmp(cmd, "tour")) {
            int st = 0;
            if (c->tour_req) *c->tour_req = !strcmp(rest, "stop") ? -1 : (sscanf(rest, "%d", &st) == 1 ? st + 1 : 1);
            if (s->settle < 30) s->settle = 30;
        } else if (!strcmp(cmd, "build") || !strcmp(cmd, "restart")) {
            bool build = cmd[0] == 'b';
            srv_log(s, "%s: leaving (%s)", cmd, build ? "it is built and started again" : "it is started again"); if (build) SDL_SaveFile("out/build.ask", "1", 1);
            s->pc++;
            srv_leave(s, c, build ? 4 : 3);
            return;
        } else if (!strcmp(cmd, "quit")) {
            s->pc = s->n;
            *c->run = false;
            s->exit_code = 0;
            break;
        } else {
            srv_log(s, "unknown command: %s", cmd);
            srv_finish(s, c, "ticket ends: unknown command");
            return;
        }
        s->pc++;
    }
    if (s->pc >= s->n && s->active) srv_finish(s, c, "done");
}
