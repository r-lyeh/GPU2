// walk.c: going on foot. What holds one up and what one bumps into: the land, the caves' rock (src/ground.c), trunks, and everything built, by the very triangles that are drawn (flora.c keeps them), so whatever
// a recipe builds can be walked into, up its stairs and over its floors, with nothing said about it here. Free flight is demo.c's.
#define WK_EYE 1.95f                                    // a tall person: over the grass. Under a low ceiling one stoops
#define WK_LOW 1.05f                                    // and crouching: under the tips of the grass
#define WK_R 0.40f                                      // half a person's width, elbows out: the camera's near plane stays off the walls
#define WK_STEP 0.48f                                   // the highest step taken without a jump
typedef struct { float feet[3], vy, eye, off; int stuck; bool on, ground, thing, swim, low; float tip[2], held, from[2], down; } Walk;      // low: crouching, down: how far the eye has come down for it; thing: one stands on something built; tip: how a boat under one slopes (up along x, along z)

static const int *wk_sel; static int wk_nsel;           // when set: only these things are looked at (src/boat.c)
static void wk_local(const WyThing *t, const float p[3], float o[3]) { const float c = cosf(t->yaw), s = sinf(t->yaw), dx = p[0] - t->x, dz = p[2] - t->z; o[0] = (dx * c + dz * s) / t->scale; o[2] = (-dx * s + dz * c) / t->scale; o[1] = (p[1] - t->y) / t->scale - o[0] * t->tilt / t->scale; }
// a thing where it is just now: boats rise and tip with the water (fl__deer keeps them), all else stands
static WyThing wk_now(const Flora *f, const WyThing *t) { WyThing o = *t; if (t->name == WT_BOAT) for (int i = 0; i < f->nboat; i++) if (f->boat[i][0] == t->x && f->boat[i][1] == t->z) { o.y = f->boat[i][3]; o.tilt = f->boat[i][4]; break; } return o; }
static bool wk_near(const Flora *f, const WyThing *t, const float p[3], float more) { const int id = f->thing[t->name]; if (id < 0 || !f->col[id].n || wt_soft(t->name)) return false; const float r = (f->col[id].reach) * t->scale + more, dx = p[0] - t->x, dz = p[2] - t->z; return dx * dx + dz * dz < r * r; }
// what stands within 8 m, and all boats, for they come by themselves: looked for again every 3 m. (Each step of a walk asked all 3600 things four times)
static int wk_list[256]; static struct { float x, z, x0; int n, all; } wk_l = { 1e9f, 1e9f, 0, 0, -1 };
static void wk_select(const Flora *f, float x, float z) {
    if (hypotf(x - wk_l.x, z - wk_l.z) > 3.0f || wk_l.all != wy_nthing || (wy_nthing > 0 && wk_l.x0 != wy_thing[0].x)) {
        const float p[3] = { x, 0.0f, z }; wk_l.x = x; wk_l.z = z; wk_l.all = wy_nthing; wk_l.x0 = wy_nthing > 0 ? wy_thing[0].x : 0.0f; wk_l.n = 0;
        for (int i = 0; i < wy_nthing; i++) if (wy_thing[i].name == WT_BOAT || wk_near(f, &wy_thing[i], p, 8.0f)) { if (wk_l.n == 256) { wk_l.n = -1; break; } wk_list[wk_l.n++] = i; }      // (too many: then all are asked)
    }
    wk_sel = wk_l.n < 0 ? NULL : wk_list; wk_nsel = wk_l.n;
}

static void wk_closest(const float *t, const float p[3], float q[3]) {      // the point of a triangle nearest to p (Ericson)
    const float *a = t, *b = t + 3, *c = t + 6; float ab[3], ac[3], ap[3], bp[3], cp[3]; for (int i = 0; i < 3; i++) { ab[i] = b[i] - a[i]; ac[i] = c[i] - a[i]; ap[i] = p[i] - a[i]; bp[i] = p[i] - b[i]; cp[i] = p[i] - c[i]; }
    #define D3(u, v) ((u)[0] * (v)[0] + (u)[1] * (v)[1] + (u)[2] * (v)[2])
    const float d1 = D3(ab, ap), d2 = D3(ac, ap), d3 = D3(ab, bp), d4 = D3(ac, bp), d5 = D3(ab, cp), d6 = D3(ac, cp); float u = 0, v = 0; const float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
    if (d1 <= 0 && d2 <= 0) {} else if (d3 >= 0 && d4 <= d3) u = 1; else if (vc <= 0 && d1 >= 0 && d3 <= 0) u = d1 / (d1 - d3); else if (d6 >= 0 && d5 <= d6) v = 1; else if (vb <= 0 && d2 >= 0 && d6 <= 0) v = d2 / (d2 - d6);
    else if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { v = (d4 - d3) / ((d4 - d3) + (d5 - d6)); u = 1 - v; } else { const float k = 1.0f / (va + vb + vc); u = vb * k; v = vc * k; }
    #undef D3
    if (!(u >= -0.001f && u <= 1.001f && v >= -0.001f && v <= 1.001f)) u = v = 0.0f;      // (a triangle without a face)
    for (int i = 0; i < 3; i++) q[i] = a[i] + ab[i] * u + ac[i] * v;
}
// the highest thing to stand on at or under `top` (world height), and the lowest ceiling over `head`
static float wk_floor(const Flora *f, const float p[3], float top, float head, float *roof) {
    float best = -1e9f; *roof = 1e9f;
    for (int i_ = 0; f && i_ < (wk_sel ? wk_nsel : wy_nthing); i_++) { const int i = wk_sel ? wk_sel[i_] : i_;
        const WyThing *t = &wy_thing[i]; if (!wk_near(f, t, p, 0.0f)) continue; const WyThing T_ = wk_now(f, t); t = &T_; const FlCol *c = &f->col[f->thing[t->name]]; float o[3]; wk_local(t, p, o);
        const int bx = (int)floorf(o[0] - c->x0), bz = (int)floorf(o[2] - c->z0); if (bx < 0 || bz < 0 || bx >= c->nx || bz >= c->nz) continue;
        for (int k = c->at[bz * c->nx + bx]; k < c->at[bz * c->nx + bx + 1]; k++) {
            const float *q = &c->tri[c->list[k] * 9], d = (q[3] - q[0]) * (q[8] - q[2]) - (q[6] - q[0]) * (q[5] - q[2]); if (fabsf(d) < 1e-7f) continue;
            const float u = ((o[0] - q[0]) * (q[8] - q[2]) - (q[6] - q[0]) * (o[2] - q[2])) / d, v = ((q[3] - q[0]) * (o[2] - q[2]) - (o[0] - q[0]) * (q[5] - q[2])) / d; if (u < 0 || v < 0 || u + v > 1) continue;
            const float sx = ((q[4] - q[1]) * (q[8] - q[2]) - (q[7] - q[1]) * (q[5] - q[2])) / d, sz = ((q[7] - q[1]) * (q[3] - q[0]) - (q[4] - q[1]) * (q[6] - q[0])) / d; if (sx * sx + sz * sz > 2.0f) continue;      // (too steep to stand on)
            const float y = t->y + t->scale * (q[1] + u * (q[4] - q[1]) + v * (q[7] - q[1])) + o[0] * t->tilt; if (y <= top && y > best) best = y; if (y > head && y < *roof) *roof = y;
        }
    }
    return best;
}
static bool wk_crouch;                                  // (wk_walls: as one goes now)
static bool wk_walls(const Flora *f, float p[3]) {      // out of the walls, level
    bool hit = false; static const float AT[4] = { WK_STEP + 0.17f, 1.05f, 1.30f, 1.58f };      // (the lowest: just over what one steps up. Without it a wall as high as a knee was none, and one stood between its two sides. It reaches less far, or the step after the next would hold one on a stair)
    for (int i_ = 0; f && i_ < (wk_sel ? wk_nsel : wy_nthing); i_++) { const int i = wk_sel ? wk_sel[i_] : i_;
        const WyThing *t = &wy_thing[i]; if (!wk_near(f, t, p, WK_R)) continue; const WyThing T_ = wk_now(f, t); t = &T_; const FlCol *c = &f->col[f->thing[t->name]]; const float S = t->scale, cy = cosf(t->yaw), sy = sinf(t->yaw);
        for (int h = 0; h < (wk_crouch ? 2 : 4); h++) { const float R = (h ? WK_R : 0.18f) / S, w[3] = { p[0], p[1] + AT[h], p[2] }; float o[3]; wk_local(t, w, o); float mx = 0, mz = 0;
            for (int bz = (int)floorf(o[2] - R - c->z0); bz <= (int)floorf(o[2] + R - c->z0); bz++) for (int bx = (int)floorf(o[0] - R - c->x0); bx <= (int)floorf(o[0] + R - c->x0); bx++) { if (bx < 0 || bz < 0 || bx >= c->nx || bz >= c->nz) continue;
                for (int k = c->at[bz * c->nx + bx]; k < c->at[bz * c->nx + bx + 1]; k++) { const float P[3] = { o[0] + mx, o[1], o[2] + mz }, *T = &c->tri[c->list[k] * 9]; if (h && fminf(T[1], fminf(T[4], T[7])) > o[1] + 0.05f / S) continue;      /* (a beam over one's head: one stoops. It held one in the passage through the gatehouse) */ float q[3]; wk_closest(T, P, q); const float dx = P[0] - q[0], dy = P[1] - q[1], dz = P[2] - q[2], d2 = dx * dx + dy * dy + dz * dz, l = sqrtf(dx * dx + dz * dz); if (d2 >= R * R || l < 1e-4f || fabsf(dy) > 0.8f * R) continue; const float push = sqrtf(R * R - dy * dy) - l; if (push <= 0) continue; mx += dx / l * push; mz += dz / l * push; } }
            if (mx != 0 || mz != 0) { p[0] += S * (mx * cy - mz * sy); p[2] += S * (mx * sy + mz * cy); hit = true; } }
    }
    return hit;
}
// is anything built, or near rock, within R of a point in the air? (the torch in one's hand)
static bool wk_touch(const Flora *f, const float w[3], float R) {
    const float d_ = gd_near(w[0], w[1], w[2]); if (d_ < R) return true;
    for (int i = 0; f && i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; if (!wk_near(f, t, w, R)) continue; const WyThing T_ = wk_now(f, t); t = &T_; const FlCol *c = &f->col[f->thing[t->name]]; const float r = R / t->scale; float o[3]; wk_local(t, w, o);
        for (int bz = (int)floorf(o[2] - r - c->z0); bz <= (int)floorf(o[2] + r - c->z0); bz++) for (int bx = (int)floorf(o[0] - r - c->x0); bx <= (int)floorf(o[0] + r - c->x0); bx++) { if (bx < 0 || bz < 0 || bx >= c->nx || bz >= c->nz) continue;
            for (int k = c->at[bz * c->nx + bx]; k < c->at[bz * c->nx + bx + 1]; k++) { float q[3]; wk_closest(&c->tri[c->list[k] * 9], o, q); const float dx = o[0] - q[0], dy = o[1] - q[1], dz = o[2] - q[2]; if (dx * dx + dy * dy + dz * dz < r * r) return true; } } }
    return false;
}
static bool wk_hollow(const float p[3], float up) { const float q[3] = { p[0], p[1] + up, p[2] }; return geo_cave_count() && q[1] < geo_terrain_height(p[0], p[2]) + 0.3f && gd_air(q) < -0.02f; }
// what the ground is under a place: in a cave its floor, else the land; -1e9 over a hole
static float wk_land(const float p[3]) {
    const float h = geo_terrain_height(p[0], p[2]); float q[3] = { p[0], p[1] + 0.9f, p[2] };
    if (geo_cave_count() && gd_air(q) < 0.0f) {         // (also in a mouth, where the hill has begun to rise and the gallery has already cut into it: one could not get into the mine)
        const bool in = q[1] < h || wo_open(p[0], p[2], 0.0f); for (int i = 0; i < 40; i++) { const float a = gd_air(q); if (a > -0.03f) break; q[1] -= fmaxf(-0.6f * a, 0.02f); if (q[1] < p[1] - 6.0f) return in ? -1e9f : h; } return in ? q[1] : fminf(q[1], h); }
    if (gd_near(p[0], h, p[2]) < 50.0f) {               // the near rock: down from a step over the feet to its surface. In the rock already: as high as one is (wk_rocks gets one out)
        float y = p[1] + WK_STEP, d = gd_near(p[0], y, p[2]); if (d < 0.0f) return p[1];
        for (int i = 0; i < 90 && d > 0.008f && y > h - 4.5f; i++) { y -= fmaxf(0.75f * d, 0.01f); d = gd_near(p[0], y, p[2]); } return y; }
    return h;
}
// under the hill's height, but in the open: in a cleft of the near rock, not in a cave
static bool wk_cleft(const float p[3]) { const float d = gd_near(p[0], p[1] + 0.9f, p[2]), q[3] = { p[0], p[1] + 0.9f, p[2] }; return d < 50.0f && d > 0.0f && (!geo_cave_count() || gd_air(q) > 0.3f); }
static bool wk_under(const float p[3]) { return geo_cave_count() && geo_terrain_height(p[0], p[2]) > p[1] + 0.9f && !wk_cleft(p); }
// out of boulders, slabs and rock faces, level. A roof or a slope that one can walk up pushes nobody aside
static bool wk_rocks(float p[3]) {
    static const float AT[3] = { WK_STEP + 0.20f, 1.05f, 1.55f }, R[3] = { 0.20f, 0.34f, 0.34f }; bool hit = false;
    for (int i = 0; i < 3; i++) { const float y = p[1] + AT[i], d = gd_near(p[0], y, p[2]), e = 0.14f; if (d >= R[i]) continue; const float gx = gd_near(p[0] + e, y, p[2]) - gd_near(p[0] - e, y, p[2]), gz = gd_near(p[0], y, p[2] + e) - gd_near(p[0], y, p[2] - e), l = sqrtf(gx * gx + gz * gz); if (l < 0.6f * e || l > 9.0f) continue; const float m = fminf(R[i] - d, 0.30f); p[0] += gx / l * m; p[2] += gz / l * m; hit = true; }
    return hit;
}
static float wk_water(const float x, const float z) { float w = -1e9f; for (int i = 0; i < 4; i++) if (hypotf(wo_lake[i][0] - x, wo_lake[i][1] - z) < wo_lake[i][2]) w = fmaxf(w, wo_lake[i][3]); return w; }
#define WK_NEAR 96
// how high the top of a lying trunk is there (`more`: beyond its sides), -1e9: none. Its thin end is stepped over, further down one jumps onto it, and only a giant's root end is a wall
static float wk_lying(const Flora *f, const FlInst *q, float x, float z, float more) {
    const int l = f->lies[(int)q->id]; if (!l) return -1e9f; const float c = cosf(q->yaw), s = sinf(q->yaw), dx = x - q->x, dz = z - q->z, S = q->scale, R = f->p[(int)q->id].radius, u = (dx * c + dz * s) / S, v = (-dx * s + dz * c) / S;
    const int i = (int)floorf((u / R + 1.0f) * 0.5f * FL_LIE); if (i < 0 || i >= FL_LIE) return -1e9f; const float *o = f->lie[l - 1][i]; if (o[0] <= 0.0f || fabsf(v - o[1]) > o[2] + more / S) return -1e9f;
    return q->y + S * o[0] + (f->big[(int)q->id] ? u * S * q->rad : 0.0f);
}
static float wk_trunks(const Flora *f, const int *near, int n, float x, float z, float more) { float y = -1e9f; for (int i = 0; i < n; i++) y = fmaxf(y, wk_lying(f, &f->all[near[i]], x, z, more)); return y; }
// a trunk, a wall or a fallen tree right there. Bushes, ferns and grass let one through: in the high grass one ran into shrubs that nobody could see
static bool wk_trunk(const Flora *f, const int *near, int n, float x, float z, float feet) {
    for (int i = 0; i < n; i++) {
        const FlInst *q = &f->all[near[i]]; const FlPlant *p = &f->p[(int)q->id]; const float dx = q->x - x, dz = q->z - z, d2 = dx * dx + dz * dz; if (d2 > 60.0f) continue;
        if (p->kind < 2) { const float r = fminf(0.030f * p->height * q->scale, 0.9f) + 0.22f; if (p->height * q->scale > 2.4f && d2 < r * r) return true; }      // (as thick as a tree that high is)
        else if (f->lies[(int)q->id]) { if (wk_lying(f, q, x, z, 0.18f) > feet + WK_STEP) return true; }
        else if ((p->name[0] == 't' && p->name[1] != 'u') || (p->name[0] == 'w' && p->name[1] != 'r') || !strncmp(p->name, "fen", 3)) { const float c = cosf(q->yaw), s = sinf(q->yaw), u = -(dx * c + dz * s), v = dx * s - dz * c; if (fabsf(u) < p->radius * q->scale && fabsf(v) < 0.6f) return true; }
    }
    return false;
}
static void wk_start(Walk *w, const float eye[3]) { w->feet[0] = eye[0]; w->feet[1] = eye[1] - WK_EYE; w->feet[2] = eye[2]; w->vy = 0; w->eye = eye[1]; w->off = 0; w->swim = false; w->on = true; w->tip[0] = w->tip[1] = 0; w->ground = false; w->stuck = 0; w->held = 0; w->from[0] = eye[0]; w->from[1] = eye[2]; }
// the water that one swims in: over deep ground its waves carry one, in the shallows one stands and they only wash past
static float wk_sea(const R *r, const Walk *w) {
    int q = 0; if (geo_pond_count() && geo_pond_dist(w->feet[0], w->feet[2], &q) < 0.0f && geo_pond_get(q)->kind != GEO_POND_LAVA) return fmaxf(geo_pond_get(q)->y, r->water.on ? r->water.level : -1e9f);      // (a pond: one walked on its bed, two metres under)
    if (!r->water.on) return -1e9f; const float l = r->water.level, d = l - geo_terrain_height(w->feet[0], w->feet[2]); if (d <= 1.0f) return l;
    const float h = sw_height(r, w->feet[0], w->feet[2]) - l; return l + fminf(fmaxf(d - 1.0f, 0.0f) / 1.5f, 1.0f) * h;
}
static void wk_step(Walk *w, const Flora *f, float level, float wx, float wz, bool jump, float dt);
// one frame. (wx, wz): where one wants to go, metres a second; level: the sea's or the lake's height
// a slope that nobody goes up: over 53 degrees, and higher than a bank that one takes with a long step and a hand on the grass
static bool wk_steep(const float a[3], const float b[3], float ya, float yb, float mv) {
    if (mv < 1e-5f) return false; if (yb > a[1] && gd_near(a[0] + (b[0] - a[0]) * 0.35f / mv, a[1] + WK_STEP + 0.24f, a[2] + (b[2] - a[2]) * 0.35f / mv) < 0.0f) return true;      // (a face of the near rock: higher than a step, right there)
    if (yb <= a[1] || yb - ya <= 1.35f * mv + 0.02f) return false; const float k = 0.85f / mv, q[3] = { a[0] + (b[0] - a[0]) * k, a[1], a[2] + (b[2] - a[2]) * k }; return geo_terrain_height(q[0], q[2]) - ya > 1.35f * 0.85f + 0.12f;
}
static void wk_step(Walk *w, const Flora *f, float level, float wx, float wz, bool jump, float dt) {
    dt = fminf(dt, 0.1f); const int n = 1 + (int)(fmaxf(sqrtf(wx * wx + wz * wz), fabsf(w->vy) + 3.0f) * dt / 0.12f); const float h = dt / (float)n; if (jump && w->ground) { w->vy = w->swim ? 3.6f : 4.6f; w->ground = false; }
    int near[WK_NEAR], near_ = 0; if (f) for (int i = 0; i < f->nall && near_ < WK_NEAR; i++) { const FlInst *q = &f->all[i]; const FlPlant *l = &f->p[(int)q->id]; const float dx = q->x - w->feet[0], dz = q->z - w->feet[2]; if (dx * dx + dz * dz < 144.0f && l->kind != 2 && f->big[(int)q->id] != 10) near[near_++] = i; }
    if (f && w->thing) for (int i = 0; i < f->nboat; i++) { const float *b = f->boat[i], dx = w->feet[0] - b[0] + b[5], dz = w->feet[2] - b[1] + b[6]; if (dx * dx + dz * dz > 5.5f || fabsf(w->feet[1] - b[3]) > 0.7f || fabsf(b[5]) + fabsf(b[6]) > 1.0f) continue; const float c = cosf(b[7]), s = sinf(b[7]); w->feet[0] = b[0] + dx * c - dz * s; w->feet[2] = b[1] + dx * s + dz * c; break; }      // (a boat takes one along)
    if (!wk_under(w->feet) && gd_near(w->feet[0], w->feet[1] + 0.9f, w->feet[2]) < 0.0f) for (int i = 0; i < 40 && gd_near(w->feet[0], w->feet[1] + 0.25f, w->feet[2]) < 0.0f; i++) w->feet[1] += 0.25f;      // (put down in a boulder, or its tile came only now: onto it)
    wk_crouch = w->low; const float eye0 = w->eye - w->off; const bool stood = w->ground; if (f) wk_select(f, w->feet[0], w->feet[2]);
    for (int i = 0; i < n; i++) {
        float p[3] = { w->feet[0], w->feet[1], w->feet[2] }; const bool cave = wk_under(p); const float land0 = wk_land(p), wet = cave && !gd_sea(p[0], p[2]) ? wk_water(p[0], p[2]) : level; const bool swim = w->swim = wk_land(p) < wet - (w->swim ? 1.15f : 1.30f) && p[1] < wet - 1.10f; const float k = swim ? 0.45f : 1.0f;
        p[0] += wx * h * k; p[2] += wz * h * k;
        if (near_ && wk_trunk(f, near, near_, p[0], p[2], p[1]) && !wk_trunk(f, near, near_, w->feet[0], w->feet[2], p[1])) {      // round it, not stuck to it: the nearest way past, a little slower
            static const float TURN[6] = { 0.6f, -0.6f, 1.1f, -1.1f, 1.6f, -1.6f }; const float dx = p[0] - w->feet[0], dz = p[2] - w->feet[2]; bool past = false;
            for (int t = 0; t < 6 && !past; t++) { const float c = cosf(TURN[t]), s = sinf(TURN[t]), m = fmaxf(c, 0.35f), x = w->feet[0] + m * (dx * c - dz * s), z = w->feet[2] + m * (dx * s + dz * c); if (!wk_trunk(f, near, near_, x, z, p[1])) { p[0] = x; p[2] = z; past = true; } }
            if (!past) { p[0] = w->feet[0]; p[2] = w->feet[2]; }
        }
        if (cave && !wk_hollow(p, 0.9f)) { float a[3] = { w->feet[0], w->feet[1] + 0.9f, w->feet[2] }, b[3] = { p[0], p[1] + 0.9f, p[2] }; if (geo_terrain_height(p[0], p[2]) > p[1] + 0.9f) { gd_keep(a, b); p[0] = b[0]; p[2] = b[2]; } }      // (out of the mouth or up a hole nothing holds)
        for (int q = 0; q < 3 && wk_walls(f, p); q++) {}
        if (!cave) { for (int q = 0; q < 4 && wk_rocks(p); q++) {} if (gd_near(p[0], p[1] + 0.9f, p[2]) < 0.05f && gd_near(w->feet[0], p[1] + 0.9f, w->feet[2]) >= 0.05f) { p[0] = w->feet[0]; p[2] = w->feet[2]; } }
        if (cave && !wk_hollow(p, 0.9f) && geo_terrain_height(p[0], p[2]) > p[1] + 0.9f) { p[0] = w->feet[0]; p[2] = w->feet[2]; if (!wk_hollow(p, 0.9f)) { w->vy = 0; if (++w->stuck < 120) { wk_sel = NULL; return; } p[1] = geo_terrain_height(p[0], p[2]); } } else w->stuck = 0;      // (rock all round: one stays where one is)
        float roof; const float land = wk_land(p), mv = hypotf(p[0] - w->feet[0], p[2] - w->feet[2]); if (!cave && !w->thing && w->ground && wk_steep(w->feet, p, land0, land, mv)) {      // too steep to climb: along it, if that goes, not stuck to it
            static const float TURN[6] = { 0.6f, -0.6f, 1.1f, -1.1f, 1.5f, -1.5f }; const float dx = p[0] - w->feet[0], dz = p[2] - w->feet[2]; p[0] = w->feet[0]; p[2] = w->feet[2];
            for (int t = 0; t < 6; t++) { const float c = cosf(TURN[t]), s = sinf(TURN[t]), m = fmaxf(c, 0.25f), q[3] = { w->feet[0] + m * (dx * c - dz * s), p[1], w->feet[2] + m * (dx * s + dz * c) }; const float l2 = wk_land(q); if (wk_steep(w->feet, q, land0, l2, hypotf(q[0] - w->feet[0], q[2] - w->feet[2])) || (near_ && wk_trunk(f, near, near_, q[0], q[2], p[1]))) continue; float k3[3] = { q[0], q[1], q[2] }; if (wk_walls(f, k3)) continue; p[0] = q[0]; p[2] = q[2]; break; } }
        const float built = wk_floor(f, p, p[1] + (swim ? 1.25f : WK_STEP), p[1] + (swim ? 1.7f : 1.2f), &roof)      /* (who swims comes up onto a block that lies under the water: he went into it, and stood inside the basalt) */, lies = near_ ? wk_trunks(f, near, near_, p[0], p[2], 0.10f) : -1e9f, g = fmaxf(fmaxf(built, lies <= p[1] + WK_STEP ? lies : -1e9f), wk_land(p));
        if (swim && w->vy > 0.0f) { p[1] += w->vy * h; w->vy -= 9.8f * h; if (p[1] < g) p[1] = g; }      // (a kick that lifts one half out of the water: onto a bank or a jetty)
        else if (swim) { w->vy = 0; p[1] += fminf(1.6f * h, wet - 1.2f - p[1]); w->ground = true; if (p[1] < g) p[1] = g; }
        else {
            if (w->ground && w->vy <= 0 && p[1] - g < WK_STEP) { p[1] = g; w->vy = 0; }      // (down a stair as well as up)
            else { w->vy -= 9.8f * h; w->vy = fmaxf(w->vy, -30.0f); p[1] += w->vy * h; w->ground = false; if (w->vy > 0 && p[1] + 1.8f > roof) { w->vy = 0; p[1] = fmaxf(w->feet[1], fminf(p[1], roof - 1.8f)); } if (p[1] <= g) { p[1] = g; w->vy = 0; w->ground = true; } }
            w->thing = built > -1e8f && p[1] <= built + 0.02f;
        }
        memcpy(w->feet, p, sizeof p);
    }
    float tip[2] = { 0 }; if (f && w->thing) for (int i = 0; i < f->nboat; i++) { const float *b = f->boat[i], dx = w->feet[0] - b[0], dz = w->feet[2] - b[1]; if (dx * dx + dz * dz < 9.0f && fabsf(w->feet[1] - b[3]) < 1.2f) { tip[0] = b[4] * cosf(b[2]); tip[1] = b[4] * sinf(b[2]); } }
    for (int i = 0; i < 2; i++) w->tip[i] += (tip[i] - w->tip[i]) * (1.0f - expf(-dt * 6.0f));
    float roof; wk_floor(f, w->feet, w->feet[1] + WK_STEP, w->feet[1] + 1.2f, &roof); wk_sel = NULL; w->down += ((w->low && !w->swim ? WK_EYE - WK_LOW : 0.0f) - w->down) * (1.0f - expf(-dt * 10.0f)); if (w->down < 0.001f) w->down = 0.0f; float up = fminf(WK_EYE - w->down, fmaxf(roof - w->feet[1] - 0.20f, fminf(1.50f, WK_EYE - w->down)));
    if (wk_under(w->feet) && wk_hollow(w->feet, 1.4f)) for (; up > 1.5f && !wk_hollow(w->feet, up + 0.15f); up -= 0.08f) {}
    // steps are taken softly: what the ground lifts one by at once, the eye makes up for in a moment. In the air there are no steps: it falls as one falls (it lagged behind, was put right, lagged again: at 30 m/s that shook)
    const float e = w->feet[1] + up; if (stood && w->ground) w->off += eye0 - e; w->off *= expf(-dt * 14.0f); if (fabsf(w->off) > 1.5f) w->off = 0.0f; w->eye = e + w->off;
}

// how far one gets from here in a second, in the best of twelve directions (it stops looking at `enough`)
static float wk_free(const Walk *w, const Flora *f, float level, float enough) {
    float most = 0.0f; for (int g = 0; g < 12 && most < enough; g++) { Walk o = *w; for (int k = 0; k < 20; k++) wk_step(&o, f, level, 2.8f * cosf((float)g * 0.5236f), 2.8f * sinf((float)g * 0.5236f), false, 0.05f); most = fmaxf(most, hypotf(o.feet[0] - w->feet[0], o.feet[2] - w->feet[2])); } return most;
}
// one frame, and nobody is held for good: who wants to go and has not moved for most of a second, and could not in any other direction either (between a wall's two sides, in a cleft), is put on the nearest place that one can walk away from
static void wk_move(Walk *w, const Flora *f, float level, float wx, float wz, bool jump, float dt) {
    wk_step(w, f, level, wx, wz, jump, dt);
    if (hypotf(wx, wz) < 0.5f || hypotf(w->feet[0] - w->from[0], w->feet[2] - w->from[1]) > 0.25f) { w->held = 0.0f; w->from[0] = w->feet[0]; w->from[1] = w->feet[2]; return; }
    w->held += dt; if (w->held < 0.8f) return; w->held = 0.0f; if (wk_free(w, f, level, 0.5f) >= 0.5f) return;
    const float to = atan2f(wz, wx);
    for (int q = 1; q <= 12; q++) for (int g = 0; g < 16; g++) {
        const float a = to + (float)((g + 1) / 2) * (g & 1 ? 0.3927f : -0.3927f), d = 0.35f * (float)q; Walk o = *w; o.feet[0] += d * cosf(a); o.feet[2] += d * sinf(a); float roof; const float at[3] = { o.feet[0], w->feet[1] + 0.3f, o.feet[2] };
        o.feet[1] = fmaxf(wk_land(at), wk_floor(f, at, w->feet[1] + 1.0f, w->feet[1] + 1.6f, &roof)); if (fabsf(o.feet[1] - w->feet[1]) > 2.0f) continue; float p[3] = { o.feet[0], o.feet[1], o.feet[2] }; if (wk_walls(f, p) || wk_free(&o, f, level, 1.5f) < 1.5f) continue;
        o.eye = w->eye; o.off = w->eye - (o.feet[1] + WK_EYE); if (fabsf(o.off) > 1.5f) o.off = 0.0f; o.held = 0.0f; o.from[0] = o.feet[0]; o.from[1] = o.feet[2]; o.vy = 0.0f; SDL_Log("gpu2: held at %.2f %.2f %.2f, put %.2f m further", (double)w->feet[0], (double)w->feet[1], (double)w->feet[2], (double)d); *w = o; return;
    }
}

// a camera held in the hand: a mass on springs. Its place (x, world) and the way it points (a: turned, tipped, tilted) each have a now and a before, and are moved by verlet steps of 1/240 s; the hand pulls them after
// where one is and where one looks. So nothing is played back: it swings behind when one sets off and past when one stops, leans in a turn, dips in the knees of a landing, bounces over stairs, and when one only looks
// about it sets off late, runs on a little and tilts. The gait moves the body, not the picture; the hand's own tremble is a torque.
// o: right, up, forward (m), turned, tipped, tilted (radians), from where one looks. Only what is drawn moves (demo.c), one's place does not; tickets and the big pictures stand still
#define WK_HZ 240.0f
typedef struct { bool on; float t, step, go, h, x[3], x0[3], body[3], a[3], a0[3], aim[3], foot[2], n[3]; Uint32 seed; } WkHand;
static float wk_soft(float x, float m) { return m * tanhf(x / m); }      // (an arm is only so long)
static void wk_hand(WkHand *h, const Walk *w, float yaw, float pitch, float dt, float o[6]) {
    static const float AW[3] = { 52.0f, 48.0f, 17.0f }, AZ[3] = { 0.80f, 0.75f, 0.50f };      // how stiff (radians a second), how damped (1: no swing at all): turned, tipped, tilted
    static const float TQ[3] = { 6.1f, 6.4f, 1.3f };        // (turning is stiff: one's hands follow one's eyes, and what swings is small; so what pushes the camera has to push harder to be seen)
    enum { PW = 17 }; const float PZ = 0.50f; memset(o, 0, 6 * sizeof *o); dt = fmaxf(fminf(dt, 0.1f), 1e-4f);
    if (!h->on || hypotf(w->feet[0] - h->foot[0], w->feet[2] - h->foot[1]) > 1.5f || fabsf(w->eye - h->body[1]) > 1.5f + 32.0f * dt) {      // (put somewhere else)
        const float t = h->t; memset(h, 0, sizeof *h); h->on = true; h->t = t; h->seed = 77; h->h = 1.0f / WK_HZ; h->x[0] = h->x0[0] = h->body[0] = w->feet[0]; h->x[1] = h->x0[1] = h->body[1] = w->eye; h->x[2] = h->x0[2] = h->body[2] = w->feet[2];
        h->a[0] = h->a0[0] = h->aim[0] = yaw; h->a[1] = h->a0[1] = h->aim[1] = pitch; h->foot[0] = w->feet[0]; h->foot[1] = w->feet[2]; }
    { const float turn = 6.2831853f * floorf((yaw - h->aim[0]) / 6.2831853f + 0.5f); h->a[0] += turn; h->a0[0] += turn; h->aim[0] += turn; }      // (a whole turn more is no turn)
    const float speed = w->ground ? hypotf(w->feet[0] - h->foot[0], w->feet[2] - h->foot[1]) / dt : 0.0f; h->foot[0] = w->feet[0]; h->foot[1] = w->feet[2];
    const int n = (int)ceilf(dt * WK_HZ - 1e-3f); const float s = dt / (float)n, k = s / h->h; h->h = s;
    for (int i = 0; i < 3; i++) { h->x0[i] = h->x[i] - (h->x[i] - h->x0[i]) * k; h->a0[i] = h->a[i] - (h->a[i] - h->a0[i]) * k; }      // (steps of another length)
    const float sy = sinf(yaw), cy = cosf(yaw), cp = cosf(pitch), from[3] = { h->body[0], h->body[1], h->body[2] }, look[3] = { h->aim[0], h->aim[1], 0.0f }; float to[3], aim[3];
    h->t += dt; h->go += (speed - h->go) * (1.0f - expf(-dt * 6.0f)); const float t = h->t, walk = fminf(h->go / 2.0f, 1.0f), run = fmaxf(0.0f, fminf((h->go - 3.0f) / 4.0f, 1.0f));
    h->step += dt * h->go / (0.72f + 0.10f * h->go) * 3.14159f;                                   // (pi: a step; a run has longer ones)
    // the body: up over each leg, and from one foot to the other; its weight comes down faster than it goes up. The arms drift
    #define WK_S(a, b, c) (0.5f * sinf(t * (a)) + 0.3f * sinf(t * (b) + 1.7f) + 0.2f * sinf(t * (c) + 4.1f))
    const float up = fabsf(sinf(h->step)) - 0.637f, side = cosf(h->step), bob = walk * (0.0065f + 0.0165f * run), sway = walk * (0.0050f + 0.0070f * run), slow = 1.0f + 0.3f * walk + 0.5f * run;
    to[0] = w->feet[0] + cy * (side * sway + 0.007f * WK_S(0.83f, 1.31f, 2.17f)); to[1] = w->eye + up * bob + 0.006f * WK_S(0.71f, 1.57f, 2.43f); to[2] = w->feet[2] + sy * (side * sway + 0.007f * WK_S(0.83f, 1.31f, 2.17f));
    aim[0] = yaw + 0.0052f * slow * WK_S(0.61f, 1.39f, 2.71f); aim[1] = pitch + 0.0046f * slow * WK_S(0.77f, 1.19f, 2.93f); aim[2] = 0.0060f * slow * WK_S(0.47f, 1.03f, 2.09f);
    aim[1] += 0.55f * (w->tip[0] * sy - w->tip[1] * cy); aim[2] -= 0.75f * (w->tip[0] * cy + w->tip[1] * sy);      // (in a boat: one leans against it, but not all the way)
    #undef WK_S
    for (int j = 1; j <= n; j++) {
        const float u = (float)j / (float)n; float f[3], tq[3], ac[3];
        for (int i = 0; i < 3; i++) {                                         // the place: the hand's spring, and what it takes from the body's speed
            const float v = h->x[i] - h->x0[i], b = (to[i] - from[i]) / (float)n, at = from[i] + (to[i] - from[i]) * u; f[i] = PW * PW * (at - b - h->x[i]) - 2.0f * PZ * PW * (v - b) / s; const float x = h->x[i] + v + f[i] * s * s; h->x0[i] = h->x[i]; h->x[i] = x; }
        const float fr = f[0] * cy + f[2] * sy, ff = f[0] * sy - f[2] * cy;      // what pushes it, to its right and forward
        for (int i = 0; i < 3; i++) { h->seed = h->seed * 1664525u + 1013904223u; h->n[i] += ((float)(h->seed >> 8) / 8388608.0f - 1.0f - h->n[i]) * (1.0f - expf(-s * 60.0f)); tq[i] = h->n[i] * (1.3f + 0.7f * walk + 2.0f * run) * (i == 2 ? 0.5f : 1.0f) * TQ[i]; }
        tq[0] += TQ[0] * fr * 0.030f; tq[1] += TQ[1] * (ff * 0.260f * cp - f[1] * 0.240f); tq[2] -= fr * 0.260f;      // (the lens is heavier than the grip: what pushes the hand tips the camera the other way)
        for (int i = 0; i < 3; i++) { const float v = h->a[i] - h->a0[i], b = (aim[i] - look[i]) / (float)n, at = look[i] + (aim[i] - look[i]) * u; if (i == 2) tq[2] -= ac[0] * 0.050f; ac[i] = AW[i] * AW[i] * (at - (i < 2 ? b : 0.0f) - h->a[i]) - 2.0f * AZ[i] * AW[i] * (v - (i < 2 ? b : 0.0f)) / s + tq[i]; const float x = h->a[i] + v + ac[i] * s * s; h->a0[i] = h->a[i]; h->a[i] = x; }
    }
    memcpy(h->body, to, sizeof to); memcpy(h->aim, aim, sizeof aim); h->aim[2] = 0.0f;
    const float d[3] = { h->x[0] - w->feet[0], h->x[1] - w->eye, h->x[2] - w->feet[2] };
    o[0] = wk_soft(d[0] * cy + d[2] * sy, 0.10f); o[1] = wk_soft(d[1], 0.16f); o[2] = wk_soft(d[0] * sy - d[2] * cy, 0.10f); o[3] = wk_soft(h->a[0] - yaw, 0.030f); o[4] = wk_soft(h->a[1] - pitch, 0.030f); o[5] = wk_soft(h->a[2], 0.045f);
}
