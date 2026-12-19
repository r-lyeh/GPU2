// rook.c: the rooks behind the plough (part of gpu.c). They stand as what they are (farm/rook, src/ways.c); when somebody comes near, one goes up, the rest after it, they circle over the field and come down again, each to its own place,
// when the way is clear. By night they are off to the woods. While a bird is in the air its standing self is out of sight, and small.vert draws its wings (kind 23) from rook_rows.
#define RK_MAX 48
enum { RK_STANDS, RK_STARTLED, RK_FLIES, RK_LANDS, RK_ROOSTS };
typedef struct RkBird { float hx, hy, hz, yaw, size, x, y, z, vx, vy, vz, clock, flap; int act, flock; } RkBird;
static struct { RkBird b[RK_MAX]; int n, of; float ox, cx[4], cz[4], calm[4]; int nflock; bool night; } rook;
static void rook_find(void) {      // (again when the world is another)
    if (rook.of == wy_nthing && (!wy_nthing || rook.ox == wy_thing[0].x)) return; memset(&rook, 0, sizeof rook); rook.of = wy_nthing; if (wy_nthing) rook.ox = wy_thing[0].x; int m[4] = { 0 };
    for (int i = 0; i < wy_nthing && rook.n < RK_MAX; i++) {
        const WyThing *t = &wy_thing[i]; if (t->name != WT_ROOK_A && t->name != WT_ROOK_B) continue; int g = 0; while (g < rook.nflock && hypotf(rook.cx[g] / (float)m[g] - t->x, rook.cz[g] / (float)m[g] - t->z) > 60.0f) g++; if (g == 4) continue; if (g == rook.nflock) rook.nflock++;
        rook.cx[g] += t->x; rook.cz[g] += t->z; m[g]++; RkBird *b = &rook.b[rook.n++]; b->hx = b->x = t->x; b->hy = b->y = t->y; b->hz = b->z = t->z; b->yaw = t->yaw; b->size = t->scale; b->flock = g;
    }
    for (int g = 0; g < rook.nflock; g++) { rook.cx[g] /= (float)m[g]; rook.cz[g] /= (float)m[g]; }
}
static void rook_step(const R *r, const float cam[3], float dt) {
    rook_find(); if (!rook.n) return; const bool night = -r->sky_sun[1] < -0.03f || !r->life.birds;
    static float at[3], came[3]; static bool stirred; const bool jump = fabsf(cam[0] - at[0]) + fabsf(cam[1] - at[1]) + fabsf(cam[2] - at[2]) > 25.0f; memcpy(at, cam, sizeof at); if (jump) { memcpy(came, cam, sizeof came); stirred = false; } stirred = stirred || fabsf(cam[0] - came[0]) + fabsf(cam[1] - came[1]) + fabsf(cam[2] - came[2]) > 1.2f;      // (who comes from elsewhere at once finds them as if nobody had been there, and as long as he keeps still they stay)
    if (dt <= 0.0f || jump) { if (night != rook.night || jump) for (int i = 0; i < rook.n; i++) { RkBird *b = &rook.b[i]; b->act = night ? RK_ROOSTS : RK_STANDS; b->x = b->hx; b->y = b->hy; b->z = b->hz; } rook.night = night; return; }      // (the clock has jumped, or stands: nobody flies)
    for (int g = 0; g < rook.nflock; g++) {
        float d = 1e9f, sx = 0.0f, sz = 0.0f; for (int i = 0; i < rook.n; i++) { const RkBird *b = &rook.b[i]; if (b->flock != g) continue; const float dx = b->hx - cam[0], dz = b->hz - cam[2], dy = 0.6f * (b->hy + 1.0f - cam[1]), e = sqrtf(dx * dx + dy * dy + dz * dz); if (e < d) { d = e; sx = b->hx; sz = b->hz; } }
        if (d > 32.0f) rook.calm[g] += dt; else rook.calm[g] = 0.0f;
        for (int i = 0; i < rook.n; i++) {      // who is near goes first, the alarm runs through the flock
            RkBird *b = &rook.b[i]; if (b->flock != g) continue; const float u = vg_h01((uint32_t)i * 77u + 5u);
            if (b->act == RK_STANDS && ((d < 11.0f && stirred) || night)) { b->act = RK_STARTLED; b->clock = night && d >= 11.0f ? 12.0f * u : 0.045f * hypotf(b->hx - sx, b->hz - sz) + 0.7f * u * u; }
            if (b->act == RK_ROOSTS && !night) { const float a = 6.2832f * vg_h01((uint32_t)g + 9u) + 0.25f * u; b->act = RK_FLIES; b->clock = 4.0f; b->x = rook.cx[g] + 170.0f * cosf(a) + 20.0f * u; b->z = rook.cz[g] + 170.0f * sinf(a); b->y = fmaxf(geo_terrain_height(b->x, b->z), b->hy) + 26.0f + 9.0f * u; b->vx = -9.0f * cosf(a); b->vz = -9.0f * sinf(a); b->vy = 0.0f; }
            if (b->act == RK_FLIES && !night && b->clock < 0.0f && rook.calm[g] > 2.0f + 9.0f * u) b->act = RK_LANDS;
            if (b->act == RK_LANDS && (d < 22.0f || night)) { b->act = RK_FLIES; b->clock = 8.0f + 6.0f * u; }
        }
    }
    rook.night = night;
    for (int i = 0; i < rook.n; i++) {
        RkBird *b = &rook.b[i]; const int g = b->flock; const uint32_t h = (uint32_t)i * 131u + 17u; const float u = vg_h01(h), w = vg_h01(h + 1u); if (b->act == RK_STANDS || b->act == RK_ROOSTS) continue; b->clock -= dt;
        if (b->act == RK_STARTLED) {
            if (b->clock > 0.0f) continue; const float dx = b->x - cam[0], dz = b->z - cam[2], e = 1.0f / fmaxf(sqrtf(dx * dx + dz * dz), 0.5f), a = 0.9f * (u - 0.5f), c = cosf(a), s = sinf(a);      // off, away from who comes
            b->act = RK_FLIES; b->clock = 14.0f + 9.0f * w; b->vx = 2.6f * (dx * c - dz * s) * e; b->vz = 2.6f * (dz * c + dx * s) * e; b->vy = 2.4f; b->y += 0.25f;
        }
        float ax, ay, az, want = 8.5f + 1.5f * w, turn = 7.0f;      // where to, how fast, how hard it turns (m/s2)
        if (b->act == RK_FLIES) {      // round the middle of the field, each ring a little wider or higher than the next; at night to the woods, straight on
            const float ox = b->x - rook.cx[g], oz = b->z - rook.cz[g], e = fmaxf(sqrtf(ox * ox + oz * oz), 1.0f), R_ = 20.0f + 16.0f * u, in = fminf(fmaxf((e - R_) / 14.0f, -1.0f), 1.0f);
            ax = -oz / e - in * ox / e; az = ox / e - in * oz / e; if (night) { ax = ox / e; az = oz / e; if (e > 190.0f) { b->act = RK_ROOSTS; b->x = b->hx; b->y = b->hy; b->z = b->hz; continue; } }
            ay = (fmaxf(geo_terrain_height(b->x, b->z), b->hy) + 9.0f + 9.0f * w - b->y) * 0.10f; ay = fminf(fmaxf(ay, -0.35f), 0.50f);
        } else {      // down: in a long slope, slower and slower, the last metre from above
            const float ox = b->hx - b->x, oy = b->hy + 0.15f - b->y, oz = b->hz - b->z, e = sqrtf(ox * ox + oz * oz), up = fminf(0.34f * fmaxf(e - 1.0f, 0.0f), 10.0f); if (e < 0.35f && oy > -0.35f) { b->act = RK_STANDS; b->x = b->hx; b->y = b->hy; b->z = b->hz; b->vx = b->vy = b->vz = 0.0f; continue; }
            const float l = 1.0f / fmaxf(e, 0.2f); ax = ox * l; az = oz * l; ay = fminf(fmaxf((oy + up) / fmaxf(e * 0.5f, 0.8f), -0.8f), 0.4f); want = fminf(want, 1.3f + 0.55f * e); turn = 12.0f;
        }
        for (int k = 0; k < rook.n; k++) { const RkBird *o = &rook.b[k]; if (k == i || o->act < RK_FLIES || o->act > RK_LANDS) continue; const float dx = b->x - o->x, dy = b->y - o->y, dz = b->z - o->z, dd = dx * dx + dy * dy + dz * dz; if (dd < 4.0f && dd > 1e-4f) { const float s = 0.5f * (1.0f - sqrtf(dd) / 2.0f) / sqrtf(dd); ax += dx * s; ay += dy * s; az += dz * s; } }      // (not through each other)
        const float l = want / fmaxf(sqrtf(ax * ax + ay * ay + az * az), 0.01f); float gx = ax * l - b->vx, gy = ay * l - b->vy, gz = az * l - b->vz; const float q = sqrtf(gx * gx + gy * gy + gz * gz), m = q > 1e-4f ? fminf(q * 2.5f, turn) / q * dt : 0.0f; b->vx += gx * m; b->vy += gy * m; b->vz += gz * m;
        b->x += b->vx * dt; b->y += b->vy * dt; b->z += b->vz * dt; const float gr = geo_terrain_height(b->x, b->z) + 0.15f; if (b->y < gr) { b->y = gr; b->vy = fmaxf(b->vy, 0.0f); }
        const float fl = b->vy > 0.5f || b->act == RK_LANDS ? 1.0f : 0.30f + 0.55f * (sinf(b->clock * 1.1f + 20.0f * u) > -0.1f ? 1.0f : 0.0f); b->flap += (fl - b->flap) * fminf(4.0f * dt, 1.0f);      // (hard up and down, between that some beats and a glide)
    }
}
static bool rook_up(const FlInst *q) { for (int i = 0; i < rook.n; i++) if (rook.b[i].hx == q->x && rook.b[i].hz == q->z) return rook.b[i].act >= RK_FLIES; return false; }
static float rook_ground(const FlInst *q) { for (int i = 0; i < rook.n; i++) if (rook.b[i].hx == q->x && rook.b[i].hz == q->z) return rook.b[i].hy; return q->y; }
// those in the air, for the shader, twelve at a time: x, y, z, and which way (0..255) * 8 + how hard it beats its wings (0..7) + its phase. from: where to go on; -1: that was all
static int rook_rows(int *from, float o[12][4]) {
    int n = 0, i = *from; memset(o, 0, 12 * sizeof *o); for (; i < rook.n && n < 12; i++) { const RkBird *b = &rook.b[i]; if (b->act != RK_FLIES && b->act != RK_LANDS) continue; const float a = atan2f(b->vz, b->vx) / 6.2831853f + 1.0f; o[n][0] = b->x; o[n][1] = b->y; o[n][2] = b->z; o[n++][3] = (float)(((int)(a * 256.0f) & 255) * 8 + (int)(b->flap * 7.0f + 0.5f)) + 0.05f + 0.9f * vg_h01((uint32_t)i * 7u + 3u); }
    *from = i < rook.n ? i : -1; return n;
}
