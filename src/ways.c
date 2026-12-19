// ways.c: where people and animals have been (part of gpu.c). Looks at the land's shape once at the start (8 m cells of the height map) and works out: how damp each place is (the land that drains through it),
// where a cart road and the trodden trails run (the cheapest way there: round a hill sooner than over it, across a stream only where it must, and along a way that is there already), and where a barn, its walls and fences stand.
// The ways themselves are kept by terrain.c (geo_way_dist); the ground's paint reads the map made here (vt_bake.frag); the things are drawn like plants (flora.c, "wall a", "barn", ..: library/farm).
#define WY 512                          // cells a side
#define WY_C (GEO_WORLD / (float)WY)
static uint8_t *wy_damp;                // geo_damp reads it
typedef struct WyQ { float f; int c; } WyQ;
typedef struct Wy { float *h, *g; int *from; uint8_t *way, *shut; float *soil; int soil_of, hole; WyQ *q; int nq, cap; } Wy;
static void wy_push(Wy *w, float f, int c) { if (w->nq >= w->cap) return; int i = w->nq++; while (i && w->q[(i - 1) / 2].f > f) { w->q[i] = w->q[(i - 1) / 2]; i = (i - 1) / 2; } w->q[i] = (WyQ){ f, c }; }
static WyQ wy_pop(Wy *w) { const WyQ r = w->q[0], e = w->q[--w->nq]; int i = 0; for (;;) { int a = 2 * i + 1; if (a >= w->nq) break; if (a + 1 < w->nq && w->q[a + 1].f < w->q[a].f) a++; if (w->q[a].f >= e.f) break; w->q[i] = w->q[a]; i = a; } w->q[i] = e; return r; }
static float wy_x(int c) { return ((float)(c % WY) + 0.5f) * WY_C - GEO_WORLD * 0.5f; }
static float wy_z(int c) { return ((float)(c / WY) + 0.5f) * WY_C - GEO_WORLD * 0.5f; }
static int wy_at(float x, float z) { int i = (int)((x + GEO_WORLD * 0.5f) / WY_C), k = (int)((z + GEO_WORLD * 0.5f) / WY_C); i = i < 2 ? 2 : i > WY - 3 ? WY - 3 : i; k = k < 2 ? 2 : k > WY - 3 ? WY - 3 : k; return k * WY + i; }
static const int WY_D[16][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }, { 2, 1 }, { 2, -1 }, { -2, 1 }, { -2, -1 }, { 1, 2 }, { 1, -2 }, { -1, 2 }, { -1, -2 } };

// rain runs from every cell to the lowest one beside it, hollows overflow at their lowest edge (the flood from the sea upward gives the order); how much passes through each says how damp it is
static void wy_rain(Wy *w) {
    const int F = WY * WY; int *ord = (int *)SDL_malloc((size_t)F * sizeof(int)), n = 0; float *a = w->g; if (!ord) return;
    memset(w->shut, 0, (size_t)F); w->nq = 0;
    for (int c = 0; c < F; c++) { const int i = c % WY, k = c / WY; a[c] = WY_C * WY_C; if (w->h[c] < -1.9f || !i || !k || i == WY - 1 || k == WY - 1) { wy_push(w, w->h[c], c); w->shut[c] = 1; w->from[c] = c; } }
    while (w->nq) {
        const WyQ q = wy_pop(w); ord[n++] = q.c; const int i = q.c % WY, k = q.c / WY;
        for (int d = 0; d < 8; d++) { const int I = i + WY_D[d][0], K = k + WY_D[d][1], c = K * WY + I; if (I < 0 || K < 0 || I >= WY || K >= WY || w->shut[c]) continue; w->shut[c] = 1; w->from[c] = q.c; wy_push(w, fmaxf(w->h[c], q.f + 1e-4f), c); }
    }
    for (int j = 0; j < n; j++) {
        const int c = ord[j], i = c % WY, k = c / WY; if (w->from[c] == c) continue; float best = 0.0f;
        for (int d = 0; d < 8; d++) { const int I = i + WY_D[d][0], K = k + WY_D[d][1], e = K * WY + I; if (I < 0 || K < 0 || I >= WY || K >= WY) continue; const float s = (w->h[c] - w->h[e]) / (d > 3 ? 1.4142f : 1.0f); if (s > best) { best = s; w->from[c] = e; } }
    }
    SDL_free(ord);
    ord = (int *)SDL_calloc((size_t)F, sizeof(int)); if (!ord) return;      // (the steepest way down may go against the flood's order: count what each cell waits for)
    for (int c = 0; c < F; c++) if (w->from[c] != c) ord[w->from[c]]++;
    int *st = (int *)SDL_malloc((size_t)F * sizeof(int)); n = 0; if (!st) { SDL_free(ord); return; }
    for (int c = 0; c < F; c++) if (!ord[c]) st[n++] = c;
    while (n) { const int c = st[--n], t = w->from[c]; if (t == c) continue; a[t] += a[c]; if (--ord[t] == 0) st[n++] = t; }
    SDL_free(st); SDL_free(ord);
    if (!wy_damp) wy_damp = (uint8_t *)SDL_malloc((size_t)F); uint8_t *t = (uint8_t *)SDL_malloc((size_t)F); if (!wy_damp || !t) { SDL_free(t); return; }
    for (int c = 0; c < F; c++) { const float v = (log2f(a[c]) - 5.5f) / 13.0f; wy_damp[c] = (uint8_t)(255.0f * fminf(fmaxf(v, 0.0f), 1.0f)); }
    for (int q = 0; q < 2; q++) { memcpy(t, wy_damp, (size_t)F); for (int k = 1; k < WY - 1; k++) for (int i = 1; i < WY - 1; i++) { const int c = k * WY + i; wy_damp[c] = (uint8_t)((4 * t[c] + 2 * (t[c - 1] + t[c + 1] + t[c - WY] + t[c + WY]) + t[c - WY - 1] + t[c - WY + 1] + t[c + WY - 1] + t[c + WY + 1]) / 16); } }
    SDL_free(t); geo_set_damp(wy_damp, WY);
}
#define WY_FORT_H 18.2f                 // half the side of a castle's yard, from the middle of one tower to the next
// the cheapest way from a to b; out: its cells, in order. 0: there is none
static int wy_find(Wy *w, int a, int b, int kind, int *out, int room) {
    const int F = WY * WY; const bool road = kind == GEO_ROAD; for (int c = 0; c < F; c++) w->g[c] = 1e18f;
    if (w->soil_of != kind) { w->soil_of = kind; for (int c = 0; c < F; c++) w->soil[c] = -1.0f; }
    memset(w->shut, 0, (size_t)F); w->nq = 0; w->g[a] = 0.0f; w->from[a] = a; wy_push(w, 0.0f, a); const float bx = (float)(b % WY), bz = (float)(b / WY), H = road ? 0.9f : 0.42f; int seen = 0;
    while (w->nq) {
        const int c = wy_pop(w).c, i = c % WY, k = c / WY; if (w->shut[c]) continue; w->shut[c] = 1; if (c == b || ++seen > 120000) break;
        for (int d = 0; d < 16; d++) {
            const int I = i + WY_D[d][0], K = k + WY_D[d][1], e = K * WY + I; if (I < 2 || K < 2 || I >= WY - 2 || K >= WY - 2 || w->shut[e] || w->h[e] < (road ? 0.8f : 0.0f) || (w->hole >= 0 && abs(I - w->hole % WY) < 2 && abs(K - w->hole / WY) < 2)) continue;      // (hole: where the barn stands)
            if (geo_erg_at(wy_x(e), wy_z(e)) > 0.02f) continue;      // (nobody has made a way through the sand)
            const float len = WY_C * (d < 4 ? 1.0f : d < 8 ? 1.41421f : 2.23607f), up = fabsf(w->h[e] - w->h[c]) / len; if (up > (road ? 0.24f : 0.75f)) continue;
            float s = 1.0f + (road ? up * up * 260.0f : up * up * 28.0f), side = fabsf(w->h[e - WY] - w->h[e + WY]) + fabsf(w->h[e - 1] - w->h[e + 1]); s += (road ? 2.2f : 0.5f) * (side / (4.0f * WY_C)) * 4.0f;
            if (w->soil[e] < 0.0f && road) { bool in = false; for (int q = 0; q < wy_nfort; q++) { const float x = wy_x(e) - wy_fort[q][0], z = wy_z(e) - wy_fort[q][1], C = cosf(wy_fort[q][2]), S = sinf(wy_fort[q][2]); in |= fabsf(x * C + z * S) < WY_FORT_H + 7.0f && fabsf(-x * S + z * C) < WY_FORT_H + 5.0f; } if (in) w->soil[e] = 40.0f; }      // (nor through a castle)
            if (w->soil[e] < 0.0f) { const float x = wy_x(e), z = wy_z(e); w->soil[e] = (road ? 1.0f + 0.7f * vg_smooth(0.48f, 0.58f, fl_wood(x, z)) : 1.0f) * (0.85f + 0.35f * vg_vnoise(x * 0.021f, z * 0.021f, 131u + (uint32_t)kind)); if (geo_river_dist(x, z, NULL) < 5.0f) w->soil[e] += 100.0f; }      // (worked out once a cell; over 100: a river)
            const bool ford = w->soil[e] > 50.0f; s *= ford ? w->soil[e] - 100.0f : w->soil[e]; if (w->way[e]) s *= 0.45f;
            float cost = len * s; if (ford) cost += road ? 90.0f : 14.0f;
            if (w->g[c] + cost < w->g[e]) { w->g[e] = w->g[c] + cost; w->from[e] = c; const float dx = (float)I - bx, dz = (float)K - bz; wy_push(w, w->g[e] + H * WY_C * sqrtf(dx * dx + dz * dz), e); }
        }
    }
    if (!w->shut[b]) return 0;
    int n = 0; for (int c = b; n < room; c = w->from[c]) { out[n++] = c; if (c == a) break; }
    for (int i = 0; i < n / 2; i++) { const int t = out[i]; out[i] = out[n - 1 - i]; out[n - 1 - i] = t; }
    return n;
}
// lays a way: the stretches that are not trodden yet
static void wy_lay(Wy *w, int a, int b, int kind) {
    enum { MOST = 1500 }; static int c[MOST]; static float p[MOST][2], q[MOST][2]; const int n = wy_find(w, a, b, kind, c, MOST); if (n < 4) { SDL_Log("gpu2: no way for a %s from %.0f %.0f to %.0f %.0f", kind == GEO_ROAD ? "road" : "trail", wy_x(a), wy_z(a), wy_x(b), wy_z(b)); return; }
    for (int i = 0; i < n; i++) { p[i][0] = wy_x(c[i]); p[i][1] = wy_z(c[i]); }
    for (int s = 0; s < (kind == GEO_ROAD ? 4 : 2); s++) { memcpy(q, p, sizeof q); for (int i = 1; i + 1 < n; i++) if (!w->way[c[i]] || kind == GEO_ROAD) for (int m = 0; m < 2; m++) p[i][m] = 0.25f * q[i - 1][m] + 0.5f * q[i][m] + 0.25f * q[i + 1][m]; }
    for (int i = 0; i < n;) {
        while (i < n && w->way[c[i]]) i++;
        int e = i; while (e < n && !w->way[c[e]]) e++;
        const int i0 = i > 0 ? i - 1 : i, e1 = e < n ? e + 1 : e;      // (on to the way it meets)
        if (e - i >= 3) geo_way_add(kind, (const float (*)[2])&p[i0], e1 - i0);
        i = e;
    }
    for (int i = 0; i < n; i++) w->way[c[i]] = 1;
}
static float wy_mesh(float x, float z); static float gd_rock_at(float x, float z, float gx, float gz);
static void wy_put(int name, float x, float z, float yaw, float len, float scale, float far_) {      // a thing `len` long along its yaw, on the ground's slope
    if (wy_nthing >= WY_THINGS) return;
    const float c = cosf(yaw), s = sinf(yaw), a = wy_mesh(x - 0.5f * len * c, z - 0.5f * len * s), b = wy_mesh(x + 0.5f * len * c, z + 0.5f * len * s); WyThing *t = &wy_thing[wy_nthing++];
    t->x = x; t->z = z; t->y = 0.5f * (a + b); t->yaw = yaw; t->tilt = len > 0.0f ? (b - a) / len : 0.0f; t->scale = scale; t->far_ = far_; t->name = name;
}
static float wy_mesh(float x, float z) {                // the ground as its mesh has it: flat triangles with corners 2 m apart
    const float cx = floorf(x * 0.5f) * 2.0f, cz = floorf(z * 0.5f) * 2.0f, fx = (x - cx) * 0.5f, fz = (z - cz) * 0.5f, a = geo_terrain_height(cx, cz), b = geo_terrain_height(cx + 2.0f, cz), d = geo_terrain_height(cx, cz + 2.0f), e = geo_terrain_height(cx + 2.0f, cz + 2.0f);
    return fx + fz < 1.0f ? a + (b - a) * fx + (d - a) * fz : e + (d - e) * (1.0f - fx) + (b - e) * (1.0f - fz);
}
static float wy_flat(const Wy *w, int c, int R) {       // how uneven the ground is around a cell (the most it rises or falls, m)
    float lo = 1e9f, hi = -1e9f; for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) { if (a * a + b * b > R * R + 1) continue; const float h = w->h[c + b * WY + a]; lo = fminf(lo, h); hi = fmaxf(hi, h); } return hi - lo;
}
// the stones that stand out of the brooks. Where: a stretch of 2.6 m has one or none, by its number from the spring; the water's shader (water_px.glsl rv_stone) knows the same rule and leads the current round them
#define WY_BROOK 2.6f
static bool wy_stone(int i, float hw, float *s, float *across, float *r) {      // r: its radius at the water's level (m)
    if (sw_h01((float)i, 3.0f) > 0.62f) return false; const float b = sw_h01((float)i, 31.0f), w = fminf(hw, 2.4f); *s = ((float)i + 0.2f + 0.6f * sw_h01((float)i, 11.0f)) * WY_BROOK; *across = (1.5f * sw_h01((float)i, 23.0f) - 0.75f) * hw; *r = w * (0.13f + 0.27f * b * b); return true;
}
static void wy_brook_stones(void) {
    const GeoRiverPt *q = geo_river_points(); const int n = geo_river_count(), before = wy_nthing; int last = -1;
    for (int i = 1; i < n; i++) {
        if (q[i].start) { last = -1; continue; } if (q[i].lava || q[i].pond || q[i].slow || q[i].y < -1.70f || q[i].slope > 0.9f) continue; const int c = (int)floorf(q[i].s / WY_BROOK); float s, a, r; if (c == last || !wy_stone(c, q[i].w, &s, &a, &r) || q[i].s < s) continue; last = c; if (wy_nthing >= WY_THINGS) return;
        const float x = q[i].x - q[i].dz * a - q[i].dx * (q[i].s - s), z = q[i].z + q[i].dx * a - q[i].dz * (q[i].s - s); bool free_ = true; for (int k = 0; k < before && free_; k++) if (!wt_soft(wy_thing[k].name) && fabsf(wy_thing[k].x - x) < 14.0f && fabsf(wy_thing[k].z - z) < 14.0f) free_ = wy_from(&wy_thing[k], x, z) > 0.8f; (void)free_;
        const float bed = geo_terrain_height(x, z), size = 2.0f * r * 1.12f, top = q[i].y + 0.10f + 0.70f * r; if (top - bed > 1.6f * size) continue;
        wy_thing[wy_nthing++] = (WyThing){ x, z, top - 0.60f * size, 6.2832f * sw_h01((float)c, 41.0f), 0.0f, size, 110.0f, sw_h01((float)c, 43.0f) < 0.65f ? WT_STONE_A : WT_STONE_B };
    }
    SDL_Log("gpu2: %d stones in the brooks", wy_nthing - before);
}
static float wy_steep(float x, float z) { const float gx = 0.25f * (geo_terrain_height(x + 2.0f, z) - geo_terrain_height(x - 2.0f, z)), gz = 0.25f * (geo_terrain_height(x, z + 2.0f) - geo_terrain_height(x, z - 2.0f)); return sqrtf(gx * gx + gz * gz); }
static float wy_wall[WY_WALL][3]; static int wy_nwall;     // the paddock's wall: its corners, some 2 m apart, all the way round
// The paddock is worked land: the hill was cut and filled to an even slope, the stones carted off, and only then the wall went up, in one clean line. Where: on that side of the barn where it
// takes the least digging. f: its middle x, z, height there, slope in x and z. Returns how much work it is
// (how much work: metres of cutting and filling, in the mean; the river and the road count as well)
typedef struct WySite { GeoWork w; float work; } WySite;
static WySite wy_site(float x, float z, float yaw, float hx, float hz, float out, float steepest) {
    WySite o = { { x, z, yaw, hx, hz, out, 0.0f, 0.0f, 0.0f }, 0.0f }; float h[49], P[49][2], m = 0.0f, a = 0.0f, b = 0.0f, qx = 0.0f, qz = 0.0f; const float c = cosf(yaw), s = sinf(yaw);
    for (int i = 0; i < 49; i++) { const float u = (hx + 0.3f * out) * (float)(i % 7 - 3) / 3.0f, v = (hz + 0.3f * out) * (float)(i / 7 - 3) / 3.0f; P[i][0] = u; P[i][1] = v; h[i] = geo_terrain_height(x + u * c - v * s, z + u * s + v * c); m += h[i] / 49.0f; a += h[i] * u; b += h[i] * v; qx += u * u; qz += v * v; }
    a /= qx; b /= qz; const float g = sqrtf(a * a + b * b), k = g > steepest ? steepest / g : 1.0f; a *= k; b *= k;
    for (int i = 0; i < 49; i++) { const float e = fabsf(h[i] - m - a * P[i][0] - b * P[i][1]), X = x + P[i][0] * c - P[i][1] * s, Z = z + P[i][0] * s + P[i][1] * c; o.work += (e + 0.25f * e * e) / 49.0f + (h[i] < 0.6f ? 0.5f : 0.0f) + (geo_river_dist(X, Z, NULL) < 5.0f ? 0.6f : 0.0f) + (fabsf(geo_way_dist(X, Z, GEO_ROAD, NULL)) < 3.4f ? 0.6f : 0.0f); }
    o.w.y = m; o.w.gx = a * c - b * s; o.w.gz = a * s + b * c; return o;
}
static WySite wy_fold_site(float X, float Z) {
    WySite best = { { 0 }, 1e9f }; for (int k = 0; k < 16; k++) { const float a = 6.2831853f * (float)k / 16.0f; const WySite s = wy_site(X + 40.0f * cosf(a), Z + 40.0f * sinf(a), a, 19.5f, 17.5f, 13.0f, 0.20f); if (s.work < best.work) best = s; } return best;
}
static void wy_fold(void) {
    const WySite f = wy_fold_site(wy_farm[0], wy_farm[1]); GeoWork w = f.w; const float c = cosf(w.yaw), s = sinf(w.yaw); float lx = 0.0f, lz = 0.0f; wy_nwall = 0; enum { A = 720 };
    geo_work_add(&w); SDL_Log("gpu2: a paddock at %.0f %.0f (%.1f m of digging)", w.x, w.z, f.work); wy_field_add(w.x, w.z, 16.9f, 15.1f, w.yaw, WF_HAY);
    for (int i = 0; i < A && wy_nwall < WY_WALL; i++) {
        const float a = 6.2831853f * (float)i / (float)A, q = 6.0f, r = 15.5f / powf(powf(fabsf(cosf(a)), q) + powf(fabsf(sinf(a)), q), 1.0f / q), u = 1.12f * r * cosf(a), v = r * sinf(a), x = w.x + u * c - v * s, z = w.z + u * s + v * c;      // (a rectangle with round corners)
        if (wy_nwall) { const float d = (x - lx) * (x - lx) + (z - lz) * (z - lz), e = (x - wy_wall[0][0]) * (x - wy_wall[0][0]) + (z - wy_wall[0][2]) * (z - wy_wall[0][2]); if (d < 4.2f || (i > A / 2 && e < 1.0f)) continue; }
        wy_wall[wy_nwall][0] = lx = x; wy_wall[wy_nwall][1] = 0.0f; wy_wall[wy_nwall++][2] = lz = z;
    }
    wy_paddock[0] = w.x; wy_paddock[1] = w.z; wy_paddock[2] = 17.0f;
}
// a bridge where a road crosses a river: the road is lifted to it, its banks filled up
static void wy_bridges(void) {
    GeoWayPt *p = (GeoWayPt *)geo_way_points(GEO_ROAD); const int n = geo_way_count(GEO_ROAD);
    for (int i = 6; i < n - 6; i++) {
        GeoRiverPt r; if (geo_river_dist(p[i].x, p[i].z, &r) > -0.55f * r.w) continue; int a = i, b = i;
        while (a > 0 && !p[a].start && geo_river_dist(p[a].x, p[a].z, NULL) < 0.0f) a--; while (b < n - 1 && !p[b].end && geo_river_dist(p[b].x, p[b].z, NULL) < 0.0f) b++;
        const int m = (a + b) / 2, m0 = m - 4 < 0 ? 0 : m - 4, m1 = m + 4 > n - 1 ? n - 1 : m + 4; const float yaw = atan2f(p[m1].z - p[m0].z, p[m1].x - p[m0].x), c = cosf(yaw), s = sinf(yaw); geo_river_dist(p[m].x, p[m].z, &r);
        float y = 0.0f; for (int e = -1; e <= 1; e += 2) y += 0.5f * geo_terrain_height(p[m].x + 9.5f * (float)e * c, p[m].z + 9.5f * (float)e * s); y = fmaxf(y, r.y + 0.85f);
        for (int k = m - 22; k <= m + 22; k++) if (k >= 0 && k < n && (p[k].x - p[m].x) * (p[k].x - p[m].x) + (p[k].z - p[m].z) * (p[k].z - p[m].z) < 50.0f * 50.0f) { const float d = fabsf((float)(k - m)) * 2.0f, w = vg_smooth(40.0f, 9.0f, d); p[k].y += (y - p[k].y) * w; if (d < 12.0f) { const float t = (p[k].x - p[m].x) * c + (p[k].z - p[m].z) * s; p[k].x = p[m].x + t * c; p[k].z = p[m].z + t * s; p[k].dx = c; p[k].dz = s; } }      // (straight over it)
        if (wy_nthing < WY_THINGS) { wy_thing[wy_nthing++] = (WyThing){ p[m].x, p[m].z, y + 0.03f, yaw, 0.0f, 1.0f, 900.0f, WT_BRIDGE }; if (wy_bridge[3] < 0.5f) { wy_bridge[0] = p[m].x; wy_bridge[1] = p[m].z; wy_bridge[2] = yaw; wy_bridge[3] = 1.0f; } }
        i = b + 12;
    }
}
static void wy_house(const WySite *s, int name, float yaw, float far_) {      // on its own level ground
    geo_work_add(&s->w); if (wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ s->w.x, s->w.z, s->w.y + 0.06f, yaw, 0.0f, 1.0f, far_, name };
}
static float wy_garden[24][4]; static int wy_ngarden;
// the hamlet: cottages on both sides of the road, their doors toward it, each on a level strip; a well where the road is widest; the chapel on the best place a little way off
static void wy_village(void) {
    const float X = wo.hamlet[0], Z = wo.hamlet[1]; const int want = (int)wo.hamlet[2], n = geo_way_count(GEO_ROAD); GeoWayPt *w = (GeoWayPt *)geo_way_points(GEO_ROAD); if (want < 1 || !n) return;
    int mid = 0; float best = 1e18f; for (int i = 0; i < n; i++) { const float d = (w[i].x - X) * (w[i].x - X) + (w[i].z - Z) * (w[i].z - Z); if (d < best) { best = d; mid = i; } } if (best > 60.0f * 60.0f) { SDL_Log("gpu2: no road comes by the hamlet"); return; }
    const float yaw0 = atan2f(w[mid].dz, w[mid].dx); wy_hamlet[2] = yaw0; float at[24][3]; int have = 0;
    { const float x = w[mid].x - w[mid].dz * 5.0f, z = w[mid].z + w[mid].dx * 5.0f; wy_hamlet[0] = x; wy_hamlet[1] = z; wy_hamlet[3] = 1.0f; const WySite s = wy_site(x, z, yaw0, 2.4f, 2.0f, 3.0f, 0.06f); wy_house(&s, WT_WELL, yaw0, 260.0f); at[have][0] = x; at[have][1] = z; at[have++][2] = 2.0f; }
    static const float LEN[5] = { 9.5f, 11.0f, 7.2f, 12.0f, 15.5f }, WID[5] = { 5.6f, 5.6f, 5.0f, 5.6f, 6.8f };
    for (int k = 0, built = 0; k < 90 && built < want; k++) {      // outward from the well, this side and that
        const int side = k & 1 ? 1 : -1, step = (k / 2 + 1) / 2 * (k / 2 & 1 ? 1 : -1) * 3, i = mid + step; if (i < 3 || i >= n - 3) continue; const uint32_t q = vg_hash(7100u + (uint32_t)(k * 13)); const int kind = built % 5 == 2 ? 4 : (built + (int)(q & 1u)) & 3;
        const float dx = w[i].dx, dz = w[i].dz, off = 0.5f * WID[kind] + 4.6f + 3.4f * vg_h01(q + 1u) * vg_h01(q + 2u), x = w[i].x - (float)side * dz * off, z = w[i].z + (float)side * dx * off, yaw = atan2f(dz, dx) + 0.16f * (vg_h01(q + 3u) - 0.5f) + (side > 0 ? 3.14159265f : 0.0f);
        bool free_ = true; for (int j = 0; j < have && free_; j++) free_ = hypotf(at[j][0] - x, at[j][1] - z) > at[j][2] + 0.5f * LEN[kind] + 3.0f + 5.0f * vg_h01(q + 5u);
        if (!free_ || geo_river_dist(x, z, NULL) < 8.5f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 0.5f * WID[kind] + 3.2f) continue;
        WySite s = wy_site(x, z, yaw, 0.5f * LEN[kind] + 0.9f, 0.5f * WID[kind] + 1.4f, 5.0f, 0.0f); if (s.work > 2.2f) continue;
        s.w.y = fmaxf(s.w.y, w[i].y - 0.35f); wy_house(&s, WT_COTTAGE_A + kind, yaw, 900.0f); at[have][0] = x; at[have][1] = z; at[have++][2] = 0.5f * LEN[kind]; built++;
        if (wy_ngarden < 24) { const float c = cosf(yaw), g = sinf(yaw), b = 0.5f * WID[kind] + 7.6f, gx = x + b * g, gz = z - b * c; const WySite p = wy_site(gx, gz, yaw, 5.4f, 4.4f, 4.0f, 0.12f); bool ok = p.work < 1.6f; for (int j = 0; j < have && ok; j++) ok = hypotf(at[j][0] - gx, at[j][1] - gz) > at[j][2] + 5.0f || j == have - 1;      // (a garden behind it, where there is room)
            if (ok && geo_work_add(&p.w)) { float *f = wy_garden[wy_ngarden++]; f[0] = gx; f[1] = gz; f[2] = yaw; f[3] = 1.0f; wy_field_add(gx, gz, 5.0f, 4.0f, yaw, WF_GARDEN); at[have][0] = gx; at[have][1] = gz; at[have++][2] = 5.0f; } }
        if (have > 22) break;
    }
    WySite c = { { 0 }, 1e9f }; float score = 1e9f; for (int k = 0; k < 64; k++) { const float a = 6.2831853f * (float)(k % 32) / 32.0f, r = k < 32 ? 42.0f : 62.0f, x = X + r * cosf(a), z = Z + r * sinf(a); WySite s = wy_site(x, z, 0.0f, 9.0f, 4.6f, 7.0f, 0.0f); bool free_ = fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) > 7.5f && geo_river_dist(x, z, NULL) > 9.0f; for (int j = 0; j < have && free_; j++) free_ = hypotf(at[j][0] - x, at[j][1] - z) > at[j][2] + 12.0f; const float v = s.work - 0.25f * s.w.y; if (free_ && v < score) { score = v; c = s; } }
    if (score < 1e8f) { wy_house(&c, WT_CHAPEL, 0.0f, 1400.0f); if (wy_nthing) wy_thing[wy_nthing - 1].x += 1.4f; }
}
// round the cottages, what a household has out: washing, firewood, tubs by the door, hives in the garden that hum all summer
static void wy_beside(const WyThing *h, int name, float u, float v, float turn, float far_) {      // u, v: along the house and out of its front
    const float c = cosf(h->yaw), s = sinf(h->yaw), x = h->x + u * c - v * s, z = h->z + u * s + v * c; if (fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 3.0f || geo_river_dist(x, z, NULL) < 2.0f || wy_steep(x, z) > 0.35f) return;
    for (int i = 0; i < wy_nthing; i++) if (&wy_thing[i] != h && !wt_soft(wy_thing[i].name) && fabsf(wy_thing[i].x - x) < 25.0f && fabsf(wy_thing[i].z - z) < 25.0f && wy_from(&wy_thing[i], x, z) < 1.6f) return;
    float hl, hw; wy_half(name, &hl, &hw); if (hl > 2.5f) for (int k = 0; k < 15; k++) {      // (a big thing needs room for all of itself: a granary once stood in the middle of the great barn)
        const float a = hl * (0.5f * (float)(k % 5) - 1.0f), b = hw * (float)(k / 5 - 1), ct = cosf(h->yaw + turn), st = sinf(h->yaw + turn), px = x + a * ct - b * st, pz = z + a * st + b * ct; for (int i = 0; i < wy_nthing; i++) if (!wt_soft(wy_thing[i].name) && fabsf(wy_thing[i].x - px) < 25.0f && fabsf(wy_thing[i].z - pz) < 25.0f && wy_from(&wy_thing[i], px, pz) < 0.8f) return; }
    wy_put(name, x, z, h->yaw + turn, 1.5f, 1.0f, far_);
    if (name == WT_THRESH) wy_field_add(x, z, hl, hw, h->yaw + turn, WF_YARD);      // (no grass on the threshing floor)
}
// the graves beside a church, all with their heads to one side, in rows that are not quite rows, and the cross that stands among them
static void wy_graves(const WyThing *h, float hw, int cols) {
    wy_beside(h, WT_YARDCROSS, 0.5f, hw + 5.2f, 3.1415926f, 700.0f);
    { const float c = cosf(h->yaw), s = sinf(h->yaw), v = hw + 2.8f; wy_field_add(h->x - v * s, h->z + v * c, 1.75f * (float)cols + 2.5f, 5.6f, h->yaw, WF_TURF); }      // (the grass is kept short there)
    for (int k = 0; k < cols * 4; k++) { const uint32_t q = vg_hash(9900u + (uint32_t)k * 3u + (uint32_t)(int)h->x); if (vg_h01(q) < 0.24f) continue; const int c = k % cols, r = k / cols; const float u = 3.3f * ((float)c - 0.5f * (float)(cols - 1)) + 0.5f * (vg_h01(q + 1u) - 0.5f), v = hw + 1.7f * (float)r + 0.3f * (vg_h01(q + 2u) - 0.5f), m = vg_h01(q + 3u); if (hypotf(u - 0.5f, v - hw - 5.2f) < 1.9f) continue;
        const int n = wy_nthing; wy_beside(h, m < 0.45f ? WT_GRAVE_A : m < 0.70f ? WT_GRAVE_B : m < 0.88f ? WT_GRAVE_C : WT_GRAVE_D, u, v, 0.12f * (vg_h01(q + 4u) - 0.5f), 240.0f); if (wy_nthing > n) wy_thing[n].scale = 0.88f + 0.2f * vg_h01(q + 5u); }
    for (int k = 0, m = wy_nthing; k < 8 && wy_nthing == m; k++) wy_beside(h, WT_CHARNEL, (k & 1 ? -1.0f : 1.0f) * (1.75f * (float)cols + 3.5f + (float)(k / 2)), hw + 4.5f, 0.0f, 900.0f);
}
static void wy_yards(void) {
    const int n = wy_nthing; for (int i = 0; i < n; i++) { const WyThing h = wy_thing[i]; if (h.name < WT_COTTAGE_A || h.name > WT_LONGHOUSE) continue; const uint32_t q = vg_hash(8800u + (uint32_t)i * 7u); const float e = q & 1u ? 1.0f : -1.0f;
        wy_beside(&wy_thing[i], WT_TUBS, e * 3.9f, 3.8f, 0.3f, 220.0f); if (vg_h01(q + 1u) < 0.75f) wy_beside(&wy_thing[i], WT_PILE, -e * 8.2f, -0.5f, -e * 1.4f, 350.0f); if (vg_h01(q + 2u) < 0.7f) wy_beside(&wy_thing[i], WT_WASHING, e * 9.4f, 0.5f, 1.2f, 400.0f); if (h.name == WT_LONGHOUSE || vg_h01(q + 6u) < 0.25f) { const int m = wy_nthing; for (int k = 0; k < 8 && wy_nthing == m; k++) wy_beside(&wy_thing[i], WT_GRANARY, (k & 1 ? -e : e) * (11.5f + (float)(k / 2)), (float)(k / 2) * 2.5f - 1.0f, 0.2f * (vg_h01(q + 7u) - 0.5f), 900.0f); } if (vg_h01(q + 3u) < 0.6f) wy_beside(&wy_thing[i], WT_FAGGOTS, e * 7.6f, -2.6f, 1.5f, 260.0f); if (vg_h01(q + 4u) < 0.55f) wy_beside(&wy_thing[i], WT_DUNG, -e * 8.6f, 4.4f, 0.4f, 380.0f); }
    if (wy_farm[3] > 0.5f) for (int i = 0; i < n; i++) if (wy_thing[i].name == WT_BARN) { wy_beside(&wy_thing[i], WT_DUNG, 8.6f, 3.2f, 0.5f, 500.0f); wy_beside(&wy_thing[i], WT_FAGGOTS, -7.4f, 1.5f, 1.5f, 260.0f); for (int k = 0, m = wy_nthing; k < 6 && wy_nthing == m; k++) wy_beside(&wy_thing[i], WT_GRANARY, (k & 1 ? -1.0f : 1.0f) * (11.0f + (float)(k / 2)), 2.0f, 0.1f, 900.0f); }
    for (int i = 0; i < n; i++) if (wy_thing[i].name == WT_BARN) { const int m = wy_nthing; for (int k = 0; k < 40 && wy_nthing == m; k++) wy_beside(&wy_thing[i], WT_THRESH, (k < 28 ? -1.0f : 1.0f) * (17.0f + 1.2f * (float)(k % 28 / 4)), -8.0f + 4.0f * (float)(k % 4), 0.06f, 1500.0f); break; }      // the great barn, where the corn is threshed
    { int m = wy_nthing, had = 0; for (int i = 0; i < n && had < 3; i++) { const WyThing h = wy_thing[i]; if (h.name < WT_COTTAGE_A || h.name > WT_LONGHOUSE) continue; m = wy_nthing; for (int k = 0; k < 10 && wy_nthing == m; k++) wy_beside(&wy_thing[i], WT_HOPS, (k & 1 ? -1.0f : 1.0f) * (12.0f + 1.5f * (float)(k / 2)), -3.0f, 0.1f, 700.0f); had += wy_nthing > m; } }      // hops by some of the houses
    for (int i = 0; i < wy_nfield; i++) if (wy_field[i][6] == (float)WF_GRAIN) { const float *f = wy_field[i]; const int nu = (int)(2.0f * f[2] / 8.0f), nv = (int)(2.0f * f[3] / 7.4f); for (int k = 0; k < nu * nv && wy_nthing < WY_THINGS; k++) { const float u = 2.0f * f[2] * (((float)(k % nu) + 0.5f) / (float)nu - 0.5f), v = 2.0f * f[3] * (((float)(k / nu) + 0.5f) / (float)nv - 0.5f), x = f[0] + u * f[4] - v * f[5], z = f[1] + u * f[5] + v * f[4];
        wy_thing[wy_nthing++] = (WyThing){ x, z, geo_terrain_height(x, z), atan2f(f[5], f[4]), 0.0f, 1.02f, 900.0f, WT_CROP }; } }      // (seen past the last blade: flora.c)
    for (int i = 0; i < n; i++) if (wy_thing[i].name == WT_WELL) { for (int k = 0; k < 24; k++) { const int m = wy_nthing; const float a = 0.8f * (float)k, d = 7.0f + 0.5f * (float)k; wy_beside(&wy_thing[i], WT_OVEN, d * cosf(a), d * sinf(a), a + 1.5707963f, 700.0f); if (wy_nthing > m) break; } break; }      // the village's oven, in the open: sparks
    for (int i = 0; i < n; i++) if (wy_thing[i].name == WT_CHAPEL) {      // (on the side where no field is)
        WyThing h = wy_thing[i]; const float c = cosf(h.yaw), s = sinf(h.yaw), x = h.x - 10.0f * s, z = h.z + 10.0f * c; bool field = false; for (int k = 0; k < wy_nfield && !field; k++) { const float *f = wy_field[k], dx = x - f[0], dz = z - f[1]; field = fabsf(dx * f[4] + dz * f[5]) < f[2] + 5.0f && fabsf(-dx * f[5] + dz * f[4]) < f[3] + 5.0f; } if (field) h.yaw += 3.14159265f; const float w = wy_thing[i].yaw; wy_thing[i].yaw = h.yaw; wy_graves(&wy_thing[i], 7.0f, 5); wy_thing[i].yaw = w; }
    for (int i = 0; i < wy_ngarden; i++) { const float *f = wy_garden[i], c = cosf(f[2]), s = sinf(f[2]); wy_put(WT_PLOT, f[0], f[1], f[2], 6.0f, 1.0f, 380.0f); if (i % 2 == 0) wy_put(WT_HIVES, f[0] - 6.6f * c, f[1] - 6.6f * s, f[2] + 1.2f, 1.5f, 1.0f, 260.0f); }
}
static void wy_line(float x0, float z0, float x1, float z1, int kind, uint32_t seed) {      // 0: a dry stone wall, 1: a hedge, 2: rails
    const float dx = x1 - x0, dz = z1 - z0, l = sqrtf(dx * dx + dz * dz), step = kind == 1 ? 1.35f : kind ? 3.1f : 2.1f; const int n = (int)(l / step + 0.5f); const float yaw = atan2f(dz, dx);
    for (int i = 0; i < n; i++) {
        const float t = ((float)i + 0.5f) / (float)n, x = x0 + dx * t, z = z0 + dz * t, q = vg_h01(vg_hash(seed * 977u + (uint32_t)i)); if (fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 3.2f || geo_river_dist(x, z, NULL) < 1.5f || geo_terrain_height(x, z) < 0.4f || wy_steep(x, z) > 0.8f) continue;
        if (kind == 1) wy_put(q < 0.45f ? WT_HEDGE_A : q < 0.80f ? WT_HEDGE_B : WT_HEDGE_C, x + 0.5f * (vg_h01(vg_hash(seed + (uint32_t)i * 31u)) - 0.5f), z + 0.5f * (vg_h01(vg_hash(seed + (uint32_t)i * 57u)) - 0.5f), 6.28f * q, 0.0f, 0.50f + 0.28f * vg_h01(vg_hash(seed + (uint32_t)i)), 700.0f);
        else wy_put(kind ? (q < 0.12f ? WT_FENCE_B : WT_FENCE_A) : i % 3 == 1 ? WT_WALL_B : WT_WALL_A, x, z, yaw + (!kind && i % 2 ? 3.14159265f : 0.0f), l / (float)n, 1.0f, kind ? 330.0f : 520.0f);
    }
}
// the fields round the hamlet: parcels on one grid, turned as the road runs there; each takes the slope the land has, a little evened out
enum { WY_PG = 11 }; static uint8_t wy_parcel[WY_PG][WY_PG];
static float wy_pc[4];                                  // the grid: x, z, cos, sin
#define WY_PX 46.0f
#define WY_PZ 34.0f
static int wy_reaped[12], wy_nreaped;                  // the fields that have been cut already: their sheaves stand in shocks
static void wy_parcels(void) {
    memset(wy_parcel, 0, sizeof wy_parcel); wy_nreaped = 0; const int want = (int)wo.fields[3]; if (want < 1) return; const float yaw = wy_hamlet[3] > 0.5f ? wy_hamlet[2] : 0.0f, c = cosf(yaw), s = sinf(yaw); wy_pc[0] = wo.fields[0]; wy_pc[1] = wo.fields[1]; wy_pc[2] = c; wy_pc[3] = s;
    for (int m = 0; m < want; m++) {
        WySite b = { { 0 }, 1e9f }; int at = -1; float least = 1e9f;
        for (int e = 0; e < WY_PG * WY_PG; e++) {
            const int i = e % WY_PG, k = e / WY_PG; if (wy_parcel[k][i]) continue; const float u = (float)(i - WY_PG / 2) * WY_PX, v = (float)(k - WY_PG / 2) * WY_PZ, x = wy_pc[0] + u * c - v * s, z = wy_pc[1] + u * s + v * c, d = hypotf(u, v); if (d > wo.fields[2]) continue;
            bool free_ = true; for (int q = 0; q < 35 && free_; q++) { const float a = (0.5f * WY_PX - 1.0f) * (float)(q % 7 - 3) / 3.0f, f = (0.5f * WY_PZ - 1.0f) * (float)(q / 7 - 2) / 2.0f, X = x + a * c - f * s, Z = z + a * s + f * c; free_ = geo_way_dist(X, Z, GEO_ROAD, NULL) > 1e8f ? true : fabsf(geo_way_dist(X, Z, GEO_ROAD, NULL)) > 3.4f; free_ = free_ && geo_river_dist(X, Z, NULL) > 4.5f && geo_work_dist(X, Z) > -0.5f && geo_terrain_height(X, Z) > 0.8f; }
            if (!free_) continue; const WySite p = wy_site(x, z, yaw, 0.5f * WY_PX - 1.5f, 0.5f * WY_PZ - 1.5f, 6.0f, 0.16f); if (p.work > 2.6f) continue;
            const float score = p.work + 0.008f * d; if (score < least) { least = score; b = p; at = e; }
        }
        if (at < 0) break; const int i = at % WY_PG, k = at / WY_PG; static const uint8_t K[5] = { WF_GRAIN, WF_HAY, WF_PLOUGHED, WF_GREEN, WF_HAY }; const int kind_ = (i * 2 + k * 3 + 20) % 5, kind = K[kind_]; if (!geo_work_add(&b.w)) break; wy_parcel[k][i] = (uint8_t)(1 + kind); if (kind_ == 4 && wy_nreaped < 12) wy_reaped[wy_nreaped++] = wy_nfield; wy_field_add(b.w.x, b.w.z, b.w.hx, b.w.hz, yaw, kind);
    }
    // whatever the land gave: one field stands in ears and one is cut
    int first = -1, n[8] = { 0 }; for (int i = 0; i < wy_nfield; i++) if (wy_field[i][6] >= 0.0f && wy_field[i][6] < 8.0f && fabsf(wy_field[i][2] - (0.5f * WY_PX - 1.5f)) < 0.01f) { if (first < 0) first = i; n[(int)wy_field[i][6]]++; }
    if (first < 0) return;
    static const int FROM[4] = { WF_HAY, WF_GREEN, WF_PLOUGHED, WF_GRAIN };
    for (int e = 0; e < 4 && !wy_nreaped; e++) for (int i = wy_nfield - 1; i >= first && !wy_nreaped; i--) if (wy_field[i][6] == (float)FROM[e] && (FROM[e] != WF_GRAIN || n[WF_GRAIN] > 1)) { wy_field[i][6] = (float)WF_HAY; wy_reaped[wy_nreaped++] = i; }
    if (!n[WF_GRAIN]) for (int e = 0; e < 3; e++) for (int i = first; i < wy_nfield; i++) if (wy_field[i][6] == (float)FROM[e] && i != wy_reaped[0]) { wy_field[i][6] = (float)WF_GRAIN; return; }
}
// what is grown on them besides corn and hay: two orchards near the houses, a vineyard on the slope that looks south the most, a field of cabbages by the houses, one of flax. Corn, hay and ploughed earth stay in the majority
static void wy_crops(void) {
    int c[WY_FIELDS], n = 0, have[WF_VINES + 1] = { 0 }; for (int i = 0; i < wy_nfield; i++) { bool cut = false; for (int e = 0; e < wy_nreaped; e++) cut |= wy_reaped[e] == i; if (fabsf(wy_field[i][2] - (0.5f * WY_PX - 1.5f)) > 0.01f || fabsf(wy_field[i][3] - (0.5f * WY_PZ - 1.5f)) > 0.01f) continue; have[(int)wy_field[i][6]]++; if (!cut) c[n++] = i; }
    static const int WANT[5] = { WF_ORCHARD, WF_VINES, WF_CABBAGE, WF_ORCHARD, WF_FLAX }; const float hx = wy_hamlet[3] > 0.5f ? wy_hamlet[0] : wy_pc[0], hz = wy_hamlet[3] > 0.5f ? wy_hamlet[1] : wy_pc[1];
    for (int k = 0; k < 5 && n > 5 - k + 2; k++) {
        int at = -1; float best = 1e9f; for (int i = 0; i < n; i++) { const float *f = wy_field[c[i]]; const int kind = (int)f[6]; if ((kind == WF_GRAIN || kind == WF_PLOUGHED) && have[kind] < 2) continue;
            const float south = (geo_terrain_height(f[0], f[1] - 12.0f) - geo_terrain_height(f[0], f[1] + 12.0f)) / 24.0f, d = hypotf(f[0] - hx, f[1] - hz), v = WANT[k] == WF_VINES ? -south : WANT[k] == WF_FLAX ? -d : d; if (v < best) { best = v; at = i; } }
        if (at < 0) break; have[(int)wy_field[c[at]][6]]--; wy_field[c[at]][6] = (float)WANT[k]; c[at] = c[--n];
    }
    int m[WF_VINES + 1] = { 0 }; for (int i = 0; i < wy_nfield; i++) m[(int)wy_field[i][6]]++; SDL_Log("gpu2: fields: %d of corn, %d hay, %d ploughed, %d green, %d orchards, %d vines, %d cabbages, %d flax (%d of %d in all)", m[WF_GRAIN], m[WF_HAY], m[WF_PLOUGHED], m[WF_GREEN], m[WF_ORCHARD], m[WF_VINES], m[WF_CABBAGE], m[WF_FLAX], wy_nfield, WY_FIELDS);
}
#define FU(U, V) f[0] + (U) * f[4] - (V) * f[5], f[1] + (U) * f[5] + (V) * f[4]
static void wy_planted(void) {      // and what stands on them
    int orchard = 0; for (int i = 0; i < wy_nfield; i++) {
        const float *f = wy_field[i], yaw = atan2f(f[5], f[4]); const int kind = (int)f[6]; const uint32_t q = vg_hash(9100u + (uint32_t)i * 13u); if (f[2] < 15.0f || (i == 0 && kind < WF_CABBAGE)) continue;
        if (kind == WF_ORCHARD) {      // each row is of one kind. Some trees have died: a young one stands there, or nothing yet
            static const uint8_t ROW[2][5] = { { 0, 1, 2, 0, 1 }, { 3, 4, 2, 1, 3 } }; const int nu = (int)((2.0f * f[2] - 3.0f) / 7.0f), nv = (int)((2.0f * f[3] - 2.0f) / 6.6f), o = orchard++ & 1; int under = 0;
            for (int b = 0; b < nv; b++) for (int a = 0; a < nu; a++) { const uint32_t h = vg_hash(q + (uint32_t)(b * 31 + a)); const float r = vg_h01(h), u = 7.0f * ((float)a - 0.5f * (float)(nu - 1)) + 0.7f * (vg_h01(h + 1u) - 0.5f), v = 6.6f * ((float)b - 0.5f * (float)(nv - 1)) + 0.7f * (vg_h01(h + 2u) - 0.5f); if (r < 0.05f) continue; const int name = WT_APPLE + ROW[o][b % 5];
                const float big = r < 0.13f ? 0.45f : 0.86f + 0.26f * vg_h01(h + 3u); wy_put(name, FU(u, v), 6.28f * vg_h01(h + 4u), 0.0f, big, 1100.0f); if (big < 0.5f || name > WT_APPLE_B) continue;
                under++; if (under % 3 == 1) wy_put(WT_WINDFALLS, FU(u + 0.4f, v + 0.3f), 6.28f * r, 2.0f, 1.0f, 60.0f);
                if (under == 3) { const float t = 0.9f, k = 1.55f; wy_put(WT_LADDER, FU(u - k * cosf(t), v - k * sinf(t)), yaw + t, 0.0f, 1.0f, 200.0f); wy_put(WT_BASKETS, FU(u - 2.4f, v + 0.3f), 1.0f, 0.0f, 1.0f, 110.0f); } if (under == 8) wy_put(WT_BASKETS, FU(u + 1.9f, v - 1.2f), 2.6f, 0.0f, 1.0f, 110.0f); }
            wy_put(WT_HIVES, FU(f[2] - 2.6f, 0.0f), yaw - 1.5707963f, 1.5f, 1.0f, 260.0f); if (!o) wy_put(WT_CART, FU(0.0f, f[3] - 2.0f), yaw + 0.1f, 2.5f, 1.0f, 400.0f);
        } else if (kind == WF_VINES) { const int nu = (int)((2.0f * f[2] - 2.0f) / 6.0f), nv = (int)((2.0f * f[3] - 2.0f) / 2.1f) & ~1; for (int b = 0; b < nv; b++) for (int a = 0; a < nu; a++) if (a != nu / 2 || (b != 3 && b != nv - 4)) wy_put(WT_VINES, FU(6.0f * ((float)a - 0.5f * (float)(nu - 1)), 2.1f * ((float)b - 0.5f * (float)(nv - 1))), yaw + (vg_h01(q + (uint32_t)(b * 17 + a)) < 0.5f ? 3.14159265f : 0.0f), 6.0f, 1.0f, 420.0f); }
        else if (kind == WF_CABBAGE) { const int nu = (int)((2.0f * f[2] - 2.0f) / 6.0f), nv = (int)((2.0f * f[3] - 1.6f) / 1.25f); for (int b = 0; b < nv; b++) for (int a = 0; a < nu; a++) wy_put(WT_CABBAGES, FU(6.0f * ((float)a - 0.5f * (float)(nu - 1)), 1.25f * ((float)b - 0.5f * (float)(nv - 1))), yaw + (vg_h01(q + (uint32_t)(b * 17 + a)) < 0.5f ? 3.14159265f : 0.0f), 6.0f, 1.0f, 170.0f); wy_put(WT_SCARECROW, FU(3.0f, 0.62f), yaw + 0.5f, 0.0f, 1.0f, 300.0f); }
        else if (kind == WF_GRAIN) { if (vg_h01(q) < 0.6f) wy_put(WT_SCARECROW, FU((vg_h01(q + 1u) - 0.5f) * f[2], (vg_h01(q + 2u) - 0.5f) * f[3]), 6.28f * vg_h01(q + 3u), 0.0f, 1.08f, 300.0f); }
        else if (kind == WF_PLOUGHED) {      // the plough stands where the day ended; rooks go over the new furrows
            const float e = vg_h01(q) < 0.5f ? 1.0f : -1.0f, v = (vg_h01(q + 1u) - 0.5f) * f[3]; wy_put(WT_PLOUGH, FU(e * (f[2] - 5.0f), v), yaw + (e > 0.0f ? 0.0f : 3.14159265f), 2.6f, 1.0f, 300.0f);
            for (int b = 0; b < (int)(2.0f * f[3] / 5.2f + 0.1f); b++) for (int a = 0; a < (int)((2.0f * f[2] - 3.0f) / 6.0f); a++) { const float u = 6.0f * ((float)a - 0.5f * (float)((int)((2.0f * f[2] - 3.0f) / 6.0f) - 1)), w = 5.2f * ((float)b + 0.5f - 0.1f * sinf(u * 0.045f + f[7] * 7.0f)) - f[3]; if (w + 2.3f < f[3]) wy_put(WT_FURROWS, FU(u, w), yaw, 0.0f, 1.0f, 95.0f); }      // (its ridges, strip by strip: the strips are vt_bake.frag's)
            for (int k = 0; k < 17; k++) { const uint32_t h = vg_hash(q + 40u + (uint32_t)k); wy_put(vg_h01(h) < 0.55f ? WT_ROOK_B : WT_ROOK_A, FU(e * (f[2] - 9.0f - 24.0f * powf(vg_h01(h + 1u), 1.4f)), v + 5.5f * (vg_h01(h + 2u) + vg_h01(h + 3u) - 1.0f)), 6.28f * vg_h01(h + 4u), 0.0f, 0.95f + 0.2f * vg_h01(h + 5u), 170.0f); }
        }
    }
    // a shrine where the road comes past the fields, and pollard willows along the brook: rods for baskets, fences and vines
    { const GeoWayPt *w = geo_way_points(GEO_ROAD); const int n = geo_way_count(GEO_ROAD); int at = -1; float best = 1e9f; for (int i = 0; i < n; i += 2) for (int k = 0; k < wy_nfield; k++) { if (wy_field[k][2] < 15.0f) continue; const float d = hypotf(w[i].x - wy_field[k][0], w[i].z - wy_field[k][1]), far_ = hypotf(w[i].x - wy_hamlet[0], w[i].z - wy_hamlet[1]); if (far_ > 55.0f && d < best) { best = d; at = i; } }
      for (int e = -1; at >= 0 && e < 2; e += 2) { const float x = w[at].x - (float)e * 3.0f * w[at].dz, z = w[at].z + (float)e * 3.0f * w[at].dx; if (geo_work_dist(x, z) < 0.6f || wy_steep(x, z) > 0.35f || geo_river_dist(x, z, NULL) < 2.0f) continue; wy_put(WT_SHRINE, x, z, atan2f(w[at].x - x, -(w[at].z - z)) + 3.14159265f, 0.0f, 1.0f, 300.0f); break; } }
    { const GeoRiverPt *p = geo_river_points(); const int n = geo_river_count(); int had = 0; float lx = 1e9f, lz = 1e9f; for (int i = 1; i + 1 < n && had < 34; i++) {
        if (hypotf(p[i].x - wy_pc[0], p[i].z - wy_pc[1]) > 250.0f) continue; const float tx = p[i + 1].x - p[i - 1].x, tz = p[i + 1].z - p[i - 1].z, l = sqrtf(tx * tx + tz * tz) + 1e-4f; const uint32_t h = vg_hash(9900u + (uint32_t)i); const float e = vg_vnoise(p[i].x * 0.012f, p[i].z * 0.012f, 77u) < 0.5f ? 1.0f : -1.0f; float off = 2.0f; float x = 0.0f, z = 0.0f; for (int k = 0; k < 14; k++, off += 0.5f) { x = p[i].x - e * off * tz / l; z = p[i].z + e * off * tx / l; if (geo_river_dist(x, z, NULL) > 1.3f) break; }
        if (hypotf(x - lx, z - lz) < 6.5f + 3.0f * vg_h01(h) || geo_river_dist(x, z, NULL) < 1.1f || wy_steep(x, z) > 0.45f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 3.2f || geo_work_dist(x, z) < 1.2f || (wy_bridge[3] > 0.5f && hypotf(x - wy_bridge[0], z - wy_bridge[1]) < 34.0f) || fl_wood(x, z) > 0.50f || vg_h01(h + 1u) < 0.12f) continue; lx = x; lz = z; wy_put(WT_POLLARD, x, z, 6.28f * vg_h01(h + 2u), 0.0f, 0.80f + 0.35f * vg_h01(h + 3u), 900.0f); had++; }
      SDL_Log("gpu2: %d pollard willows by the brook", had); }
}
#undef FU
static void wy_hedges(void) {                           // along the edges of the parcels: once each, with a gap to get in
    const float c = wy_pc[2], s = wy_pc[3];
    for (int k = 0; k <= WY_PG; k++) for (int i = 0; i <= WY_PG; i++) for (int d = 0; d < 2; d++) {
        #define PARCEL(K, I) ((K) >= 0 && (I) >= 0 && (K) < WY_PG && (I) < WY_PG ? wy_parcel[K][I] : 0)
        const int a = PARCEL(k, i), b = d ? PARCEL(k, i - 1) : PARCEL(k - 1, i); if (!a && !b) continue; const uint32_t q = vg_hash(3300u + (uint32_t)(k * 64 + i * 2 + d)); const float r = vg_h01(q); if (a && b && r < 0.30f) continue;      // (some have no border but a change of colour)
        const float u0 = ((float)(i - WY_PG / 2) - 0.5f) * WY_PX, v0 = ((float)(k - WY_PG / 2) - 0.5f) * WY_PZ, u1 = u0 + (d ? 0.0f : WY_PX), v1 = v0 + (d ? WY_PZ : 0.0f), g = 0.35f + 0.3f * vg_h01(q + 1u), gap = d ? 1.15f / WY_PZ : 1.15f / WY_PX; const int kind = r < 0.68f ? 1 : 0;
        const float U0 = u0 + (u1 - u0) * (g - gap), V0 = v0 + (v1 - v0) * (g - gap), U1 = u0 + (u1 - u0) * (g + gap), V1 = v0 + (v1 - v0) * (g + gap);
        wy_line(wy_pc[0] + u0 * c - v0 * s, wy_pc[1] + u0 * s + v0 * c, wy_pc[0] + U0 * c - V0 * s, wy_pc[1] + U0 * s + V0 * c, kind, q); wy_line(wy_pc[0] + U1 * c - V1 * s, wy_pc[1] + U1 * s + V1 * c, wy_pc[0] + u1 * c - v1 * s, wy_pc[1] + u1 * s + v1 * c, kind, q + 7u);
        { const float gu = 0.5f * (U0 + U1), gv = 0.5f * (V0 + V1), x = wy_pc[0] + gu * c - gv * s, z = wy_pc[1] + gu * s + gv * c, yaw = atan2f(s, c) + (d ? 1.5707963f : 0.0f), ajar = vg_h01(q + 11u) < 0.35f ? 0.9f : 0.0f; if (vg_h01(q + 9u) < 0.75f && fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) > 3.4f && geo_river_dist(x, z, NULL) > 2.0f && wy_steep(x, z) < 0.5f) wy_put(WT_GATE, x + 1.0f * (1.0f - cosf(ajar)) * cosf(yaw), z + 1.0f * (1.0f - cosf(ajar)) * sinf(yaw), yaw + ajar, 2.0f, 1.0f, 330.0f); }      // (some have been left open)
        #undef PARCEL
    }
    for (int e = 0; e < wy_nreaped; e++) { const float *f = wy_field[wy_reaped[e]]; const int nu = (int)(2.0f * f[2] / 8.0f), nv = (int)(2.0f * f[3] / 8.0f); for (int k = 0; k < nu * nv; k++) { const uint32_t q = vg_hash(5100u + (uint32_t)(e * 97 + k)); if (vg_h01(q) < 0.14f) continue;      // (in rows, as the reapers came through)
        const float u = 8.0f * ((float)(k % nu) - 0.5f * (float)(nu - 1)) + 1.6f * (vg_h01(q + 1u) - 0.5f), v = 8.0f * ((float)(k / nu) - 0.5f * (float)(nv - 1)) + 0.8f * (vg_h01(q + 2u) - 0.5f); wy_put(WT_SHOCK, f[0] + u * f[4] - v * f[5], f[1] + u * f[5] + v * f[4], 6.28f * vg_h01(q + 3u), 0.0f, 0.9f + 0.2f * vg_h01(q + 4u), 420.0f); } }
    for (int i = 1; i < wy_nfield; i++) if (wy_field[i][6] == (float)WF_PLOUGHED || wy_field[i][6] == (float)WF_GREEN || wy_field[i][6] == (float)WF_GRAIN) { const float *f = wy_field[i]; const uint32_t q = vg_hash(5700u + (uint32_t)i); const float a = vg_h01(q) < 0.5f ? 1.0f : -1.0f, b = vg_h01(q + 1u) < 0.5f ? 1.0f : -1.0f, u = a * (f[2] - 1.6f), v = b * (f[3] - 1.4f); wy_put(WT_CAIRN, f[0] + u * f[4] - v * f[5], f[1] + u * f[5] + v * f[4], f[4] > 0.7f ? 0.2f : 1.4f, 2.0f, 0.9f + 0.3f * vg_h01(q + 2u), 420.0f); }      // (what the plough turned up lies in a corner)
    for (int i = 0; i < wy_nfield; i++) { bool cut = false; for (int e = 0; e < wy_nreaped; e++) cut |= wy_reaped[e] == i; if (wy_field[i][6] == (float)WF_HAY && i && !cut) for (int k = 0; k < 6; k++) { const float *f = wy_field[i], u = f[2] * 0.72f * (float)(k % 3 - 1), v = f[3] * (k / 3 ? 0.42f : -0.42f), j = vg_h01(vg_hash((uint32_t)(i * 9 + k))); if (j < 0.25f) continue; wy_put(WT_HAY, f[0] + (u + 3.0f * j) * f[4] - v * f[5], f[1] + (u + 3.0f * j) * f[5] + v * f[4], 6.28f * j, 0.0f, 0.8f + 0.3f * j, 420.0f); } }
    for (int i = 0; i < wy_ngarden; i++) {              // a garden: rails on three sides, an apple tree or two
        const float *f = wy_garden[i], C = cosf(f[2]), S = sinf(f[2]), a = 5.2f, b = 4.3f; const uint32_t q = vg_hash(4400u + (uint32_t)i); 
        #define GX(U, V) f[0] + (U) * C - (V) * S, f[1] + (U) * S + (V) * C
        const int kind = vg_h01(q) < 0.4f ? 1 : 2; wy_line(GX(-a, b), GX(-a, -b), kind, q); wy_line(GX(-a, -b), GX(a, -b), kind, q + 1u); wy_line(GX(a, -b), GX(a, b), kind, q + 2u);
        for (int e = 0; e < 2; e++) if (vg_h01(q + 5u + (uint32_t)e) < 0.7f) { const float u = e ? 3.0f : -2.6f, v = e ? -1.8f : 1.0f; wy_put(WT_APPLE + (int)(4.99f * vg_h01(q + 13u + (uint32_t)e)), f[0] + u * C - v * S, f[1] + u * S + v * C, 6.28f * vg_h01(q + 9u), 0.0f, 0.78f + 0.24f * vg_h01(q + 11u + (uint32_t)e), 900.0f); }
        #undef GX
    }
}
static void wy_farmyard(void) {                         // the barn, a paddock with a dry stone wall round it, a fence along the road
    const float X = wy_farm[0], Z = wy_farm[1], yaw = wy_farm[2], c = cosf(yaw), s = sinf(yaw);
    wy_put(WT_BARN, X, Z, yaw, 0.0f, 1.0f, 1400.0f);
    { float lo = 1e9f; for (int i = 0; i < 9; i++) { const float a = 5.0f * (float)(i % 3 - 1), b = 3.5f * (float)(i / 3 - 1); lo = fminf(lo, wy_mesh(X + a * c - b * s, Z + a * s + b * c)); } wy_thing[wy_nthing - 1].y = lo + 0.10f; }
    const float px = wy_paddock[0], pz = wy_paddock[1]; int gate = 0; float near_ = 1e9f;
    for (int i = 0; i < wy_nwall; i++) { const float *a = wy_wall[i], *b = wy_wall[(i + 1) % wy_nwall], mx = 0.5f * (a[0] + b[0]) - X, mz = 0.5f * (a[2] + b[2]) - Z, d = mx * mx + mz * mz; if (d < near_) { near_ = d; gate = i; } }      // (the gate is where one comes from the barn)
    for (int i = 0; i < wy_nwall; i++) {
        const float *a = wy_wall[i], *b = wy_wall[(i + 1) % wy_nwall], dx = b[0] - a[0], dz = b[2] - a[2], l = sqrtf(dx * dx + dz * dz), mx = 0.5f * (a[0] + b[0]), mz = 0.5f * (a[2] + b[2]);
        if (fabsf(geo_way_dist(mx, mz, GEO_ROAD, NULL)) > 2.6f && geo_river_dist(mx, mz, NULL) > 1.0f) wy_put(i == gate ? WT_GATE : i % 3 == 1 ? WT_WALL_B : WT_WALL_A, mx, mz, atan2f(dz, dx) + (i % 2 && i != gate ? 3.14159265f : 0.0f), l, 1.0f, 520.0f);
    }
    for (int i = 0; i < 7; i++) { const float a = 2.4f * (float)i + 0.7f, r = 5.0f + 2.5f * (float)i; const float x = px + r * cosf(a), z = pz + r * sinf(a); if (wy_steep(x, z) > 0.30f || r > 0.75f * wy_paddock[2]) continue; wy_put(WT_HAY, x, z, a, 0.0f, 0.85f + 0.3f * vg_h01(vg_hash((uint32_t)i)), 420.0f); }
    const GeoWayPt *w = geo_way_points(GEO_ROAD); const int n = geo_way_count(GEO_ROAD); float lx = 1e9f, lz = 0.0f;
    for (int i = 0; i < n; i++) {                       // rails along the road, on one side, where the farm's land is; some have fallen
        const float x = w[i].x + 3.3f * w[i].dz, z = w[i].z - 3.3f * w[i].dx, d = (x - X) * (x - X) + (z - Z) * (z - Z);
        if (w[i].start || lx > 1e8f || d > 330.0f * 330.0f || d < 19.0f * 19.0f || geo_river_dist(x, z, NULL) < 1.5f || geo_work_dist(x, z) < 1.0f || (wy_hamlet[3] > 0.5f && hypotf(x - wy_hamlet[0], z - wy_hamlet[1]) < 75.0f) || fl_wood(x, z) > 0.56f) { lx = x; lz = z; if (d > 330.0f * 330.0f) lx = 1e9f; continue; }
        const float dx = x - lx, dz = z - lz, l = sqrtf(dx * dx + dz * dz); if (l < 2.95f) continue;
        const float r = vg_h01(vg_hash((uint32_t)i + 900u)), mx = 0.5f * (x + lx), mz = 0.5f * (z + lz);
        if (l < 4.2f && r > 0.05f && ((mx - px) * (mx - px) + (mz - pz) * (mz - pz) > 40.0f * 40.0f)) { if (wy_steep(mx, mz) < 0.75f) wy_put(r < 0.20f ? WT_FENCE_B : WT_FENCE_A, mx, mz, atan2f(dz, dx), l, 1.0f, 330.0f); }
        lx = x; lz = z;
    }
}
// where a road or a trail runs along a drop, rails on that side, so that nobody and no cart goes over the edge at night; with gaps, for they rot
static void wy_guard(void) {
    for (int kind = 0; kind < 2; kind++) { const GeoWayPt *w = geo_way_points(kind ? GEO_TRAIL : GEO_ROAD); const int n = geo_way_count(kind ? GEO_TRAIL : GEO_ROAD); const float side = kind ? 1.7f : 3.1f; int made = 0;
        for (int e = -1; e <= 1; e += 2) { float lx = 1e9f, lz = 0.0f; for (int i = 0; i < n && made < (kind ? 220 : 420); i++) {
            const float ox = (float)e * w[i].dz, oz = -(float)e * w[i].dx, x = w[i].x + side * ox, z = w[i].z + side * oz, h = geo_terrain_height(x, z), drop = h - geo_terrain_height(x + 5.0f * ox, z + 5.0f * oz);
            const bool no = w[i].start || drop < 2.3f || h < 1.5f || h > 60.0f || vg_vnoise(x * 0.018f, z * 0.018f, 911u) < 0.40f || geo_river_dist(x, z, NULL) < 1.5f || geo_work_dist(x, z) < 1.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 2.6f || fabsf(geo_way_dist(x, z, GEO_TRAIL, NULL)) < 1.2f || pl_near(x, z, 2.0f) || wy_steep(x, z) > 0.7f || (geo_cave_count() && geo_cave_dist(x, z, NULL) < 5.0f);
            if (no) { lx = 1e9f; continue; } if (lx > 1e8f) { lx = x; lz = z; continue; } const float dx = x - lx, dz = z - lz, l = sqrtf(dx * dx + dz * dz); if (l < 2.95f) continue; const float r = vg_h01(vg_hash((uint32_t)(i * 2 + kind) + 1900u));
            bool there = false; const float mx = 0.5f * (x + lx), mz = 0.5f * (z + lz); for (int k = 0; k < wy_nthing && !there; k++) there = fabsf(wy_thing[k].x - mx) < 24.0f && fabsf(wy_thing[k].z - mz) < 24.0f && !wt_soft(wy_thing[k].name) && wy_from(&wy_thing[k], mx, mz) < 0.7f;
            if (l < 4.2f && r > 0.06f && !there) { wy_put(r < 0.18f ? WT_FENCE_B : WT_FENCE_A, mx, mz, atan2f(dz, dx), l, 1.0f, 330.0f); made++; }
            lx = x; lz = z; } } if (made) SDL_Log("gpu2: %d rails beside a drop, along the %s", made, kind ? "trails" : "road"); }
}
// a fence of one or two pieces keeps nobody in or out: it goes on at both ends, as the land allows; where not even three will stand, none does
static bool wy_rail(int i) { return wy_thing[i].name == WT_FENCE_A || wy_thing[i].name == WT_FENCE_B || wy_thing[i].name == WT_GATE; }
static void wy_chain(void) {
    static uint8_t seen[WY_THINGS]; memset(seen, 0, sizeof seen); int more = 0, less = 0; const float L = 3.05f; const int n0 = wy_nthing;
    for (int i = 0; i < n0; i++) {
        if (seen[i] || !wy_rail(i) || wy_thing[i].name == WT_GATE) continue; int run[64], n = 1; run[0] = i; seen[i] = 1;      // (what hangs together)
        for (int a = 0; a < n; a++) for (int k = 0; k < n0 && n < 64; k++) if (!seen[k] && wy_rail(k) && hypotf(wy_thing[k].x - wy_thing[run[a]].x, wy_thing[k].z - wy_thing[run[a]].z) < 4.4f) { seen[k] = 1; run[n++] = k; }
        if (n >= 4) continue; int made = 0;
        for (int a = 0; a < n; a++) for (int e = -1; e <= 1; e += 2) {
            const WyThing t = wy_thing[run[a]]; float yaw = t.yaw, x = t.x, z = t.z; const float bend = 0.16f * (vg_h01(vg_hash((uint32_t)(run[a] * 2 + e + 1) + 5200u)) - 0.5f); bool end = true;
            for (int b = 0; b < n && end; b++) end = b == a || hypotf(wy_thing[run[b]].x - x - (float)e * L * cosf(yaw), wy_thing[run[b]].z - z - (float)e * L * sinf(yaw)) > 2.2f; if (!end) continue;
            for (int k = 0; k < 3; k++) {
                const float c0 = cosf(yaw), s0 = sinf(yaw), y1 = yaw + bend, x1 = x + (float)e * 0.5f * L * (c0 + cosf(y1)), z1 = z + (float)e * 0.5f * L * (s0 + sinf(y1)); bool free_ = wy_steep(x1, z1) < 0.7f && geo_terrain_height(x1, z1) > 0.6f && geo_river_dist(x1, z1, NULL) > 1.5f && fabsf(geo_way_dist(x1, z1, GEO_ROAD, NULL)) > 2.6f && geo_work_dist(x1, z1) > 1.0f;
                for (int q = 0; q < wy_nthing && free_; q++) free_ = wy_rail(q) || fabsf(wy_thing[q].x - x1) > 24.0f || fabsf(wy_thing[q].z - z1) > 24.0f || wt_soft(wy_thing[q].name) || wy_from(&wy_thing[q], x1, z1) > 1.7f;
                if (!free_) break; wy_put(k == 2 ? WT_FENCE_B : WT_FENCE_A, x1, z1, y1, L, 1.0f, 330.0f); x = x1; z = z1; yaw = y1; made++; } }
        if (n + made < 3) for (int a = 0; a < n; a++) { if (wy_thing[run[a]].name == WT_GATE) continue; wy_thing[run[a]].x = 1e6f; less++; } more += made;
    }
    int w = 0; for (int i = 0; i < wy_nthing; i++) if (wy_thing[i].x < 9e5f) wy_thing[w++] = wy_thing[i]; wy_nthing = w; if (more || less) SDL_Log("gpu2: lone pieces of fence: %d put beside them, %d taken away", more, less);
}
// ---- time: what people left long ago, and what has grown there since (world.c: castle, croft, stones)
static WySite wy_oldw[4];
static float wy_above(float x, float z, float r) { float m = 0.0f; for (int i = 0; i < 12; i++) { const float a = 6.2831853f * (float)i / 12.0f; m += geo_terrain_height(x + r * cosf(a), z + r * sinf(a)) / 12.0f; } return geo_terrain_height(x, z) - m; }      // how far a place stands over the land around it
static void wy_old_sites(void) {                        // where: before the land is finished, because the yards are levelled ground
    const float *P[4] = { wo.castle, wo.croft, wo.stones, wo.abbey };
    for (int k = 0; k < 4; k++) {
        wy_old[k][3] = 0.0f; const float R = P[k][2]; if (R <= 0.0f) continue; const int n = (int)(R / 8.0f); float best = 1e9f;
        for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
            const float x = P[k][0] + 8.0f * (float)a, z = P[k][1] + 8.0f * (float)b, h = geo_terrain_height(x, z), wood = fl_wood(x, z); if (a * a + b * b > n * n || h < 2.5f || h > 52.0f) continue;
            const float r = k == 0 ? 20.0f : k == 3 ? 17.0f : 13.0f; if (geo_work_dist(x, z) < r + 4.0f || geo_river_dist(x, z, NULL) < r + 2.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < r + 3.0f) continue;
            const float yaw = 6.2831853f * vg_h01(vg_hash(8100u + (uint32_t)k)); const WySite s = k == 0 ? wy_site(x, z, yaw, 13.0f, 13.0f, 10.0f, 0.10f) : k == 3 ? wy_site(x, z, yaw, 13.0f, 8.0f, 9.0f, 0.03f) : k == 1 ? wy_site(x, z, yaw, 5.6f, 3.8f, 6.0f, 0.0f) : wy_site(x, z, yaw, 9.0f, 9.0f, 8.0f, 0.14f);
            const float v = k == 3 ? 1.6f * s.work + 14.0f * fabsf(wood - 0.47f) - 0.3f * fminf(wy_above(x, z, 60.0f), 8.0f) : k == 0 ? 1.1f * s.work - 0.55f * fminf(wy_above(x, z, 60.0f), 14.0f) + 8.0f * fabsf(wood - 0.50f) : k == 1 ? s.work + 22.0f * fabsf(wood - 0.53f) : 2.0f * s.work - 0.4f * fminf(wy_above(x, z, 45.0f), 5.0f) + 20.0f * fmaxf(wood - 0.46f, 0.0f);
            if (v < best) { best = v; wy_oldw[k] = s; }
        }
        if (best > 1e8f || (k != 2 && !geo_work_add(&wy_oldw[k].w))) { SDL_Log("gpu2: no place for %s", k == 0 ? "the castle" : k == 1 ? "the croft" : k == 3 ? "the church" : "the stones"); continue; }
        wy_old[k][0] = wy_oldw[k].w.x; wy_old[k][1] = wy_oldw[k].w.z; wy_old[k][2] = k == 0 ? 36.0f : 24.0f; wy_old[k][3] = 1.0f;
        SDL_Log("gpu2: %s at %.0f %.0f (%.1f m of digging, %.0f m over the land)", k == 0 ? "a ruined castle" : k == 1 ? "an old croft" : k == 3 ? "a ruined church" : "standing stones", (double)wy_old[k][0], (double)wy_old[k][1], (double)wy_oldw[k].work, (double)wy_above(wy_old[k][0], wy_old[k][1], 50.0f));
    }
}
static void wy_stand(int name, float x, float z, float yaw, float r, float scale, float far_) {      // upright, its foot on the lowest ground under it
    float lo = 1e9f; for (int i = 0; i < 5; i++) lo = fminf(lo, wy_mesh(x + (i == 1 ? r : i == 2 ? -r : 0.0f) * cosf(yaw) - (i == 3 ? 0.4f : i == 4 ? -0.4f : 0.0f) * sinf(yaw), z + (i == 1 ? r : i == 2 ? -r : 0.0f) * sinf(yaw) + (i == 3 ? 0.4f : i == 4 ? -0.4f : 0.0f) * cosf(yaw)));
    if (wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ x, z, lo + 0.04f, yaw, 0.0f, scale, far_, name };
}
static void wy_grown(float X, float Z, float r0, float r1, int n, uint32_t seed) {      // what has come back by itself: brambles and ferns against the walls, thorn and birch where there is room
    const int first = wy_nthing;
    for (int i = 0, t = 0; i < n && t < n * 8; t++) {
        const uint32_t q = vg_hash(seed * 131u + (uint32_t)t); const float a = 6.2831853f * vg_h01(q), r = r0 + (r1 - r0) * sqrtf(vg_h01(q + 1u)), x = X + r * cosf(a), z = Z + r * sinf(a), u = vg_h01(q + 2u); float d = 1e9f, e = 1e9f;
        for (int k = 0; k < wy_nthing; k++) if (fabsf(wy_thing[k].x - x) < 14.0f && fabsf(wy_thing[k].z - z) < 14.0f) { if (k < first) d = fminf(d, wy_from(&wy_thing[k], x, z)); else e = fminf(e, hypotf(wy_thing[k].x - x, wy_thing[k].z - z)); }
        const int name = d < 1.3f ? (u < 0.5f ? WT_HEDGE_C : WT_FERN) : d < 3.0f ? (u < 0.45f ? WT_FERN : u < 0.75f ? WT_HEDGE_C : WT_HEDGE_B) : u < 0.42f ? WT_BIRCH : u < 0.70f ? WT_HEDGE_B : WT_HEDGE_A;
        if (d < 0.35f || e < (name == WT_BIRCH ? 4.0f : 1.6f) || wy_steep(x, z) > 0.8f) continue;
        const float s = vg_h01(q + 3u); wy_put(name, x, z, 6.28f * vg_h01(q + 4u), 0.0f, name == WT_BIRCH ? 0.55f + 0.45f * s : name == WT_FERN ? 1.5f + 0.8f * s : name == WT_HEDGE_C ? 0.7f + 0.5f * s : 0.55f + 0.4f * s, name == WT_FERN ? 160.0f : 900.0f); wy_thing[wy_nthing - 1].y -= 0.05f; i++;
    }
}
#define WY_WATER -2.0f                  // where the lakes stand (R_WATER0 in gpu.c)
static void wy_jetty(void) {                            // by the lake: where the shore is gentle, the water soon deep enough for a boat, and open
    wy_pier[3] = 0.0f; const float R = wo.jetty[2]; if (R <= 0.0f) return; const int n = (int)(R / 3.0f); float best = 1e9f;
    for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
        const float x = wo.jetty[0] + 3.0f * (float)a, z = wo.jetty[1] + 3.0f * (float)b, h = geo_terrain_height(x, z) - WY_WATER; if (a * a + b * b > n * n || h < 0.25f || h > 0.75f || geo_river_dist(x, z, NULL) < 9.0f) continue;
        for (int i = 0; i < 16; i++) {
            const float an = 0.3927f * (float)i, c = cosf(an), s = sinf(an), h4 = geo_terrain_height(x + 5.0f * c, z + 5.0f * s) - WY_WATER, h9 = geo_terrain_height(x + 10.0f * c, z + 10.0f * s) - WY_WATER, h15 = geo_terrain_height(x + 16.0f * c, z + 16.0f * s) - WY_WATER, h30 = geo_terrain_height(x + 34.0f * c, z + 34.0f * s) - WY_WATER, in = geo_terrain_height(x - 8.0f * c, z - 8.0f * s) - WY_WATER;
            if (h9 > -0.4f || h15 > -0.8f || h15 < -3.2f || h30 > -1.0f || in > 3.0f || in < 0.4f) continue;
            const float v = 0.03f * hypotf(x - wo.jetty[0], z - wo.jetty[1]) + fabsf(h15 + 1.6f) + fmaxf(h4, 0.0f) * 2.0f + 0.5f * in + 0.2f * vg_h01(vg_hash((uint32_t)(i * 977 + a * 31 + b * 1009)));
            if (v < best) { best = v; wy_pier[0] = x; wy_pier[1] = z; wy_pier[2] = an; }
        }
    }
    if (best > 1e8f) { SDL_Log("gpu2: no shore for the jetty"); return; }
    wy_pier[3] = 1.0f; const float X = wy_pier[0], Z = wy_pier[1], c = cosf(wy_pier[2]), s = sinf(wy_pier[2]); const int many = (int)wo.jetty[3];
    if (wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ X - 0.6f * c, Z - 0.6f * s, WY_WATER, wy_pier[2], 0.0f, 1.0f, 1200.0f, WT_JETTY };
    for (int i = 0; i < many && wy_nthing + 2 < WY_THINGS; i++) {
        const uint32_t q = vg_hash(8900u + (uint32_t)i); const bool up = i % 3 == 2; const float side = i & 1 ? 1.0f : -1.0f;
        if (!up) { const float l = 12.6f - 2.6f * (float)(i % 3) - 5.0f * (float)(i / 3), w = side * (1.75f + 0.25f * vg_h01(q)), x = X + l * c - w * s, z = Z + l * s + w * c; if (geo_terrain_height(x, z) > WY_WATER - 0.35f) continue; wy_thing[wy_nthing++] = (WyThing){ x, z, WY_WATER + 0.03f, wy_pier[2] + 0.12f * (vg_h01(q + 1u) - 0.5f) + (vg_h01(q + 2u) < 0.5f ? 3.14159f : 0.0f), 0.0f, 0.94f + 0.1f * vg_h01(q + 3u), 800.0f, WT_BOAT }; }
        else {                                          // drawn up on the shore
            const float w = side * (5.5f + 1.5f * (float)(i / 3)), l = -1.6f, x = X + l * c - w * s, z = Z + l * s + w * c, yaw = wy_pier[2] + 3.14159f + 0.5f * (vg_h01(q) - 0.5f), e = 1.6f, y0 = wy_mesh(x - e * cosf(yaw), z - e * sinf(yaw)), y1 = wy_mesh(x + e * cosf(yaw), z + e * sinf(yaw)); if (fminf(y0, y1) < WY_WATER - 0.1f) continue;
            wy_thing[wy_nthing++] = (WyThing){ x, z, 0.5f * (y0 + y1) + 0.14f, yaw, (y1 - y0) / (2.0f * e), 1.0f, 800.0f, WT_BOAT };
        }
    }
    { const float l = -7.0f, w = -6.0f, x = X + l * c - w * s, z = Z + l * s + w * c; if (wy_steep(x, z) < 0.35f && geo_way_dist(x, z, GEO_ROAD, NULL) > 3.0f && geo_work_dist(x, z) > 2.0f && wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ x, z, wy_mesh(x, z), wy_pier[2] + 1.35f, 0.0f, 1.0f, 300.0f, WT_NETS }; }
    SDL_Log("gpu2: a jetty at %.0f %.0f", (double)X, (double)Z);
}
// stones that have come down round a building: n heaps between r0 and r1 from its middle, not in its doors, on the road or in the water
static void wy_debris(float X, float Z, float r0, float r1, int n, uint32_t seed) {
    for (int i = 0, t = 0; i < n && t < n * 10; t++) {
        const uint32_t q = vg_hash(seed * 137u + (uint32_t)t); const float a = 6.2831853f * vg_h01(q), r = r0 + (r1 - r0) * vg_h01(q + 1u), x = X + r * cosf(a), z = Z + r * sinf(a), u = vg_h01(q + 2u); float d = 1e9f;
        if (wy_steep(x, z) > 0.55f || geo_terrain_height(x, z) < 0.4f || geo_river_dist(x, z, NULL) < 3.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 3.6f) continue;
        for (int k = 0; k < wy_nthing; k++) if (fabsf(wy_thing[k].x - x) < 14.0f && fabsf(wy_thing[k].z - z) < 14.0f) d = fminf(d, wy_from(&wy_thing[k], x, z)); if (d < 1.1f) continue;
        const float s = 0.55f + 0.5f * vg_h01(q + 3u); wy_stand(u < 0.52f ? WT_BLOCKS_A : u < 0.72f ? WT_BLOCKS_B : WT_RUBBLE, x, z, 6.28f * vg_h01(q + 4u), 1.2f, s, 420.0f); if (wy_nthing) wy_thing[wy_nthing - 1].y -= 0.10f; i++;
    }
}
// the small ruins (world.c: ruins): what is left of a tower, a corner of a house, a row of pillars, one wall of a chapel, a cottage; each where the land is level enough, away from the others and from what is in use
static void wy_small_ruins(void) {
    const float *R = wo.ruins; int want = (int)R[3], have = 0; if (want > WY_OLD - 4) want = WY_OLD - 4;
    for (int t = 0; t < 16000 && have < want; t++) {
        const uint32_t q = vg_hash(8900u + (uint32_t)t * 7u); const float a = 6.2831853f * vg_h01(q), r = R[2] * sqrtf(vg_h01(q + 1u)), x = R[0] + r * cosf(a), z = R[1] + r * sinf(a), h = geo_terrain_height(x, z); if (h < 2.5f || h > 48.0f) continue;
        float lo = h, hi = h; for (int i = 0; i < 12; i++) { const float e = geo_terrain_height(x + 7.0f * cosf(0.5236f * (float)i), z + 7.0f * sinf(0.5236f * (float)i)); lo = fminf(lo, e); hi = fmaxf(hi, e); } if (hi - lo > (t < 5000 ? 1.8f : t < 10000 ? 2.6f : 3.4f)) continue;
        if (geo_work_dist(x, z) < 16.0f || geo_river_dist(x, z, NULL) < 12.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 9.0f || geo_burnt(x, z) > 0.05f || geo_coast(x, z) < 0.9f || fl_wood(x, z) > 0.62f) continue; { GeoCavePt cp; if (geo_cave_dist(x, z, &cp) < 12.0f) continue; }
        bool free_ = true; for (int k = 0; k < WY_OLD && free_; k++) if (wy_old[k][3] > 0.5f) free_ = hypotf(wy_old[k][0] - x, wy_old[k][1] - z) > (k < 4 ? 60.0f : (t < 6000 ? 0.45f : 0.22f) * R[2] / sqrtf((float)want + 1.0f) + 26.0f); for (int i = 0; i < wy_nfield && free_; i++) free_ = hypotf(wy_field[i][0] - x, wy_field[i][1] - z) > fmaxf(wy_field[i][2], wy_field[i][3]) + 12.0f; if (!free_ || geo_downs_at(x, z) > 0.0f) continue;
        const float yaw = 6.2831853f * vg_h01(q + 2u), c = cosf(yaw), s = sinf(yaw); const int kind = have % 5; float *o = wy_old[4 + have]; o[0] = x; o[1] = z; o[2] = 15.0f; o[3] = 1.0f; have++;
        #define OX(U, V) x + (U) * c - (V) * s, z + (U) * s + (V) * c
        if (kind == 0) { wy_stand(WT_STUMP, x, z, yaw, 3.0f, 1.0f, 1500.0f); wy_stand(WT_STUB, OX(-0.6f, 6.6f), yaw + 1.65f, 2.6f, 1.0f, 900.0f); }
        else if (kind == 1) { wy_stand(WT_ABBEY_C, x, z, yaw, 5.0f, 0.9f, 1600.0f); wy_stand(WT_STUB, OX(5.6f, -3.6f), yaw - 1.5707963f, 2.6f, 1.0f, 900.0f); }
        else if (kind == 2) { for (int i = 0; i < 6; i++) for (int e = -1; e <= 1; e += 2) { const float p = vg_h01(q + 20u + (uint32_t)(i * 2 + (e > 0))); if (p < 0.22f) continue; wy_stand(p > 0.70f ? WT_PILLAR_B : p > 0.36f ? WT_PILLAR_A : WT_BLOCKS_B, OX(3.1f * ((float)i - 2.5f), 2.9f * (float)e), 6.0f * p, 0.6f, p > 0.36f ? 0.92f + 0.14f * p : 0.6f, 900.0f); } }
        else if (kind == 3) { wy_stand(WT_STUB, x, z, yaw, 2.6f, 1.0f, 900.0f); wy_stand(WT_STUB, OX(3.2f, -3.0f), yaw - 1.5707963f, 2.6f, 1.05f, 900.0f); wy_stand(WT_CURTAIN_B, OX(-6.6f, -0.1f), yaw, 3.4f, 0.8f, 1200.0f); }
        else wy_stand(WT_CROFT, x, z, yaw, 4.2f, 0.95f, 900.0f);
        #undef OX
        wy_debris(x, z, 2.0f, 11.0f, 6, 9100u + (uint32_t)have); wy_grown(x, z, 1.5f, 12.0f, 14, 9200u + (uint32_t)have);
    }
    if (R[3] > 0.5f) SDL_Log("gpu2: %d small ruins", have);
}
// the mill: where a bank stands a little over the brook and falls to it on one side only, by its fastest water. Nothing is dug: its foot reaches down
static void wy_mill_on(float *mill, int name, float R, const float *off_) {      // (off_: the other one, which it must not stand beside)
    mill[3] = 0.0f; if (R <= 0.0f) return; int at = -1; const GeoRiverPt *p = geo_river_points(); float best = 1e9f, by = 0.0f, bw = 0.0f, turn = 1.0f;
    for (int i = 8; i + 8 < geo_river_count(); i += 2) {
        const GeoRiverPt *q = &p[i]; if (q->lava || q->pond || p[i - 8].s > q->s || p[i + 8].s < q->s || hypotf(q->x - wo.mill[0], q->z - wo.mill[1]) > R || (off_ && hypotf(q->x - off_[0], q->z - off_[1]) < 55.0f)) continue;
        for (int e = -1; e <= 1; e += 2) {                      // (e: on which bank)
            const float nx = -q->dz * (float)e, nz = q->dx * (float)e, off = q->w + 4.0f, x = q->x + nx * off, z = q->z + nz * off, yaw = atan2f(nx, -nz); float lo = 1e9f, hi = -1e9f; const float c = cosf(yaw), s = sinf(yaw);
            for (int k = 0; k < 9; k++) { const float u = 3.8f * (float)(k % 3 - 1), v = 2.9f * (float)(k / 3 - 1) - 0.6f, h = geo_terrain_height(x + u * c - v * s, z + u * s + v * c); lo = fminf(lo, h); hi = fmaxf(hi, h); }
            if (hi - lo > 2.2f || geo_work_dist(x, z) < 6.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 6.0f || fabsf(p[i - 8].dx * q->dz - p[i - 8].dz * q->dx) > 0.35f) continue;
            const float v = (hi - lo) + 1.5f * fabsf(hi - q->y - 1.0f) - 12.0f * fminf(q->slope, 0.08f) + 0.01f * hypotf(q->x - wo.mill[0], q->z - wo.mill[1]) + 8.0f * fmaxf(fl_wood(x, z) - 0.52f, 0.0f); if (v < best) { best = v; at = i; mill[0] = x - nx * 0.9f; mill[1] = z - nz * 0.9f; mill[2] = yaw;      /* (the bank is judged a little further back: the wheel has to hang over the water) */ by = q->y; bw = hi; turn = (float)e;      /* (the water pushes the lowest boards along: on the other bank the wheel turns the other way) */ }
        }
    }
    if (best > 1e8f) { SDL_Log("gpu2: no bank for the %s", WT_NAME[name]); return; }
    const float X = mill[0], Z = mill[1], c = cosf(mill[2]), s = sinf(mill[2]), v = 2.9f + 0.95f; mill[3] = 1.0f; const float y = fmaxf(bw - 0.10f, by + 0.5f);
    if (wy_nthing + 1 < WY_THINGS) { wy_thing[wy_nthing++] = (WyThing){ X, Z, y, mill[2], 0.0f, 1.0f, 1500.0f, name }; wy_thing[wy_nthing++] = (WyThing){ X - v * s, Z + v * c, by + 1.72f, mill[2], 0.001f * turn, 1.0f, 700.0f, WT_WHEEL }; }
    wy_field_add(X, Z, name == WT_HAMMER ? 4.2f : 3.9f, 3.0f, mill[2], WF_YARD);      // (no grass on its floor)
    SDL_Log("gpu2: a %s at %.0f %.0f, %.1f m over the brook", WT_NAME[name], (double)X, (double)Z, (double)(y - by));
    // a weir above it: it keeps the water high for the wheel
    int k = at; while (k > 4 && p[at].s - p[k].s < 15.0f) k--; const GeoRiverPt *q = &p[k]; const float yaw = atan2f(-q->dx, q->dz), S = fminf(fmaxf((2.0f * q->w + 0.9f) / 7.0f, 0.5f), 1.5f);
    if (p[at].s - q->s > 10.0f && !q->lava && !q->pond && q->slope < 0.12f && wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ q->x, q->z, q->y, yaw, 0.0f, S, 600.0f, WT_WEIR };
}
// the mill by the village, and another one further along the same water, whose wheel lifts hammers
static void wy_milled(void) { wy_mill_on(wy_mill, WT_MILL, wo.mill[2], NULL); wy_hammer[3] = 0.0f; if (wy_mill[3] > 0.5f) wy_mill_on(wy_hammer, WT_HAMMER, 3.0f * wo.mill[2], wy_mill); }
// the shelf: where the waves have cut a level step into the shore. Laid along the water's edge, where the least has to be moved; its pools are hollows in the near rock (src/ground.c) that hold water of their own (terrain.glsl)
static float wy_pool_u(const float *p, float x, float z) { return hypotf(x - p[0], z - p[1]) / p[2] * (1.0f + 0.55f * (vg_vnoise(x * 0.8f, z * 0.8f, 57u) - 0.5f)); }      // (0 in its middle, 1 at its edge, which is not round)
static void wy_shelved(void) {
    memset(wy_shelf, 0, sizeof wy_shelf); wy_npool = 0; const float R = wo.shelf[2], HX = 13.0f, HZ = 6.0f, Y = WY_WATER + 0.95f; if (R <= 0.0f) return; float best = 1e9f; GeoWork g = { 0 };
    for (int i = 0; i < 60000; i++) {
        const float a = 2.39996f * (float)i, d = R * sqrtf((float)i / 60000.0f), x = wo.shelf[0] + d * cosf(a), z = wo.shelf[1] + d * sinf(a), h = geo_terrain_height(x, z); if (h < Y - 0.7f || h > Y + 0.9f) continue;
        const float gx = geo_terrain_height(x + 5.0f, z) - geo_terrain_height(x - 5.0f, z), gz = geo_terrain_height(x, z + 5.0f) - geo_terrain_height(x, z - 5.0f), l = sqrtf(gx * gx + gz * gz); if (l < 0.3f) continue; const float ux = gx / l, uz = gz / l;      // (u: up the shore)
        float dig = 0.0f; for (int k = 0; k < 15; k++) { const float u = HZ * (float)(k / 5 - 1), v = HX * 0.5f * (float)(k % 5 - 2); dig += fabsf(geo_terrain_height(x + u * ux - v * uz, z + u * uz + v * ux) - Y) / 15.0f; }
        const float back = geo_terrain_height(x + 16.0f * ux, z + 16.0f * uz), sea = geo_terrain_height(x - 22.0f * ux, z - 22.0f * uz), v = dig - 0.10f * fminf(fmaxf(back - Y, 0.0f), 12.0f) + 0.5f * fmaxf(sea - WY_WATER + 0.8f, 0.0f) + 0.002f * d; if (v < best && dig < 2.6f) { best = v; g = (GeoWork){ x, z, atan2f(ux, -uz), HX, HZ, 8.0f, Y, -0.012f * -ux, -0.012f * -uz }; }
    }
    if (best > 1e8f || !geo_work_add(&g)) { SDL_Log("gpu2: no place for a rock shelf"); return; }
    const float c = cosf(g.yaw), s = sinf(g.yaw); wy_shelf[0] = g.x; wy_shelf[1] = g.z; wy_shelf[2] = c; wy_shelf[3] = s; wy_shelf[4] = HX; wy_shelf[5] = HZ; wy_shelf[6] = Y; wy_field_add(g.x, g.z, HX + 2.5f, HZ + 3.0f, g.yaw, WF_SHELF);
    for (int t = 0; t < 400 && wy_npool < 8; t++) {
        const uint32_t q = vg_hash(12100u + (uint32_t)t); const float r = wy_npool == 0 ? 2.5f : 1.05f + 1.0f * vg_h01(q), u = (HX - r) * (2.0f * vg_h01(q + 1u) - 1.0f) * (wy_npool ? 1.0f : 0.25f), v = (HZ - r) * (2.0f * vg_h01(q + 2u) - 1.0f) * (wy_npool ? 1.0f : 0.3f), x = g.x + u * c - v * s, z = g.z + u * s + v * c; bool free_ = true;
        for (int k = 0; k < wy_npool && free_; k++) free_ = hypotf(wy_pool[k][0] - x, wy_pool[k][1] - z) > wy_pool[k][2] + r + 0.55f; if (!free_) continue;
        float *p = wy_pool[wy_npool++]; p[0] = x; p[1] = z; p[2] = r; p[3] = Y + g.gx * (x - g.x) + g.gz * (z - g.z) - 0.14f; p[4] = 0.30f + 0.16f * r;
        const int n = 4 + (int)(7.0f * r); for (int k = 0; k < n && wy_nthing < WY_THINGS; k++) {      // what lives there: stars on the bed, anemones on the sides, mussels at the edge
            const uint32_t e = vg_hash(q + 40u + (uint32_t)k); const float a = 6.2831853f * vg_h01(e), w = vg_h01(e + 1u), f = k < 2 ? 0.55f * w : k < 2 + (int)(2.6f * r) ? 0.50f + 0.34f * w : 0.98f + 0.06f * w; const int name = k < 2 ? WT_SEASTAR : f > 0.9f ? WT_MUSSELS : vg_h01(e + 2u) < 0.6f ? WT_ANEMONE_A : WT_ANEMONE_B;
            const float X = x + f * r * cosf(a), Z = z + f * r * sinf(a);
            wy_thing[wy_nthing++] = (WyThing){ X, Z, geo_terrain_height(X, Z) + (name == WT_SEASTAR ? 0.05f : 0.02f) /* (tree.vert sets it down on the near rock, into the pool; its fine relief stands out a few cm more) */, 6.28f * vg_h01(e + 3u), 0.0f, (name == WT_MUSSELS ? 1.0f : name == WT_SEASTAR ? 1.5f : 1.35f) * (0.75f + 0.6f * vg_h01(e + 4u)), 60.0f, name }; }
    }
    SDL_Log("gpu2: a rock shelf at %.0f %.0f with %d pools", (double)g.x, (double)g.z, wy_npool);
}
// the crypt under the church: a gallery dug from the nave's floor, open to the sky over the stair, and the masonry that stands in it (library/farm/crypt.c2: the stair goes down toward -x)
static void wy_dig_crypt(void) {
    wy_crypt[4] = 0.0f; if (wy_old[3][3] < 0.5f || wo_nshaft + 3 > 8) return; const GeoWork *w = &wy_oldw[3].w; const float c = cosf(w->yaw), s = sinf(w->yaw), ox = 0.6f, X = w->x + ox * c, Z = w->z + ox * s; float S = 1e9f;
    for (int i = 0; i < 12; i++) { const float u = -7.0f + 1.1f * (float)i; S = fminf(S, geo_terrain_height(X + u * c, Z + u * s)); } S += 0.05f; if (S < 4.5f) { SDL_Log("gpu2: the church stands too low for a crypt"); return; }
    #define CX(U) X + (U) * c, Z + (U) * s
    { GeoCavePt q[4] = { { CX(-5.9f), S - 6.3f, 4.6f, 4.4f, 0 }, { CX(-2.2f), S - 6.3f, 4.6f, 4.4f, 0 }, { CX(1.2f), S - 6.2f, 2.3f, 3.9f, 0 }, { CX(3.9f), S - 3.9f, 2.0f, 3.6f, 0 } }; geo_cave_add(q, 4); }
    for (int i = 0; i < 3; i++) { float *h = wo_shaft[wo_nshaft++]; const float p[2] = { CX(2.05f + 0.98f * (float)i) }; h[0] = p[0]; h[1] = p[1]; h[2] = 0.96f; h[3] = S - 3.6f + 0.9f * (float)i - 6.0f; }
    #undef CX
    wy_crypt[0] = X; wy_crypt[1] = Z; wy_crypt[2] = w->yaw; wy_crypt[3] = S; wy_crypt[4] = 1.0f; if (wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ X, Z, S, w->yaw, 0.0f, 1.0f, 160.0f, WT_CRYPT };
    SDL_Log("gpu2: a crypt under the church, its floor at %.1f m", (double)(S - 5.6f));
}
// sheep in the walled meadow, cows on the grass by the road (they stand in the list where they live; flora.c makes them walk)
static float wy_arch[4];                // the desert's arch: x, z, how it is turned, 1 when there is one
static void wy_desert(void) {                           // blocks that have come down from the red walls, and an arch that stands by itself between two dunes
    wy_arch[3] = 0.0f; const float *e = geo_erg(), *o = geo_oasis(0); if (e[4] < 0.5f) return; float t[3]; int n = 0;
    for (int k = 0; geo_erg_tor(k, t) && n < 150; k++) for (int i = 0, have = 0; i < 90 && have < (k ? 12 : 26); i++) {
        const uint32_t h = vg_hash(0x8ED0u + (uint32_t)(k * 128 + i)); const float a = 6.2832f * vg_h01(h), r = t[2] * (0.35f + 0.85f * vg_h01(h + 1u)), x = t[0] + r * cosf(a), z = t[1] + r * sinf(a), y = geo_terrain_height(x, z), s = wy_steep(x, z); if (s > 0.55f || y < 1.0f || geo_pan_dist(x, z) < 2.0f || geo_pond_dist(x, z, NULL) < 9.0f) continue;
        float up = 0.0f; for (int j = 0; j < 8; j++) { const float b = 0.7854f * (float)j; up = fmaxf(up, geo_terrain_height(x + 6.5f * cosf(b), z + 6.5f * sinf(b)) - y); } if (up < 4.2f) continue;      // (at the foot of a wall)
        const float u = vg_h01(h + 2u), sc = 0.22f + 1.05f * u * u; wy_stand(vg_h01(h + 3u) < 0.6f ? WT_RED_A : WT_RED_B, x, z, 6.2832f * vg_h01(h + 4u), 0.9f * sc, sc, 260.0f + 500.0f * sc); if (wy_nthing) wy_thing[wy_nthing - 1].y += 0.06f * sc - 0.12f * s; have++; n++; }
    for (int i = 0, have = 0; i < 9000 && have < 120; i++) {      // (and below the hills that stand round it)
        const uint32_t h = vg_hash(0x51ABu + (uint32_t)i); const float a = 6.2832f * vg_h01(h), r = 1.25f * e[2] * sqrtf(vg_h01(h + 1u)), x = e[0] + r * cosf(a), z = e[1] + r * sinf(a), y = geo_terrain_height(x, z), s = wy_steep(x, z); if (s > 0.60f || y < 1.0f || geo_erg_at(x, z) < 0.35f || geo_pan_dist(x, z) < 2.0f || hypotf(x - o[0], z - o[1]) < 26.0f || geo_pond_dist(x, z, NULL) < 9.0f) continue;
        float up = 0.0f; for (int j = 0; j < 8; j++) { const float b = 0.7854f * (float)j; up = fmaxf(up, geo_terrain_height(x + 7.0f * cosf(b), z + 7.0f * sinf(b)) - y); } if (up < 5.6f) continue;
        const float u = vg_h01(h + 2u), sc = 0.25f + 1.55f * u * u; wy_stand(vg_h01(h + 3u) < 0.6f ? WT_RED_A : WT_RED_B, x, z, 6.2832f * vg_h01(h + 4u), 0.9f * sc, sc, 260.0f + 500.0f * sc); if (wy_nthing) wy_thing[wy_nthing - 1].y += 0.06f * sc - 0.12f * s; have++; n++; }
    float best = 1e9f, X = 0, Z = 0; for (int i = 0; i < 2600; i++) { const uint32_t h = vg_hash(0xA3C4u + (uint32_t)i); const float a = 6.2832f * vg_h01(h), r = e[2] * 0.95f * sqrtf(vg_h01(h + 1u)), x = e[0] + r * cosf(a), z = e[1] + r * sinf(a), y = geo_terrain_height(x, z); if (y < 2.5f || geo_erg_at(x, z) < 0.95f || geo_erg_stone(x, z) > -1.0f || geo_pan_dist(x, z) < 12.0f || hypotf(x - o[0], z - o[1]) < 55.0f || (geo_oasis(1)[2] > 0.0f && geo_oasis_at(1, x, z) < 36.0f)) continue;
        float lo = 1e9f, hi = -1e9f, far_ = 0.0f; for (int j = 0; j < 12; j++) { const float b = 0.5236f * (float)j, g = geo_terrain_height(x + 9.0f * cosf(b), z + 9.0f * sinf(b)); lo = fminf(lo, g); hi = fmaxf(hi, g); far_ += geo_terrain_height(x + 45.0f * cosf(b), z + 45.0f * sinf(b)) / 12.0f; } const float v = (hi - lo) + 0.25f * (y - far_) + 0.01f * hypotf(x - e[0], z - e[1]); if (v < best) { best = v; X = x; Z = z; } }
    if (best < 4.0f) { float yaw = 0.0f, flat = 1e9f; for (int j = 0; j < 12; j++) { const float b = 0.2618f * (float)j, q = fabsf(geo_terrain_height(X + 7.5f * cosf(b), Z + 7.5f * sinf(b)) - geo_terrain_height(X - 7.5f * cosf(b), Z - 7.5f * sinf(b))); if (q < flat) { flat = q; yaw = b; } } wy_stand(WT_REDARCH, X, Z, yaw, 7.0f, 1.0f, 1500.0f); wy_arch[0] = X; wy_arch[1] = Z; wy_arch[2] = yaw; wy_arch[3] = 1.0f; }
    SDL_Log("gpu2: the desert: %d fallen blocks, an arch at %.0f %.0f (%.1f)", n, (double)X, (double)Z, (double)best);
}
static void wy_beasts(void) {
    for (int i = 0, t = 0; wy_paddock[2] > 0.0f && i < 9 && t < 90; t++) { const uint32_t q = vg_hash(9800u + (uint32_t)t); const float a = 6.2831853f * vg_h01(q), r = 0.66f * wy_paddock[2] * sqrtf(vg_h01(q + 1u)), x = wy_paddock[0] + r * cosf(a), z = wy_paddock[1] + r * sinf(a); bool free_ = true; for (int k = 0; k < wy_nthing && free_; k++) if (fabsf(wy_thing[k].x - x) < 6.0f && fabsf(wy_thing[k].z - z) < 6.0f) free_ = wy_from(&wy_thing[k], x, z) > 1.1f; if (!free_) continue;
        const float u = vg_h01(q + 2u); wy_put(u < 0.7f ? WT_SHEEP_A : WT_SHEEP_B, x, z, 6.28f * vg_h01(q + 3u), 0.0f, 0.90f + 0.16f * vg_h01(q + 4u) - (u > 0.92f ? 0.3f : 0.0f), 420.0f); i++; }
    const float *f = wy_farm; int cows = 0; float px = 0.0f, pz = 0.0f; if (f[3] < 0.5f) return;
    for (int t = 0; t < 900 && cows < 6; t++) {
        const uint32_t q = vg_hash(9900u + (uint32_t)t); const float a = 6.2831853f * vg_h01(q), r = cows ? 3.5f + 11.0f * vg_h01(q + 1u) : 24.0f + 50.0f * vg_h01(q + 1u), x = (cows ? px : f[0]) + r * cosf(a), z = (cows ? pz : f[1]) + r * sinf(a), h = geo_terrain_height(x, z);
        if (h < 1.0f || wy_steep(x, z) > 0.16f || fl_wood(x, z) > 0.47f || geo_river_dist(x, z, NULL) < 5.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 5.0f || geo_work_dist(x, z) < 3.0f || geo_pond_dist(x, z, NULL) < 5.0f) continue;
        bool free_ = true; for (int i = 0; i < wy_nfield && free_; i++) free_ = hypotf(wy_field[i][0] - x, wy_field[i][1] - z) > fmaxf(wy_field[i][2], wy_field[i][3]) + 2.0f; for (int k = 0; k < wy_nthing && free_; k++) if (fabsf(wy_thing[k].x - x) < 7.0f && fabsf(wy_thing[k].z - z) < 7.0f) free_ = wy_from(&wy_thing[k], x, z) > 1.8f; if (!free_) continue;
        if (!cows) { px = x; pz = z; } const float u = vg_h01(q + 2u); wy_put(u < 0.62f ? WT_COW_A : WT_COW_B, x, z, 6.28f * vg_h01(q + 3u), 0.0f, 1.72f + 0.20f * vg_h01(q + 4u) - (cows == 5 ? 0.65f : 0.0f), 700.0f); cows++;
    }
    SDL_Log("gpu2: sheep in the paddock at %.0f %.0f, %d cows at %.0f %.0f", (double)wy_paddock[0], (double)wy_paddock[1], cows, (double)px, (double)pz);
}
// the green hills (world.c: downs): a shepherd's cottage where the land is level and low, a pen beside it, the flock on the slope over it, and somebody on the way, alone on a ridge
static float wy_down[8];                // the cottage: x, z, yaw, 1 when there is one; the traveller: x, z, y, 1
static void wy_down_site(void) {        // (before the land is finished: its ground is levelled)
    const float *d = geo_downs(); memset(wy_down, 0, sizeof wy_down); if (d[5] < 0.5f) return; float best = 1e9f;
    for (int i = 0; i < 1200; i++) { const uint32_t q = vg_hash(12100u + (uint32_t)i * 7u); const float a = 6.2831853f * vg_h01(q), r = 0.62f * d[2] * sqrtf(vg_h01(q + 1u)), x = d[0] + r * cosf(a), z = d[1] + r * sinf(a), h = geo_terrain_height(x, z); float lo = h, hi = h, up = 0.0f;
        for (int k = 0; k < 12; k++) { const float c = cosf(0.5236f * (float)k), s = sinf(0.5236f * (float)k), e = geo_terrain_height(x + 7.0f * c, z + 7.0f * s); lo = fminf(lo, e); hi = fmaxf(hi, e); up = fmaxf(up, geo_terrain_height(x + 60.0f * c, z + 60.0f * s) - h); }
        const float v = (hi - lo) + 0.05f * fmaxf(h - d[3], 0.0f) - 0.10f * fminf(up, 25.0f); if (h > 2.0f && v < best) { best = v; wy_down[0] = x; wy_down[1] = z; wy_down[3] = 1.0f; } }
    if (wy_down[3] > 0.5f) { const float x = wy_down[0], z = wy_down[1], gx = geo_terrain_height(x + 8.0f, z) - geo_terrain_height(x - 8.0f, z), gz = geo_terrain_height(x, z + 8.0f) - geo_terrain_height(x, z - 8.0f); wy_down[2] = atan2f(gz, gx) + 1.5707963f; WySite p = wy_site(x, z, wy_down[2], 5.4f, 3.8f, 7.0f, 0.0f); geo_work_add(&p.w); }      // (its long side along the slope)
}
static void wy_down_things(void) {
    if (wy_down[3] < 0.5f) return; const float *d = geo_downs(), x = wy_down[0], z = wy_down[1], yaw = wy_down[2], c = cosf(yaw), s = sinf(yaw); wy_stand(WT_COTTAGE_C, x, z, yaw, 3.4f, 1.0f, 1500.0f);
    #define DX(U, V) x + (U) * c - (V) * s, z + (U) * s + (V) * c
    wy_stand(WT_PILE, DX(-5.6f, 0.6f), yaw + 1.57f, 0.6f, 0.9f, 200.0f);
    #undef DX
    for (int i = 0, t = 0; i < 26 && t < 400; t++) {      // the flock, spread as sheep spread: in loose knots
        const uint32_t q = vg_hash(12900u + (uint32_t)t * 5u), g = vg_hash(12800u + (uint32_t)(i / 5)); const float ga = 6.2831853f * vg_h01(g + (uint32_t)(t / 40) * 91u), gr = 14.0f + 36.0f * vg_h01(g + 1u), a = 6.2831853f * vg_h01(q), r = 11.0f * sqrtf(vg_h01(q + 1u)), X = x + gr * cosf(ga) + r * cosf(a), Z = z + gr * sinf(ga) + r * sinf(a), u = vg_h01(q + 2u);
        if (hypotf(X - x, Z - z) < 9.0f || wy_steep(X, Z) > 0.85f || geo_downs_at(X, Z) < 0.4f) continue; bool free_ = true; for (int k = wy_nthing - 1; k >= 0 && k > wy_nthing - 30 && free_; k--) free_ = hypotf(wy_thing[k].x - X, wy_thing[k].z - Z) > 1.5f; if (!free_) continue;
        wy_put(u < 0.35f ? WT_SHEEP_A : WT_SHEEP_B, X, Z, 6.28f * vg_h01(q + 3u), 0.0f, 0.90f + 0.16f * vg_h01(q + 4u) - (u > 0.88f ? 0.3f : 0.0f), 420.0f); i++; }
    float best = -1e9f; for (int i = 0; i < 900; i++) {      // where one stands out: on a ridge, not on the top
        const uint32_t q = vg_hash(12500u + (uint32_t)i * 5u); const float a = 6.2831853f * vg_h01(q), r = 0.72f * d[2] * sqrtf(vg_h01(q + 1u)), X = d[0] + r * cosf(a), Z = d[1] + r * sinf(a), h = geo_terrain_height(X, Z); float ring = 0.0f; for (int k = 0; k < 8; k++) ring += 0.125f * geo_terrain_height(X + 26.0f * cosf(0.7854f * (float)k), Z + 26.0f * sinf(0.7854f * (float)k));
        const float v = (h - ring) - 6.0f * wy_steep(X, Z) - 0.12f * fabsf(h - d[3] - 0.45f * d[4]) - (hypotf(X - x, Z - z) < 60.0f ? 9.0f : 0.0f); if (v > best) { best = v; wy_down[4] = X; wy_down[5] = Z; wy_down[7] = 1.0f; } }
    if (wy_down[7] > 0.5f) { wy_down[6] = geo_terrain_height(wy_down[4], wy_down[5]); wy_put(WT_TRAVELLER, wy_down[4], wy_down[5], 2.2f, 0.0f, 1.0f, 700.0f); }
    { int k = 0; for (int i = 0; i < wy_nthing; i++) k += (wy_thing[i].name == WT_SHEEP_A || wy_thing[i].name == WT_SHEEP_B) && geo_downs_at(wy_thing[i].x, wy_thing[i].z) > 0.3f; SDL_Log("gpu2: %d sheep on the green hills", k); }
    SDL_Log("gpu2: green hills: a cottage at %.0f %.0f, a traveller at %.0f %.0f", (double)x, (double)z, (double)wy_down[4], (double)wy_down[5]);
}
static void wy_old_things(void) {
    if (wy_old[3][3] > 0.5f) {                          // the church: its front, its east end, what stands of its sides, the pillars of its nave, and the graves beside it
        wy_dig_crypt(); const GeoWork *w = &wy_oldw[3].w; const float c = cosf(w->yaw), s = sinf(w->yaw), HP = 1.5707963f;
        #define OX(U, V) w->x + (U) * c - (V) * s, w->z + (U) * s + (V) * c
        wy_stand(WT_ABBEY_A, OX(-11.6f, 0.0f), w->yaw + HP, 5.0f, 1.0f, 2200.0f); wy_stand(WT_ABBEY_B, OX(11.6f, 0.0f), w->yaw - HP, 5.0f, 1.0f, 2200.0f);
        wy_stand(WT_ABBEY_C, OX(5.7f, 5.0f), w->yaw, 5.2f, 1.0f, 1800.0f); wy_stand(WT_ABBEY_C, OX(-5.6f, -5.0f), w->yaw + 3.1415927f, 5.2f, 1.0f, 1800.0f); wy_stand(WT_STUB, OX(-7.6f, 5.0f), w->yaw + 3.1415927f, 2.8f, 1.0f, 900.0f); wy_stand(WT_STUB, OX(7.2f, -5.0f), w->yaw, 2.8f, 1.0f, 900.0f);
        for (int i = 0; i < 5; i++) for (int e = -1; e <= 1; e += 2) { const float p = vg_h01(vg_hash(8950u + (uint32_t)(i * 2 + (e > 0)))); wy_stand(p > 0.55f ? WT_PILLAR_B : p > 0.20f ? WT_PILLAR_A : WT_BLOCKS_B, OX(-7.6f + 3.7f * (float)i, 2.3f * (float)e), 0.0f, 0.6f, p > 0.20f ? 0.85f + 0.2f * p : 0.55f, 900.0f); }
        for (int i = 0; i < 9; i++) { const uint32_t q = vg_hash(8970u + (uint32_t)i); if (vg_h01(q) < 0.2f) continue; wy_stand(WT_MENHIR, OX(-7.0f + 3.0f * (float)(i % 5) + 0.6f * vg_h01(q + 1u), 9.4f + 2.9f * (float)(i / 5) + 0.5f * vg_h01(q + 2u)), w->yaw + HP + 0.3f * (vg_h01(q + 3u) - 0.5f), 0.2f, 0.36f + 0.12f * vg_h01(q + 4u), 260.0f); }
        #undef OX
        wy_debris(w->x, w->z, 1.0f, 19.0f, 16, 9000u); wy_grown(w->x, w->z, 2.0f, 18.0f, 34, 9010u);
    }
    if (wy_old[0][3] > 0.5f) {                          // the castle: a yard of 26 m, the keep in the corner that stands highest, what is left of the wall around it
        const GeoWork *w = &wy_oldw[0].w; const float c = cosf(w->yaw), s = sinf(w->yaw), H = 12.2f; int kc = 0; float top = -1e9f;
        for (int i = 0; i < 4; i++) { const float u = i == 0 || i == 3 ? 20.0f : -20.0f, v = i < 2 ? 20.0f : -20.0f, h = geo_terrain_height(w->x + u * c - v * s, w->z + u * s + v * c); if (h > top) { top = h; kc = i; } }
        #define OX(U, V) w->x + (U) * c - (V) * s, w->z + (U) * s + (V) * c
        { const float u = kc == 0 || kc == 3 ? H - 1.6f : -H + 1.6f, v = kc < 2 ? H - 1.6f : -H + 1.6f; wy_stand(WT_KEEP, OX(u, v), w->yaw + atan2f(-v, -u) + 0.5f, 4.0f, 1.0f, 2200.0f); }
        for (int e = 0; e < 4; e++) for (int i = 0; i < 3; i++) {      // (four sides of three pieces, 7 m each; corners and the middle of one side are open)
            const float a = 1.5707963f * (float)e, t = 7.5f * (float)(i - 1), nx = cosf(a), nz = sinf(a), u = H * nx - t * nz, v = H * nz + t * nx, r = vg_h01(vg_hash(8300u + (uint32_t)(e * 3 + i))); const float ku = kc == 0 || kc == 3 ? H - 1.6f : -H + 1.6f, kv = kc < 2 ? H - 1.6f : -H + 1.6f; if (hypotf(u - ku, v - kv) < 7.8f) continue;
            const float yaw = w->yaw + a - 1.5707963f; if (r < 0.16f) { wy_stand(WT_RUBBLE, OX(u, v), yaw + r * 9.0f, 1.0f, 1.0f, 500.0f); continue; }
            wy_stand(i == 1 && e != (kc + 1) % 4 && r > 0.45f ? WT_CURTAIN_B : WT_CURTAIN_A, OX(u, v), yaw, 3.4f, 1.0f, 1600.0f);
        }
        for (int i = 0; i < 5; i++) { const uint32_t q = vg_hash(8400u + (uint32_t)i); wy_stand(WT_RUBBLE, OX(18.0f * (vg_h01(q) - 0.5f), 18.0f * (vg_h01(q + 1u) - 0.5f)), 6.0f * vg_h01(q + 2u), 1.0f, 0.6f + 0.5f * vg_h01(q + 3u), 400.0f); }
        #undef OX
        wy_debris(w->x, w->z, 4.0f, 26.0f, 20, 8450u); wy_grown(w->x, w->z, 2.0f, 21.0f, 46, 8500u);
    }
    if (wy_old[1][3] > 0.5f) {                          // the croft: its walls, and the ring of its garden wall with more gaps than stones
        const GeoWork *w = &wy_oldw[1].w; wy_stand(WT_CROFT, w->x, w->z, w->yaw, 4.2f, 1.0f, 900.0f);
        for (int i = 0; i < 46; i++) { const float a = 6.2831853f * (float)i / 46.0f, x = w->x + 15.6f * cosf(a), z = w->z + 15.0f * sinf(a), r = vg_h01(vg_hash(8600u + (uint32_t)(i / 3))); if (r < 0.42f || wy_steep(x, z) > 0.8f || geo_river_dist(x, z, NULL) < 1.5f) continue; wy_put(i % 3 == 1 ? WT_WALL_B : WT_WALL_A, x, z, a + 1.5707963f, 2.1f, 1.0f, 520.0f); if (r < 0.62f) wy_thing[wy_nthing - 1].y -= 0.35f; }
        wy_debris(w->x, w->z, 2.0f, 12.0f, 6, 8650u); wy_grown(w->x, w->z, 0.5f, 15.0f, 26, 8700u);
    }
    if (wy_old[2][3] > 0.5f) {                          // the stones: older than all of it; one is missing
        const GeoWork *w = &wy_oldw[2].w; const int n = (int)wo.stones[3] < 5 ? 5 : (int)wo.stones[3] > 24 ? 24 : (int)wo.stones[3]; const float R = 1.15f * (float)n / 1.7f + 1.5f;
        for (int i = 0; i < n; i++) { const uint32_t q = vg_hash(8800u + (uint32_t)i); if (i == n / 3) continue; const float a = 6.2831853f * ((float)i + 0.18f * (vg_h01(q) - 0.5f)) / (float)n; wy_stand(WT_MENHIR, w->x + R * cosf(a), w->z + R * sinf(a), a + 1.5707963f + 0.4f * (vg_h01(q + 1u) - 0.5f), 0.4f, 0.62f + 0.5f * vg_h01(q + 2u), 900.0f); }
    }
}
// ---- castles that are lived in, watchtowers, a lighthouse (world.c: fort, tower, light)
static void wy_fort_sites(const float door[2]) {        // before the roads: one of them goes to the gate. Level ground, a little over the land around it, the gate toward the farm
    wy_nfort = 0; const float H = WY_FORT_H;
    for (int k = 0; k < wo.nfort; k++) {
        const float *P = wo.fort[k], R = P[2]; const int n = (int)(R / 10.0f); float best = 1e9f; WySite o = { { 0 }, 0.0f };
        for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
            const float x = P[0] + 10.0f * (float)a, z = P[1] + 10.0f * (float)b, h = geo_terrain_height(x, z); if (a * a + b * b > n * n || h < 3.0f || h > 58.0f || geo_coast(x, z) < 0.6f || geo_work_dist(x, z) < 42.0f || geo_river_dist(x, z, NULL) < 34.0f) continue;
            bool near_ = false; for (int q = 0; q < wy_nfort; q++) near_ |= hypotf(x - wy_fort[q][0], z - wy_fort[q][1]) < 140.0f;
            if (near_ || (wo.hamlet[2] > 0.0f && hypotf(x - wo.hamlet[0], z - wo.hamlet[1]) < 95.0f) || (fl_oldw[3] > 0.5f && hypotf(x - fl_oldw[0], z - fl_oldw[1]) < fl_oldw[2] + 40.0f)) continue;
            const float up = wy_above(x, z, 60.0f), wood = fl_wood(x, z), w0 = wy_site(x, z, 0.0f, H + 2.5f, H + 2.5f, 13.0f, 0.03f).work, v0 = 1.6f * w0 - 0.35f * fminf(up, 12.0f) + 8.0f * fmaxf(wood - 0.46f, 0.0f) + 0.006f * hypotf(x - P[0], z - P[1]); if (v0 > best + 1.0f) continue;
            for (int q = 0; q < 8; q++) {
                const float yaw = 0.785398f * (float)q + 0.3f, gx = -sinf(yaw), gz = cosf(yaw), l = hypotf(door[0] - x, door[1] - z) + 1.0f, front = fabsf(geo_terrain_height(x + 34.0f * gx, z + 34.0f * gz) - h) + 0.6f * fabsf(geo_terrain_height(x + 46.0f * gx, z + 46.0f * gz) - h); const WySite s = wy_site(x, z, yaw, H + 2.5f, H + 2.5f, 13.0f, 0.03f);
                const float v = v0 + 1.6f * (s.work - w0) + 0.45f * front - 1.2f * (gx * (door[0] - x) + gz * (door[1] - z)) / l; if (v < best) { best = v; o = s; }
            }
        }
        if (best > 1e8f || o.work > 4.5f || !geo_work_add(&o.w)) { SDL_Log("gpu2: no place for a castle near %.0f %.0f", (double)P[0], (double)P[1]); continue; }
        float *f = wy_fort[wy_nfort++]; f[0] = o.w.x; f[1] = o.w.z; f[2] = o.w.yaw; f[3] = 30.0f; wy_field_add(f[0], f[1], H - 1.2f, H - 1.2f, f[2], WF_COURT); { const float g = H + 8.0f; wy_field_add(f[0] - g * sinf(f[2]), f[1] + g * cosf(f[2]), 2.6f, 8.0f, f[2], WF_COURT); } SDL_Log("gpu2: a castle at %.0f %.0f (%.1f m of digging, %.0f m over the land)", (double)f[0], (double)f[1], (double)o.work, (double)wy_above(f[0], f[1], 60.0f));
    }
}
static float wy_burg[24][4]; static int wy_nburg;       // the houses along the road to a gate: x, z, yaw, which one
static void wy_burg_sites(void) {                       // (their yards are levelled, so before the land is finished)
    wy_nburg = 0; const GeoWayPt *w = geo_way_points(GEO_ROAD); const int n = geo_way_count(GEO_ROAD);
    for (int k = 0; k < wy_nfort; k++) { int had = 0; for (int i = 0; i < n && had < 9 && wy_nburg < 24; i += 2) for (int e = -1; e <= 1 && had < 9 && wy_nburg < 24; e += 2) {
        const float d = hypotf(w[i].x - wy_fort[k][0], w[i].z - wy_fort[k][1]); if (d < 34.0f || d > 105.0f) continue; const float x = w[i].x + (float)e * 9.4f * w[i].dz, z = w[i].z - (float)e * 9.4f * w[i].dx, yaw = atan2f(w[i].dz, w[i].dx) + (e < 0 ? 3.14159265f : 0.0f);      // (its front, +z, to the road)
        if (hypotf(x - wy_fort[k][0], z - wy_fort[k][1]) < 33.0f || geo_river_dist(x, z, NULL) < 9.0f || geo_work_dist(x, z) < 5.4f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 8.6f) continue;
        WySite s = wy_site(x, z, yaw, 4.8f, 3.8f, 5.0f, 0.02f); if (s.work > 1.9f || !geo_work_add(&s.w)) continue; float *b = wy_burg[wy_nburg]; b[0] = x; b[1] = z; b[2] = yaw; b[3] = (float)(vg_hash(9300u + (uint32_t)wy_nburg) % 3u); wy_nburg++; had++;
    } }
}
static void wy_look_out(void) {                         // the watchtowers and the lighthouse: they stand on the land as it is
    wy_ntower = 0; wy_light[3] = 0.0f;
    for (int k = 0; k < wo.ntower; k++) {
        const float *P = wo.tower[k]; const int n = (int)(P[2] / 8.0f); float best = -1e9f, X = 0.0f, Z = 0.0f;
        for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
            const float x = P[0] + 8.0f * (float)a, z = P[1] + 8.0f * (float)b, h = geo_terrain_height(x, z); if (a * a + b * b > n * n || h < 4.0f || h > 90.0f || geo_work_dist(x, z) < 9.0f || geo_river_dist(x, z, NULL) < 9.0f || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 7.0f) continue;
            const float v = wy_above(x, z, 40.0f) + 0.6f * wy_above(x, z, 110.0f) - 14.0f * wy_steep(x, z) - 6.0f * vg_smooth(0.47f, 0.54f, fl_wood(x, z)); if (v > best) { best = v; X = x; Z = z; }
        }
        if (best < -1e8f) continue; float *t = wy_tower[wy_ntower++]; t[0] = X; t[1] = Z; t[2] = (float)(vg_hash(9400u + (uint32_t)k) & 1u);
    }
    if (wo.light[2] > 0.0f) {
        const float *P = wo.light; const int n = (int)(P[2] / 8.0f); float best = -1e9f;
        for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
            const float x = P[0] + 8.0f * (float)a, z = P[1] + 8.0f * (float)b, k = geo_coast(x, z), h = geo_terrain_height(x, z); if (a * a + b * b > n * n || k >= 1.0f || k < 0.3f || h < 2.5f || h > 40.0f || wy_steep(x, z) > 0.5f || geo_work_dist(x, z) < 12.0f) continue;
            float sea = 0.0f; for (int i = 0; i < 16; i++) { const float an = 0.392699f * (float)i; if (geo_terrain_height(x + 60.0f * cosf(an), z + 60.0f * sinf(an)) < -2.5f) sea += 1.0f; }
            const float v = sea + 0.16f * h - 5.0f * wy_steep(x, z); if (sea > 4.0f && v > best) { best = v; wy_light[0] = x; wy_light[1] = z; wy_light[2] = 20.3f; wy_light[3] = 1.0f; }
        }
        if (wy_light[3] < 0.5f) SDL_Log("gpu2: no head of land for the lighthouse"); else SDL_Log("gpu2: a lighthouse at %.0f %.0f", (double)wy_light[0], (double)wy_light[1]);
    }
}
// a light by the way down to the deep caves: an iron basket on legs by the wall, here and there (its fire: src/fire.c). They hung in the air there
static void wy_cave_lights(void) {
    if (wo_nhall) { const GeoCavePt *q = geo_cave_points(); for (int i = 2; i + 1 < geo_cave_count(); i++) if (q[i].h < 6.0f && !q[i].start && !q[i + 1].start && i % 4 == 0 && geo_terrain_height(q[i].x, q[i].z) > q[i].y + q[i].h + 2.0f) for (int k = 0; k < wo_nhall; k++) if (hypotf(q[i].x - wo_hall[k][0], q[i].z - wo_hall[k][1]) < 70.0f && fabsf(q[i].y - wo_hall[k][2]) < 11.0f && geo_cave_dist(q[i].x, q[i].z, NULL) < 0.0f) {
        const float dx = q[i + 1].x - q[i - 1].x, dz = q[i + 1].z - q[i - 1].z, l = sqrtf(dx * dx + dz * dz) + 1e-4f, e = (i & 4 ? 1.0f : -1.0f) * 0.72f * q[i].r; if (wy_nthing < WY_THINGS) wy_thing[wy_nthing++] = (WyThing){ q[i].x - dz / l * e, q[i].z + dx / l * e, q[i].y - 0.10f, 0.7f * (float)i, 0.0f, 0.85f, 90.0f, WT_BRAZIER }; break; } }
}
static void wy_fort_things(void) {
    const float H = WY_FORT_H;
    for (int k = 0; k < wy_nfort; k++) {
        const float *f = wy_fort[k], c = cosf(f[2]), s = sinf(f[2]); const uint32_t q = vg_hash(9100u + (uint32_t)k); const bool roofed = vg_h01(q) < 0.6f;
        #define FX(U, V) f[0] + (U) * c - (V) * s, f[1] + (U) * s + (V) * c
        for (int i = 0; i < 4; i++) wy_stand(roofed && (i & 1) == (int)(q & 1u) ? WT_TOWER_D : WT_TOWER_C, FX(i & 1 ? H : -H, i & 2 ? H : -H), f[2] + 1.5707963f * (float)(i ^ (i >> 1)), 3.4f, 1.0f, 2600.0f);
        for (int e = 0; e < 4; e++) for (int i = 0; i < 4; i++) {      // (e: which side; its outside is the wall's +z)
            const float a = 1.5707963f * (float)e, t = 8.0f * ((float)i - 1.5f), nx = -sinf(a), nz = cosf(a); if (e == 0 && (i == 1 || i == 2)) continue; const float T = e == 0 ? (i ? 10.85f : -10.85f) : t;
            wy_stand((i + e) & 1 ? WT_RAMPART_B : WT_RAMPART_A, FX(H * nx + T * nz, H * nz - T * nx), f[2] + a, 3.6f, 1.0f, 2200.0f);
        }
        wy_stand(WT_GATEHOUSE, FX(0.0f, H + 0.6f), f[2], 5.0f, 1.0f, 2600.0f);
        for (int e = 0; e < 2; e++) wy_stand(WT_STAIR, FX(e ? 11.25f : -10.15f, H - 1.65f), f[2], 3.2f, 1.0f, 900.0f);      // (steps up to the walk behind the battlements, a metre of ground before the first one: it was inside the gatehouse, and nobody could get onto them)
        const float m = q >> 8 & 1u ? 1.0f : -1.0f; wy_stand(WT_DONJON, FX(m * (H - 9.2f), -H + 9.0f), f[2], 5.5f, 1.0f, 2800.0f);      // the great tower in a far corner, the hall along the other side, houses against the wall by the gate
        wy_stand(WT_HALL, FX(-m * (H - 6.2f), -4.5f), f[2] + (m > 0.0f ? -1.5707963f : 1.5707963f), 7.0f, 0.95f, 2000.0f);
        for (int i = 0; i < 2; i++) { const float e = i ? -m : m; wy_stand(i ? WT_TIMBER_B : WT_TIMBER_A, FX(e * (H - 5.4f), i ? 9.6f : 8.6f), f[2] + (e > 0.0f ? 1.5707963f : -1.5707963f), 3.0f, 0.92f, 1500.0f); }      // (one on each side: the second one stood before the great tower's door, its corner on the stair)
        for (int e = -1; e <= 1; e += 2) { wy_stand(WT_BRAZIER, FX(2.9f * (float)e, H + 5.6f), 0.0f, 0.2f, 1.0f, 300.0f); wy_stand(WT_BRAZIER, FX(2.7f * (float)e, H - 5.6f), 1.0f, 0.2f, 1.0f, 300.0f); }
        wy_stand(WT_FIRE, FX(m * 1.5f, 7.0f), 0.0f, 0.5f, 1.0f, 300.0f);
        wy_stand(WT_WELL, FX(-m * 2.0f, 1.5f), f[2], 0.8f, 1.0f, 500.0f); wy_stand(WT_HAY, FX(m * (H - 4.6f), 2.2f), 0.7f, 0.6f, 0.9f, 400.0f);
        #undef FX
    }
    for (int i = 0; i < wy_nburg; i++) { const float *b = wy_burg[i]; wy_stand(WT_TIMBER_A + (int)b[3], b[0], b[1], b[2], 3.4f, 1.0f, 1500.0f); }
    for (int i = 0; i < wy_ntower; i++) { const float *t = wy_tower[i]; wy_stand(t[2] > 0.5f ? WT_WATCH : WT_TOWER_B, t[0], t[1], vg_h01(vg_hash(9500u + (uint32_t)i)) * 6.28f, t[2] > 0.5f ? 1.5f : 3.3f, t[2] > 0.5f ? 1.0f : 0.9f, 2600.0f); }
    if (wy_light[3] > 0.5f) { wy_stand(wo.light[3] > 0.5f ? WT_LIGHT : WT_BEACON, wy_light[0], wy_light[1], 0.0f, 3.4f, 1.0f, 4000.0f); if (wo.light[3] < 0.5f) { wy_light[2] = 14.35f; wy_debris(wy_light[0], wy_light[1], 6.0f, 15.0f, 5, 9400u); for (int i = wy_nthing - 1; i >= 0; i--) if (wy_thing[i].name == WT_BEACON) { wy_light[2] += wy_thing[i].y; break; } } else wy_light[2] += wy_thing[wy_nthing - 1].y; }
}
// where the farm could stand: how good each place is, by rows on a few threads; then the fields of the best 64
typedef struct WyFarm { const Wy *w; float *s; const int *ci; float work[64]; SDL_AtomicInt row, fold; } WyFarm;
static int SDLCALL wy_farm_rows(void *arg) {
    WyFarm *f = (WyFarm *)arg; const Wy *w = f->w; int k;
    while ((k = SDL_AddAtomicInt(&f->row, 1)) < WY) for (int i = 0; i < WY; i++) {
        const int c = k * WY + i; f->s[c] = 1e9f; if (k < 12 || i < 12 || k >= WY - 12 || i >= WY - 12) continue;
        const float h = w->h[c], x = wy_x(c), z = wy_z(c), d = hypotf(x + 140.0f, z + 60.0f); if (h < 2.0f || h > 60.0f || d < 170.0f || d > 1500.0f || (d >= 900.0f && d <= 950.0f)) continue;
        const float up = d < 900.0f ? 2.2f * wy_flat(w, c, 2) + 0.5f * wy_flat(w, c, 6) : wy_flat(w, c, 3); if (up > 40.0f) continue; const float wood = vg_smooth(0.46f, 0.56f, fl_wood(x, z)), r = geo_river_dist(x, z, NULL);
        if (r < 12.0f) continue;
        if (wo.farm[2] > 0.0f && d < 900.0f && hypotf(x - wo.farm[0], z - wo.farm[1]) > wo.farm[2]) continue;
        f->s[c] = d < 900.0f ? up + 1.2f * fmaxf(9.0f - h, 0.0f) + 14.0f * wood + 0.012f * fabsf(d - 300.0f) + (geo_river_dist(x, z - 40.0f, NULL) < 40.0f ? 5.0f : 0.0f) : up + 6.0f * wood;
    }
    return 0;
}
static int SDLCALL wy_farm_folds(void *arg) { WyFarm *f = (WyFarm *)arg; int i; while ((i = SDL_AddAtomicInt(&f->fold, 1)) < 64) if (f->ci[i] >= 0) f->work[i] = wy_fold_site(wy_x(f->ci[i]), wy_z(f->ci[i])).work; return 0; }
static void wy_crew(int (SDLCALL *run)(void *), void *arg) {
    SDL_Thread *th[8] = { NULL }; int n = SDL_GetNumLogicalCPUCores(); n = n < 1 ? 1 : n > 8 ? 8 : n;
    for (int i = 1; i < n; i++) th[i] = SDL_CreateThread(run, "ways", arg);
    run(arg); for (int i = 1; i < n; i++) if (th[i]) SDL_WaitThread(th[i], NULL);
}
typedef struct WyBeds { uint16_t *px; SDL_AtomicInt at; } WyBeds;
static int SDLCALL wy_beds(void *arg) {                 // the high ground of the height map once more, now with the beds of its rock
    WyBeds *b = (WyBeds *)arg; const float t = GEO_WORLD / (float)GEO_HM, half = GEO_WORLD * 0.5f; const uint16_t low = (uint16_t)((14.9f - GEO_HMIN) / GEO_HRANGE * 65535.0f);
    for (int k; (k = SDL_AddAtomicInt(&b->at, 1)) < GEO_HM; ) { uint16_t *o = b->px + (size_t)k * GEO_HM; for (int i = 0; i < GEO_HM; i++) if (o[i] >= low) { const float h = (geo_terrain_height(-half + ((float)i + 0.5f) * t, -half + ((float)k + 0.5f) * t) - GEO_HMIN) / GEO_HRANGE; o[i] = (uint16_t)(fminf(fmaxf(h, 0.0f), 1.0f) * 65535.0f + 0.5f); } }
    return 0;
}
// px: the height map (GEO_HM a side) without the road; what the road changes is written back into it
#include "sites.c"
static void wy_make(uint16_t *px) {
    memset(wy_old, 0, sizeof wy_old); geo_way_clear(); geo_work_clear(); wy_nthing = wy_nfield = wy_ngarden = wy_nwall = 0; wy_farm[3] = wy_paddock[2] = wy_hamlet[3] = wy_bridge[3] = wy_pier[3] = wy_light[3] = 0.0f; wy_nfort = wy_ntower = wy_nburg = 0; geo_set_damp(NULL, 0);
    if (geo_terrain_has_heightmap()) return;
    const Uint64 t0 = SDL_GetTicks(); const int F = WY * WY, S = GEO_HM / WY; Wy w = { 0 };
    w.cap = F * 3; w.h = (float *)SDL_malloc((size_t)F * 4); w.g = (float *)SDL_malloc((size_t)F * 4); w.from = (int *)SDL_malloc((size_t)F * 4); w.way = (uint8_t *)SDL_calloc((size_t)F, 1); w.shut = (uint8_t *)SDL_malloc((size_t)F); w.soil = (float *)SDL_malloc((size_t)F * 4); w.soil_of = -1; w.hole = -1; w.q = (WyQ *)SDL_malloc((size_t)w.cap * sizeof(WyQ));
    if (w.h && w.g && w.from && w.way && w.shut && w.soil && w.q) {
        for (int k = 0; k < WY; k++) for (int i = 0; i < WY; i++) { float s = 0.0f; for (int b = 1; b < 3; b++) for (int a = 1; a < 3; a++) s += (float)px[(size_t)(k * S + b) * GEO_HM + (size_t)(i * S + a)]; w.h[k * WY + i] = GEO_HMIN + s * (GEO_HRANGE / (4.0f * 65535.0f)); }
        wy_rain(&w);
        int farm = -1, there = -1, ci[64]; float b0 = 1e9f, b1 = 1e9f, cs[64]; for (int i = 0; i < 64; i++) { cs[i] = 1e9f; ci[i] = -1; }      // the farm: a level meadow not far from the middle of things (the box); and where its road goes: another one, a long way off
        WyFarm fm = { &w, (float *)SDL_malloc((size_t)F * 4), ci, { 0 }, { 0 }, { 0 } };
        if (fm.s) {
            wy_crew(wy_farm_rows, &fm);
            for (int k = 12; k < WY - 12; k++) for (int i = 12; i < WY - 12; i++) {
                const int c = k * WY + i; const float v = fm.s[c]; if (v >= 1e9f || geo_erg_at(wy_x(c), wy_z(c)) > 0.0f) continue;
                if (hypotf(wy_x(c) + 140.0f, wy_z(c) + 60.0f) < 900.0f) { if (v < cs[63]) { int q = 63; while (q && cs[q - 1] > v) { cs[q] = cs[q - 1]; ci[q] = ci[q - 1]; q--; } cs[q] = v; ci[q] = c; } }
                else if (v < b1) { b1 = v; there = c; }
            }
            wy_crew(wy_farm_folds, &fm);
            for (int i = 0; i < 64; i++) if (ci[i] >= 0) { const float u = cs[i] + 14.0f * fm.work[i]; if (u < b0) { b0 = u; farm = ci[i]; } }      // (of the best 64 places for a barn the one with the best field)
            SDL_free(fm.s);
        }
        if (farm >= 0) {
            const float X = wy_x(farm), Z = wy_z(farm);
            { WySite p = wy_site(X, Z, 0.0f, 7.5f, 7.5f, 11.0f, 0.0f); geo_work_add(&p.w); }
            w.hole = farm; const int door = wy_at(X + 18.0f, Z + 18.0f);
            { const float d[2] = { X, Z }; wy_fort_sites(d); }
            for (int q = 0; q < wo.nroad; q++) for (int k = 0; k + 1 < wo.road[q].n; k++) {
                int e[2]; for (int m = 0; m < 2; m++) { const float *p = wo.road[q].p[k + m]; e[m] = p[0] == WO_FARM ? door : p[0] == WO_HAMLET ? wy_at(wo.hamlet[0], wo.hamlet[1]) : p[0] == WO_FAR ? there : wy_at(p[0], p[1]); }
                if (e[0] >= 0 && e[1] >= 0) wy_lay(&w, e[0], e[1], GEO_ROAD);
            }
            if (!wo.nroad && there >= 0) wy_lay(&w, door, there, GEO_ROAD);
            for (int q = 0; q < wy_nfort; q++) wy_lay(&w, door, wy_at(wy_fort[q][0] - 31.0f * sinf(wy_fort[q][2]), wy_fort[q][1] + 31.0f * cosf(wy_fort[q][2])), GEO_ROAD);
            wy_bridges();
            { const GeoWayPt *p = geo_way_points(GEO_ROAD); wy_farm[0] = X; wy_farm[1] = Z; wy_farm[2] = geo_way_count(GEO_ROAD) > 4 ? atan2f(p[4].dz, p[4].dx) : 0.6f; wy_farm[3] = 1.0f; }
            const GeoRiverPt *rv = geo_river_points(); const int rn = geo_river_count();
            if (rn > 200) { wy_lay(&w, wy_at(X + 18.0f, Z + 18.0f), wy_at(rv[rn - 60].x + 9.0f, rv[rn - 60].z), GEO_TRAIL); }
            for (int k = 0, tries = 0; k < 34 && tries < 700; tries++) {      // animals: from the edge of a wood, where they lie by day, to where they drink; and from wood to wood
                const uint32_t q = vg_hash(5000u + (uint32_t)tries); const float x = (vg_h01(q) - 0.5f) * 3000.0f, z = (vg_h01(vg_hash(q + 1u)) - 0.5f) * 3000.0f, e = fl_wood(x, z); const int a = wy_at(x, z);
                if (e < 0.50f || e > 0.57f || w.h[a] < 1.5f || w.h[a] > 60.0f) continue;
                int b = -1; float best = 1e9f;
                for (int j = 0; j < 40; j++) {
                    const uint32_t u = vg_hash(q + 77u + (uint32_t)j); const float an = 6.2831853f * vg_h01(u), l = 110.0f + 330.0f * vg_h01(vg_hash(u + 3u)), X2 = x + l * cosf(an), Z2 = z + l * sinf(an); if (fabsf(X2) > 1900.0f || fabsf(Z2) > 1900.0f) continue; const int c = wy_at(X2, Z2); const float h = w.h[c]; if (h < 0.1f || h > 60.0f) continue;
                    float s = l * 0.002f + (k % 3 == 2 ? fabsf(fl_wood(X2, Z2) - 0.53f) * 12.0f : fminf(fabsf(h - 0.6f), 2.0f + 0.1f * h)); const float r = geo_river_dist(X2, Z2, NULL); if (k % 3 != 2 && r < 9.0f && r > 1.0f) s = 0.0f;
                    if (s < best) { best = s; b = c; }
                }
                if (b >= 0 && best < 1.6f) { wy_lay(&w, a, b, GEO_TRAIL); k++; }
            }
            wy_fold(); wy_village(); wy_parcels(); wy_crops(); wy_burg_sites(); wy_old_sites(); wy_look_out(); wy_shelved(); pl_sites(&w); wy_down_site();      // (whatever levels ground comes before this: the far ground's mesh knew nothing of the rock shelf, and a hole to the sky stood behind it)
            for (int i = 0; i < pl_n; i++) { const struct Place *p = &pl_all[i]; if (p->ok && p->r > 0.0f && p->kind != PL_HEATH && p->kind != PL_SWAMP) geo_beds_quiet(p->x, p->z, p->r); }
            geo_beds(true); { WyBeds b = { px, { 0 } }; wy_crew(wy_beds, &b); }      // (from here on the land is as it stays)
            {                                           // all that has been cut and filled goes into the height map: the roads, and the ground that was worked
                const GeoWayPt *p = geo_way_points(GEO_ROAD); const int n = geo_way_count(GEO_ROAD); const float t = GEO_WORLD / (float)GEO_HM, half = GEO_WORLD * 0.5f; uint8_t *done = (uint8_t *)SDL_calloc((size_t)GEO_HM * GEO_HM / 8, 1);
                for (int i = 0; done && i < n + geo_work_count(); i++) {
                    float x = 0.0f, z = 0.0f, R = 10.0f; if (i < n) { if (i & 1) continue; x = p[i].x; z = p[i].z; } else { const GeoWork *g = geo_work_get(i - n); x = g->x; z = g->z; R = sqrtf(g->hx * g->hx + g->hz * g->hz) + g->out + 2.0f; }
                    for (int b = (int)((z - R + half) / t); b <= (int)((z + R + half) / t); b++) for (int a = (int)((x - R + half) / t); a <= (int)((x + R + half) / t); a++) {
                        if (a < 0 || b < 0 || a >= GEO_HM || b >= GEO_HM) continue; const size_t c = (size_t)b * GEO_HM + (size_t)a; if (done[c >> 3] >> (c & 7) & 1) continue; done[c >> 3] |= (uint8_t)(1u << (c & 7));
                        const float h = (geo_terrain_height(-half + ((float)a + 0.5f) * t, -half + ((float)b + 0.5f) * t) - GEO_HMIN) / GEO_HRANGE; px[c] = (uint16_t)(fminf(fmaxf(h, 0.0f), 1.0f) * 65535.0f + 0.5f); } }
                SDL_free(done);
            }
            wy_hedges(); wy_planted();
            wy_farmyard();
            wy_milled();
            wy_old_things();
            wy_fort_things(); wy_small_ruins(); for (int i = 0; i < wy_nfort; i++) wy_debris(wy_fort[i][0], wy_fort[i][1], WY_FORT_H + 7.0f, WY_FORT_H + 24.0f, 11, 9300u + (uint32_t)i);      // (a castle that has stood for so long has lost some of its stones too)
            wy_yards(); wy_jetty(); wy_desert(); wy_beasts(); pl_things(); wy_guard(); wy_chain(); wy_down_things(); wy_brook_stones(); wy_cave_lights();
        }
    }
    if (SDL_getenv("WY_LOG2")) { for (int i = 0; i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; const float gx = (wy_mesh(t->x + 2, t->z) - wy_mesh(t->x - 2, t->z)) / 4, gz = (wy_mesh(t->x, t->z + 2) - wy_mesh(t->x, t->z - 2)) / 4; SDL_Log("THING %s %.1f %.1f %.1f yaw %.2f tilt %.2f slope %.2f rock %.2f", WT_NAME[t->name], t->x, t->y, t->z, t->yaw, t->tilt, sqrtf(gx * gx + gz * gz), gd_rock_at(t->x, t->z, gx, gz)); } }
    if (SDL_getenv("WY_LOG")) { FILE *f = fopen("/tmp/ways.txt", "w"); if (f) { for (int k = 0; k < GEO_WAYS; k++) for (int i = 0; i < geo_way_count(k); i++) fprintf(f, "%d %.1f %.1f %.1f\n", k, geo_way_points(k)[i].x, geo_way_points(k)[i].z, geo_way_points(k)[i].y); for (int i = 0; i < wy_nthing; i++) fprintf(f, "%d %.1f %.1f %.1f\n", 10 + wy_thing[i].name, wy_thing[i].x, wy_thing[i].z, wy_thing[i].y); fclose(f); } }
    SDL_free(w.h); SDL_free(w.g); SDL_free(w.from); SDL_free(w.way); SDL_free(w.shut); SDL_free(w.soil); SDL_free(w.q);
    SDL_Log("gpu2: ways: %d m of road, %d m of trails, a farm at %.0f %.0f, %d things, in %llu ms", geo_way_count(GEO_ROAD) * 2, (int)((float)geo_way_count(GEO_TRAIL) * 1.5f), (double)wy_farm[0], (double)wy_farm[1], wy_nthing, (unsigned long long)(SDL_GetTicks() - t0));
}
typedef struct WyBand { const uint16_t *px; uint8_t *p; int z0, z1; } WyBand;
static int SDLCALL wy_land_band(void *arg) {             // some rows of it (four million places: a thread each)
    const WyBand *w = (const WyBand *)arg; const uint16_t *px = w->px; uint8_t *p = w->p; const int n = GEO_HM;
        const float k = GEO_HRANGE / 65535.0f / (2.0f * GEO_WORLD / (float)n);
        for (int z = w->z0; z < w->z1; z++) for (int x = 0; x < n; x++) {
            const int x0 = x ? x - 1 : 0, x1 = x < n - 1 ? x + 1 : x, z0 = z ? z - 1 : 0, z1 = z < n - 1 ? z + 1 : z; const size_t c = (size_t)z * (size_t)n + (size_t)x;
            const float a = -((float)px[(size_t)z * n + x1] - (float)px[(size_t)z * n + x0]) * k, b = -((float)px[(size_t)z1 * n + x] - (float)px[(size_t)z0 * n + x]) * k, l = 1.0f / sqrtf(1.0f + a * a + b * b), wx = ((float)x + 0.5f) * 2.0f - 2048.0f, wz = ((float)z + 0.5f) * 2.0f - 2048.0f;
            p[c * 4] = (uint8_t)(a * l * 127.0f + 128.0f); p[c * 4 + 1] = (uint8_t)(b * l * 127.0f + 128.0f); p[c * 4 + 2] = (uint8_t)(fminf(fmaxf(geo_damp(wx, wz), 0.0f), 1.0f) * 200.0f); p[c * 4 + 3] = (uint8_t)(fminf(fmaxf(geo_laid(wx, wz) * 12.0f, -127.0f), 127.0f) + 128.0f);
        }
    return 0;
}
// the map for the ground's paint, GEO_HM a side. land: rg the ground's normal (x, z), b how damp it is (up to 0.78; over 0.80: rock wet from a waterfall), a what water has laid down there (over half) or taken away; with mips, so a far hill keeps the light
// and shade of its gullies. way: how far to the middle of a trail (r) and of the road (g), signed, and to what people have built (b), 1 is 8 m
static uint8_t *wy_paint;                                // both maps, before the GPU has them
static void wy_maps_cpu(const uint16_t *px) {           // (beside the making of the device: src/gpu.c r__land)
    SDL_free(wy_paint); wy_paint = NULL; if (geo_terrain_has_heightmap()) return;
    const int n = GEO_HM; int mips = 1; while ((n >> mips) >= 8) mips++; size_t total = 0; for (int m = 0; m < mips; m++) total += (size_t)(n >> m) * (size_t)(n >> m) * 4;
    uint8_t *p = wy_paint = (uint8_t *)SDL_malloc(total + (size_t)n * (size_t)n * 4);
    if (p) {
        int nt = SDL_GetNumLogicalCPUCores(); nt = nt < 1 ? 1 : nt > 8 ? 8 : nt; WyBand band[8]; SDL_Thread *th[8] = { NULL };
        for (int q = 0; q < nt; q++) { band[q] = (WyBand){ px, p, n * q / nt, n * (q + 1) / nt }; if (q) th[q] = SDL_CreateThread(wy_land_band, "land", &band[q]); }
        wy_land_band(&band[0]); for (int q = 1; q < nt; q++) { if (th[q]) SDL_WaitThread(th[q], NULL); else wy_land_band(&band[q]); }
        { const GeoRiverPt *q = geo_river_points();      // over that range: rock that a waterfall keeps wet
          for (int i = 1; i < geo_river_count(); i++) { if (q[i].slope < 0.8f || q[i].start || q[i].lava) continue; const int cx = (int)((q[i].x + 2048.0f) * 0.5f), cz = (int)((q[i].z + 2048.0f) * 0.5f);
            const float wide = q[i].slope > 2.0f ? 2.1f : 1.0f; for (int b = -8; b <= 8; b++) for (int a = -8; a <= 8; a++) { const int x = cx + a, z = cz + b; if (x < 0 || z < 0 || x >= n || z >= n) continue; const float X = ((float)x + 0.5f) * 2.0f - 2048.0f, Z = ((float)z + 0.5f) * 2.0f - 2048.0f;
                const float e = hypotf(X - q[i].x, Z - q[i].z) - q[i].w, k = 1.0f - vg_smooth(0.5f, 6.5f, e / wide - 1.0f + 5.0f * (vg_vnoise(X * 0.21f, Z * 0.21f, 77u) - 0.5f)); uint8_t *o = &p[((size_t)z * (size_t)n + (size_t)x) * 4 + 2]; const int v = 205 + (int)(50.0f * k); if (k > 0.02f && v > *o) *o = (uint8_t)v; } } }
        size_t at = 0; for (int m = 1, s = n / 2; m < mips; m++, s /= 2) { const uint8_t *q = p + at; at += (size_t)s * 2 * s * 2 * 4; uint8_t *o = p + at; for (int z = 0; z < s; z++) for (int x = 0; x < s; x++) for (int e = 0; e < 4; e++) { const size_t c = ((size_t)z * 2 * (size_t)s * 2 + (size_t)x * 2) * 4 + (size_t)e, w = (size_t)s * 2 * 4; o[((size_t)z * (size_t)s + (size_t)x) * 4 + (size_t)e] = (uint8_t)((q[c] + q[c + 4] + q[c + w] + q[c + w + 4] + 2) / 4); } }
        int8_t *w = (int8_t *)(p + total); memset(w, 127, (size_t)n * (size_t)n * 4);
        for (int kind = 0; kind < GEO_WAYS; kind++) { const GeoWayPt *q = geo_way_points(kind); for (int i = 0; i < geo_way_count(kind); i++) { const int cx = (int)((q[i].x + 2048.0f) * 0.5f), cz = (int)((q[i].z + 2048.0f) * 0.5f); for (int b = -4; b <= 4; b++) for (int a = -4; a <= 4; a++) {
            const int x = cx + a, z = cz + b; if (x < 0 || z < 0 || x >= n || z >= n) continue; int8_t *o = &w[((size_t)z * (size_t)n + (size_t)x) * 4 + (size_t)kind]; if (*o != 127) continue; const float d = geo_way_dist(((float)x + 0.5f) * 2.0f - 2048.0f, ((float)z + 0.5f) * 2.0f - 2048.0f, kind, NULL); *o = (int8_t)lrintf(fminf(fmaxf(d / 8.0f, -1.0f), 126.0f / 127.0f) * 127.0f); } } }
        if (wy_farm[3] > 0.5f) for (int b = -5; b <= 5; b++) for (int a = -5; a <= 5; a++) {      // (the barn's floor and what is trodden before its doors is bare)
            const int x = (int)((wy_farm[0] + 2048.0f) * 0.5f) + a, z = (int)((wy_farm[1] + 2048.0f) * 0.5f) + b; const float X = ((float)x + 0.5f) * 2.0f - 2048.0f - wy_farm[0], Z = ((float)z + 0.5f) * 2.0f - 2048.0f - wy_farm[1], c = cosf(wy_farm[2]), s = sinf(wy_farm[2]), u = fabsf(X * c + Z * s) - 5.0f, v = fabsf(-X * s + Z * c) - 4.4f, d = fmaxf(u, v);
            int8_t *o = &w[((size_t)z * (size_t)n + (size_t)x) * 4 + 1]; if (d < 2.5f && abs(*o) > 12) *o = (int8_t)(127.0f * (0.78f + fmaxf(d, 0.0f) * 0.6f) / 8.0f);
        }
        { const GeoRiverPt *q = geo_river_points(); for (int i = 0; i < geo_river_count(); i += 2) if (q[i].slow) for (int b = -6; b <= 6; b++) for (int a = -6; a <= 6; a++) {      // (no boulders in a slow river: it can not carry them)
            const int x = (int)((q[i].x + 2048.0f) * 0.5f) + a, z = (int)((q[i].z + 2048.0f) * 0.5f) + b; if (x < 0 || z < 0 || x >= n || z >= n) continue; if (geo_river_dist(((float)x + 0.5f) * 2.0f - 2048.0f, ((float)z + 0.5f) * 2.0f - 2048.0f, NULL) < 1.0f) w[((size_t)z * (size_t)n + (size_t)x) * 4 + 2] = 0; } }
        for (int i = 0; i < wy_nthing; i++) if (!wy_buried(&wy_thing[i])) for (int b = -5; b <= 5; b++) for (int a = -5; a <= 5; a++) {
            const int x = (int)((wy_thing[i].x + 2048.0f) * 0.5f) + a, z = (int)((wy_thing[i].z + 2048.0f) * 0.5f) + b; if (x < 0 || z < 0 || x >= n || z >= n) continue;
            int8_t *o = &w[((size_t)z * (size_t)n + (size_t)x) * 4 + 2]; const int d = (int)(fminf(fmaxf(wy_from(&wy_thing[i], ((float)x + 0.5f) * 2.0f - 2048.0f, ((float)z + 0.5f) * 2.0f - 2048.0f) / 8.0f, 0.0f), 1.0f) * 127.0f); if (d < *o) *o = (int8_t)d;
        }
    }
}
static void wy_maps(R *r) {
    if (geo_terrain_has_heightmap()) return;
    const int n = GEO_HM; int mips = 1; while ((n >> mips) >= 8) mips++; size_t total = 0; for (int m = 0; m < mips; m++) total += (size_t)(n >> m) * (size_t)(n >> m) * 4;
    SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_2D; ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.width = ti.height = (Uint32)n; ti.layer_count_or_depth = 1; ti.num_levels = (Uint32)mips; ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    r->land = SDL_CreateGPUTexture(r->dev, &ti); ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_SNORM; ti.num_levels = 1; r->way = SDL_CreateGPUTexture(r->dev, &ti);
    SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = (Uint32)(total + (size_t)n * (size_t)n * 4);
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(r->dev, &bi); uint8_t *map = tb ? (uint8_t *)SDL_MapGPUTransferBuffer(r->dev, tb, false) : NULL, *p = wy_paint;
    if (map && p && r->land && r->way) {
        memcpy(map, p, total + (size_t)n * (size_t)n * 4);
        SDL_UnmapGPUTransferBuffer(r->dev, tb);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(r->dev); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); size_t at = 0;
        for (int m = 0, s = n; m < mips; m++, s /= 2) { SDL_GPUTextureTransferInfo q; SDL_zero(q); q.transfer_buffer = tb; q.offset = (Uint32)at; q.pixels_per_row = q.rows_per_layer = (Uint32)s; SDL_GPUTextureRegion g; SDL_zero(g); g.texture = r->land; g.mip_level = (Uint32)m; g.w = g.h = (Uint32)s; g.d = 1; SDL_UploadToGPUTexture(cp, &q, &g, false); at += (size_t)s * (size_t)s * 4; }
        { SDL_GPUTextureTransferInfo q; SDL_zero(q); q.transfer_buffer = tb; q.offset = (Uint32)total; q.pixels_per_row = q.rows_per_layer = (Uint32)n; SDL_GPUTextureRegion g; SDL_zero(g); g.texture = r->way; g.w = g.h = (Uint32)n; g.d = 1; SDL_UploadToGPUTexture(cp, &q, &g, false); }
        SDL_EndGPUCopyPass(cp); SDL_SubmitGPUCommandBuffer(cmd);
    } else { SDL_Log("gpu2: no map of the land (%s)", SDL_GetError()); }
    SDL_free(p); wy_paint = NULL; if (tb) SDL_ReleaseGPUTransferBuffer(r->dev, tb);
}
