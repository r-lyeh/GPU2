// place.c: single places, each asked for by a line `place KIND X Z R` in the world file: within R metres the best spot for that kind is found, the ground made ready, and what library/place builds is set there.
// pl_gorge comes with the rivers (it cuts the land), pl_sites before the land is finished (they level ground), pl_things after it.
static float vg_vnoise(float x, float y, uint32_t seed);
enum { PL_WINDMILL, PL_AQUEDUCT, PL_BATH, PL_TERRACE, PL_BASALT, PL_GLACIER, PL_MONASTERY, PL_VILLAGE, PL_HARBOUR, PL_MINE, PL_CHARCOAL, PL_FORGE, PL_HEATH, PL_ALP, PL_SWAMP, PL_GORGE, PL_KINDS };
static const char *const PL_NAME[PL_KINDS] = { "windmill", "aqueduct", "bath", "terraces", "basalt", "glacier", "monastery", "village", "harbour", "mine", "charcoal", "forge", "heath", "alp", "swamp", "gorge" };
#define PL_MOST 24
static struct Place { int kind; float ask[3], x, z, y, yaw, c, s, gx, gz, r, a, b; bool ok; } pl_all[PL_MOST]; static int pl_n;      // x, z, y: its middle; yaw: which way its own x goes; gx, gz: how its ground climbs; r: how far it reaches; a, b: of its kind
static bool pl_ask(const char *line) { char k[16]; float v[3]; if (sscanf(line, "%*s %15s %f %f %f", k, &v[0], &v[1], &v[2]) != 4 || pl_n >= PL_MOST) return false; for (int i = 0; i < PL_KINDS; i++) if (!strcmp(k, PL_NAME[i])) { memset(&pl_all[pl_n], 0, sizeof pl_all[0]); pl_all[pl_n].kind = i; memcpy(pl_all[pl_n++].ask, v, 12); return true; } return false; }
static void pl_face(struct Place *p, float yaw) { p->yaw = yaw; p->c = cosf(yaw); p->s = sinf(yaw); }
static void pl_at(const struct Place *p, float u, float v, float *x, float *z) { *x = p->x + u * p->c - v * p->s; *z = p->z + u * p->s + v * p->c; }
static bool pl_near(float x, float z, float more) { for (int i = 0; i < pl_n; i++) if (pl_all[i].ok && hypotf(x - pl_all[i].x, z - pl_all[i].z) < pl_all[i].r + more) return true; return false; }
static const struct Place *pl_of(int kind) { for (int i = 0; i < pl_n; i++) if (pl_all[i].ok && pl_all[i].kind == kind) return &pl_all[i]; return NULL; }
// how much a place belongs to a wide one (heath, alp): 1 in it .. 0 outside, with an uneven edge
static float pl_in(int kind, float x, float z) { const struct Place *p = pl_of(kind); if (!p) return 0.0f; const float d = hypotf(x - p->x, z - p->z); return d > p->r * 1.3f ? 0.0f : 1.0f - vg_smooth(0.72f * p->r, 1.05f * p->r, d + 0.5f * p->r * (vg_vnoise(x * 0.035f, z * 0.035f, 311u) - 0.5f)); }

// a gorge: from the shore of a lake straight into a hill, its floor nearly level, so that its walls grow as the land rises over it
static void pl_gorge(void) {
    geo_cut_clear();
    for (int q = 0; q < pl_n; q++) { struct Place *p = &pl_all[q]; if (p->kind != PL_GORGE) continue; const int n = (int)(p->ask[2] / 14.0f); float best = 1e9f, A = 0.0f;
        for (int b = -n; b <= n; b++) for (int a = -n; a <= n; a++) {
            const float x = p->ask[0] + 14.0f * (float)a, z = p->ask[1] + 14.0f * (float)b, h = geo_terrain_height(x, z); if (a * a + b * b > n * n || h < -1.7f || h > 1.2f || geo_coast(x, z) < 1.0f) continue;
            for (int k = 0; k < 16; k++) { const float an = 0.392699f * (float)k, c = cosf(an), s = sinf(an); if (geo_terrain_height(x - 22.0f * c, z - 22.0f * s) > -3.0f) continue; const float h1 = geo_terrain_height(x + 55.0f * c, z + 55.0f * s); if (h1 < 16.0f) continue; const float h2 = geo_terrain_height(x + 100.0f * c, z + 100.0f * s), h3 = geo_terrain_height(x + 150.0f * c, z + 150.0f * s); if (h2 < 28.0f || h3 < 30.0f) continue;
                float side = 0.0f; for (int e = -1; e <= 1; e += 2) for (int i = 1; i < 4; i++) side += fabsf(geo_terrain_height(x + 45.0f * (float)i * c - 26.0f * (float)e * s, z + 45.0f * (float)i * s + 26.0f * (float)e * c) - geo_terrain_height(x + 45.0f * (float)i * c, z + 45.0f * (float)i * s)); const float v = side * 0.5f + fabsf(h2 - 46.0f) * 0.5f + fabsf(h3 - 50.0f) * 0.3f + 0.02f * hypotf(x - p->ask[0], z - p->ask[1]); if (v < best) { best = v; p->x = x; p->z = z; A = an; } } }
        if (best > 1e8f) { SDL_Log("gpu2: no hill by a lake for a gorge near %.0f %.0f", (double)p->ask[0], (double)p->ask[1]); continue; }
        pl_face(p, A); p->ok = true; p->a = 150.0f; p->r = 0.0f;
        const GeoCut g = { p->x, p->z, p->c, p->s, p->a, 1.9f, -1.9f, 5.0f, 7.0f }; geo_cut_add(&g);
        if (wo.nriver < WO_RIVERS) { const int m = 12; wo.river[wo.nriver].w0 = 0.7f; wo.river[wo.nriver].w1 = 1.3f; wo.river[wo.nriver].n = m; for (int i = 0; i < m; i++) { const float u = p->a - 6.0f - (p->a + 10.0f) * (float)i / (float)(m - 1); float x, z; pl_at(p, u, geo_cut_mid(&g, u), &x, &z); wo.river[wo.nriver].p[i][0] = x; wo.river[wo.nriver].p[i][1] = z; } wo.nriver++; }
        SDL_Log("gpu2: a gorge at %.0f %.0f, %.0f m long", (double)p->x, (double)p->z, (double)p->a); }
}
