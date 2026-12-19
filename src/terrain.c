// terrain.c: a procedural heightfield as a packed-vertex grid. SDL-free (tests/test.c builds it without a window).
// Stand-in for the real terrain (a clipmap / CDLOD streamed from a heightmap) that replaces it: it gives the passes after it
// something big and rolling to light.
//   world: x, z on the ground, y up; the grid is centered on the origin.
#include <stdint.h>
#include <stdlib.h>
#include "terrain.h"

static float geo__hash(int x, int z) {                  // a lattice value in 0..1 (integer hash: the same everywhere)
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xffffffu) / 16777215.0f;
}

static float geo__vnoise(float x, float z) {            // smooth value noise, 0..1
    float fx = floorf(x), fz = floorf(z);
    int ix = (int)fx, iz = (int)fz;
    float tx = x - fx, tz = z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);
    float a = geo__hash(ix, iz), b = geo__hash(ix + 1, iz), c = geo__hash(ix, iz + 1), d = geo__hash(ix + 1, iz + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

// a heightmap from a file (geo_terrain_load_heightmap) stands in for the noise: n x n 16-bit samples over the whole world, 0 = GEO_HMIN, 65535 = GEO_HMIN + GEO_HRANGE
static const uint16_t *geo__hm;
static int geo__hm_n;
static float geo__world = GEO_WORLD;
void geo_terrain_set_heightmap(const uint16_t *px, int n) {
    geo__hm = px; geo__hm_n = px ? n : 0;
    geo__world = geo__hm_n > GEO_HM ? (float)geo__hm_n * (GEO_WORLD / (float)GEO_HM) : GEO_WORLD;      // (a bigger file keeps the 2 m texel and makes the world bigger)
}
float geo_terrain_world(void) { return geo__world; }
int  geo_terrain_streamed(void) { return geo__hm_n > GEO_HM; }
int  geo_terrain_has_heightmap(void) { return geo__hm_n; }

static float geo__hm_height(float x, float z) {          // bilinear, with the samples at the texel centers (the same as the GPU's texture)
    float fx = (x / geo__world + 0.5f) * (float)geo__hm_n - 0.5f, fz = (z / geo__world + 0.5f) * (float)geo__hm_n - 0.5f;
    float mx = (float)(geo__hm_n - 1);
    fx = fx < 0.0f ? 0.0f : fx > mx ? mx : fx;
    fz = fz < 0.0f ? 0.0f : fz > mx ? mx : fz;
    int ix = (int)fx, iz = (int)fz, jx = ix + 1 < geo__hm_n ? ix + 1 : ix, jz = iz + 1 < geo__hm_n ? iz + 1 : iz;
    float tx = fx - (float)ix, tz = fz - (float)iz;
    float a = (float)geo__hm[iz * geo__hm_n + ix], b = (float)geo__hm[iz * geo__hm_n + jx], c = (float)geo__hm[jz * geo__hm_n + ix], d = (float)geo__hm[jz * geo__hm_n + jx];
    float q = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
    return GEO_HMIN + q / 65535.0f * GEO_HRANGE;
}

// value noise with its slopes: 0..1, d: its change per unit of x and z
static float geo__dnoise(float x, float z, float d[2]) {
    float fx = floorf(x), fz = floorf(z);
    int ix = (int)fx, iz = (int)fz;
    float tx = x - fx, tz = z - fz, ux = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f), uz = tz * tz * tz * (tz * (tz * 6.0f - 15.0f) + 10.0f);
    float dx = 30.0f * tx * tx * (tx * (tx - 2.0f) + 1.0f), dz = 30.0f * tz * tz * (tz * (tz - 2.0f) + 1.0f);
    float a = geo__hash(ix, iz), b = geo__hash(ix + 1, iz), c = geo__hash(ix, iz + 1), e = geo__hash(ix + 1, iz + 1), k1 = b - a, k2 = c - a, k4 = a - b - c + e;
    d[0] = dx * (k1 + k4 * uz); d[1] = dz * (k2 + k4 * ux);
    return a + k1 * ux + k2 * uz + k4 * ux * uz;
}

// ---- rivers: a course is a few points on the map (geo_river_add); this lays it on the ground: the water's level never rises on the way down, where it is steep it goes in pools and short falls as mountain
// streams do, and the ground is cut or banked up to hold it. geo_terrain_height has the bed and the banks in it, so everything that stands on the ground knows about them.
#define GEO__RV_G 512                                   // the grid that finds the nearest point: cells of 8 m
static GeoRiverPt geo__rv[GEO_RIVER_MAX];
static int geo__rv_n, geo__rv_on = 1;
static int16_t *geo__rv_grid;
static float geo__base_height(float x, float z);
int geo_river_count(void) { return geo__rv_n; }
const GeoRiverPt *geo_river_points(void) { return geo__rv; }
void geo_river_show(int on) { geo__rv_on = on; }
void geo_river_clear(void) { geo__rv_n = 0; free(geo__rv_grid); geo__rv_grid = NULL; }
static float geo__sm(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; return x * x * (3.0f - 2.0f * x); }

int geo_river_add(const float (*c)[2], int nc, float w0, float w1, float end) {      // from the spring down; w0, w1: half the width there and at the mouth (m); end: the level of the water it runs into
    if (geo__hm_n || nc < 2 || geo__rv_n + 8 > GEO_RIVER_MAX) return 0;
    GeoRiverPt *p = geo__rv + geo__rv_n; int n = 0; const int room = GEO_RIVER_MAX - geo__rv_n;
    float s = 0.0f, lx = 0.0f, lz = 0.0f;
    for (int k = 0; k + 1 < nc; k++) {                  // a smooth line through the points, a point every GEO_RIVER_STEP metres
        const float *a = c[k > 0 ? k - 1 : 0], *b = c[k], *d = c[k + 1], *e = c[k + 2 < nc ? k + 2 : nc - 1];
        for (int i = 0; i < 200; i++) {
            float t = (float)i / 200.0f, q[2];
            for (int m = 0; m < 2; m++) q[m] = 0.5f * (2.0f * b[m] + (d[m] - a[m]) * t + (2.0f * a[m] - 5.0f * b[m] + 4.0f * d[m] - e[m]) * t * t + (3.0f * b[m] - a[m] - 3.0f * d[m] + e[m]) * t * t * t);
            q[0] += 5.0f * (geo__vnoise(q[0] * 0.045f + 3.0f, q[1] * 0.045f) - 0.5f) * 2.0f; q[1] += 5.0f * (geo__vnoise(q[0] * 0.045f, q[1] * 0.045f + 50.0f) - 0.5f) * 2.0f;      // (it wanders)
            float l = n ? sqrtf((q[0] - lx) * (q[0] - lx) + (q[1] - lz) * (q[1] - lz)) : 1e9f;
            if (l < GEO_RIVER_STEP || n >= room) continue;
            s += n ? l : 0.0f; lx = q[0]; lz = q[1];
            p[n].x = lx; p[n].z = lz; p[n].s = s; p[n].start = n == 0; n++;
        }
    }
    if (n < 4) return 0;
    float low = 1e9f, *y = (float *)malloc((size_t)n * 2 * sizeof *y), *y2 = y + n;
    if (!y) return 0;
    for (int i = 0; i < n; i++) {
        int a = i > 0 ? i - 1 : 0, b = i < n - 1 ? i + 1 : n - 1; float dx = p[b].x - p[a].x, dz = p[b].z - p[a].z, l = sqrtf(dx * dx + dz * dz) + 1e-6f;
        p[i].dx = dx / l; p[i].dz = dz / l; p[i].w = w0 + (w1 - w0) * p[i].s / s; p[i].w *= 0.85f + 0.4f * geo__vnoise(p[i].s * 0.05f, (float)geo__rv_n);
        float g = geo__base_height(p[i].x, p[i].z) - 0.45f; low = g < low ? g : low; y[i] = low > end ? low : end;
    }
    for (int i = 0; i < n; i++) {                       // the mean slope of some 26 m
        float t = 0.0f, k = 0.0f; for (int j = -13; j <= 13; j++) { int q = i + j < 0 ? 0 : i + j >= n ? n - 1 : i + j; float v = 14.0f - fabsf((float)j); t += y[q] * v; k += v; } y2[i] = fminf(t / k, y[i] + 0.5f); }
    for (int i = 0; i < n; i++) {                       // where the land is a cliff the water falls down it, as it is; from the lowest point so far
        int a = i > 5 ? i - 5 : 0, b = i < n - 6 ? i + 5 : n - 1; float k = geo__sm(0.55f, 1.0f, (y[a] - y[b]) / (p[b].s - p[a].s + 0.1f));
        if (k > 0.0f) y2[i] += (y[i] - 0.2f - y2[i]) * k;
        if (i && y2[i] > y2[i - 1]) y2[i] = y2[i - 1];
    }
    int from = 0;        // then pools: a stretch stays (nearly) level until the ground is a fall lower
    for (int i = 0; i < n; i++) p[i].y = p[i].yb = y2[i];
    while (from < n - 1) {
        const int ah = from + 12 < n ? from + 12 : n - 1; float fall = (y2[from] - y2[ah]) / fmaxf(p[ah].s - p[from].s, 1.0f), drop;
        float len = (0.7f + 0.8f * geo__hash(from, 77)) / fmaxf(fall, 0.03f); int to = from;      // (the steeper, the shorter the pools)
        len = len < 4.0f ? 4.0f : len > 17.0f ? 17.0f : len;
        while (to < n - 1 && p[to].s - p[from].s < len) to++;
        drop = y2[from] - y2[to];
        if (drop > 0.30f && fall < 0.9f) for (int i = from; i <= to; i++) {      // flat, then the fall over the last two or three metres
            float u = (p[i].s - p[from].s) / (p[to].s - p[from].s), f = 1.0f - fminf(3.0f / len, 0.6f); float k = 0.18f * u + 0.82f * geo__sm(f, 1.0f, u);
            p[i].y = y2[from] - drop * k;
        }
        from = to;
    }
    for (int i = 0; i < n; i++) {                       // (at the mouth no pool stands over the water it runs into)
        const float g = geo__base_height(p[i].x, p[i].z) + 0.1f, top = g > end ? g : end; if (top < end + 1.6f && p[i].y > top) p[i].y = p[i].yb = top;
        if (i && p[i].y > p[i - 1].y) p[i].y = p[i - 1].y;
    }
    for (int i = 0; i < n; i++) { int a = i > 0 ? i - 1 : 0, b = i < n - 1 ? i + 1 : n - 1; p[i].slope = (p[a].y - p[b].y) / fmaxf(p[b].s - p[a].s, 0.5f); }
    p[n - 1].end = 1;
    free(y);
    if (!geo__rv_grid) { geo__rv_grid = (int16_t *)malloc(GEO__RV_G * GEO__RV_G * 2); if (!geo__rv_grid) { geo__rv_n = 0; return 0; } memset(geo__rv_grid, 0xff, GEO__RV_G * GEO__RV_G * 2); }
    const float cell = GEO_WORLD / (float)GEO__RV_G; const int reach = (int)((GEO_RIVER_REACH + 6.0f) / cell) + 1;
    for (int i = 0; i < n; i++) {
        int cx = (int)((p[i].x + GEO_WORLD * 0.5f) / cell), cz = (int)((p[i].z + GEO_WORLD * 0.5f) / cell);
        for (int b = -reach; b <= reach; b++) for (int a = -reach; a <= reach; a++) {
            int gx = cx + a, gz = cz + b; if (gx < 0 || gz < 0 || gx >= GEO__RV_G || gz >= GEO__RV_G) continue;
            float mx = ((float)gx + 0.5f) * cell - GEO_WORLD * 0.5f, mz = ((float)gz + 0.5f) * cell - GEO_WORLD * 0.5f, d = (mx - p[i].x) * (mx - p[i].x) + (mz - p[i].z) * (mz - p[i].z);
            if (d > (GEO_RIVER_REACH + 6.0f) * (GEO_RIVER_REACH + 6.0f)) continue;
            int16_t *g = &geo__rv_grid[gz * GEO__RV_G + gx];
            if (*g >= 0) { const GeoRiverPt *o = &geo__rv[*g]; if ((mx - o->x) * (mx - o->x) + (mz - o->z) * (mz - o->z) <= d) continue; }
            *g = (int16_t)(geo__rv_n + i);
        }
    }
    geo__rv_n += n;
    return n;
}
static GeoCavePt geo__cave[GEO_CAVE_MAX]; static int geo__cave_n; static float geo__cave_box[4];
void geo_cave_clear(void) { geo__cave_n = 0; geo__cave_box[0] = geo__cave_box[1] = 1e9f; geo__cave_box[2] = geo__cave_box[3] = -1e9f; }
int geo_cave_count(void) { return geo__cave_n; }
const GeoCavePt *geo_cave_points(void) { return geo__cave; }
void geo_beds_quiet(float x, float z, float r);
int geo_cave_add(const GeoCavePt *p, int n) {
    for (int i = 0; i < n; i++) geo_beds_quiet(p[i].x, p[i].z, p[i].r + 6.0f);
    if (geo__cave_n + n > GEO_CAVE_MAX || n < 2) return 0;
    for (int i = 0; i < n; i++) { GeoCavePt *q = &geo__cave[geo__cave_n + i]; *q = p[i]; q->start = i == 0; const float m = p[i].r + 12.0f; geo__cave_box[0] = fminf(geo__cave_box[0], p[i].x - m); geo__cave_box[1] = fminf(geo__cave_box[1], p[i].z - m); geo__cave_box[2] = fmaxf(geo__cave_box[2], p[i].x + m); geo__cave_box[3] = fmaxf(geo__cave_box[3], p[i].z + m); }
    geo__cave_n += n; return n;
}
float geo_cave_dist(float x, float z, GeoCavePt *at) {
    float best = 1e9f; if (!geo__cave_n || x < geo__cave_box[0] || z < geo__cave_box[1] || x > geo__cave_box[2] || z > geo__cave_box[3]) return best;
    for (int i = 1; i < geo__cave_n; i++) {
        const GeoCavePt *a = &geo__cave[i - 1], *b = &geo__cave[i]; if (b->start) continue;
        const float dx = b->x - a->x, dz = b->z - a->z; float t = ((x - a->x) * dx + (z - a->z) * dz) / (dx * dx + dz * dz + 1e-6f); t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        const float ex = x - a->x - dx * t, ez = z - a->z - dz * t, r = a->r + (b->r - a->r) * t, d = sqrtf(ex * ex + ez * ez) - r;
        if (d < best) { best = d; if (at) { *at = *a; at->x = a->x + dx * t; at->z = a->z + dz * t; at->y = a->y + (b->y - a->y) * t; at->r = r; at->h = a->h + (b->h - a->h) * t; } }
    }
    return best;
}
static GeoVent geo__vent[GEO_VENTS]; static int geo__vent_n;
void geo_vent_clear(void) { geo__vent_n = 0; }
bool geo_vent_add(const GeoVent *v) { if (geo__vent_n >= GEO_VENTS) return false; geo__vent[geo__vent_n++] = *v; return true; }
int geo_vent_count(void) { return geo__vent_n; }
const GeoVent *geo_vent_get(int i) { return &geo__vent[i]; }
void geo_river_slow(int first, float y) {               // (at both ends it meets a lake at its level, -2)
    for (int i = first; i < geo__rv_n; i++) { GeoRiverPt *p = &geo__rv[i]; const float end = fminf((float)(i - first), (float)(geo__rv_n - 1 - i)) * GEO_RIVER_STEP; p->y = p->yb = -1.99f + (y + 1.99f) * geo__sm(2.0f, 34.0f, end); p->slope = -0.01f; p->slow = 1; }
}
void geo_river_lava(int first) { for (int i = first; i < geo__rv_n; i++) geo__rv[i].lava = 1; }
static GeoPond geo__pond[GEO_PONDS]; static int geo__pond_n;
void geo_pond_clear(void) { geo__pond_n = 0; }
bool geo_pond_add(const GeoPond *p) { if (geo__pond_n >= GEO_PONDS) return false; geo__pond[geo__pond_n++] = *p; return true; }
int geo_pond_count(void) { return geo__pond_n; }
const GeoPond *geo_pond_get(int i) { return &geo__pond[i]; }
float geo_pond_dist(float x, float z, int *which) {
    float best = 1e9f;
    for (int i = 0; i < geo__pond_n; i++) {
        const GeoPond *p = &geo__pond[i]; const float dx = x - p->x, dz = z - p->z, far_ = p->r * 1.7f + GEO_RIVER_REACH + 4.0f; if (dx * dx + dz * dz > far_ * far_) continue;
        if (p->k > 0.0f) {      // a long one
            const float w = p->r * p->k, u = (dx * p->c + dz * p->s) / p->r, v = (-dx * p->s + dz * p->c) / w, q = sqrtf(u * u + v * v), g = sqrtf(u * u / (p->r * p->r) + v * v / (w * w)), f = 0.9f / w, e = (q < 1e-3f ? -w : q * (q - 1.0f) / g) + 0.55f * w * (geo__vnoise(x * f + 31.0f, z * f + 77.0f) - 0.5f) + 0.9f * (geo__vnoise(x * 0.35f, z * 0.35f + 12.0f) - 0.5f);
            if (e < best) { best = e; if (which) *which = i; } continue;
        }
        const float f = 1.15f / p->r, e = sqrtf(dx * dx + 1.35f * dz * dz) - p->r + 0.85f * p->r * (geo__vnoise(x * f + 31.0f, z * f + 77.0f) - 0.5f) + 0.9f * (geo__vnoise(x * 0.35f, z * 0.35f + 12.0f) - 0.5f);      // (bays and tongues of land)
        if (e < best) { best = e; if (which) *which = i; }
    }
    return best;
}
// how far a point is from the water's edge (m; negative: in the river, or a pond); 1e9 when no river is near. out: the river there
static float geo__river_only(float x, float z, GeoRiverPt *out);
float geo_river_dist(float x, float z, GeoRiverPt *out) {
    if (!geo__rv_on || geo__hm_n) return 1e9f;
    const float d = geo__rv_n ? geo__river_only(x, z, out) : 1e9f; if (!geo__pond_n) return d;
    int k = 0; const float e = geo_pond_dist(x, z, &k); if (e >= d) return d;
    if (out) { memset(out, 0, sizeof *out); out->x = geo__pond[k].x; out->z = geo__pond[k].z; out->y = out->yb = geo__pond[k].y; out->w = geo__pond[k].k > 0.0f ? geo__pond[k].r * geo__pond[k].k : geo__pond[k].r; out->dx = 1.0f; out->pond = geo__pond[k].kind; }
    return e;
}
static float geo__river_only(float x, float z, GeoRiverPt *out) {
    const float cell = GEO_WORLD / (float)GEO__RV_G;
    int gx = (int)floorf((x + GEO_WORLD * 0.5f) / cell), gz = (int)floorf((z + GEO_WORLD * 0.5f) / cell);
    if (gx < 0 || gz < 0 || gx >= GEO__RV_G || gz >= GEO__RV_G) return 1e9f;
    int k = geo__rv_grid[gz * GEO__RV_G + gx];
    if (k < 0) return 1e9f;
    int a = k, b = k; for (int q = 0; q < 26 && !geo__rv[a].start; q++) a--; for (int q = 0; q < 26 && !geo__rv[b].end; q++) b++;
    float best = 1e18f, bt = 0.0f; int bi = a;
    for (int i = a; i < b; i++) {
        const GeoRiverPt *p = &geo__rv[i], *q = p + 1; float ex = q->x - p->x, ez = q->z - p->z, t = ((x - p->x) * ex + (z - p->z) * ez) / (ex * ex + ez * ez + 1e-9f); t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        float dx = p->x + ex * t - x, dz = p->z + ez * t - z, d = dx * dx + dz * dz; if (d < best) { best = d; bi = i; bt = t; }
    }
    const GeoRiverPt *p = &geo__rv[bi], *q = p + 1; float w = p->w + (q->w - p->w) * bt;
    if (out) { *out = *p; out->y = p->y + (q->y - p->y) * bt; out->yb = p->yb + (q->yb - p->yb) * bt; out->w = w; out->s = p->s + (q->s - p->s) * bt; out->slope = p->slope + (q->slope - p->slope) * bt; }
    return sqrtf(best) - w;
}
float geo_river_bar(float x, float z) {
    GeoRiverPt r; const float e = geo_river_dist(x, z, &r);
    if (e > (r.slow ? 13.0f : 7.0f) || e < -0.4f * r.w || r.slope > 0.12f || r.pond) return 0.0f; const int R = r.slow ? 18 : 7;
    int k = 0; { const float cell = GEO_WORLD / (float)GEO__RV_G; k = geo__rv_grid[(int)floorf((z + GEO_WORLD * 0.5f) / cell) * GEO__RV_G + (int)floorf((x + GEO_WORLD * 0.5f) / cell)]; }
    int a = k, b = k; float best = 1e18f; for (int q = 0; q < 26 && !geo__rv[a].start; q++) a--; for (int q = 0; q < 26 && !geo__rv[b].end; q++) b++;
    int at = k; for (int i = a; i <= b; i++) { const float d = (geo__rv[i].x - x) * (geo__rv[i].x - x) + (geo__rv[i].z - z) * (geo__rv[i].z - z); if (d < best) { best = d; at = i; } }
    int p0 = at - R < a ? a : at - R, p1 = at + R > b ? b : at + R; const GeoRiverPt *p = &geo__rv[p0], *q = &geo__rv[p1], *m = &geo__rv[at];
    float steep = r.slope; for (int i = p0; i <= p1; i++) steep = fmaxf(steep, geo__rv[i].slope); if (steep > 0.12f) return 0.0f;      // (not beside a fall)
    const float bend = p->dx * q->dz - p->dz * q->dx, side = (x - m->x) * -m->dz + (z - m->z) * m->dx;      // (which way it turns, and which side this is)
    const float in = bend * side > 0.0f ? fminf(fabsf(bend) / 0.55f, 1.0f) : 0.0f, wide = 0.7f + (r.slow ? 9.0f : 5.0f) * in * (0.6f + 0.8f * geo__vnoise(x * 0.09f, z * 0.09f));
    return geo__sm(wide, wide * 0.55f, e) * geo__sm(0.12f, 0.05f, steep);
}
static float geo__smin(float a, float b, float k) { float q = 0.5f + 0.5f * (b - a) / k; q = q < 0.0f ? 0.0f : q > 1.0f ? 1.0f : q; return b + (a - b) * q - k * q * (1.0f - q); }
static float geo__river_carve(float x, float z, float h) {
    GeoRiverPt r; float e = geo_river_dist(x, z, &r);
    if (e > GEO_RIVER_REACH) return h;
    if (r.pond) {                                       // a bowl, steep under its edge where it is deep; the mud's shelves out, with a wide flat margin that the water has left
        const bool mud = r.pond == GEO_POND_MUD; const float in = fmaxf(-e, 0.0f), deep = mud ? 0.55f : r.pond == GEO_POND_CYAN || r.pond == GEO_POND_HOT || r.pond == GEO_POND_LAVA ? 5.0f : r.pond == GEO_POND_JADE ? 3.4f : 2.4f, bed = r.y - deep * (1.0f - expf(-in * (mud ? 0.16f : 0.42f) / deep)) - 0.03f, o = fmaxf(e, 0.0f), flat = mud ? 4.5f : 0.6f;
        const float up = fmaxf(o - flat, 0.0f), on = mud ? fmaxf(o - 1.8f, 0.0f) - 0.6f : o, lo = r.y + fminf(on * (mud ? 0.050f : 0.20f), 0.26f) - fmaxf(o - flat - 3.0f, 0.0f) * 0.40f, hi = r.y + (mud ? 0.0f : 0.05f) + fminf(on, flat) * (mud ? 0.055f : 0.25f) + up * 0.28f + up * up * 0.030f;
        const float n = e < 0.0f ? bed : bed + (geo__smin(-geo__smin(-h, -lo, 0.3f), hi, 0.4f + 0.15f * o) - bed) * geo__sm(0.0f, 0.8f, e); return h + (n - h) * geo__sm(GEO_RIVER_REACH, GEO_RIVER_REACH - 12.0f, e);
    }
    float y = r.y, bed = y - (0.22f + 0.16f * r.w) * sqrtf(fmaxf(1.0f - (e + r.w) * (e + r.w) / (r.w * r.w), 0.0f)) - 0.05f + 0.16f * (geo__vnoise(x * 0.9f, z * 0.9f) - 0.5f), n;
    if (e < 0.0f) n = bed;
    else {                                              // the banks: low by the water, then as steep as earth stands; where the land lies lower than the water, a rise that holds it
        y += (r.yb - y) * geo__sm(1.0f, 6.0f, e);
        float lo = y + fminf(e * 0.22f, 0.22f) - fmaxf(e - 3.0f, 0.0f) * 0.85f, hi = y + 0.10f + e * 0.32f + e * e * 0.055f;
        n = geo__smin(-geo__smin(-h, -lo, 0.3f), hi, 0.5f + 0.30f * e);      // (rounded: a sharp edge on a grid of 2 m comes out as teeth)
        float j = geo__sm(0.0f, 0.8f, e); n = bed + (n - bed) * j;
    }
    if (e < (r.slow ? 13.0f : 7.0f)) { const float bar = geo_river_bar(x, z); if (bar > 0.0f) { const float flat = y - 0.05f + (r.slow ? 0.045f : 0.075f) * fmaxf(e + 0.2f, 0.0f) + 0.05f * (geo__vnoise(x * 0.6f, z * 0.6f) - 0.5f); n += (fminf(flat, n) - n) * bar * geo__sm(-0.5f, 0.3f, e); } }      // (a gravel bank: hardly over the water, and nearly level)
    float k = geo__sm(GEO_RIVER_REACH, GEO_RIVER_REACH - 8.0f, e);
    if (h < -2.4f && n > h) return h;                   // (out in the lake)
    return h + (n - h) * k;
}
// ---- ways
float geo_terrain_height(float x, float z);
#define GEO__WAY_G 512                                  // cells of 8 m
static GeoWayPt geo__way[GEO_WAYS][GEO_WAY_MAX];
static int geo__way_n[GEO_WAYS]; static int16_t *geo__way_grid[GEO_WAYS];
int geo_way_count(int kind) { return geo__way_n[kind]; }
const GeoWayPt *geo_way_points(int kind) { return geo__way[kind]; }
void geo_way_clear(void) { for (int k = 0; k < GEO_WAYS; k++) { geo__way_n[k] = 0; free(geo__way_grid[k]); geo__way_grid[k] = NULL; } }
int geo_way_add(int kind, const float (*c)[2], int nc) {
    const float STEP = kind == GEO_ROAD ? 2.0f : 1.5f; GeoWayPt *p = geo__way[kind] + geo__way_n[kind]; const int room = GEO_WAY_MAX - geo__way_n[kind]; int n = 0; float lx = 0.0f, lz = 0.0f, s = 0.0f;
    if (nc < 2 || room < 8) return 0;
    for (int k = 0; k + 1 < nc; k++) {
        const float *a = c[k > 0 ? k - 1 : 0], *b = c[k], *d = c[k + 1], *e = c[k + 2 < nc ? k + 2 : nc - 1];
        for (int i = 0; i < 48; i++) {
            float t = (float)i / 48.0f, q[2];
            for (int m = 0; m < 2; m++) q[m] = 0.5f * (2.0f * b[m] + (d[m] - a[m]) * t + (2.0f * a[m] - 5.0f * b[m] + 4.0f * d[m] - e[m]) * t * t + (3.0f * b[m] - a[m] - 3.0f * d[m] + e[m]) * t * t * t);
            const float wob = kind == GEO_ROAD ? 0.8f : 1.6f; q[0] += wob * 2.0f * (geo__vnoise(q[0] * 0.11f + 7.0f, q[1] * 0.11f) - 0.5f); q[1] += wob * 2.0f * (geo__vnoise(q[0] * 0.11f, q[1] * 0.11f + 90.0f) - 0.5f);
            const float l = n ? sqrtf((q[0] - lx) * (q[0] - lx) + (q[1] - lz) * (q[1] - lz)) : 1e9f; if (l < STEP || n >= room) continue;
            s += n ? l : 0.0f; lx = q[0]; lz = q[1]; memset(&p[n], 0, sizeof p[n]); p[n].x = lx; p[n].z = lz; p[n].s = s; p[n].start = n == 0; n++;
        }
    }
    if (n < 4) return 0;
    p[n - 1].end = 1;
    for (int i = 0; i < n; i++) { int a = i > 0 ? i - 1 : 0, b = i < n - 1 ? i + 1 : n - 1; float dx = p[b].x - p[a].x, dz = p[b].z - p[a].z, l = sqrtf(dx * dx + dz * dz) + 1e-6f; p[i].dx = dx / l; p[i].dz = dz / l; }
    if (kind == GEO_ROAD) {                             // its height: the ground's, evened out over some 30 m
        float *y = (float *)malloc((size_t)n * sizeof *y); if (!y) return 0;
        for (int i = 0; i < n; i++) y[i] = geo_terrain_height(p[i].x, p[i].z);      // (its own cut is not there yet: the count goes up at the end)
        for (int i = 0; i < n; i++) { float t = 0.0f, k = 0.0f; for (int j = -9; j <= 9; j++) { int q = i + j < 0 ? 0 : i + j >= n ? n - 1 : i + j; float v = 10.0f - fabsf((float)j); t += y[q] * v; k += v; } p[i].y = t / k; }
        free(y);
    }
    int16_t **G = &geo__way_grid[kind]; if (!*G) { *G = (int16_t *)malloc(GEO__WAY_G * GEO__WAY_G * 2); if (!*G) return 0; memset(*G, 0xff, GEO__WAY_G * GEO__WAY_G * 2); }
    const float cell = GEO_WORLD / (float)GEO__WAY_G, far_ = GEO_WAY_REACH + 6.0f; const int R = (int)(far_ / cell) + 1;
    for (int i = 0; i < n; i++) {
        const int cx = (int)((p[i].x + GEO_WORLD * 0.5f) / cell), cz = (int)((p[i].z + GEO_WORLD * 0.5f) / cell);
        for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) {
            const int gx = cx + a, gz = cz + b; if (gx < 0 || gz < 0 || gx >= GEO__WAY_G || gz >= GEO__WAY_G) continue;
            const float mx = ((float)gx + 0.5f) * cell - GEO_WORLD * 0.5f, mz = ((float)gz + 0.5f) * cell - GEO_WORLD * 0.5f, d = (mx - p[i].x) * (mx - p[i].x) + (mz - p[i].z) * (mz - p[i].z);
            if (d > far_ * far_) continue;
            int16_t *g = &(*G)[gz * GEO__WAY_G + gx]; if (*g >= 0) { const GeoWayPt *o = &geo__way[kind][*g]; if ((mx - o->x) * (mx - o->x) + (mz - o->z) * (mz - o->z) <= d) continue; }
            *g = (int16_t)(geo__way_n[kind] + i);
        }
    }
    geo__way_n[kind] += n;
    return n;
}
float geo_way_dist(float x, float z, int kind, GeoWayPt *out) {
    if (!geo__way_n[kind] || geo__hm_n) return 1e9f;
    const float cell = GEO_WORLD / (float)GEO__WAY_G; const int gx = (int)floorf((x + GEO_WORLD * 0.5f) / cell), gz = (int)floorf((z + GEO_WORLD * 0.5f) / cell);
    if (gx < 1 || gz < 1 || gx >= GEO__WAY_G - 1 || gz >= GEO__WAY_G - 1) return 1e9f;
    const GeoWayPt *W = geo__way[kind]; float best = 1e18f, bt = 0.0f; int bi = -1, last = -1;
    for (int c = 0; c < 9; c++) {                       // (the cells around too: where two ways meet the nearest one is the other)
        const int k = geo__way_grid[kind][(gz + c / 3 - 1) * GEO__WAY_G + gx + c % 3 - 1]; if (k < 0 || k == last) continue; last = k;
        int a = k, b = k; for (int q = 0; q < 6 && !W[a].start; q++) a--; for (int q = 0; q < 6 && !W[b].end; q++) b++;
        for (int i = a; i < b; i++) {
            const GeoWayPt *p = &W[i], *q = p + 1; const float ex = q->x - p->x, ez = q->z - p->z; float t = ((x - p->x) * ex + (z - p->z) * ez) / (ex * ex + ez * ez + 1e-9f); t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            const float dx = p->x + ex * t - x, dz = p->z + ez * t - z, d = dx * dx + dz * dz; if (d < best) { best = d; bi = i; bt = t; }
        }
    }
    if (bi < 0 || best > GEO_WAY_REACH * GEO_WAY_REACH) return 1e9f;
    const GeoWayPt *p = &W[bi], *q = p + 1;
    if (out) { *out = *p; out->y = p->y + (q->y - p->y) * bt; out->s = p->s + (q->s - p->s) * bt; }
    const float side = (x - p->x) * -(q->z - p->z) + (z - p->z) * (q->x - p->x);
    return side < 0.0f ? -sqrtf(best) : sqrtf(best);
}
static GeoWork geo__work[GEO_WORKS]; static float geo__work_cs[GEO_WORKS][2]; static int geo__work_n;
#define GEO__WK_G 128                                   // which works reach into a cell of 32 m: a bit for each
static uint64_t geo__work_in[GEO__WK_G * GEO__WK_G];
void geo_work_clear(void) { geo__work_n = 0; memset(geo__work_in, 0, sizeof geo__work_in); }
bool geo_work_add(const GeoWork *w) {
    if (geo__work_n >= GEO_WORKS) return false;
    const int k = geo__work_n; const float r = sqrtf(w->hx * w->hx + w->hz * w->hz) + fmaxf(w->out, 6.0f) + 1.0f, C = GEO_WORLD / (float)GEO__WK_G, half = GEO_WORLD * 0.5f; geo__work[k] = *w; geo__work_cs[k][0] = cosf(w->yaw); geo__work_cs[k][1] = sinf(w->yaw);
    for (int j = (int)floorf((w->z - r + half) / C); j <= (int)floorf((w->z + r + half) / C); j++) for (int i = (int)floorf((w->x - r + half) / C); i <= (int)floorf((w->x + r + half) / C); i++) if (i >= 0 && j >= 0 && i < GEO__WK_G && j < GEO__WK_G) geo__work_in[j * GEO__WK_G + i] |= (uint64_t)1 << k;
    geo__work_n++; return true;
}
int geo_work_count(void) { return geo__work_n; }
const GeoWork *geo_work_get(int i) { return &geo__work[i]; }
static float geo__work_edge(int k, float x, float z) {
    const GeoWork *w = &geo__work[k]; const float c = geo__work_cs[k][0], s = geo__work_cs[k][1], dx = x - w->x, dz = z - w->z, a = fabsf(dx * c + dz * s) - w->hx, b = fabsf(-dx * s + dz * c) - w->hz, u = a > 0.0f ? a : 0.0f, v = b > 0.0f ? b : 0.0f;
    return u > 0.0f || v > 0.0f ? sqrtf(u * u + v * v) : a > b ? a : b;
}
static uint64_t geo__works_at(float x, float z) {
    if (!geo__work_n) return 0; const int i = (int)floorf((x + GEO_WORLD * 0.5f) * ((float)GEO__WK_G / GEO_WORLD)), j = (int)floorf((z + GEO_WORLD * 0.5f) * ((float)GEO__WK_G / GEO_WORLD));
    return i < 0 || j < 0 || i >= GEO__WK_G || j >= GEO__WK_G ? 0 : geo__work_in[j * GEO__WK_G + i];
}
float geo_work_dist(float x, float z) { float d = 1e9f; uint64_t m = geo__works_at(x, z); for (int k = 0; m; k++, m >>= 1) if (m & 1) d = fminf(d, geo__work_edge(k, x, z)); return d; }
static float geo__works(float x, float z, float h) {
    uint64_t m = geo__works_at(x, z);
    for (int k = 0; m; k++, m >>= 1) if (m & 1) { const GeoWork *w = &geo__work[k]; const float e = geo__work_edge(k, x, z); if (e < w->out) h += (w->y + w->gx * (x - w->x) + w->gz * (z - w->z) - h) * geo__sm(w->out, 0.0f, e); }
    return h;
}
static float geo__road_carve(float x, float z, float h) {      // level from side to side, the slope above cut and the one below banked up
    GeoWayPt w; const float d = fabsf(geo_way_dist(x, z, GEO_ROAD, &w)); if (d > GEO_WAY_REACH) return h;
    float k = geo__sm(7.5f, 2.2f, d); if ((geo__rv_n || geo__pond_n) && geo__rv_on) { const float e = geo_river_dist(x, z, NULL); k *= geo__sm(0.5f, 7.0f, e); }
    if (geo__work_n && k > 0.0f) k *= geo__sm(-0.5f, 4.5f, geo_work_dist(x, z));      // (where people have made the ground even the road lies on it: its bank ran right through a village)
    return h + (w.y - h) * k;
}
float geo_terrain_height(float x, float z) {
    if (geo__hm_n) return geo__hm_height(x, z);
    float h = geo__base_height(x, z);
    if ((geo__rv_n || geo__pond_n) && geo__rv_on) h = geo__river_carve(x, z, h);
    h = geo__works(x, z, h);
    return geo__way_n[GEO_ROAD] ? geo__road_carve(x, z, h) : h;
}

// meters above the sea level at (x, z). The broad shapes are plain noise. The finer ones are laid on as weather would leave them: each size counts less where the ground made so far is steep, so
// slopes are swept into long clean flanks, the detail gathers on ridges and shoulders, and the valley floors stay smooth; and high up the noise is folded into sharp crests
// what water has done to the noise's land (tools/erode.c): the difference in 1/128 m, n x n over the world, and how wet each place is. NULL: nothing, the land as the noise has it
static const int16_t *geo__er; static const uint8_t *geo__wet; static int geo__er_n;
void geo_terrain_set_erosion(const int16_t *d, const uint8_t *wet, int n) { geo__er = d; geo__wet = wet; geo__er_n = d ? n : 0; }
int geo_erosion_side(void) { return geo__er_n; }
static float geo__ox, geo__oz;
static float geo__er_at(float x, float z, int wet) {
    x += geo__ox; z += geo__oz;                         // (the worn heights belong to that part of the noise)
    float u = (x / GEO_WORLD + 0.5f) * (float)geo__er_n - 0.5f, v = (z / GEO_WORLD + 0.5f) * (float)geo__er_n - 0.5f; const float m = (float)geo__er_n - 1.001f;
    u = u < 0.0f ? 0.0f : u > m ? m : u; v = v < 0.0f ? 0.0f : v > m ? m : v; const int i = (int)u, k = (int)v, c = k * geo__er_n + i; u -= (float)i; v -= (float)k; float q[4];
    for (int e = 0; e < 4; e++) { const int w = c + (e & 1) + (e >> 1) * geo__er_n; q[e] = wet ? (float)geo__wet[w] / 255.0f : (float)geo__er[w] / 128.0f; }
    return q[0] + (q[1] - q[0]) * u + (q[2] - q[0] + (q[0] - q[1] - q[2] + q[3]) * u) * v;
}
static float geo__rain_at[8][5]; static int geo__rain_n = -1;
void geo_set_rain(const float (*r)[5], int n) { geo__rain_n = n > 8 ? 8 : n; if (n > 0) memcpy(geo__rain_at, r, sizeof r[0] * (size_t)geo__rain_n); }
float geo_rain(float x, float z) {
    if (!geo__er) return 0.0f; if (geo__rain_n < 0) return 1.0f;
    float w = 0.0f; for (int i = 0; i < geo__rain_n; i++) { const float *r = geo__rain_at[i], dx = x - r[0], dz = z - r[1], d2 = dx * dx + dz * dz, o = r[2] + r[3]; if (d2 < o * o) w = fmaxf(w, r[4] * geo__sm(o, r[2], sqrtf(d2))); }
    return w;
}
float geo_wet(float x, float z) { return geo__er && geo_rain(x, z) > 0.5f ? geo__er_at(x, z, 1) : -1.0f; }      // 0: a dry ridge .. 1: where a big stream runs; below 0: nobody knows
static const uint8_t *geo__dmp; static int geo__dmp_n;
void geo_set_damp(const uint8_t *px, int n) { geo__dmp = px; geo__dmp_n = px ? n : 0; }
float geo_damp(float x, float z) {
    const float rain = geo_rain(x, z); if (rain >= 1.0f || (rain > 0.0f && !geo__dmp)) return geo__er_at(x, z, 1);
    if (!geo__dmp) return -1.0f;
    float u = (x / GEO_WORLD + 0.5f) * (float)geo__dmp_n - 0.5f, v = (z / GEO_WORLD + 0.5f) * (float)geo__dmp_n - 0.5f; const float m = (float)geo__dmp_n - 1.001f; u = u < 0.0f ? 0.0f : u > m ? m : u; v = v < 0.0f ? 0.0f : v > m ? m : v;
    const int i = (int)u, k = (int)v; const uint8_t *q = geo__dmp + k * geo__dmp_n + i; u -= (float)i; v -= (float)k;
    const float d = (((float)q[0] * (1.0f - u) + (float)q[1] * u) * (1.0f - v) + ((float)q[geo__dmp_n] * (1.0f - u) + (float)q[geo__dmp_n + 1] * u) * v) / 255.0f;
    return rain > 0.0f ? d + (geo__er_at(x, z, 1) - d) * rain : d;
}
float geo_laid(float x, float z) { const float w = geo_rain(x, z); return w > 0.0f ? geo__er_at(x, z, 0) * w : 0.0f; }
static float geo__ox, geo__oz;             // another land: which part of the endless noise this one is
void geo_set_land(float x, float z) { geo__ox = x; geo__oz = z; }
bool geo_land_moved(float *x, float *z) { if (x) { *x = geo__ox; *z = geo__oz; } return geo__ox != 0.0f || geo__oz != 0.0f; }
static float geo__noise_height(float x, float z);
static float geo__vnoise(float x, float z);
static GeoPlain geo__plain[8]; static float geo__plain_cs[8][2]; static int geo__plain_n;
void geo_set_plains(const GeoPlain *p, int n) { geo__plain_n = n > 8 ? 8 : n; for (int i = 0; i < geo__plain_n; i++) { geo__plain[i] = p[i]; geo__plain_cs[i][0] = cosf(p[i].yaw); geo__plain_cs[i][1] = sinf(p[i].yaw); } }
// the ages of the land: rock (the noise), what has filled the valleys (plains), what the rain has worn, and where the sea comes in. Rivers, people and their roads: geo_terrain_height
static float geo__relief = 1.0f; void geo_set_relief(float k) { geo__relief = k; }
// the world is an island: toward its edge the land goes down into the sea, along a coast with bays and headlands, its corners rounded off (else it ends in a cut that one can look into)
// 1 on the island .. 0 off its coast; deep: the same for the edge of the shelf, where the ground goes down again
static GeoStack geo__stack[16]; static int geo__stack_n; static float geo__stack_box[4];
void geo_set_stacks(const GeoStack *s, int n) { geo__stack_n = n > 16 ? 16 : n; geo__stack_box[0] = geo__stack_box[1] = 1e9f; geo__stack_box[2] = geo__stack_box[3] = -1e9f; for (int i = 0; i < geo__stack_n; i++) { geo__stack[i] = s[i]; const float m = s[i].rx + 8.0f; geo__stack_box[0] = fminf(geo__stack_box[0], s[i].x - m); geo__stack_box[1] = fminf(geo__stack_box[1], s[i].z - m); geo__stack_box[2] = fmaxf(geo__stack_box[2], s[i].x + m); geo__stack_box[3] = fmaxf(geo__stack_box[3], s[i].z + m); } }
static float geo__stacks(float x, float z, float h) {
    for (int i = 0; i < geo__stack_n; i++) {
        const GeoStack *q = &geo__stack[i]; const float dx = x - q->x, dz = z - q->z; if (dx * dx + dz * dz > (q->rx + 8.0f) * (q->rx + 8.0f)) continue;
        const float a = (dx * q->c + dz * q->s) / q->rx, b = (-dx * q->s + dz * q->c) / q->rz, d = (sqrtf(a * a + b * b) - 1.0f) * q->rz + 2.4f * (geo__vnoise(x * 0.35f, z * 0.35f) - 0.5f) + 2.0f * (geo__vnoise(x * 0.13f + 9.0f, z * 0.13f) - 0.5f);
        const float y = q->top + 1.6f * (geo__vnoise(x * 0.2f, z * 0.2f) - 0.5f) - 0.10f * q->top * fmaxf(d / q->rz + 1.0f, 0.0f), k = geo__sm(3.6f, -0.4f, d); h += (y - h) * k; h = fmaxf(h, h + (-3.2f - h) * geo__sm(7.0f, 2.0f, d) * (h < -3.2f ? 1.0f : 0.0f));
    }
    return h;
}
static float geo__coast_w(float x, float z) {      // metres from the line where the land begins to go down (the land's side: above 0)
    const float ax = fabsf(x) / 1024.0f, az = fabsf(z) / 1024.0f, m = 1024.0f * cbrtf(ax * ax * ax + az * az * az), c = GEO_WORLD * 0.5f - 24.0f - 430.0f * geo__vnoise(x * 0.0022f + 40.0f, z * 0.0022f - 15.0f) - 90.0f * geo__vnoise(x * 0.0095f + 7.0f, z * 0.0095f) - 26.0f * geo__vnoise(x * 0.031f, z * 0.031f + 60.0f);
    return c - m;
}
static float geo__coast(float x, float z, float deep) {
    if (fmaxf(fabsf(x), fabsf(z)) < 1070.0f) return 1.0f;              // (the coast lies nowhere nearer: its corner is at 0.8 of the least distance below)
    const float w = geo__coast_w(x, z);
    return deep > 0.0f ? geo__sm(-190.0f, -5.0f, w) : geo__sm(0.0f, 120.0f, w);
}
float geo_coast(float x, float z) { return geo__hm_n ? 1.0f : geo__coast(x, z, 0.0f); }
// the volcano: as steep at its top as ash and cinders lie, flatter below, with gullies; at its top a bowl
static float geo__vol[6];
const float *geo_volcano(void) { return geo__vol; }
static float geo__cone(float t) { const float q = 1.0f - t; return q <= 0.0f ? 0.0f : 0.80f * q * q + 0.20f * q; }
void geo_set_volcano(const float v[4]) {
    memset(geo__vol, 0, sizeof geo__vol); if (!v || v[3] <= 0.0f || v[2] < 60.0f) return;
    float foot = 0.0f; for (int i = 0; i < 24; i++) { const float a = 0.261799f * (float)i, h = geo__base_height(v[0] + 0.8f * v[2] * cosf(a), v[1] + 0.8f * v[2] * sinf(a)); foot += fminf(fmaxf(h, 0.0f), 30.0f) / 24.0f; }
    memcpy(geo__vol, v, 16); geo__vol[5] = fminf(fmaxf(0.11f * v[2], 14.0f), 42.0f); geo__vol[4] = 0.4f * foot + v[3] * geo__cone(geo__vol[5] / v[2]) - 0.55f * geo__vol[5];
}
static float geo__volcano(float x, float z, float h) {
    const float dx = x - geo__vol[0], dz = z - geo__vol[1], R = geo__vol[2], d2 = dx * dx + dz * dz; if (d2 >= R * R) return h;
    const float d = sqrtf(d2), rc = geo__vol[5], t = d / R, ux = dx / (d + 1e-3f), uz = dz / (d + 1e-3f), g = geo__vnoise(ux * 7.0f + 20.0f, uz * 7.0f + d * 0.004f) + 0.5f * geo__vnoise(ux * 17.0f + 40.0f, uz * 17.0f + d * 0.008f) - 0.75f;
    float y = 0.4f * (geo__vol[4] + 0.55f * rc - geo__vol[3] * geo__cone(rc / R)) / 0.4f + geo__vol[3] * geo__cone(t) + geo__vol[3] * 0.16f * g * geo__sm(rc / R, 0.35f, t) * (1.0f - t) + 3.0f * (geo__vnoise(x * 0.05f, z * 0.05f) - 0.5f) * geo__sm(1.0f, 0.6f, t);
    if (d < rc * 1.25f) { const float lip = geo__vol[4] + 0.55f * rc + rc * 0.22f * (geo__vnoise(ux * 2.5f + 9.0f, uz * 2.5f + 3.0f) - 0.5f), k = d / rc, in = lip - rc * 0.75f * (1.0f - k * k * k); y = k < 1.0f ? in : lip + (y - lip) * geo__sm(1.0f, 1.25f, k); }
    const float w = geo__sm(1.0f, 0.62f, t), low = h * (1.0f - w); return geo__smin(-geo__smin(-(low + (y - low) * geo__sm(1.0f, 0.75f, t)), -low, 4.0f), 1e6f, 1.0f);
}
float geo_burnt(float x, float z) {
    float k = 0.0f;
    if (geo__vol[3] > 0.0f) { const float dx = x - geo__vol[0], dz = z - geo__vol[1], d = sqrtf(dx * dx + dz * dz) / geo__vol[2]; if (d < 1.0f) k = geo__sm(0.92f, 0.74f, d + 0.16f * (geo__vnoise(x * 0.02f, z * 0.02f) - 0.5f)); }
    for (int i = 0; i < geo__pond_n && k < 1.0f; i++) if (geo__pond[i].kind == GEO_POND_HOT) { const float dx = x - geo__pond[i].x, dz = z - geo__pond[i].z, d = sqrtf(dx * dx + dz * dz) - geo__pond[i].r; k = fmaxf(k, geo__sm(1.4f * geo__pond[i].r + 6.0f, 0.9f * geo__pond[i].r + 2.0f, d)); }
    return k;
}
static float geo__base_height0(float x, float z);
static GeoCut geo__cut[2]; static int geo__cut_n; const GeoCut *geo_cut_get(int i) { return &geo__cut[i]; } void geo_cut_clear(void) { geo__cut_n = 0; } void geo_cut_add(const GeoCut *g) { if (geo__cut_n < 2) geo__cut[geo__cut_n++] = *g; }
float geo_cut_mid(const GeoCut *g, float u) { return g->amp * geo__sm(0.0f, 0.2f * g->len, u) * (sinf(u * 0.062f + 1.0f) + 0.35f * sinf(u * 0.17f)); }
static float geo__cuts(float x, float z, float h) {
    for (int i = 0; i < geo__cut_n; i++) { const GeoCut *g = &geo__cut[i]; const float dx = x - g->x, dz = z - g->z, u = dx * g->c + dz * g->s, v = -dx * g->s + dz * g->c; if (u < -14.0f || u > g->len + 22.0f || fabsf(v) > g->amp * 1.4f + 30.0f) continue;
        const float t = u / g->len, fl = g->y0 + (g->y1 - g->y0) * fmaxf(t, 0.0f), n = geo__vnoise(x * 0.11f + 5.0f, z * 0.11f), e = fabsf(v - geo_cut_mid(g, u)) - g->w * (0.85f + 0.9f * geo__vnoise(u * 0.07f, 3.0f)) - 6.0f * geo__sm(12.0f, -10.0f, u), d = fmaxf(e, u - g->len) + 2.2f * (n - 0.5f); if (d < 0.0f) { if (h > fl) h = fl + 0.7f * n; continue; }
        const float wall = fl + 0.7f * n + (d < 7.0f ? 5.6f * d : 39.2f + 9.0f * (d - 7.0f)); if (wall < h) h = geo__smin(wall, h, 1.6f); }      // (walls some 80 degrees steep, with ledges where the noise has them)
    return h;
}
static float geo__base_height(float x, float z) { float h = geo__base_height0(x, z); if (geo__vol[3] > 0.0f) h = geo__volcano(x, z, h); return geo__cut_n ? geo__cuts(x, z, h) : h; }
// the beds of the rock: what is hard stands out as a wall and what is soft lies back as a step, in thick beds and thinner ones between them. By height alone, so it shows only where the land is steep; not on low ground
// The land is chosen without them: the courses of rivers and roads, and the places people have built at, look at its big shapes (geo_beds(false)); then they come in, everywhere but at the quiet places: over caves, whose
// roofs and mouths were cut to the smooth hill, and where something stands that was set on it
static struct { bool on; int n; float at[320][3]; uint8_t near[64][64]; } geo__bed;
void geo_beds(bool on) { geo__bed.on = on; }
void geo_beds_clear(void) { memset(&geo__bed, 0, sizeof geo__bed); }
void geo_beds_quiet(float x, float z, float r) {
    if (geo__bed.n >= 320) return; float *q = geo__bed.at[geo__bed.n++]; q[0] = x; q[1] = z; q[2] = r; const float c = GEO_WORLD / 64.0f, R = r + 26.0f;
    for (int k = (int)floorf((z - R) / c) + 32; k <= (int)floorf((z + R) / c) + 32; k++) for (int i = (int)floorf((x - R) / c) + 32; i <= (int)floorf((x + R) / c) + 32; i++) if (i >= 0 && k >= 0 && i < 64 && k < 64) geo__bed.near[k][i] = 1;
}
static float geo__bed_loud(float x, float z) {
    const int i = (int)floorf(x * 64.0f / GEO_WORLD) + 32, k = (int)floorf(z * 64.0f / GEO_WORLD) + 32; if (i < 0 || k < 0 || i > 63 || k > 63 || !geo__bed.near[k][i]) return 1.0f;
    float w = 1.0f; for (int q = 0; q < geo__bed.n; q++) { const float *p = geo__bed.at[q], dx = x - p[0], dz = z - p[1], R = p[2] + 26.0f, d2 = dx * dx + dz * dz; if (d2 < R * R) w = fminf(w, geo__sm(p[2], R, sqrtf(d2))); }
    return w;
}
static float geo__beds(float x, float z, float h) {
    if (!geo__bed.on || h < 15.0f) return h;
    const float k = geo__sm(15.0f, 34.0f, h) * (0.55f + 0.45f * geo__sm(0.30f, 0.62f, geo__vnoise(x * 0.0085f + 50.0f, z * 0.0085f))); if (k <= 0.0f) return h;
    const float q = h + 24.0f * geo__vnoise(x * 0.0062f + 8.0f, z * 0.0062f + 90.0f) + 2.2f * geo__vnoise(x * 0.045f, z * 0.045f + 33.0f), a = 6.2831853f * q / 11.5f, b = 6.2831853f * q / 4.7f + 1.7f;
    return h - k * geo__bed_loud(x, z) * (1.65f * sinf(a + 0.55f * sinf(a)) + 0.42f * sinf(b) * geo__sm(0.35f, 0.65f, geo__vnoise(x * 0.021f, z * 0.021f + 12.0f)));
}
// downs: old soft hills, their folds smoothed by grass and sheep. Broad swells, and long rounded ridges that run down between them; nowhere too steep for turf
static float geo__down[6];
void geo_set_downs(const float d[6]) { if (d) memcpy(geo__down, d, sizeof geo__down); else memset(geo__down, 0, sizeof geo__down); }
const float *geo_downs(void) { return geo__down; }
float geo_downs_at(float x, float z) {
    const float *d = geo__down; if (d[5] < 0.5f) return 0.0f; const float dx = x - d[0], dz = z - d[1], q = dx * dx + dz * dz; if (q > 2.6f * d[2] * d[2]) return 0.0f;
    return geo__sm(1.45f, 0.80f, sqrtf(q) / d[2] + 0.30f * (geo__vnoise(x * 0.009f + 41.0f, z * 0.009f) - 0.5f));
}
static float geo__down_y(float x, float z) {
    const float *d = geo__down, wx = x + 34.0f * (geo__vnoise(x * 0.010f, z * 0.010f + 61.0f) - 0.5f), wz = z + 34.0f * (geo__vnoise(x * 0.010f + 23.0f, z * 0.010f) - 0.5f), a = geo__vnoise(wx * 0.0068f + 7.0f, wz * 0.0068f + 3.0f), b = geo__vnoise(wx * 0.0125f + wz * 0.006f + 9.0f, wz * 0.0125f - wx * 0.006f), e = 2.0f * b - 1.0f;
    return d[3] + d[4] * (1.55f * (a - 0.40f) + 0.60f * (1.0f - sqrtf(e * e + 0.030f)) * (0.35f + a));
}
// erg: a sea of sand, as in the Namib. Long dunes lie across the wind: a gentle side that the wind sweeps up, a crest as sharp as a knife, and a lee side as steep as sand can lie (33 degrees); their crests wander, rise
// and fall. Lower ones ride on their backs. In one of the valleys between them a pan of white clay, where a river once ended (d: middle xz, radius, height of the valleys, 1 when there is one; the pan: xz, radius, its height)
static float geo__erg[5], geo__pan[4], geo__oasis[2][5];
float geo_oasis_at(int i, float x, float z) { const float *o = geo__oasis[i], dx = x - o[0], dz = z - o[1], a = 0.940f * dx + 0.342f * dz, b = (-0.342f * dx + 0.940f * dz) * (i ? o[4] : 1.0f); return sqrtf(a * a + b * b); }
#define ERG_W 108.0f
// red sandstone that comes up through the sand, as in the Wadi Rum: long backs in steps, as its beds lie, each tread full of sand. x, z, half its length and width, its height, cos and sin of its turn
#define ERG_ROCKS 11
static struct { float x, z, a, b, h, c, s; } geo__tor[ERG_ROCKS]; static int geo__ntor;
static float geo__erg_rock(float x, float z) {      // how high it stands over the valleys' floor; far below 0: none
    float best = -9.0f; for (int i = 0; i < geo__ntor; i++) {
        const float dx = x - geo__tor[i].x, dz = z - geo__tor[i].z, far_ = geo__tor[i].a * 1.5f; if (dx * dx + dz * dz > far_ * far_) continue;
        const float u = (dx * geo__tor[i].c + dz * geo__tor[i].s) / geo__tor[i].a, v = (-dx * geo__tor[i].s + dz * geo__tor[i].c) / geo__tor[i].b, d = sqrtf(u * u + v * v) + 0.62f * (geo__vnoise(x * 0.047f + 13.0f * (float)i, z * 0.047f) - 0.5f) + 0.26f * (geo__vnoise(x * 0.15f, z * 0.15f + 7.0f) - 0.5f);
        const float raw = geo__tor[i].h * geo__sm(1.10f, 0.30f, d) - 1.2f + 0.035f * dx, n = raw / 2.7f + 0.55f * geo__vnoise(x * 0.05f, z * 0.05f + 30.0f), f = n - floorf(n); best = fmaxf(best, d > 1.25f ? -9.0f : (floorf(n) + 0.16f * f + 0.84f * geo__sm(0.56f, 0.86f, f)) * 2.7f - 0.7f);
    }
    return best;
}
static void geo__erg_at(float x, float z, float *a, float *b) { const float dx = x - geo__erg[0], dz = z - geo__erg[1]; *a = 0.940f * dx + 0.342f * dz; *b = -0.342f * dx + 0.940f * dz; }
float geo_erg_at(float x, float z) {
    const float *d = geo__erg; if (d[4] < 0.5f) return 0.0f; const float dx = x - d[0], dz = z - d[1], q = dx * dx + dz * dz; if (q > 2.6f * d[2] * d[2]) return 0.0f;
    return geo__sm(1.45f, 0.95f, sqrtf(q) / d[2] + 0.30f * (geo__vnoise(x * 0.009f + 11.0f, z * 0.009f + 5.0f) - 0.5f));
}
// up: how far up its dune a place is (0 the valley .. 1 the crest), less than 0 on the lee side
static float geo__erg_y(float x, float z, float *up) {
    const float *d = geo__erg; float a, b; geo__erg_at(x, z, &a, &b);
    const float way = a + 52.0f * (geo__vnoise(b * 0.0105f + 5.0f, a * 0.0021f + 9.0f) - 0.5f) + 15.0f * (geo__vnoise(b * 0.034f + 40.0f, a * 0.004f) - 0.5f), u = way / ERG_W, i = floorf(u), f = u - i, S = 0.66f;
    const float high = 26.0f * (0.52f + 0.48f * geo__vnoise(b * 0.0082f + 17.3f * i, 3.7f * i + 60.0f)) * (0.86f + 0.14f * geo__vnoise(b * 0.031f, 9.1f * i)); float p, back;
    if (f < S) { const float t = f / S; p = 0.50f * t + 0.50f * t * t * (3.0f - 2.0f * t); p = p * p * 0.35f + p * 0.65f; back = geo__sm(0.06f, 0.30f, t) * geo__sm(1.0f, 0.86f, t); if (up) *up = t; } else { const float t = (1.0f - f) / (1.0f - S); p = (sqrtf(t * t + 0.012f) - 0.1095f) / 0.8965f; back = 0.0f; if (up) *up = -t; }
    const float w = (0.80f * a + 0.60f * b + 15.0f * geo__vnoise(a * 0.017f + 7.0f, b * 0.017f)) / 25.0f, g = w - floorf(w), r = g < 0.70f ? g / 0.70f : (1.0f - g) / 0.30f;
    return d[3] + high * p + 2.0f * r * back * geo__sm(0.32f, 0.68f, geo__vnoise(a * 0.013f + 30.0f, b * 0.013f)) + 1.6f * (geo__vnoise(x * 0.021f, z * 0.021f + 77.0f) - 0.5f) * (1.0f - 0.8f * p);
}
float geo_erg_up(float x, float z) { float up = 0.0f; if (geo__erg[4] > 0.5f) geo__erg_y(x, z, &up); return up; }
void geo_set_erg(const float d[5]) {
    memset(geo__erg, 0, sizeof geo__erg); memset(geo__pan, 0, sizeof geo__pan); memset(geo__oasis, 0, sizeof geo__oasis); geo__ntor = 0; if (!d) return; memcpy(geo__erg, d, sizeof geo__erg); float best = 1e9f, bx = d[0], bz = d[1];
    for (int k = -12; k <= 12; k++) for (int i = -12; i <= 12; i++) {      // the pan: where the valley is widest
        const float x = d[0] + 0.045f * d[2] * (float)i, z = d[1] + 0.045f * d[2] * (float)k; float s = 0.03f * hypotf((float)i, (float)k); for (int q = 0; q < 16; q++) { const float an = 0.3927f * (float)q, r = q & 1 ? 20.0f : 42.0f; s += geo__erg_y(x + r * cosf(an), z + r * sinf(an), NULL) / 16.0f; }
        if (s < best) { best = s; bx = x; bz = z; } }
    geo__pan[0] = bx; geo__pan[1] = bz; geo__pan[2] = 30.0f; geo__pan[3] = d[3] + 0.6f; geo__ntor = 0; best = 1e9f;
    for (int k = -14; k <= 14; k++) for (int i = -14; i <= 14; i++) {      // the oasis: in another valley, deep in the sand: well away from the pan, and with a dune between it and the sea
        const float x = d[0] + 0.06f * d[2] * (float)i, z = d[1] + 0.06f * d[2] * (float)k; if (i * i + k * k > 196 || geo__coast_w(x, z) < 290.0f || geo_erg_at(x, z) < 0.99f || hypotf(x - bx, z - bz) < 105.0f) continue; float s = 0.015f * hypotf((float)i, (float)k); for (int q = 0; q < 16; q++) { const float an = 0.3927f * (float)q, r = q & 1 ? 9.0f : 20.0f; s += geo__erg_y(x + r * cosf(an), z + r * sinf(an), NULL) / 16.0f; }
        if (s < best) { best = s; geo__oasis[0][0] = x; geo__oasis[0][1] = z; geo__oasis[0][2] = 8.5f; geo__oasis[0][3] = d[3] + 0.9f; geo__oasis[0][4] = 1.0f; } }
    best = 1e9f; for (int k = -30; k <= 30; k++) for (int i = -30; i <= 30; i++) {      // and a long one, where a valley stays wide for seventy metres
        const float x = d[0] + 0.033f * d[2] * (float)i, z = d[1] + 0.033f * d[2] * (float)k, L = 43.0f; if (geo__coast_w(x, z) < 245.0f || hypotf(x - bx, z - bz) < 98.0f || hypotf(x - geo__oasis[0][0], z - geo__oasis[0][1]) < 84.0f) continue; float s = 0.0f; bool in = true;
        for (int q = -4; q <= 4 && in; q++) for (int w = -1; w <= 1; w++) { const float b = 11.5f * (float)q, a = 13.0f * (float)w, X = x - 0.342f * b + 0.940f * a, Z = z + 0.940f * b + 0.342f * a; if (geo_erg_at(X, Z) < 0.96f || geo__coast_w(X, Z) < 200.0f) { in = false; break; } s += geo__erg_y(X, Z, NULL) / 27.0f; }
        if (in && s < best) { best = s; geo__oasis[1][0] = x; geo__oasis[1][1] = z; geo__oasis[1][2] = L; geo__oasis[1][3] = d[3] + 0.9f; geo__oasis[1][4] = 0.30f; } }
    for (int i = 0; i < 60 && geo__ntor < ERG_ROCKS; i++) {
        const float q = geo__vnoise((float)i * 7.3f + 0.5f, 3.5f), e = geo__vnoise((float)i * 5.1f + 0.5f, 9.5f), t = geo__vnoise((float)i * 3.7f + 0.5f, 21.5f); const bool great = geo__ntor == 0; const float an = great ? 3.35f + 0.05f * (float)i : 2.39996f * (float)i, r = great ? 0.86f * d[2] : d[2] * (0.25f + 0.95f * sqrtf((float)(i % 23) / 23.0f)), x = d[0] + r * cosf(an), z = d[1] + r * sinf(an), A = great ? 66.0f : 20.0f + 30.0f * q, B = great ? 38.0f : 9.0f + 13.0f * e;
        if (geo__coast(x, z, 0.0f) < 1.0f || geo_erg_at(x, z) < 0.5f || hypotf(x - bx, z - bz) < 52.0f + 0.8f * A || hypotf(x - geo__oasis[0][0], z - geo__oasis[0][1]) < 34.0f + 0.8f * A || (geo__oasis[1][2] > 0.0f && geo_oasis_at(1, x, z) < 30.0f + 0.6f * A)) continue; bool near_ = false; for (int k = 0; k < geo__ntor; k++) near_ |= hypotf(x - geo__tor[k].x, z - geo__tor[k].z) < 0.8f * (A + geo__tor[k].a); if (near_) continue;
        if (!great && 7.0f + 12.0f * e < geo__erg_y(x, z, NULL) - d[3] + 6.5f) continue;      // (on the crest of a dune only a tip of it would look out)
        const float yaw = great ? 1.1f : 0.5f + 1.6f * t; geo__tor[geo__ntor].x = x; geo__tor[geo__ntor].z = z; geo__tor[geo__ntor].a = A; geo__tor[geo__ntor].b = B; geo__tor[geo__ntor].h = great ? 36.0f : 7.0f + 12.0f * e; geo__tor[geo__ntor].c = cosf(yaw); geo__tor[geo__ntor++].s = sinf(yaw); }
}
const float *geo_erg(void) { return geo__erg; }
const float *geo_pan(void) { return geo__pan; }
const float *geo_oasis(int i) { return geo__oasis[i]; }
float geo_erg_stone(float x, float z) {     // how far red rock stands out of the sand here (m); the hills round the dunes: 9
    return geo_erg_at(x, z) < 0.93f ? 9.0f : geo__erg_rock(x, z) + geo__erg[3] - geo__erg_y(x, z, NULL);
}
bool geo_erg_tor(int i, float o[3]) { if (i >= geo__ntor) return false; o[0] = geo__tor[i].x; o[1] = geo__tor[i].z; o[2] = geo__tor[i].a; return true; }
float geo_pan_dist(float x, float z) {      // metres past its edge (below 0: on it). Longer than wide, along the valley
    if (geo__pan[2] < 1.0f) return 1e9f; const float dx = x - geo__pan[0], dz = z - geo__pan[1], a = 0.940f * dx + 0.342f * dz, b = (-0.342f * dx + 0.940f * dz) * 0.62f; return sqrtf(a * a + b * b) + 15.0f * (geo__vnoise(x * 0.035f + 3.0f, z * 0.035f) - 0.5f) - geo__pan[2];
}
static float geo__base_height0(float x, float z) {
    float h = geo__noise_height(x, z);
    if (h > 0.0f && geo__relief != 1.0f) h *= geo__relief;              // (a low country: the lakes stay as they are)
    for (int i = 0; i < geo__plain_n; i++) {
        const GeoPlain *p = &geo__plain[i]; const float dx = x - p->x, dz = z - p->z, a = (dx * geo__plain_cs[i][0] + dz * geo__plain_cs[i][1]) / p->rx, b = (-dx * geo__plain_cs[i][1] + dz * geo__plain_cs[i][0]) / p->rz, d2 = a * a + b * b; if (d2 > 2.3f) continue;
        const float d = sqrtf(d2) + 0.34f * (geo__vnoise(x * 0.013f + 11.0f, z * 0.013f) - 0.5f), k = geo__sm(1.30f, 0.62f, d);      // (its edge comes and goes, as a valley floor meets the hills)
        const float y = p->y + p->sx * dx + p->sz * dz + p->roll * (1.5f * (geo__vnoise(x * 0.011f + 70.0f, z * 0.011f) - 0.5f) + 0.5f * (geo__vnoise(x * 0.034f, z * 0.034f + 20.0f) - 0.5f)); h += (y - h) * k;
    }
    const float rain = geo_rain(x, z); if (rain > 0.0f) h += rain * geo__er_at(x, z, 0);
    const float dn = geo_downs_at(x, z); if (dn < 1.0f) h = geo__beds(x, z, h); if (dn > 0.0f) h += (geo__down_y(x, z) - h) * dn;
    const float eg = geo_erg_at(x, z); if (eg > 0.0f) { float y = geo__erg_y(x, z, NULL); const float d_rock = geo__erg_rock(x, z); const float pd = geo_pan_dist(x, z); if (pd < 32.0f) y += (geo__pan[3] - y) * geo__sm(32.0f, 1.0f, pd); for (int q = 0; q < 2; q++) if (geo__oasis[q][2] > 0.0f) { const float o = geo_oasis_at(q, x, z), E = q ? 20.0f : 15.0f; if (o < 31.0f + E) y += (geo__oasis[q][3] + 0.02f * o - y) * geo__sm(31.0f + E, E, o); }
        const float rk = d_rock + geo__erg[3], q = rk - y; if (q > -1.0f) y = q > 1.0f ? rk : y + 0.25f * (q + 1.0f) * (q + 1.0f);      // (rounded where the two meet: the wind lays the sand against the rock)
        h += (y - h) * eg; }
    const float k = geo__coast(x, z, 0.0f); if (k >= 1.0f && (eg <= 0.0f || geo__coast_w(x, z) > 172.0f)) return h;
    const float kc = k, land_ = h;
    h = -14.0f + (h + 14.0f) * k; float ec = 0.0f;
    if (eg > 0.0f) {                                            // the sea of sand ends in the sea: dunes, a wide beach, and shallow water far out, over which long breakers come in
        const float w = geo__coast_w(x, z), bed = w < 25.0f ? -14.0f + 10.4f * geo__sm(-10.0f, 25.0f, w) : w < 85.0f ? -3.6f * (85.0f - w) / 60.0f : fminf(0.065f * (w - 85.0f), 1.3f); ec = geo__sm(0.0f, 0.5f, eg);
        h += (bed + (fmaxf(land_, 1.3f) - bed) * geo__sm(102.0f, 172.0f, w) - h) * ec;
    }
    h -= 46.0f * (1.0f - geo__coast(x, z, 1.0f));
    if (ec < 0.5f && kc > 0.02f && h > -1.4f && h < 4.5f) {                  // dunes: the wind has heaped the sand behind the beach, in ridges with blown-out hollows between them
        const float a = geo__vnoise(x * 0.055f + 31.0f, z * 0.055f), b = geo__vnoise(x * 0.13f, z * 0.13f + 17.0f), r = 1.0f - fabsf(2.0f * (0.7f * a + 0.3f * b) - 1.0f); h += 2.1f * r * r * geo__sm(-1.2f, 0.3f, h) * geo__sm(4.5f, 1.6f, h);
    }
    return x > geo__stack_box[0] && z > geo__stack_box[1] && x < geo__stack_box[2] && z < geo__stack_box[3] ? geo__stacks(x, z, h) : h;      // (a shelf first, then the deep sea)
}
static float geo__noise_height(float x, float z) {
    x += geo__ox; z += geo__oz;
    float h = 0.0f, amp = 1.0f, freq = 1.0f / 220.0f, sx = 0.0f, sz = 0.0f, norm = 0.0f, px = x, pz = z;
    for (int o = 0; o < 7; o++) {
        float d[2], n = geo__dnoise(px * freq + 17.0f * (float)o, pz * freq - 31.0f * (float)o, d);
        if (o) { sx += d[0] * amp; sz += d[1] * amp; }
        float w = o < 2 ? 1.0f : 1.0f / (1.0f + 1.1f * (sx * sx + sz * sz));
        if (o > 4) w *= o == 5 ? 0.75f : 0.20f;           // (6 and 3 m across: on a grid of 2 m they are teeth along every ridge. The near ground has shapes of its own that small)
        h += amp * (0.5f + (n - 0.5f) * w);
        norm += amp;
        amp *= 0.5f;
        freq *= 2.03f;
        float r = px * 0.921f - pz * 0.389f;              // (each size turned a little: no grid shows)
        pz = px * 0.389f + pz * 0.921f; px = r;
    }
    h /= norm;                                          // 0..1, mostly near 0.5
    h = (h - 0.35f) * 1.8f;
    if (h < 0.0f) h *= 0.35f;                           // flatter valleys
    h *= 140.0f;
    float up = (h - 16.0f) / 55.0f;
    up = up < 0.0f ? 0.0f : up > 1.0f ? 1.0f : up;
    up = up * up * (3.0f - 2.0f * up);
    if (up > 0.0f) {                                    // the crests
        float d[2], a = 1.0f, f = 1.0f / 95.0f, c = 0.0f, prev = 1.0f, wx = x + 22.0f * geo__vnoise(x * 0.013f + 5.0f, z * 0.013f), wz = z + 22.0f * geo__vnoise(x * 0.013f, z * 0.013f + 9.0f);
        for (int o = 0; o < 5; o++) {
            float n = geo__dnoise(wx * f + 71.0f * (float)o, wz * f + 13.0f * (float)o, d), e = 2.0f * n - 1.0f, r_ = 0.030f * (float)(1 << o), k = 1.0f - (sqrtf(e * e + r_ * r_) - r_);      // (its edge as round as a grid of 2 m can draw it)
            k *= k * prev;
            c += a * k;
            prev = 0.35f + 0.65f * k;
            a *= o == 3 ? 0.12f : 0.48f; f *= 2.1f;
        }
        h += up * (c * 34.0f - 11.0f);
    }
    return h;
}

// cells x cells quads over size x size meters: (cells+1)^2 vertices, 6 * cells^2 indices. The vectors are the caller's to
// vec_free. Triangles are counter-clockwise seen from above (+y).
void geo_gen_terrain(GeoVertex **vv, uint32_t **ii, int cells, float size) {
    int n = cells + 1;
    float step = size / (float)cells, e = step * 0.5f;
    GeoVertex *v = NULL;
    uint32_t *idx = NULL;
    vec_resize(v, n * n);
    vec_resize(idx, cells * cells * 6);
    for (int j = 0; j < n; j++) {
        for (int i = 0; i < n; i++) {
            float x = -size * 0.5f + (float)i * step, z = -size * 0.5f + (float)j * step;
            float y = geo_terrain_height(x, z);
            float dx = (geo_terrain_height(x + e, z) - geo_terrain_height(x - e, z)) / (2.0f * e);
            float dz = (geo_terrain_height(x, z + e) - geo_terrain_height(x, z - e)) / (2.0f * e);
            float nn[3] = { -dx, 1.0f, -dz }, l = sqrtf(nn[0] * nn[0] + 1.0f + nn[2] * nn[2]);
            nn[0] /= l; nn[1] /= l; nn[2] /= l;
            float tt[4] = { 1.0f, dx, 0.0f, 1.0f }, tl = sqrtf(1.0f + dx * dx);
            tt[0] /= tl; tt[1] /= tl;
            float p[3] = { x, y, z }, uv[2] = { (float)i * 16.0f / (float)cells, (float)j * 16.0f / (float)cells };
            geo_vertex_pack(&v[j * n + i], p, nn, tt, uv);
        }
    }
    uint32_t *o = idx;
    for (int j = 0; j < cells; j++) {
        for (int i = 0; i < cells; i++) {
            uint32_t a = (uint32_t)(j * n + i), b = a + 1, c = a + (uint32_t)n, d = c + 1;
            *o++ = a; *o++ = c; *o++ = b;
            *o++ = b; *o++ = c; *o++ = d;
        }
    }
    *vv = v;
    *ii = idx;
}

// the whole heightfield as the texture the vertex stage samples: texel (i, j) is centered at world (-W/2 + (i+.5) W/n, ...)
void geo_terrain_bake_rows(uint16_t *out, int j0, int j1) {       // rows j0 .. j1-1 (independent of the others: a thread each)
    const int n = GEO_HM;
    const float t = GEO_WORLD / (float)n;
    for (int j = j0; j < j1; j++)
        for (int i = 0; i < n; i++) {
            float h = geo_terrain_height(-GEO_WORLD * 0.5f + ((float)i + 0.5f) * t, -GEO_WORLD * 0.5f + ((float)j + 0.5f) * t);
            float q = (h - GEO_HMIN) / GEO_HRANGE;
            q = q < 0.0f ? 0.0f : q > 1.0f ? 1.0f : q;
            out[j * n + i] = (uint16_t)(q * 65535.0f + 0.5f);
        }
}

// the whole world as the coarse height texture (GEO_HM^2 texels over geo_terrain_world() meters): each texel the mean of the file's block under it
void geo_terrain_coarse(uint16_t *out) {
    const int n = geo__hm_n, s = n > GEO_HM ? n / GEO_HM : 1;
    for (int j = 0; j < GEO_HM; j++)
        for (int i = 0; i < GEO_HM; i++) {
            if (!n) { out[j * GEO_HM + i] = 0; continue; }
            unsigned sum = 0;
            for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) sum += geo__hm[(j * s + y) * n + i * s + x];
            out[j * GEO_HM + i] = (uint16_t)(sum / (unsigned)(s * s));
        }
}

// a tile of the window: window texel t is the file's texel t + n/2 - 1024 (the edge texel repeats outside the file)
void geo_terrain_tile(int t0x, int t0z, uint16_t *out) {
    const int n = geo__hm_n, off = n / 2 - GEO_HM / 2;
    for (int j = 0; j < GEO_TILE; j++) {
        int sz = t0z + j + off;
        sz = sz < 0 ? 0 : sz >= n ? n - 1 : sz;
        for (int i = 0; i < GEO_TILE; i++) {
            int sx = t0x + i + off;
            sx = sx < 0 ? 0 : sx >= n ? n - 1 : sx;
            out[j * GEO_TILE + i] = n ? geo__hm[sz * n + sx] : 0;
        }
    }
}

void geo_terrain_bake(uint16_t *out) { geo_terrain_bake_rows(out, 0, GEO_HM); }

// one chunk's grid, in grid units: x, z in 0..cells, and y = 1 on the skirt (a ring one cell wide that the vertex stage drops
// below the surface, hiding the cracks between chunks of different sizes). (cells+3)^2 vertices; the vectors are the caller's.
void geo_gen_chunk(GeoVertex **vv, uint32_t **ii, int cells) {
    int n = cells + 3;
    GeoVertex *v = NULL;
    uint32_t *idx = NULL;
    vec_resize(v, n * n);
    vec_resize(idx, (n - 1) * (n - 1) * 6);
    memset(v, 0, sizeof *v * (size_t)(n * n));
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            int ci = i - 1 < 0 ? 0 : i - 1 > cells ? cells : i - 1, cj = j - 1 < 0 ? 0 : j - 1 > cells ? cells : j - 1;
            GeoVertex *o = &v[j * n + i];
            o->p[0] = (float)ci;
            o->p[1] = (i == 0 || j == 0 || i == n - 1 || j == n - 1) ? 1.0f : 0.0f;
            o->p[2] = (float)cj;
        }
    uint32_t *o = idx;
    for (int skirt = 0; skirt < 2; skirt++)                     // (the skirts last: they hang under the ground, and were lit all the way down before the ground came over them)
    for (int j = 0; j < n - 1; j++)
        for (int i = 0; i < n - 1; i++) {
            if ((i == 0 || j == 0 || i == n - 2 || j == n - 2) != (skirt == 1)) continue;
            uint32_t a = (uint32_t)(j * n + i), b = a + 1, c = a + (uint32_t)n, d = c + 1;
            *o++ = a; *o++ = c; *o++ = b;
            *o++ = b; *o++ = c; *o++ = d;
        }
    *vv = v;
    *ii = idx;
}

// the visible chunks: a quadtree over the world, split where the camera is near (dist < size * k), dropped where the view
// frustum (vp, column-major, may be NULL) does not reach. k ~ 1.5 .. 3.2: bigger is finer.
static int geo__outside(const float *m, float x0, float z0, float s) {
    float lo[3] = { x0, GEO_HMIN, z0 }, hi[3] = { x0 + s, GEO_HMIN + GEO_HRANGE, z0 + s };
    for (int pl = 0; pl < 6; pl++) {
        float a, b, c, d;                                   // the plane as rows of the matrix (clip = m * p): row3 +- row0/1/2
        int r = pl >> 1;
        float sg = (pl & 1) ? -1.0f : 1.0f;
        a = m[3] + sg * m[r];
        b = m[7] + sg * m[4 + r];
        c = m[11] + sg * m[8 + r];
        d = m[15] + sg * m[12 + r];
        if (pl == 4) { a = m[2]; b = m[6]; c = m[10]; d = m[14]; }              // near: z >= 0 (depth 0..1)
        float px = a >= 0 ? hi[0] : lo[0], py = b >= 0 ? hi[1] : lo[1], pz = c >= 0 ? hi[2] : lo[2];
        if (a * px + b * py + c * pz + d < 0.0f) return 1;
    }
    return 0;
}

// terrain occlusion: a max pyramid of the heights (16 m cells at the finest, then 2 x 2 up), built once from the 2 m texels. A quadtree node is dropped when the rays from the
// camera to nine points over it, at the node's highest height, all pass below the ground somewhere on the way (by a margin). No readback and no frame of latency, and it
// only ever errs toward drawing: the rays that can miss a blocker are the ones that leave the node drawn.
#define GEO_OCC_LEVELS 9
static uint16_t *geo__occ[GEO_OCC_LEVELS];
static int geo__occ_n[GEO_OCC_LEVELS];                  // cells per side of each level
static float geo__occ_cell0, geo__occ_origin;           // meters per cell of level 0, and the world's corner
static int geo__occ_on = 1, geo__occ_culled;
static uint16_t *geo__occ_copy;                         // the heights again when the world is the noise (geo_terrain_height would run 6 octaves a sample)
static const uint16_t *geo__occ_src;
static int geo__occ_srcn;
static float geo__occ_height(float x, float z) {        // bilinear, as geo__hm_height
    const int n = geo__occ_srcn;
    float fx = (x / geo__world + 0.5f) * (float)n - 0.5f, fz = (z / geo__world + 0.5f) * (float)n - 0.5f, mx = (float)(n - 1);
    fx = fx < 0.0f ? 0.0f : fx > mx ? mx : fx;
    fz = fz < 0.0f ? 0.0f : fz > mx ? mx : fz;
    int ix = (int)fx, iz = (int)fz, jx = ix + 1 < n ? ix + 1 : ix, jz = iz + 1 < n ? iz + 1 : iz;
    float tx = fx - (float)ix, tz = fz - (float)iz;
    float a = (float)geo__occ_src[iz * n + ix], b = (float)geo__occ_src[iz * n + jx], c = (float)geo__occ_src[jz * n + ix], d = (float)geo__occ_src[jz * n + jx];
    float q = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
    return GEO_HMIN + q / 65535.0f * GEO_HRANGE;
}
float geo_terrain_seen_height(float x, float z) { return geo__occ_src ? geo__occ_height(x, z) : -1e6f; }
void geo_terrain_set_occlusion(int on) { geo__occ_on = on; }
int geo_terrain_occluded_count(void) { return geo__occ_culled; }

void geo_terrain_occluder(const uint16_t *px, int n) {
    for (int l = 0; l < GEO_OCC_LEVELS; l++) { free(geo__occ[l]); geo__occ[l] = NULL; geo__occ_n[l] = 0; }
    free(geo__occ_copy); geo__occ_copy = NULL; geo__occ_src = NULL;
    if (geo__hm_n) { px = geo__hm; n = geo__hm_n; }
    else if (px && n >= 64) { geo__occ_copy = (uint16_t *)malloc((size_t)n * (size_t)n * 2); if (geo__occ_copy) memcpy(geo__occ_copy, px, (size_t)n * (size_t)n * 2); px = geo__occ_copy; }
    if (!px || n < 64) return;
    geo__occ_src = px; geo__occ_srcn = n;
    const int b = 8;                                    // texels a level-0 cell covers per side
    int m = n / b;
    geo__occ_cell0 = geo__world / (float)m;
    geo__occ_origin = -geo__world * 0.5f;
    geo__occ[0] = (uint16_t *)malloc((size_t)m * (size_t)m * 2);
    if (!geo__occ[0]) return;
    geo__occ_n[0] = m;
    for (int j = 0; j < m; j++)
        for (int i = 0; i < m; i++) {
            uint16_t mx = 0;
            for (int y = 0; y < b; y++) for (int x = 0; x < b; x++) { uint16_t v = px[(size_t)(j * b + y) * (size_t)n + (size_t)(i * b + x)]; mx = v > mx ? v : mx; }
            geo__occ[0][j * m + i] = mx;
        }
    for (int l = 1; l < GEO_OCC_LEVELS && geo__occ_n[l - 1] >= 2; l++) {
        int mm = geo__occ_n[l - 1] / 2;
        geo__occ[l] = (uint16_t *)malloc((size_t)mm * (size_t)mm * 2);
        if (!geo__occ[l]) return;
        geo__occ_n[l] = mm;
        for (int j = 0; j < mm; j++)
            for (int i = 0; i < mm; i++) {
                const uint16_t *s = geo__occ[l - 1] + (2 * j) * geo__occ_n[l - 1] + 2 * i;
                uint16_t a = s[0] > s[1] ? s[0] : s[1], c = s[geo__occ_n[l - 1]] > s[geo__occ_n[l - 1] + 1] ? s[geo__occ_n[l - 1]] : s[geo__occ_n[l - 1] + 1];
                geo__occ[l][j * mm + i] = a > c ? a : c;
            }
    }
}

// a rock that one can look through (the arch in the sea): it hides nothing that is higher than y
void geo_terrain_see_through(float x, float z, float r, float y) {
    if (!geo__occ_copy) return; const int n = geo__occ_srcn; const float c = geo__world / (float)n; const uint16_t q = (uint16_t)fmaxf(fminf((y - GEO_HMIN) / GEO_HRANGE * 65535.0f, 65535.0f), 0.0f);
    for (int j = 0; j < n; j++) { const float dz = ((float)j + 0.5f) * c - geo__world * 0.5f - z; if (fabsf(dz) < r) for (int i = 0; i < n; i++) { const float dx = ((float)i + 0.5f) * c - geo__world * 0.5f - x; uint16_t *t = &geo__occ_copy[(size_t)j * (size_t)n + (size_t)i]; if (dx * dx + dz * dz < r * r && *t > q) *t = q; } }
}

static float geo__occ_hmax(float x0, float z0, float s) {          // the highest ground under the square (and 2 m around it: the bilinear texels)
    int l = 0;
    float cell = geo__occ_cell0;
    while (l + 1 < GEO_OCC_LEVELS && geo__occ_n[l + 1] > 0 && cell < s * 0.5f) { l++; cell *= 2.0f; }
    int n = geo__occ_n[l];
    int i0 = (int)floorf((x0 - 2.0f - geo__occ_origin) / cell), i1 = (int)floorf((x0 + s + 2.0f - geo__occ_origin) / cell);
    int j0 = (int)floorf((z0 - 2.0f - geo__occ_origin) / cell), j1 = (int)floorf((z0 + s + 2.0f - geo__occ_origin) / cell);
    i0 = i0 < 0 ? 0 : i0; j0 = j0 < 0 ? 0 : j0; i1 = i1 >= n ? n - 1 : i1; j1 = j1 >= n ? n - 1 : j1;
    uint16_t mx = 0;
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { uint16_t v = geo__occ[l][j * n + i]; mx = v > mx ? v : mx; }
    return GEO_HMIN + (float)mx / 65535.0f * GEO_HRANGE;
}

static int geo__occluded(const float cam[3], float x0, float z0, float s) {
    if (!geo__occ_on || !geo__occ[0] || geo__occ_height(cam[0], cam[2]) > cam[1] + 0.3f) return 0;      // (from under the ground, out of a cave's mouth, everything can be seen)
    float dx = (x0 + s * 0.5f) - cam[0], dz = (z0 + s * 0.5f) - cam[2];
    if (dx * dx + dz * dz < 9.0f * s * s) return 0;                 // (the near ground is never behind anything)
    float top = geo__occ_hmax(x0, z0, s) + 1.0f;
    for (int pj = 0; pj < 3; pj++)
        for (int pi = 0; pi < 3; pi++) {
            float px = x0 + s * 0.5f * (float)pi, pz = z0 + s * 0.5f * (float)pj;
            float rx = px - cam[0], rz = pz - cam[2], ry = top - cam[1];
            float dist = sqrtf(rx * rx + rz * rz);
            float margin = 3.0f + 0.005f * dist;
            int blocked = 0;
            for (int k = 1; k <= 16 && !blocked; k++) {
                float t = (float)k / 17.0f;
                if (geo__occ_height(cam[0] + rx * t, cam[2] + rz * t) - margin > cam[1] + ry * t) blocked = 1;
            }
            if (!blocked) return 0;                                 // one visible point is enough to draw it
        }
    return 1;
}

static void geo__split(GeoChunk **out, const float cam[3], const float *vp, float k, float x0, float z0, float s) {
    if (vp && geo__outside(vp, x0, z0, s)) return;
    if (geo__occluded(cam, x0, z0, s)) { geo__occ_culled++; return; }
    float cx = cam[0] < x0 ? x0 : cam[0] > x0 + s ? x0 + s : cam[0];
    float cy = cam[1] < GEO_HMIN ? GEO_HMIN : cam[1] > GEO_HMIN + GEO_HRANGE ? GEO_HMIN + GEO_HRANGE : cam[1];
    float cz = cam[2] < z0 ? z0 : cam[2] > z0 + s ? z0 + s : cam[2];
    float dx = cam[0] - cx, dy = cam[1] - cy, dz = cam[2] - cz;
    float dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (s > GEO_LEAF * 1.01f && dist < s * k) {
        float h = s * 0.5f;
        geo__split(out, cam, vp, k, x0, z0, h);
        geo__split(out, cam, vp, k, x0 + h, z0, h);
        geo__split(out, cam, vp, k, x0, z0 + h, h);
        geo__split(out, cam, vp, k, x0 + h, z0 + h, h);
        return;
    }
    // the chunk splits when dist < s*k, and its parent takes over when dist >= 2*s*k: over the last half of that range its odd vertices slide to the parent's grid,
    // so the children (which are at the parent's grid at their far end) and this chunk meet without a jump
    float m = 2.0f * (dist / (s * k) - 1.5f);
    GeoChunk c = { x0, z0, s, m < 0.0f ? 0.0f : m > 1.0f ? 1.0f : m };
    vec_push(*out, c);
}

bool geo_terrain_sorted = true;
void geo_terrain_select(GeoChunk **out, const float cam[3], const float *vp, float k) {
    vec_clear(*out);
    geo__occ_culled = 0;
    geo__split(out, cam, vp, k, -geo__world * 0.5f, -geo__world * 0.5f, geo__world);
    // the nearest first: in the tree's order a hill was lit before the one that hides it, and every chunk's skirt before the ground over it
    GeoChunk *c = *out; float d[2048]; int n = vec_len(c); if (n > 2048 || !geo_terrain_sorted) return;
    for (int i = 0; i < n; i++) { const float dx = fmaxf(fmaxf(c[i].x - cam[0], cam[0] - c[i].x - c[i].size), 0.0f), dz = fmaxf(fmaxf(c[i].z - cam[2], cam[2] - c[i].z - c[i].size), 0.0f); d[i] = dx * dx + dz * dz; }
    for (int i = 1; i < n; i++) { const GeoChunk a = c[i]; const float b = d[i]; int j = i; for (; j > 0 && d[j - 1] > b; j--) { c[j] = c[j - 1]; d[j] = d[j - 1]; } c[j] = a; d[j] = b; }
}
// what the land is made from (in) and what is made of it: every variable of this file that one or the other lives in, for src/keep.c. A new one belongs here too
const char *geo_build(void) { return __DATE__ " " __TIME__; }
static bool geo__grid(int16_t **g, size_t n) { if (!*g && (*g = (int16_t *)malloc(n)) != NULL) memset(*g, 0xff, n); return *g != NULL; }
bool geo_land_each(bool in, void (*f)(void *u, void *p, size_t n), void *u) {
#define V(x) f(u, (void *)&(x), sizeof (x))
    if (in) { V(geo__plain); V(geo__plain_n); V(geo__relief); V(geo__stack); V(geo__stack_n); V(geo__vol); V(geo__down); V(geo__ox); V(geo__oz); V(geo__rain_at); V(geo__rain_n); V(geo__er_n); V(geo__rv_on); return true; }
    const size_t rg = GEO__RV_G * GEO__RV_G * 2, wg = GEO__WAY_G * GEO__WAY_G * 2; bool ok = geo__grid(&geo__rv_grid, rg); for (int k = 0; k < GEO_WAYS; k++) ok = geo__grid(&geo__way_grid[k], wg) && ok;
    if (!ok) return false;
    V(geo__rv); V(geo__rv_n); f(u, geo__rv_grid, rg); V(geo__cave); V(geo__cave_n); V(geo__cave_box); V(geo__vent); V(geo__vent_n); V(geo__pond); V(geo__pond_n); V(geo__cut); V(geo__cut_n); V(geo__bed);
    V(geo__way); V(geo__way_n); for (int k = 0; k < GEO_WAYS; k++) f(u, geo__way_grid[k], wg);
    V(geo__work); V(geo__work_n); V(geo__work_cs); V(geo__work_in);
#undef V
    return true;
}
