// crit.c: the smallest animals, that have a mind of their own (part of gpu.c): frogs that sit by the ponds and leap in when one comes near, crabs that run sideways over the wet sand, lizards that sun themselves on walls,
// wagtails that bob on the stones of a brook and fly on before one. Where they may be, the map of where.c and the shore say; a dozen of them at most are awake, the nearest. small.vert draws them (kind 13), from the 12 rows.
enum { CR_NONE, CR_FROG, CR_CRAB, CR_LIZARD, CR_WAGTAIL, CR_BEETLE, CR_SKINK };
enum { CR_REST, CR_GO, CR_AWAY, CR_GONE };
typedef struct { uint32_t id; int kind, act, seen; float hx, hy, hz, x, y, z, yaw, tx, ty, tz, sx, sy, sz, t, len, clock, pose; } Crit;      // h: its place, s and t: from where to where it goes, t of len seconds done
#define CR_MAX 48
static struct { Crit c[CR_MAX]; int n, frame; float x, z; bool on; } cr;
static Crit *cr_of(uint32_t id, int kind, float x, float y, float z, float yaw) {      // (a new one, or the one that is known)
    Crit *old = NULL; for (int i = 0; i < cr.n; i++) { if (cr.c[i].id == id) { cr.c[i].seen = cr.frame; return &cr.c[i]; } if (!old || cr.c[i].seen < old->seen) old = &cr.c[i]; }
    Crit *c = cr.n < CR_MAX ? &cr.c[cr.n++] : old && old->seen < cr.frame ? old : NULL; if (!c) return NULL;
    memset(c, 0, sizeof *c); c->id = id; c->kind = kind; c->seen = cr.frame; c->x = c->hx = x; c->y = c->hy = y; c->z = c->hz = z; c->yaw = yaw; c->clock = 1.0f + 5.0f * vg_h01(id + 9u); return c;
}
static void cr_find(const R *r, const float cam[3], float warm) {      // who lives round here
    cr.frame++; cr.x = cam[0]; cr.z = cam[2]; const float wl = r->water.level;
    if (warm > 0.3f) for (int i = 0; i < geo_pond_count(); i++) {      // frogs: on the banks of the green ponds, and by the clear ones
        const GeoPond *p = geo_pond_get(i); if ((p->kind != GEO_POND_GREEN && p->kind != GEO_POND_PEAT && geo_erg_at(p->x, p->z) < 0.5f) || hypotf(p->x - cam[0], p->z - cam[2]) > p->r + 24.0f) continue; const int n = (int)fminf(6.0f + 1.6f * p->r, 22.0f);
        for (int k = 0; k < n; k++) { const uint32_t h = vg_hash(0xF406u + (uint32_t)(i * 64 + k)); const float a = 6.2832f * ((float)k + 0.8f * vg_h01(h)) / (float)n, c = cosf(a), s = sinf(a); float lo = 0.0f, hi = 2.0f * p->r + 2.0f; for (int e = 0; e < 12; e++) { const float m = 0.5f * (lo + hi); if (geo_pond_dist(p->x + m * c, p->z + m * s, NULL) < -0.10f - 0.30f * vg_h01(h + 1u)) lo = m; else hi = m; }
            const float x = p->x + lo * c, z = p->z + lo * s; if (hypotf(x - cam[0], z - cam[2]) < 22.0f && fabsf(geo_terrain_height(x, z) - p->y) < 0.7f && wm_at(x, z).top < 2) cr_of(h, CR_FROG, x, fmaxf(wy_mesh(x, z), p->y - 0.012f), z, a + 3.1416f + 1.2f * (vg_h01(h + 2u) - 0.5f)); }
    }
    const Shore *s = r->shore; if (s && s->have && s->cpu && warm > 0.3f && fabsf(cam[1] - wl) < 9.0f) for (int b = -7; b <= 7; b++) for (int a = -7; a <= 7; a++) {      // crabs: on the strip of sand that the waves wet
        const float G = 2.6f; const int ix = (int)floorf(cam[0] / G) + a, iz = (int)floorf(cam[2] / G) + b; const uint32_t h = vg_hash((uint32_t)ix * 0x9E3779B1u ^ vg_hash((uint32_t)iz + 0xC4ABu)); if (vg_h01(h) > 0.22f) continue; const float x = ((float)ix + vg_h01(h + 1u)) * G, z = ((float)iz + vg_h01(h + 2u)) * G, g = geo_terrain_height(x, z);
        if (g < wl + 0.10f || g > wl + 0.95f) continue; float m[4], sea; sw_shore(s, x, z, m, &sea); if (sea < 0.5f || fabsf(geo_terrain_height(x + 1.5f, z) - g) + fabsf(geo_terrain_height(x, z + 1.5f) - g) > 0.8f) continue; cr_of(h, CR_CRAB, x, g, z, 6.2832f * vg_h01(h + 3u));
    }
    const Flora *f = r->flora; const float *sun = r->sky_sun; const float sy = -sun[1]; if (f && warm > 0.6f && sy > 0.25f && r->weather.rain < 0.05f) for (int i = 0; i < wy_nthing; i++) {      // lizards: on walls that the sun warms
        const WyThing *t = &wy_thing[i]; if (!(t->name <= WT_WALL_B || (t->name >= WT_COTTAGE_A && t->name <= WT_CHAPEL) || (t->name >= WT_KEEP && t->name <= WT_CROFT) || (t->name >= WT_RAMPART_A && t->name <= WT_TOWER_B) || (t->name >= WT_TOWER_C && t->name <= WT_TOWER_F) || (t->name >= WT_ABBEY_A && t->name <= WT_STUB))) continue; const int id = f->thing[t->name]; if (id < 0 || !f->col[id].n) continue; const FlCol *c = &f->col[id];
        if (hypotf(t->x - cam[0], t->z - cam[2]) > c->reach * t->scale + 12.0f) continue; const float cy = cosf(t->yaw), sn = sinf(t->yaw); int have = 0;
        for (int k = 0; k < 90 && have < 3; k++) { const uint32_t h = vg_hash((uint32_t)i * 0x9E3779B1u ^ (uint32_t)(k + 0x112A)); const float *q = &c->tri[(int)(vg_h01(h) * (float)c->n) % c->n * 9]; const float e1[3] = { q[3] - q[0], q[4] - q[1], q[5] - q[2] }, e2[3] = { q[6] - q[0], q[7] - q[1], q[8] - q[2] }; float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] }; const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (l < 0.10f || fabsf(n[1]) > 0.25f * l) continue;
            const float X = (q[0] + q[3] + q[6]) / 3.0f, Y = (q[1] + q[4] + q[7]) / 3.0f, Z = (q[2] + q[5] + q[8]) / 3.0f, nx = (n[0] * cy - n[2] * sn) / l, nz = (n[0] * sn + n[2] * cy) / l, x = t->x + t->scale * (X * cy - Z * sn), z = t->z + t->scale * (X * sn + Z * cy), y = t->y + t->scale * (Y + X * t->tilt / t->scale), up = y - geo_terrain_height(x, z);
            if (up < 0.35f || up > 2.3f || -(nx * sun[0] + nz * sun[2]) < 0.15f || hypotf(x - cam[0], z - cam[2]) > 12.0f) continue; have++; cr_of(h, CR_LIZARD, x + 0.012f * nx, y, z + 0.012f * nz, atan2f(nz, nx)); }
    }
    if (warm > 0.3f && geo_erg_at(cam[0], cam[2]) > 0.2f) for (int b = -6; b <= 6; b++) for (int a = -6; a <= 6; a++) {      // the desert: beetles that climb the dunes, lizards that lie in wait and run
        const float G = 2.4f; const int ix = (int)floorf(cam[0] / G) + a, iz = (int)floorf(cam[2] / G) + b; const uint32_t h = vg_hash((uint32_t)ix * 0x9E3779B1u ^ vg_hash((uint32_t)iz + 0xDE5Eu)); if (vg_h01(h) > 0.16f) continue; const float x = ((float)ix + vg_h01(h + 1u)) * G, z = ((float)iz + vg_h01(h + 2u)) * G;
        if (geo_erg_at(x, z) > 0.8f) cr_of(h, vg_h01(h + 4u) < 0.72f ? CR_BEETLE : CR_SKINK, x, wy_mesh(x, z), z, 6.2832f * vg_h01(h + 3u)); }
    for (int i = 0; i < wy_nthing; i++) {      // wagtails: on the stones in the brooks, one to a stretch
        const WyThing *t = &wy_thing[i]; if (t->name != WT_STONE_A && t->name != WT_STONE_B) continue; const uint32_t h = vg_hash((uint32_t)i * 977u + 0x3A6u); if (vg_h01(h) > 0.16f || hypotf(t->x - cam[0], t->z - cam[2]) > 32.0f) continue; cr_of(h, CR_WAGTAIL, t->x, t->y + 0.60f * t->scale + 0.01f, t->z, 6.2832f * vg_h01(h + 1u));
    }
}
static void cr_go(Crit *c, float x, float y, float z, float len, int act) { c->sx = c->x; c->sy = c->y; c->sz = c->z; c->tx = x; c->ty = y; c->tz = z; c->t = 0; c->len = fmaxf(len, 0.05f); c->act = act; if (hypotf(x - c->x, z - c->z) > 0.01f && c->kind != CR_LIZARD) c->yaw = atan2f(z - c->z, x - c->x) + (c->kind == CR_CRAB ? 1.5708f : 0.0f); }
static void cr_think(R *r, Crit *c, const float cam[3], float dt) {
    const float dx = c->x - cam[0], dz = c->z - cam[2], d = hypotf(dx, dz), who = fabsf(c->y - cam[1]) < 3.5f ? d : 1e9f; c->clock -= dt; const float u = vg_h01(c->id + (uint32_t)(cr.frame * 7)), wl = r->water.level;
    if (c->act == CR_GO || c->act == CR_AWAY) {
        c->t += dt; float k = fminf(c->t / c->len, 1.0f); const bool there = k >= 1.0f; const float arc = c->kind == CR_FROG ? 0.26f * c->len * 2.2f : c->kind == CR_WAGTAIL && c->len > 0.5f ? 1.3f : c->kind == CR_WAGTAIL ? 0.05f : 0.0f; if (c->kind != CR_FROG) k = k * k * (3.0f - 2.0f * k);
        c->x = c->sx + (c->tx - c->sx) * k; c->z = c->sz + (c->tz - c->sz) * k; c->y = c->sy + (c->ty - c->sy) * k + arc * 4.0f * k * (1.0f - k); if (c->kind == CR_CRAB) c->y = geo_terrain_height(c->x, c->z); if (c->kind >= CR_BEETLE) c->y = wy_mesh(c->x, c->z); if (c->kind == CR_WAGTAIL) { const float g = fmaxf(geo_terrain_height(c->x, c->z), wl) + 0.05f; if (c->y < g) c->y = g; } c->pose = k;
        if (there) { if (c->kind == CR_FROG && c->act == CR_AWAY) { rp_push(c->tx, c->tz, 0.16f, 0.55f); c->act = CR_GONE; c->clock = 9.0f + 14.0f * u; } else if ((c->kind == CR_LIZARD || c->kind == CR_CRAB) && c->act == CR_AWAY && who < 4.0f) { c->act = CR_GONE; c->clock = 8.0f + 12.0f * u; } else { c->act = CR_REST; c->clock = 1.0f + 5.0f * u; } c->pose = 0.0f; if (c->kind == CR_WAGTAIL) { c->hx = c->x; c->hy = c->y; c->hz = c->z; } }
        return;
    }
    if (c->act == CR_GONE) { if (c->clock < 0.0f && who > (c->kind == CR_FROG ? 5.0f : 4.5f)) { c->x = c->hx; c->y = c->hy; c->z = c->hz; c->act = CR_REST; c->clock = 3.0f + 5.0f * u; } return; }
    switch (c->kind) {
        case CR_BEETLE: if (c->clock < 0.0f) { const float a = c->yaw + 1.1f * (u - 0.5f), l = 0.25f + 0.5f * u, x = c->x + l * cosf(a), z = c->z + l * sinf(a); c->clock = u < 0.25f ? 2.5f : 0.05f; if (hypotf(x - c->hx, z - c->hz) < 4.0f) cr_go(c, x, c->y, z, l / 0.16f, CR_GO); else c->yaw = atan2f(c->hz - c->z, c->hx - c->x); } break;
        case CR_SKINK: { const bool off = who < 2.6f; if (off || c->clock < 0.0f) { const float a = off ? atan2f(dz, dx) + 1.2f * (u - 0.5f) : 6.2832f * u, l = off ? 1.5f + 2.0f * u : 0.3f + 0.8f * u, x = c->x + l * cosf(a), z = c->z + l * sinf(a); c->clock = 2.0f + 5.0f * u; if (geo_erg_at(x, z) > 0.6f && (off || hypotf(x - c->hx, z - c->hz) < 3.0f)) cr_go(c, x, c->y, z, l / 2.6f, off ? CR_AWAY : CR_GO); } } break;
        case CR_FROG: if (who < 2.3f + 0.7f * vg_h01(c->id + 4u)) { int k = -1; geo_pond_dist(c->hx, c->hz, &k); if (k < 0) break; const GeoPond *p = geo_pond_get(k); const float ax = p->x - c->hx, az = p->z - c->hz, l = hypotf(ax, az), j = 0.75f + 0.5f * u; cr_go(c, c->hx + ax / l * j, p->y - 0.03f, c->hz + az / l * j, 0.42f, CR_AWAY); } else if (c->clock < 0.0f) { c->yaw += 0.7f * (u - 0.5f); c->clock = 3.0f + 8.0f * u; } break;
        case CR_CRAB: { if (who < 3.0f || c->clock < 0.0f) { const bool off = who < 3.0f; const float a = off ? atan2f(dz, dx) + 1.4f * (u - 0.5f) : 6.2832f * u, l = off ? 1.3f + 1.2f * u : 0.15f + 0.5f * u, x = c->x + l * cosf(a), z = c->z + l * sinf(a), g = geo_terrain_height(x, z); c->clock = 0.5f; if (g > wl + 0.05f && g < wl + 1.1f && (off || hypotf(x - c->hx, z - c->hz) < 1.6f)) cr_go(c, x, g, z, l / (off ? 1.5f : 0.45f), off ? CR_AWAY : CR_GO); } } break;
        case CR_LIZARD: if (who < 2.2f) cr_go(c, c->x, c->y + 0.75f, c->z, 0.38f, CR_AWAY); else if (c->clock < 0.0f) { const float y = c->y + 0.22f * (u - 0.45f); c->clock = 2.0f + 6.0f * u; if (fabsf(y - c->hy) < 0.15f) cr_go(c, c->x, y, c->z, 0.10f, CR_GO); } break;
        case CR_WAGTAIL: if (who < 5.5f || c->clock < -14.0f) {      // on to another stone, away from who comes
                int best = -1; float most = -1e9f; for (int i = 0; i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; if (t->name != WT_STONE_A && t->name != WT_STONE_B) continue; const float ex = t->x - c->x, ez = t->z - c->z, e = hypotf(ex, ez); if (e < 4.0f || e > 26.0f) continue; const float w = (who < 5.5f ? (ex * dx + ez * dz) / fmaxf(d, 0.1f) : 0.0f) - 0.3f * fabsf(e - 13.0f) + 3.0f * vg_h01(c->id + (uint32_t)(i + cr.frame)); if (w > most) { most = w; best = i; } }
                c->clock = 4.0f; if (best >= 0) { const WyThing *t = &wy_thing[best]; cr_go(c, t->x, t->y + 0.60f * t->scale + 0.01f, t->z, hypotf(t->x - c->x, t->z - c->z) / 7.5f + 0.4f, CR_AWAY); } } break;
        default: break;
    }
}
// the 12 nearest that can be seen, for the shader: x, y, z, and kind * 64 + which way it looks (0..63), + its pose (0: at rest .. 0.99)
static int cr_rows(R *r, const float cam[3], float dt, float warm, float o[12][4]) {
    memset(o, 0, 12 * sizeof *o); if (warm <= 0.0f || r->hm_stream || !r->life.birds) return 0; static float next; next -= dt;
    if (!cr.on || next <= 0.0f || fabsf(cam[0] - cr.x) + fabsf(cam[2] - cr.z) > 2.5f) { cr_find(r, cam, warm); cr.on = true; next = 0.7f; }
    float far_[12]; int n = 0;
    for (int i = 0; i < cr.n; i++) {
        Crit *c = &cr.c[i]; if (c->seen < cr.frame - 1 && c->act == CR_REST) continue; if (dt > 0.0f) cr_think(r, c, cam, dt); if (c->act == CR_GONE) continue;
        const float dx = c->x - cam[0], dy = c->y - cam[1], dz = c->z - cam[2], d = dx * dx + dy * dy + dz * dz; if (d > 40.0f * 40.0f || (n == 12 && d >= far_[11])) continue; int k = n < 12 ? n++ : 11; for (; k > 0 && far_[k - 1] > d; k--) { far_[k] = far_[k - 1]; memcpy(o[k], o[k - 1], 16); }
        const float a = c->yaw / 6.2831853f; far_[k] = d; o[k][0] = c->x; o[k][1] = c->y; o[k][2] = c->z; o[k][3] = (float)(c->kind * 64 + ((int)((a - floorf(a)) * 64.0f + 0.5f) & 63)) + (c->act == CR_REST ? 0.0f : 0.05f + 0.94f * fminf(fmaxf(c->pose, 0.0f), 1.0f));
    }
    return n;
}
