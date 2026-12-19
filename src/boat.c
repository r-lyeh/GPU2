// boat.c: the boats (part of gpu.c). Moored, each lies on its rope: its bow is held, its stern swings with the wind and the water (worked out from the time alone, so a picture can be taken twice). One can be rowed:
// two oars, a stroke every two seconds, a hull that glides on when one stops; the shore, piers and other boats stop it. Where it is left it stays, on a rope of its own. Its place is written to the thing itself
// (wy_thing), so whoever walks, looks or casts a shade finds it where it is.
typedef struct { int i; float ax, az, ayaw, v, w, side, phase, dip[2], x, z, yaw, dx, dz, dyaw; } Boat;      // a: how it is moored; v: metres a second ahead, side: sideways, w: how fast it turns; dip: how deep each oar is in; d: how it has moved in this frame
static struct { Boat b[24]; int n, row; bool have; float go, turn, hard, bump; } bt = { .row = -1 };      // go, turn: what the rower wants (-1..1)
static bool bt_free(const Flora *f, const WyThing *me, float x, float z, float wl) {      // may a point of its hull be there
    if (geo_terrain_height(x, z) > wl - 0.20f) return false; float p[3] = { x, wl - 1.10f, z }; WyThing *t = (WyThing *)me; const int name = t->name; t->name = WT_STONE_A; bool hit = wk_walls(f, p); if (!hit) { float roof; const float q[3] = { x, wl, z }; hit = wk_floor(f, q, wl + 1.6f, wl + 9.0f, &roof) > wl + 0.02f; } t->name = name;      // (nor under a pier)
    return !hit;      // (its own walls do not count)
}
static bool bt_fits(const Flora *f, const WyThing *me, float x, float z, float yaw, float wl) {
    static const float P[8][2] = { { 1.80f, 0 }, { 1.0f, 0.26f }, { 1.0f, -0.26f }, { 0, 0.32f }, { 0, -0.32f }, { -1.1f, 0.30f }, { -1.1f, -0.30f }, { -1.7f, 0 } };      // (each with 0.4 m round it)
    const float c = cosf(yaw), s = sinf(yaw);
    for (int i = 0; i < 8; i++) if (!bt_free(f, me, x + P[i][0] * c - P[i][1] * s, z + P[i][0] * s + P[i][1] * c, wl)) return false; return true;
}
static void bt_gather(const Flora *f, float wl) {
    bt.have = true; bt.n = 0; for (int i = 0; i < wy_nthing && bt.n < 24; i++) { const WyThing *t = &wy_thing[i]; if (t->name != WT_BOAT || geo_terrain_height(t->x, t->z) > wl - 0.3f) continue; Boat *b = &bt.b[bt.n++]; memset(b, 0, sizeof *b); b->i = i; b->ax = b->x = t->x; b->az = b->z = t->z; b->ayaw = b->yaw = t->yaw; } (void)f;
}
static void bt_step(R *r, const Flora *f, const float cam[3], float dt, float wl) {      // before the plants' list is looked through (fl__deer)
    if (r->hm_stream || !wm.tried || !SDL_GetAtomicInt(&wm.done)) return; if (!bt.have) bt_gather(f, wl); const float t = r__secs(r), wd = r->veg.wind_deg * 0.0174532925f, ws = fminf(0.3f + r->veg.wind_strength, 2.5f);
    for (int k = 0; k < bt.n; k++) {
        Boat *b = &bt.b[k]; WyThing *th = &wy_thing[b->i]; const float x0 = b->x, z0 = b->z, y0 = b->yaw; b->dx = b->dz = b->dyaw = 0.0f; if (hypotf(b->x - cam[0], b->z - cam[2]) > 150.0f && k != bt.row) continue;
        if (k == bt.row) {
            if (dt > 0.0f) {
                const bool pull = bt.go != 0.0f || bt.turn != 0.0f; const float T = 1.9f / (1.0f + 0.35f * bt.hard); if (pull || b->phase > 0.0f) { b->phase += dt / T; if (b->phase >= 1.0f) b->phase = pull ? b->phase - 1.0f : 0.0f; }
                const float in = b->phase < 0.48f && pull ? sinf(b->phase / 0.48f * 3.14159f) : 0.0f;      // (the blades are in the water for half of it)
                const float l = fmaxf(fminf(bt.go + 0.9f * bt.turn, 1.0f), -1.0f), q = fmaxf(fminf(bt.go - 0.9f * bt.turn, 1.0f), -1.0f), pw = 3.3f * (1.0f + 0.7f * bt.hard); b->dip[0] = in * fabsf(l); b->dip[1] = in * fabsf(q);      // (left, right)
                b->v += 0.5f * (l + q) * pw * in * dt; b->w += 0.5f * (l - q) * 1.9f * in * dt; b->v *= expf(-dt * (0.30f + 0.16f * fabsf(b->v))); b->side *= expf(-dt * 1.6f); b->w *= expf(-dt * 1.05f);
                const float slip = b->w * dt, c_ = cosf(slip), s_ = sinf(slip), v = b->v; b->v = v * c_ + b->side * s_; b->side = b->side * c_ - v * s_;      // (it turns before it goes another way)
                float yaw = b->yaw + b->w * dt; const float c = cosf(yaw), s = sinf(yaw); float x = b->x + (b->v * c - b->side * s) * dt + 0.010f * ws * cosf(wd) * dt, z = b->z + (b->v * s + b->side * c) * dt + 0.010f * ws * sinf(wd) * dt; bt.bump *= expf(-dt * 5.0f);
                wk_select(f, b->x, b->z);
                if (bt_fits(f, th, x, z, yaw, wl) || !bt_fits(f, th, b->x, b->z, b->yaw, wl)) { b->x = x; b->z = z; b->yaw = yaw; }
                else if (bt_fits(f, th, x, z, b->yaw, wl)) { b->x = x; b->z = z; b->w *= -0.3f; }
                else { if (fabsf(b->v) > 0.25f) bt.bump = fminf(fabsf(b->v) * 0.05f, 0.08f); b->v *= -0.25f; b->side *= -0.25f; if (bt_fits(f, th, b->x, b->z, yaw, wl)) b->yaw = yaw; else b->w *= -0.3f; }
                wk_sel = NULL;
                if (b->phase < 0.48f && pull) for (int e = 0; e < 2; e++) if (b->dip[e] > 0.05f) { const float a = 0.55f - 1.1f * b->phase / 0.48f * ((e ? q : l) < 0.0f ? -1.0f : 1.0f) + ((e ? q : l) < 0.0f ? -1.1f : 0.0f), sd = e ? 1.0f : -1.0f, u = 0.12f + 1.15f * sinf(a), w = sd * (0.62f + 1.25f * cosf(a)); rp_push(b->x + u * c - w * s, b->z + u * s + w * c, 0.17f, dt * 3.4f * b->dip[e]); }
                if (fabsf(b->v) > 0.08f) { const float n = (b->v > 0.0f ? 2.0f : -1.9f), k_ = fminf(fabsf(b->v), 2.6f); rp_push(b->x + n * c, b->z + n * s, 0.30f, -dt * 1.9f * k_); rp_push(b->x - 0.9f * n * c, b->z - 0.9f * n * s, 0.36f, dt * 1.6f * k_); }      // (it heaps the water before it and leaves a hollow behind)
            }
        } else {                                        // on its rope, 0.4 m of it
            const float q = (float)(k * 7 % 11), sw = 0.085f * ws * (0.62f * sinf(t * 0.21f + q) + 0.38f * sinf(t * 0.47f + 2.1f * q)), side = sinf(wd - b->ayaw), yaw = b->ayaw + sw * 0.6f - 0.05f * ws * side, ease = b->v == 0.0f ? 1.0f : 1.0f; (void)ease;
            const float bx = b->ax + 2.1f * cosf(b->ayaw), bz = b->az + 2.1f * sinf(b->ayaw), g = 0.05f * ws * (sinf(t * 0.33f + 1.3f * q)); b->yaw = yaw; b->x = bx - (2.1f + g) * cosf(yaw); b->z = bz - (2.1f + g) * sinf(yaw);
        }
        b->dx = b->x - x0; b->dz = b->z - z0; b->dyaw = b->yaw - y0;
    }
}
static bool bt_rowing(void) { return bt.row >= 0; }
static const Boat *bt_of(const WyThing *t) { for (int k = 0; k < bt.n; k++) if (&wy_thing[bt.b[k].i] == t) return &bt.b[k]; return NULL; }
static bool bt_is(const WyThing *t) { return bt_of(t) != NULL; }
static bool bt_apply(const WyThing *t, FlInst *q) {      // the plants' list holds it where it was: now it goes where it is. true: it has moved so far that its shade must be drawn anew
    const Boat *b = bt_of(t); if (!b) return false; WyThing *w = (WyThing *)t; const bool far_ = hypotf(b->x - t->x, b->z - t->z) + 2.0f * fabsf(b->yaw - t->yaw) > 1e-6f; w->x = q->x = b->x; w->z = q->z = b->z; w->yaw = q->yaw = b->yaw; static float at[3]; if (b != &bt.b[bt.row < 0 ? 0 : bt.row]) return false;
    if (!far_ || fabsf(at[0] - b->x) + fabsf(at[1] - b->z) + 2.0f * fabsf(at[2] - b->yaw) < 0.40f) return false; at[0] = b->x; at[1] = b->z; at[2] = b->yaw; return true;
}
static void bt_moved(const WyThing *t, float o[3]) { const Boat *b = bt_of(t); o[0] = b ? b->dx : 0.0f; o[1] = b ? b->dz : 0.0f; o[2] = b ? b->dyaw : 0.0f; }
// ---- for whoever sits in it (demo.c)
static int bt_near(const float p[3]) { int best = -1; float d = 3.0f; for (int k = 0; k < bt.n; k++) { const float e = hypotf(bt.b[k].x - p[0], bt.b[k].z - p[2]); if (e < d) { d = e; best = k; } } return best; }
static bool bt_take(const float p[3]) { const int k = bt_near(p); if (k < 0) return false; bt.row = k; Boat *b = &bt.b[k]; b->v = b->w = b->side = b->phase = 0.0f; bt.go = bt.turn = bt.hard = 0.0f; return true; }
static void bt_leave(void) { if (bt.row < 0) return; Boat *b = &bt.b[bt.row]; b->ax = b->x; b->az = b->z; b->ayaw = b->yaw; b->dip[0] = b->dip[1] = b->phase = 0.0f; bt.row = -1; }
static bool bt_seat(const R *r, float o[3], float *dyaw, float tip[2]) {      // the rower's hips; how far the boat has turned; how it slopes
    if (bt.row < 0) return false; const Boat *b = &bt.b[bt.row]; float y = r->water.level + 0.03f, tilt = 0.0f; const Flora *f = r->flora; for (int i = 0; f && i < f->nboat; i++) if (fabsf(f->boat[i][0] - wy_thing[b->i].x) + fabsf(f->boat[i][1] - wy_thing[b->i].z) < 0.02f) { y = f->boat[i][3]; tilt = f->boat[i][4]; }
    o[0] = b->x - 0.55f * cosf(b->yaw); o[1] = y + 0.28f - 0.55f * tilt; o[2] = b->z - 0.55f * sinf(b->yaw); *dyaw = b->dyaw; tip[0] = tilt * cosf(b->yaw); tip[1] = tilt * sinf(b->yaw); return true;
}
static bool bt_is_rowed(const WyThing *t) { return bt.row >= 0 && bt_of(t) == &bt.b[bt.row]; }
static struct { float y, was; bool on; float oar[2][6], old[2][6]; } bt_up;      // (oar: x, y, z, turn, slope, size)
static void bt_block(float a[4], float b[4], float o[4][4]) {          // for tree_vs.glsl: how the rowed boat has moved since the last frame
    memset(a, 0, 16); memset(b, 0, 16); memset(o, 0, 64); if (bt.row < 0) { bt_up.on = false; return; } const Boat *q = &bt.b[bt.row]; a[0] = q->x; a[1] = q->z; a[2] = q->dyaw; a[3] = bt_up.on ? bt_up.y - bt_up.was : 0.0f; b[0] = q->dx; b[1] = q->dz; b[2] = 1.0f;
    for (int e = 0; e < 2; e++) { const float *w = bt_up.old[e], *n = bt_up.oar[e]; float *p = o[e * 2], *s = o[e * 2 + 1]; p[0] = w[0]; p[1] = w[1]; p[2] = w[2]; p[3] = w[3]; s[0] = w[4]; s[1] = w[5]; s[2] = n[0]; s[3] = n[2]; }
}
// the oars of the nearest boats (fl__deer puts them into the plants' list): where the handle is (x, y, z), its turn, how it slopes, its size, whose it is
#define BT_OAR 2.60f                                    // how long the recipe makes it (library/farm/shore.c2)
static int bt_oars(const R *r, const Flora *f, const float cam[3], float o[12][7]) {
    int n = 0;
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < bt.n && n < 11; k++) {
        const Boat *b = &bt.b[k]; const bool rowed = k == bt.row; if (rowed != !pass || hypotf(b->x - cam[0], b->z - cam[2]) > (rowed ? 90.0f : 45.0f)) continue; float y = r->water.level + 0.03f, tilt = 0.0f; for (int i = 0; i < f->nboat; i++) if (fabsf(f->boat[i][0] - wy_thing[b->i].x) + fabsf(f->boat[i][1] - wy_thing[b->i].z) < 0.02f) { y = f->boat[i][3]; tilt = f->boat[i][4]; }
        const bool first = !bt_up.on; if (rowed) { bt_up.was = bt_up.y; bt_up.y = y; if (!bt_up.on) bt_up.was = y; bt_up.on = true; }
        const float c = cosf(b->yaw), s = sinf(b->yaw);
        for (int e = 0; e < 2; e++) {
            const float sd = e ? 1.0f : -1.0f; float A[3], B[3];
            if (rowed) { const float in = b->phase < 0.48f, a = b->phase <= 0.0f ? 0.25f : in ? 0.55f - 1.1f * b->phase / 0.48f : -0.55f + 1.1f * (b->phase - 0.48f) / 0.52f, up = b->phase <= 0.0f ? 0.10f : in ? (b->dip[e] > 0.0f ? -0.16f * b->dip[e] : 0.12f) : 0.20f * sinf((b->phase - 0.48f) / 0.52f * 3.14159f);
                A[0] = 0.12f - 0.75f * sinf(a); A[2] = sd * (0.62f - 0.42f * cosf(a)); A[1] = 0.60f - 0.35f * up; B[0] = 0.12f + 1.65f * sinf(a); B[2] = sd * (0.62f + 1.45f * cosf(a)); B[1] = 0.05f + up; }
            else { A[0] = -1.35f; A[1] = 0.305f; A[2] = sd * 0.27f; B[0] = 1.25f; B[1] = 0.32f; B[2] = sd * 0.20f; }
            float *q = o[n++]; const float ax = b->x + A[0] * c - A[2] * s, ay = y + A[1] + A[0] * tilt, az = b->z + A[0] * s + A[2] * c, bx = b->x + B[0] * c - B[2] * s, by = y + B[1] + B[0] * tilt, bz = b->z + B[0] * s + B[2] * c, l = fmaxf(hypotf(bx - ax, bz - az), 0.1f);
            q[0] = ax; q[1] = ay; q[2] = az; q[3] = atan2f(bz - az, bx - ax); q[4] = (by - ay) / l; q[5] = l / BT_OAR; q[6] = rowed ? -600.0f : -400.0f;
            if (rowed) { memcpy(bt_up.old[e], first ? q : bt_up.oar[e], sizeof bt_up.old[e]); memcpy(bt_up.oar[e], q, sizeof bt_up.oar[e]); }
        }
    }
    return n;
}
// ---- what floats: leaves, twigs and bits of bark that a brook carries along, round its stones and through the eddies behind them, or that drift on a lake (small.vert, kind 14)
typedef struct { float x, y, z, yaw, turn, age, life; int kind; bool on; } Bit_;
#define FB_MAX 36
static struct { Bit_ b[FB_MAX]; uint32_t seed; float st[24][3]; int nst; float sx, sz; } fb;
static float fb_r(void) { fb.seed = fb.seed * 1664525u + 1013904223u; return (float)(fb.seed >> 8) / 16777216.0f; }
static void fb_step(R *r, const float cam[3], float dt) {
    if (r->hm_stream || r->weather.ice > 0.1f || !r->water.on) return; const float t = r__secs(r), wl = r->water.level, wd = r->veg.wind_deg * 0.0174532925f, ws = r->veg.wind_strength;
    if (fabsf(cam[0] - fb.sx) + fabsf(cam[2] - fb.sz) > 3.0f || !fb.seed) { if (!fb.seed) fb.seed = 77u; fb.sx = cam[0]; fb.sz = cam[2]; fb.nst = 0; for (int i = 0; i < wy_nthing && fb.nst < 24; i++) { const WyThing *q = &wy_thing[i]; if ((q->name == WT_STONE_A || q->name == WT_STONE_B) && hypotf(q->x - cam[0], q->z - cam[2]) < 17.0f) { float *s = fb.st[fb.nst++]; s[0] = q->x; s[1] = q->z; s[2] = 0.45f * q->scale; } } }
    for (int k = 0; k < FB_MAX; k++) {
        Bit_ *b = &fb.b[k]; const bool first = !b->on && b->life == 0.0f;
        if (!b->on || hypotf(b->x - cam[0], b->z - cam[2]) > 17.0f || b->age > b->life) {
            b->on = false; b->life = 1.0f; const float a = 6.2832f * fb_r(), d = first ? 15.0f * sqrtf(fb_r()) : 3.0f + 12.0f * fb_r(), x = cam[0] + d * cosf(a), z = cam[2] + d * sinf(a); GeoRiverPt q; const float e = geo_river_dist(x, z, &q); const bool brook = e < -0.15f && !q.pond && !q.lava && q.slope < 0.10f && q.y > wl + 0.05f, pond = e < -0.4f && (q.pond == GEO_POND_GREEN || q.pond == GEO_POND_PEAT), lake = !brook && !pond && geo_terrain_height(x, z) < wl - 0.15f && k % 3 == 0;
            if (!brook && !pond && !lake) continue; b->x = x; b->z = z; b->y = brook || pond ? q.y : wl; b->yaw = 6.2832f * fb_r(); b->turn = fb_r() - 0.5f; b->age = 0.0f; b->life = 10.0f + 20.0f * fb_r(); b->kind = (int)(fb_r() * 4.0f); b->on = true;
        }
        if (dt <= 0.0f) continue; b->age += dt; GeoRiverPt q; const float e = geo_river_dist(b->x, b->z, &q); float vx = 0.03f * ws * cosf(wd), vz = 0.03f * ws * sinf(wd), spin = 0.10f * b->turn;
        if (e < 1.0f && !q.pond && q.y > wl + 0.02f) {
            const float in = fmaxf(fminf(-e / fmaxf(q.w, 0.3f), 1.0f), 0.0f), v = (0.55f + 2.4f * r__sstep(0.03f, 0.40f, q.slope)) * (0.30f + 0.75f * sqrtf(in)); vx = q.dx * v; vz = q.dz * v; b->y = q.y; spin = (1.6f - 1.4f * in) * b->turn * 2.0f; if (q.slope > 0.13f || e > 0.0f) b->age = b->life;      // (white water swallows it)
            for (int s = 0; s < fb.nst; s++) { const float dx = b->x - fb.st[s][0], dz = b->z - fb.st[s][1], R_ = fb.st[s][2], d2 = dx * dx + dz * dz; if (d2 > 9.0f * R_ * R_ + 0.6f) continue; const float al = dx * q.dx + dz * q.dz, ac = -dx * q.dz + dz * q.dx, d = sqrtf(d2) + 1e-3f;
                if (al < 0.3f * R_) { const float k_ = v * R_ * R_ / fmaxf(d2, 0.8f * R_ * R_); vx += dx / d * k_ * 0.9f; vz += dz / d * k_ * 0.9f; }      // (parted)
                else if (al < 3.2f * R_ && fabsf(ac) < 1.0f * R_) { const float g = v * (1.0f - fabsf(ac) / R_), sg = ac > 0.0f ? 1.0f : -1.0f; vx -= q.dx * g * 1.15f + q.dz * sg * 0.25f * v; vz -= q.dz * g * 1.15f - q.dx * sg * 0.25f * v; spin += 2.2f * sg; } }      // (behind it the water runs back and turns)
        } else { vx += 0.02f * sinf(0.3f * t + b->z); vz += 0.02f * cosf(0.27f * t + b->x); if (e < 0.5f && q.pond) { if (e > -0.35f) b->age = b->life; } else if (geo_terrain_height(b->x, b->z) > wl - 0.05f) b->age = b->life; }
        b->x += vx * dt; b->z += vz * dt; b->yaw += spin * dt;
    }
}
static int fb_rows(const float cam[3], int from, float o[12][4]) {      // twelve at a time: x, y, z, its kind * 64 + how it lies + 0.01..0.99 how clearly it is there
    memset(o, 0, 12 * sizeof *o); int n = 0; (void)cam; for (int k = from; k < from + 12 && k < FB_MAX; k++) { const Bit_ *b = &fb.b[k]; if (!b->on) continue; const float a = b->yaw / 6.2831853f, s = fminf(fminf(b->age, b->life - b->age), 1.0f); if (s <= 0.0f) continue; float *q = o[n++]; q[0] = b->x; q[1] = b->y + rp_height(b->x, b->z, b->y) + 0.012f; q[2] = b->z; q[3] = (float)((b->kind + 1) * 64 + ((int)((a - floorf(a)) * 64.0f + 0.5f) & 63)) + 0.01f + 0.98f * s; } return n;
}
// ---- the eaves of what is built: where the rain runs off a roof. Found once, by the thread that makes the map (where.c): the lower edges of the lowest slope of every roof
#define EV_MAX 28

static void ev_find(const Flora *f) {
    for (int w = 0; w < WT_HEDGE_A; w++) {
        const int id = f->thing[w]; if (id < 0 || !f->col[id].n || f->p[id].height < 2.0f || wt_soft(w) || w == WT_BOAT || w == WT_JETTY || w == WT_BRIDGE) continue; const FlCol *c = &f->col[id]; static float E[4096][8]; int n = 0;
        for (int k = 0; k < c->n && n < 4096; k++) { const float *q = &c->tri[k * 9]; const float a[3] = { q[3] - q[0], q[4] - q[1], q[5] - q[2] }, b[3] = { q[6] - q[0], q[7] - q[1], q[8] - q[2] }, N[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; const float l = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]); if (l < 0.02f || fabsf(N[1]) < 0.35f * l || fabsf(N[1]) > 0.97f * l) continue;
            for (int e = 0; e < 3 && n < 4096; e++) { const float *u = q + e * 3, *v = q + (e + 1) % 3 * 3, *o = q + (e + 2) % 3 * 3; const float L = hypotf(v[0] - u[0], v[2] - u[2]); if (L < 0.30f || fabsf(v[1] - u[1]) > 0.12f * L || u[1] < 1.4f || o[1] < fmaxf(u[1], v[1]) + 0.06f) continue; const float mx = 0.5f * (u[0] + v[0]), mz = 0.5f * (u[2] + v[2]); float ox = (v[2] - u[2]) / L, oz = -(v[0] - u[0]) / L; if (ox * (o[0] - mx) + oz * (o[2] - mz) > 0.0f) { ox = -ox; oz = -oz; } float *s = E[n++]; s[0] = u[0]; s[1] = 0.5f * (u[1] + v[1]); s[2] = u[2]; s[3] = v[0]; s[4] = v[2]; s[5] = ox; s[6] = oz; s[7] = L; } }
        for (int k = 0; k < n; k++) { const float *s = E[k], mx = 0.5f * (s[0] + s[3]), mz = 0.5f * (s[2] + s[4]); bool low = true; for (int j = 0; j < n && low; j++) { const float *q = E[j]; if (j == k || q[1] > s[1] - 0.03f || q[5] * s[5] + q[6] * s[6] < 0.8f) continue; const float dx = 0.5f * (q[0] + q[3]) - mx, dz = 0.5f * (q[2] + q[4]) - mz, out = dx * s[5] + dz * s[6], al = fabsf(-dx * s[6] + dz * s[5]); if (out > 0.02f && out < 7.0f && al < 0.5f * (q[7] + s[7]) && s[1] - q[1] < 7.0f) low = false; }      // (another slope catches it lower down)
            const float ax = mx + 0.12f * s[5], az = mz + 0.12f * s[6]; for (int k2 = 0; k2 < c->n && low; k2++) { const float *q = &c->tri[k2 * 9], d = (q[3] - q[0]) * (q[8] - q[2]) - (q[6] - q[0]) * (q[5] - q[2]); if (fabsf(d) < 1e-7f) continue;
                const float u = ((ax - q[0]) * (q[8] - q[2]) - (q[6] - q[0]) * (az - q[2])) / d, v = ((q[3] - q[0]) * (az - q[2]) - (ax - q[0]) * (q[5] - q[2])) / d; if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && q[1] + u * (q[4] - q[1]) + v * (q[7] - q[1]) > s[1] + 0.06f) low = false; }      // (nor what has something over it: the slanting beams under a tower's floors dripped into its rooms)
            if (!low) continue; if (ev[w].n < EV_MAX) { float *o = ev[w].s[ev[w].n++]; o[0] = s[0] + 0.03f * s[5]; o[1] = s[1]; o[2] = s[2] + 0.03f * s[6]; o[3] = s[3] + 0.03f * s[5]; o[4] = s[4] + 0.03f * s[6]; o[5] = s[7]; } }
    }
}
static int ev_rows(const float cam[3], float o[12][4]) {      // the six nearest: from (x, y, z), its length; along (x, z), where the ground is, a number of its own
    float far_[6]; int n = 0; memset(o, 0, 12 * sizeof *o);
    for (int i = 0; i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; if (t->name >= WT_HEDGE_A || !ev[t->name].n || hypotf(t->x - cam[0], t->z - cam[2]) > 34.0f) continue; const float c = cosf(t->yaw), s = sinf(t->yaw), S = t->scale;
        for (int k = 0; k < ev[t->name].n; k++) { const float *q = ev[t->name].s[k]; const float x0 = t->x + S * (q[0] * c - q[2] * s), z0 = t->z + S * (q[0] * s + q[2] * c), x1 = t->x + S * (q[3] * c - q[4] * s), z1 = t->z + S * (q[3] * s + q[4] * c), mx = 0.5f * (x0 + x1), mz = 0.5f * (z0 + z1), d = hypotf(mx - cam[0], mz - cam[2]) - 0.5f * q[5]; if (d > 22.0f || (n == 6 && d >= far_[5])) continue;
            int m = n < 6 ? n++ : 5; for (; m > 0 && far_[m - 1] > d; m--) { far_[m] = far_[m - 1]; memcpy(o[m * 2], o[m * 2 - 2], 32); } far_[m] = d; float *a = o[m * 2]; const float L = fmaxf(hypotf(x1 - x0, z1 - z0), 1e-3f); a[0] = x0; a[1] = t->y + S * q[1]; a[2] = z0; a[3] = L; a[4] = (x1 - x0) / L; a[5] = (z1 - z0) / L; a[6] = fmaxf(geo_terrain_height(mx, mz), -2.0f); a[7] = (float)((i * 31 + k * 7) % 97); } }
    return n;
}
