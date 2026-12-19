// stroll.c: walks along a road frame by frame and keeps the frames in which something was there for a moment only (part of serve.c, ticket `stroll`). For bugs that show for a few frames, now and then, somewhere.
// Three things are looked for, each frame against the ones around it: a pixel brighter or darker than all that was near it both N frames before and N after (N: 1 and 8), counted in blocks of 16 x 16, more than that
// block usually has; and a frame whose grain is not that of its neighbours. The oddest are written, with the ones before and after. Best without what moves by itself or flickers past: `wind 0 0`, `dial decor 0`,
// `veg 0 0 1` (no grass, no flowers). The foot of the picture is left out: what is a step away moves too far from frame to frame
#define ST_RING 17
#define ST_KEEP 14
typedef struct StKept { float score; int frame, kind; float pos[5]; int bx, by; uint8_t *px[3]; } StKept;
typedef struct Stroll { int i, w, h; uint8_t *ring[ST_RING], *grey[ST_RING]; float pos[ST_RING][5]; float *mean[2]; float grain, len; StKept k[ST_KEEP]; float dir[2]; } Stroll;
static Stroll st_;

static void st_free(void) {
    for (int i = 0; i < ST_RING; i++) { SDL_free(st_.ring[i]); SDL_free(st_.grey[i]); }
    for (int i = 0; i < 2; i++) SDL_free(st_.mean[i]);
    for (int i = 0; i < ST_KEEP; i++) for (int q = 0; q < 3; q++) SDL_free(st_.k[i].px[q]);
    memset(&st_, 0, sizeof st_);
}
static void st_keep(int kind, float score, int at, int n, int bx, int by) {      // at: the place in the ring, n: how far the ones before and after are
    const int fr = st_.i - (kind == 1 ? 8 : 1); int put = -1; float low = score;
    for (int i = 0; i < ST_KEEP; i++) if (st_.k[i].px[0] && st_.k[i].kind == kind && abs(st_.k[i].frame - fr) < 25) { if (st_.k[i].score >= score) return; put = i; break; }      // (one of each event)
    if (put < 0) for (int i = 0; i < ST_KEEP; i++) if (st_.k[i].score < low) { low = st_.k[i].score; put = i; }
    if (put < 0) return;
    StKept *k = &st_.k[put]; const size_t b = (size_t)st_.w * st_.h * 4; const int q[3] = { (at + ST_RING - n) % ST_RING, at, (at + n) % ST_RING };
    for (int i = 0; i < 3; i++) { if (!k->px[i]) k->px[i] = (uint8_t *)SDL_malloc(b); if (k->px[i]) memcpy(k->px[i], st_.ring[q[i]], b); }
    k->score = score; k->frame = fr; k->kind = kind; k->bx = bx; k->by = by; memcpy(k->pos, st_.pos[at], sizeof k->pos);
}
static void st_look(int at, int n, int which) {      // which: 0 a moment, 1 a little longer
    const int w = st_.w, h = st_.h, bw = w / 16, bh = h / 16, R = which ? 3 : 1; const uint8_t *m = st_.grey[at], *p = st_.grey[(at + ST_RING - n) % ST_RING], *q = st_.grey[(at + n) % ST_RING]; float best = 0.0f; int bi = -1;
    for (int by = 0; by < (which ? bh * 11 / 20 : bh * 4 / 5); by++) for (int bx = 0; bx < bw; bx++) {
        int sum = 0;
        for (int y = by * 16; y < by * 16 + 16; y++) for (int x = bx * 16; x < bx * 16 + 16; x++) {
            const int v = m[y * w + x], a = p[y * w + x], b = q[y * w + x]; if (abs(v - a) < 14 || abs(v - b) < 14 || (v > a) != (v > b)) continue;
            int lo = 255, hi = 0; for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { const int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const int c = p[Y * w + X], d = q[Y * w + X]; lo = c < lo ? c : lo; lo = d < lo ? d : lo; hi = c > hi ? c : hi; hi = d > hi ? d : hi; }
            const int o = v > hi ? v - hi : v < lo ? lo - v : 0; if (o > 10) sum += o;
        }
        float *u = &st_.mean[which][by * bw + bx]; const float s = (float)sum / (60.0f + 6.0f * *u); *u += ((float)sum - *u) * 0.06f; if (s > best) { best = s; bi = by * bw + bx; }
    }
    if (st_.i > 40 && best > 1.0f) st_keep(which, best, at, n, bi % bw, bi / bw);
}
static void st_frame(R *r, const float pos[5]) {      // the frame just drawn
    if (!r->ref_full) return;
    const int w = r->ref_full_w, h = r->ref_full_h; const size_t n = (size_t)w * h;
    if (st_.w != w || st_.h != h) { for (int i = 0; i < ST_RING; i++) { SDL_free(st_.ring[i]); SDL_free(st_.grey[i]); st_.ring[i] = (uint8_t *)SDL_calloc(n, 4); st_.grey[i] = (uint8_t *)SDL_calloc(n, 1); } for (int i = 0; i < 2; i++) { SDL_free(st_.mean[i]); st_.mean[i] = (float *)SDL_calloc(n / 256 + 1, sizeof(float)); } st_.w = w; st_.h = h; }
    const int at = st_.i % ST_RING; memcpy(st_.ring[at], r->ref_full, n * 4); memcpy(st_.pos[at], pos, sizeof st_.pos[at]);
    double g = 0; for (size_t i = 0; i < n; i++) { const uint8_t *c = &r->ref_full[i * 4]; st_.grey[at][i] = (uint8_t)((c[0] * 77 + c[1] * 151 + c[2] * 28) >> 8); if (i % (size_t)w > 1) g += abs(2 * st_.grey[at][i - 1] - st_.grey[at][i] - st_.grey[at][i - 2]); }
    const float grain = (float)(g / (double)n); if (st_.i > 40 && grain > 1.12f * st_.grain) st_keep(2, 30.0f * (grain / st_.grain - 1.0f), at, 1, 0, 0); st_.grain = st_.i ? st_.grain + (grain - st_.grain) * 0.1f : grain;
    st_.i++;
    if (st_.i >= 3) st_look((at + ST_RING - 1) % ST_RING, 1, 0);
    if (st_.i >= 17) st_look((at + ST_RING - 8) % ST_RING, 8, 1);
}
// the next step along the road; false at its end
static bool st_step(Walk *w, R *r, float *yaw, float *pitch, float speed) {
    GeoWayPt p; const float d = geo_way_dist(w->feet[0], w->feet[2], GEO_ROAD, &p); if (d > 60.0f) return false;
    if (st_.dir[0] == 0.0f && st_.dir[1] == 0.0f) { const float s = p.dx * sinf(*yaw) - p.dz * cosf(*yaw) < 0.0f ? -1.0f : 1.0f; st_.dir[0] = s * p.dx; st_.dir[1] = s * p.dz; }
    const float s = p.dx * st_.dir[0] + p.dz * st_.dir[1] < 0.0f ? -1.0f : 1.0f, tx = s * p.dx, tz = s * p.dz, bx = p.x - w->feet[0], bz = p.z - w->feet[2]; float x = tx + 0.25f * bx, z = tz + 0.25f * bz; const float l = hypotf(x, z) + 1e-6f; x /= l; z /= l; st_.dir[0] = tx; st_.dir[1] = tz;
    float turn = atan2f(x, -z) - *yaw; while (turn > 3.14159f) turn -= 6.28319f; while (turn < -3.14159f) turn += 6.28319f; *yaw += fmaxf(-0.02f, fminf(0.02f, turn * 0.06f)); *pitch += (0.02f - *pitch) * 0.02f;      // (one looks ahead, not at each bend)
    const float a[2] = { w->feet[0], w->feet[2] }; wk_move(w, r->flora, wk_sea(r, w), x * speed, z * speed, false, 1.0f / 60.0f); st_.len += hypotf(w->feet[0] - a[0], w->feet[2] - a[1]); return true;
}
static void st_write(const char *dir, const char *name, Srv *s) {
    static const char *KIND[3] = { "a moment", "some frames", "grain" }, *AT[3] = { "a", "b", "c" };
    for (int i = 0; i < ST_KEEP; i++) for (int j = i + 1; j < ST_KEEP; j++) if (st_.k[j].score > st_.k[i].score) { const StKept t = st_.k[i]; st_.k[i] = st_.k[j]; st_.k[j] = t; }
    srv_log(s, "%s: %d frames, %.0f m of road", name, st_.i, (double)st_.len);
    for (int i = 0; i < ST_KEEP; i++) {
        const StKept *k = &st_.k[i]; if (!k->px[1]) continue;
        for (int q = 0; q < 3; q++) { char p[260]; snprintf(p, sizeof p, "%s/%s_%02d%s.png", dir, name, i, AT[q]); if (k->px[q]) r__write_png(p, k->px[q], st_.w, st_.h, 1, ""); }
        srv_log(s, "%s_%02d: %s, %.1f, frame %d, block %d %d, cam %.2f %.2f %.2f yaw %.4f pitch %.4f", name, i, KIND[k->kind], (double)k->score, k->frame, k->bx * 16 + 8, k->by * 16 + 8, (double)k->pos[0], (double)k->pos[1], (double)k->pos[2], (double)k->pos[3], (double)k->pos[4]);
    }
}
