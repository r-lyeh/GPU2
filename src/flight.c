// flight.c: the tour (the word `tour` in the window's "move" row): the camera flies by itself from place to place, stops for a few seconds where each place's picture is taken from, and goes on. The places are those of the
// window's words that one can fly to (not the ones under the ground, under water or in a room), put in a ring that is short to fly (each leg is made when it is needed, so a click on another place, or a start from
// anywhere, only bends the way to the ring). A leg: up and out of a place where nothing is in the way, over the land, the woods and the roofs, and down to the next from behind its view. (Part of serve.c)
#define FT_STOPS 128
#define FT_N 1024
#define FT_OUT 26.0f                                    // how high one is before one turns to the next place (m)
#define FT_PAUSE 1.2f
#define FT_FAST 48.0f                                   // (m/s)
typedef struct FtStop { const char *name; vec3 pos; float yaw, pitch; } FtStop;
typedef struct Flight { bool on, fresh; FtStop s[FT_STOPS]; int n, to; float t, T, hold; int np; vec3 p[FT_N + 1]; float yaw[FT_N + 1], pitch[FT_N + 1], v[FT_N + 1], when[FT_N + 1], len; vec3 at; float ayaw, apitch, hits, low; } Flight;      // to: the stop one flies to, or (hold > 0) stands at; hits, low: of the leg, for the ticket
static Flight ft_;

typedef struct FtNear { const WyThing *t[256]; int n; } FtNear;      // what is built round the end of a leg
static void ft_near(const Flora *f, FtNear *o, vec3 c, float r) { const float p[3] = { c.x, c.y, c.z }; o->n = 0; for (int i = 0; f && i < wy_nthing && o->n < 256; i++) if (wk_near(f, &wy_thing[i], p, r)) o->t[o->n++] = &wy_thing[i]; }
static bool ft_hit(const Flora *f, const FtNear *nr, vec3 q, float R0) {      // something built within R0 metres
    const float w[3] = { q.x, q.y, q.z };
    for (int i = 0; i < nr->n; i++) {
        const WyThing *t = nr->t[i]; if (!wk_near(f, t, w, R0)) continue; const FlCol *c = &f->col[f->thing[t->name]]; const float R = R0 / t->scale; float o[3]; wk_local(t, w, o); if (o[1] > f->p[f->thing[t->name]].height + R) continue;
        for (int bz = (int)floorf(o[2] - R - c->z0); bz <= (int)floorf(o[2] + R - c->z0); bz++) for (int bx = (int)floorf(o[0] - R - c->x0); bx <= (int)floorf(o[0] + R - c->x0); bx++) { if (bx < 0 || bz < 0 || bx >= c->nx || bz >= c->nz) continue;
            for (int k = c->at[bz * c->nx + bx]; k < c->at[bz * c->nx + bx + 1]; k++) { float g[3]; wk_closest(&c->tri[c->list[k] * 9], o, g); const float dx = o[0] - g[0], dy = o[1] - g[1], dz = o[2] - g[2]; if (dx * dx + dy * dy + dz * dz < R * R) return true; } }
    }
    return false;
}
static float ft_ground(float x, float z) { return fmaxf(geo_terrain_height(x, z), WY_WATER); }
static float ft_cost(const Flora *f, const FtNear *nr, vec3 q) {      // how much is in the way at a point: 0 free air, 1 leaves, 5 a wall or the ground
    const float h = q.y - ft_ground(q.x, q.z); float c = h < 1.4f ? 5.0f : 0.0f;
    if (h < 15.0f) { const float d = fl_near_tree(q.x, q.z, R_VEG0.tree_density); if (d < 1.2f) c += 3.0f; else if (h > 2.5f && d < 4.0f) c += 1.0f; }
    if (h < 28.0f && fl__great_near(q.x, q.z) < (h > 5.0f ? 8.0f : 2.0f)) c += 1.0f;
    return ft_hit(f, nr, q, 0.9f) ? c + 5.0f : c;
}
// the way out of a place (or, backwards, into it): the straight line up to FT_OUT over the ground with the least in its way; those that lead the way `lean` looks are liked best
static vec3 ft_out(const Flora *f, const FtNear *nr, vec3 a, vec3 other, float lean, float up, float *cost) {
    static const float EL[5] = { 0.30f, 0.50f, 0.80f, 1.15f, 1.5708f }; vec3 best = v3(a.x, a.y + up, a.z); float least = 1e9f;
    for (int e = 0; e < 5; e++) for (int i = 0; i < (e == 4 ? 1 : 16); i++) {
        const float an = lean + 0.392699f * (float)((i + 1) / 2) * (i & 1 ? 1.0f : -1.0f), c = cosf(EL[e]), s = sinf(EL[e]), l = up / s, dx = sinf(an) * c, dz = -cosf(an) * c; float v = 0.45f * (1.0f - cosf(an - lean)) + 0.25f * (float)abs(e - 1) + 0.05f * fmaxf(hypotf(a.x + dx * l - other.x, a.z + dz * l - other.z) - hypotf(a.x - other.x, a.z - other.z), 0.0f); const int n = (int)(l / 1.6f) + 1;
        for (int k = 1; k <= n && v < least; k++) { const float t = l * (float)k / (float)n; v += ft_cost(f, nr, v3(a.x + dx * t, a.y + s * t, a.z + dz * t)); }
        const vec3 q = v3(a.x + dx * l, a.y + s * l, a.z + dz * l); v += 0.4f * fmaxf(0.6f * up - (q.y - ft_ground(q.x, q.z)), 0.0f); if (v < least) { least = v; best = q; }
    }
    *cost = least; return best;
}
static void ft_put(Flight *t, vec3 q) { if (t->np <= FT_N) t->p[t->np++] = q; }
static float ft_ease(float x) { x = fmaxf(fminf(x, 1.0f), 0.0f); return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f); }
static float ft_turn(float a, float b) { const float d = b - a; return d - 6.2831853f * floorf(d / 6.2831853f + 0.5f); }

// the leg from where the camera is to stop t->to
static void ft_try(Flight *t, const Flora *f, vec3 A, float ayaw, float apitch, float more) {      // more: how much higher than usual (0: also straight there, if it is near)
    static vec3 raw[FT_N + 1]; static float need[FT_N + 1], arc[FT_N + 1]; const FtStop *b = &t->s[t->to]; const vec3 B = b->pos; const float d = hypotf(B.x - A.x, B.z - A.z), way = atan2f(B.x - A.x, -(B.z - A.z)); float ca = 0, cb = 0; bool low_ = false; int n = 0;
    FtNear na, nb; ft_near(f, &na, A, 75.0f); ft_near(f, &nb, B, 75.0f);
    if (d < 130.0f && more == 0.0f) {                                   // near by and nothing between: straight there, in a low arc
        float v = 0.0f; n = 40; for (int i = 0; i <= n; i++) { const float s = (float)i / (float)n; raw[i] = v3(A.x + (B.x - A.x) * s, A.y + (B.y - A.y) * s + 0.10f * d * sinf(3.14159f * s), A.z + (B.z - A.z) * s); if (i > 1 && i < n - 1) v += ft_cost(f, s < 0.5f ? &na : &nb, raw[i]); } low_ = v < 3.0f; ca = v; }
    if (!low_) {
        const float gone = ft_ground(A.x, A.z), high = fmaxf(fminf(8.0f + 0.16f * d, FT_OUT), 10.0f) + more, up = fmaxf(high - fmaxf(A.y - gone, 0.0f), 4.0f), dn = fmaxf(high - fmaxf(B.y - ft_ground(B.x, B.z), 0.0f), 4.0f);
        const vec3 P = ft_out(f, &na, A, B, way, up, &ca), Q = ft_out(f, &nb, B, P, b->yaw + 3.14159f, dn, &cb); const float m = fminf(hypotf(Q.x - P.x, Q.z - P.z), 260.0f) * 0.9f; vec3 u = v3(P.x - A.x, 0, P.z - A.z), w = v3(B.x - Q.x, 0, B.z - Q.z); { const float a = v3_len(u), c = v3_len(w); u = a > 1.0f ? v3_scale(u, m / a) : v3(0, 0, 0); w = c > 1.0f ? v3_scale(w, m / c) : v3(0, 0, 0); }
        n = 0; for (int i = 0; i < 24; i++) { const float s = (float)i / 24.0f; raw[n++] = v3(A.x + (P.x - A.x) * s, A.y + (P.y - A.y) * s, A.z + (P.z - A.z) * s); }
        for (int i = 0; i <= 400; i++) { const float s = (float)i / 400.0f, s2 = s * s, s3 = s2 * s, h0 = 2 * s3 - 3 * s2 + 1, h1 = s3 - 2 * s2 + s, h2 = 3 * s2 - 2 * s3, h3 = s3 - s2; raw[n++] = v3(h0 * P.x + h1 * u.x + h2 * Q.x + h3 * w.x, P.y + (Q.y - P.y) * s, h0 * P.z + h1 * u.z + h2 * Q.z + h3 * w.z); }
        for (int i = 1; i <= 24; i++) { const float s = (float)i / 24.0f; raw[n++] = v3(Q.x + (B.x - Q.x) * s, Q.y + (B.y - Q.y) * s, Q.z + (B.z - Q.z) * s); }
        n--;
    }
    for (int pass = 0; pass < 2; pass++) {              // points at even distances, about a metre and a half apart
        arc[0] = 0.0f; for (int i = 1; i <= n; i++) arc[i] = arc[i - 1] + v3_len(v3_sub(raw[i], raw[i - 1])); t->len = arc[n];
        const int N = (int)fmaxf(fminf(t->len / 1.5f, (float)FT_N), 48.0f); int k = 0; t->np = 0;
        for (int i = 0; i <= N; i++) { const float s = t->len * (float)i / (float)N; while (k < n - 1 && arc[k + 1] < s) k++; const float e = fmaxf(fminf((s - arc[k]) / fmaxf(arc[k + 1] - arc[k], 1e-5f), 1.0f), 0.0f); ft_put(t, v3_add(raw[k], v3_scale(v3_sub(raw[k + 1], raw[k]), e))); }
        const float step = t->len / (float)N;
        // how high one has to be: near its ends the leg keeps the line that was found free, between them it stays over the land ahead and behind, the crowns and the roofs
        for (int i = 0; i <= N; i++) { const float e = fminf((float)i, (float)(N - i)) * step, k2 = low_ ? 0.0f : fmaxf(fminf((e - FT_OUT * 0.8f) / 45.0f, 1.0f), 0.0f); need[i] = ft_ground(t->p[i].x, t->p[i].z) + (i == 0 || i == N ? -1e6f : fminf(1.6f, 0.4f * e) + (FT_OUT - 5.0f) * k2); }
        if (!low_) for (int j = 0; j < wy_nthing; j++) { const WyThing *th = &wy_thing[j]; const int id = f ? f->thing[th->name] : -1; if (id < 0) continue; const float r = f->p[id].radius * th->scale + 6.0f, top = th->y + f->p[id].height * th->scale + 5.0f; for (int i = 0; i <= N; i++) { const float dx = t->p[i].x - th->x, dz = t->p[i].z - th->z; if (dx * dx + dz * dz < r * r && fminf((float)i, (float)(N - i)) * step > FT_OUT * 1.6f) need[i] = fmaxf(need[i], top); } }
        // one climbs before a ridge, not at it: from every point that has to be high the way there rises no steeper than this; then all of it is made round, the more the farther from its ends (one is fast there)
        for (int i = 1; i < N; i++) need[i] = fmaxf(need[i], pass ? t->p[i].y : low_ ? t->p[i].y : fmaxf(t->p[i].y, need[i])); need[0] = t->p[0].y; need[N] = t->p[N].y;
        for (int i = 1; i <= N; i++) need[i] = fmaxf(need[i], need[i - 1] - 0.38f * step); for (int i = N - 1; i >= 0; i--) need[i] = fmaxf(need[i], need[i + 1] - 0.38f * step);
        for (int i = 0; i <= N; i++) { const float cone = fminf(t->p[0].y + 1.7f * (float)i * step, t->p[N].y + 1.7f * (float)(N - i) * step); need[i] = fmaxf(fminf(need[i], cone), ft_ground(t->p[i].x, t->p[i].z) + fminf(1.6f, 0.4f * fminf((float)i, (float)(N - i)) * step)); }
        for (int i = 1; i < N; i++) t->p[i].y = need[i];
        for (int q = 0; q < (low_ ? 60 : pass ? 200 : 700); q++) { vec3 was = t->p[0]; for (int i = 1; i < N; i++) { const float e = fminf((float)i, (float)(N - i)) * step, w = 0.5f * fmaxf(fminf(e / 45.0f, 1.0f), 0.12f); const vec3 me = t->p[i]; t->p[i] = v3_add(v3_scale(me, 1.0f - w), v3_scale(v3_add(was, t->p[i + 1]), 0.5f * w)); was = me; } }
        n = N; memcpy(raw, t->p, sizeof *raw * (size_t)(N + 1));
    }
    { const int N = t->np - 1; float l = 0.0f; arc[0] = 0.0f; for (int i = 1; i <= N; i++) arc[i] = l += v3_len(v3_sub(raw[i], raw[i - 1])); int k = 0; t->len = l;      // (once more at even distances)
      for (int i = 1; i < N; i++) { const float s = l * (float)i / (float)N; while (k < N - 1 && arc[k + 1] < s) k++; t->p[i] = v3_add(raw[k], v3_scale(v3_sub(raw[k + 1], raw[k]), fmaxf(fminf((s - arc[k]) / fmaxf(arc[k + 1] - arc[k], 1e-5f), 1.0f), 0.0f))); } }
    const int N = t->np - 1; const float step = t->len / (float)N; t->hits = ca + cb; t->low = 1e9f;
    // which way one looks: ahead, a little down; from the old view to that and from that to the new one while still on the way
    const float in = fminf(55.0f, 0.40f * t->len), out = fminf(110.0f, 0.55f * t->len); float head = ayaw, prev = ayaw;
    for (int i = 0; i <= N; i++) {
        const float s = step * (float)i; const int a = (int)fminf((float)N, (float)i + 42.0f / step), c = (int)fmaxf(0.0f, (float)i - 6.0f / step); const vec3 v = v3_sub(t->p[a], t->p[c]); const float l = hypotf(v.x, v.z); if (l > 4.0f) head += ft_turn(head, atan2f(v.x, -v.z)) * fminf(1.0f, l / 25.0f);
        const float down = fmaxf(-0.45f, fminf(0.15f, 0.55f * atan2f(v.y, fmaxf(l, 1.0f)) - (low_ ? 0.02f : 0.16f))), wa = low_ ? 0.0f : ft_ease(s / in), wb = low_ ? ft_ease(s / t->len) : ft_ease((s - (t->len - out)) / (out - 6.0f));
        float y = ayaw + ft_turn(ayaw, head) * wa, p = apitch + (down - apitch) * wa; y += ft_turn(y, b->yaw) * wb; p += (b->pitch - p) * wb; prev += ft_turn(prev, y); t->yaw[i] = prev; t->pitch[i] = p; if (i > 0 && i < N) t->low = fminf(t->low, t->p[i].y - ft_ground(t->p[i].x, t->p[i].z)); }
    for (int q = 0; q < 140; q++) { float wy = t->yaw[0], wp = t->pitch[0]; for (int i = 1; i < N; i++) { const float y = t->yaw[i], p = t->pitch[i]; t->yaw[i] = 0.5f * y + 0.25f * (wy + t->yaw[i + 1]); t->pitch[i] = 0.5f * p + 0.25f * (wp + t->pitch[i + 1]); wy = y; wp = p; } }
    // how fast: as fast as one likes over open land, slower where one turns, and gently off and to a stop
    for (int i = 0; i <= N; i++) { float w = 0.0f; for (int k = i - 3; k < i + 3; k++) if (k >= 0 && k < N) w = fmaxf(w, hypotf(t->yaw[k + 1] - t->yaw[k], t->pitch[k + 1] - t->pitch[k]) / step); t->v[i] = fminf(FT_FAST, 0.72f / fmaxf(w, 1e-4f));
        if (i > 1 && i < N - 1) { const vec3 a = v3_norm(v3_sub(t->p[i], t->p[i - 2])), b_ = v3_norm(v3_sub(t->p[i + 2], t->p[i])); t->v[i] = fminf(t->v[i], sqrtf(14.0f * 2.0f * step / fmaxf(v3_len(v3_sub(b_, a)), 1e-4f))); } }      // (and slower through a bend)
    memcpy(need, t->v, sizeof *need * (size_t)(N + 1)); t->v[0] = t->v[N] = 0.0f;
    for (int q = 0; q < 2; q++) {
        for (int i = 1; q && i < N; i++) t->v[i] = fminf(t->v[i], 1.15f * need[i]);
        for (int i = 1; i <= N; i++) t->v[i] = fminf(t->v[i], sqrtf(t->v[i - 1] * t->v[i - 1] + 2.0f * step * (2.6f + 8.0f * fminf(step * (float)(i - 1) / 16.0f, 1.0f))));
        for (int i = N - 1; i >= 0; i--) t->v[i] = fminf(t->v[i], sqrtf(t->v[i + 1] * t->v[i + 1] + 2.0f * step * (2.6f + 8.0f * fminf(step * (float)(N - 1 - i) / 16.0f, 1.0f))));
        if (!q) for (int m = 0; m < 30; m++) { float was = t->v[0]; for (int i = 1; i < N; i++) { const float me = t->v[i]; t->v[i] = 0.5f * me + 0.25f * (was + t->v[i + 1]); was = me; } }
    }
    t->when[0] = 0.0f; for (int i = 1; i <= N; i++) t->when[i] = t->when[i - 1] + 2.0f * step / fmaxf(t->v[i] + t->v[i - 1], 0.05f);
    t->T = t->when[N]; t->t = 0.0f; t->hold = 0.0f;
}
static int ft_walls(const Flight *t, const Flora *f) { int w = 0; for (int i = 2; i < t->np - 2; i++) { FtNear n; ft_near(f, &n, t->p[i], 1.0f); w += ft_hit(f, &n, t->p[i], 0.45f); } return w; }
static void ft_leg(Flight *t, const Flora *f, vec3 A, float ayaw, float apitch) {      // (made round, a leg may graze what it went by before: then another one, higher)
    static const float MORE[4] = { 0.0f, 0.01f, 9.0f, 20.0f }; int best = 0, least = 1 << 30; for (int i = 0; i < 4 && least; i++) { ft_try(t, f, A, ayaw, apitch, MORE[i]); const int w = ft_walls(t, f); if (w < least) { least = w; best = i; } else if (i == 3) ft_try(t, f, A, ayaw, apitch, MORE[best]); }
}
static void ft_at(const Flight *t, float sec, vec3 *pos, float *yaw, float *pitch) {      // sec: since it set off
    const int N = t->np - 1; int lo = 0, hi = N - 1; sec = fmaxf(fminf(sec, t->T), 0.0f); while (lo < hi) { const int m = (lo + hi + 1) / 2; if (t->when[m] <= sec) lo = m; else hi = m - 1; }
    const int i = lo; const float h = t->when[i + 1] - t->when[i], q = sec - t->when[i], e = fmaxf(fminf((t->v[i] * q + 0.5f * (t->v[i + 1] - t->v[i]) / h * q * q) / (t->len / (float)N), 1.0f), 0.0f);
    // (a curve through the points, not the straight lines between them: at 40 m/s each corner was felt)
    const int a = i > 0 ? i - 1 : 0, b = i + 2 <= N ? i + 2 : N; const float e2 = e * e, e3 = e2 * e, w0 = -0.5f * e3 + e2 - 0.5f * e, w1 = 1.5f * e3 - 2.5f * e2 + 1.0f, w2 = -1.5f * e3 + 2.0f * e2 + 0.5f * e, w3 = 0.5f * e3 - 0.5f * e2;
    *pos = v3_add(v3_add(v3_scale(t->p[a], w0), v3_scale(t->p[i], w1)), v3_add(v3_scale(t->p[i + 1], w2), v3_scale(t->p[b], w3)));
    *yaw = w0 * t->yaw[a] + w1 * t->yaw[i] + w2 * t->yaw[i + 1] + w3 * t->yaw[b]; *pitch = w0 * t->pitch[a] + w1 * t->pitch[i] + w2 * t->pitch[i + 1] + w3 * t->pitch[b]; }

static bool ft_open(const R *r, const Anchor *a) {      // can one fly there?
    const float p[3] = { a->pos.x, a->pos.y, a->pos.z }, feet[3] = { p[0], p[1] - 1.6f, p[2] }; float roof;
    if (p[1] < geo_terrain_height(p[0], p[2]) + 0.4f || p[1] < WY_WATER + 0.3f || !strncmp(a->name, "box_", 4)) return false;
    if (geo_cave_count() && gd_air(p) < -0.02f) return false;
    wk_floor(r->flora, feet, p[1], p[1] - 0.2f, &roof); return roof > 1e8f;
}
static float ft_dist(const FtStop *a, const FtStop *b) { return v3_len(v3_sub(a->pos, b->pos)) + 25.0f; }
static void ft_ring(Flight *t, const R *r, const Anchor *an, int nan_) {      // the places and their order: the nearest one next, then every crossing undone
    t->n = 0;
    for (int ro = 0; ro < UI_ROWS; ro++) if (ui_goes(ro)) for (int i = 0; UI[ro].item[i]; i++) for (int k = 0; k < nan_; k++) if (!strcmp(an[k].name, UI[ro].item[i])) {
        bool had = !ft_open(r, &an[k]); for (int q = 0; q < t->n; q++) had |= v3_len(v3_sub(t->s[q].pos, an[k].pos)) < 6.0f; if (!had && t->n < FT_STOPS) t->s[t->n++] = (FtStop){ UI[ro].item[i], an[k].pos, an[k].yaw, an[k].pitch }; break; }
    FtStop *s = t->s; const int n = t->n;
    for (int i = 1; i < n; i++) { int b = i; for (int k = i + 1; k < n; k++) if (ft_dist(&s[i - 1], &s[k]) < ft_dist(&s[i - 1], &s[b])) b = k; const FtStop q = s[i]; s[i] = s[b]; s[b] = q; }
    for (bool more = n > 4; more;) { more = false; for (int i = 0; i < n - 1; i++) for (int k = i + 1; k < n; k++) { if (i == 0 && k == n - 1) continue; const FtStop *a = &s[(i + n - 1) % n], *d = &s[(k + 1) % n];
        if (ft_dist(a, &s[k]) + ft_dist(&s[i], d) < ft_dist(a, &s[i]) + ft_dist(&s[k], d) - 0.01f) { for (int x = i, y = k; x < y; x++, y--) { const FtStop q = s[x]; s[x] = s[y]; s[y] = q; } more = true; } } }
}
static void ft_begin(Flight *t, const R *r, const Anchor *an, int nan_) { if (!t->n) ft_ring(t, r, an, nan_); t->on = t->n > 1; t->fresh = true; }
// once a frame. next: do not wait. The name of the place when one gets there, else NULL
static const char *ft_step(Flight *t, const R *r, float dt, float pace, bool next, vec3 *pos, float *yaw, float *pitch) {
    if (!t->on) return NULL;
    const bool moved = t->fresh || v3_len(v3_sub(*pos, t->at)) > 0.05f; const char *got = NULL;
    if (moved) {                                        // the start, or somebody has clicked a place: from here to the nearest one, or, on one, a pause and on
        float m = 1e9f; for (int i = 0; i < t->n; i++) { const float d = v3_len(v3_sub(t->s[i].pos, *pos)); if (d < m) { m = d; t->to = i; } }
        if (m < 0.05f) { t->hold = FT_PAUSE; got = t->s[t->to].name; } else ft_leg(t, r->flora, *pos, *yaw, *pitch);
        t->fresh = false;
    } else if (next || (t->hold > 0.0f && (t->hold -= dt) <= 0.0f)) { t->to = (t->to + 1) % t->n; ft_leg(t, r->flora, *pos, *yaw, *pitch); }
    else if (t->hold <= 0.0f) {
        t->t += dt * pace; ft_at(t, t->t, pos, yaw, pitch);
        if (t->t >= t->T) { const FtStop *b = &t->s[t->to]; *pos = b->pos; *yaw = b->yaw; *pitch = b->pitch; t->hold = FT_PAUSE; got = b->name; }
    }
    t->at = *pos; return got;
}

// ---- the speedrun (the word after `tour`): the same places in the same order in a minute and a quarter, without a stop. One closed line past all of them, rounded off, as low as the land, the woods and the roofs allow; as fast as its
// bends allow, and scaled so that a round lasts FR_TIME. The camera leans into the bends
#define FR_N 8192
#define FR_TIME 75.0f                                    // (s)
#define FR_LOOP 60.0f                                   // half the width of such a loop (m)
typedef struct FtRun { bool made, on; int n; float len, T, top, high; vec3 p[FR_N]; float yaw[FR_N], pitch[FR_N], roll[FR_N], v[FR_N], when[FR_N + 1], turns; int by[FT_STOPS]; float off[FT_STOPS]; int walls; float t, run, gone; int laps, last; vec3 at, d; float dy, dp, in; } FtRun;      // by, off: where on the line it goes by each place, and how far from it; turns: what the yaw has gained after a round; d, dy, dp, in: from where one was onto the line
static FtRun fr_;
static float fr__v3x(float a, float b, float w) { return a + (b - a) * w; }
static void fr_blur(float *a, int n, int passes, float wrap) {      // round the ring (wrap: what a gains in a round)
    for (int q = 0; q < passes; q++) { const float first = a[0]; float was = a[n - 1] - wrap; for (int i = 0; i < n; i++) { const float me = a[i], nx = i + 1 < n ? a[i + 1] : first + wrap; a[i] = 0.5f * me + 0.25f * (was + nx); was = me; } }
}
static void fr_even(FtRun *t, float gap) {              // points at even distances round the ring
    static vec3 raw[FR_N + 1]; static float arc[FR_N + 1]; const int n = t->n; memcpy(raw, t->p, sizeof *raw * (size_t)n); raw[n] = raw[0]; arc[0] = 0.0f; for (int i = 1; i <= n; i++) arc[i] = arc[i - 1] + v3_len(v3_sub(raw[i], raw[i - 1]));
    t->len = arc[n]; t->n = (int)fmaxf(fminf(t->len / gap, (float)FR_N), 64.0f); int k = 0;
    for (int i = 0; i < t->n; i++) { const float s = t->len * (float)i / (float)t->n; while (k < n - 1 && arc[k + 1] < s) k++; const float e = fmaxf(fminf((s - arc[k]) / fmaxf(arc[k + 1] - arc[k], 1e-5f), 1.0f), 0.0f); t->p[i] = v3_add(raw[k], v3_scale(v3_sub(raw[k + 1], raw[k]), e)); }
}
static float fr_time(FtRun *t, const float *bend, float top, float step) {      // how long a round takes if one goes no faster than `top`
    const int n = t->n; const float A = 34.0f; for (int i = 0; i < n; i++) t->v[i] = fminf(top, bend[i]);
    for (int i = 1; i < 2 * n; i++) { const int a = (i - 1) % n, b = i % n; t->v[b] = fminf(t->v[b], sqrtf(t->v[a] * t->v[a] + 2.0f * A * step)); }
    for (int i = 2 * n - 1; i > 0; i--) { const int a = i % n, b = (i - 1) % n; t->v[b] = fminf(t->v[b], sqrtf(t->v[a] * t->v[a] + 2.0f * A * step)); }
    float T = 0.0f; for (int i = 0; i < n; i++) { t->when[i] = T; T += 2.0f * step / (t->v[i] + t->v[(i + 1) % n]); } t->when[n] = T; return T;
}
static void fr_make(FtRun *t, const Flora *f, const Flight *ring) {
    static float need[FR_N], y[FR_N], lift[FR_N], bend[FR_N], X[FR_N], Z[FR_N]; const int ns = ring->n;
    static vec3 c[FT_STOPS * 3]; int nc = 0;            // where one would have to turn round, one goes round: a loop past the place in place of its point
    for (int i = 0; i < ns; i++) {
        const vec3 a = ring->s[(i + ns - 1) % ns].pos, b = ring->s[i].pos, d = ring->s[(i + 1) % ns].pos; const float la = hypotf(b.x - a.x, b.z - a.z) + 1e-3f, ld = hypotf(d.x - b.x, d.z - b.z) + 1e-3f; const vec3 in = v3((b.x - a.x) / la, 0, (b.z - a.z) / la), out = v3((d.x - b.x) / ld, 0, (d.z - b.z) / ld);
        if (in.x * out.x + in.z * out.z > -0.35f || fminf(la, ld) < 45.0f) { c[nc++] = v3(b.x, 0, b.z); continue; }
        const vec3 e = v3_norm(v3(in.x - out.x, 0, in.z - out.z)), n = v3(-e.z, 0, e.x); const float R = fminf(FR_LOOP, 0.4f * fminf(la, ld)); vec3 p1 = v3(b.x + n.x * R, 0, b.z + n.z * R), p3 = v3(b.x - n.x * R, 0, b.z - n.z * R);
        if (hypotf(a.x - p3.x, a.z - p3.z) + hypotf(d.x - p1.x, d.z - p1.z) < hypotf(a.x - p1.x, a.z - p1.z) + hypotf(d.x - p3.x, d.z - p3.z)) { const vec3 q = p1; p1 = p3; p3 = q; }
        c[nc++] = p1; c[nc++] = v3(b.x + e.x * R * 0.9f, 0, b.z + e.z * R * 0.9f); c[nc++] = p3;
    }
    t->n = 0; for (int i = 0; i < nc; i++) { const vec3 a = c[i], b = c[(i + 1) % nc]; for (int k = 0; k < 16; k++) t->p[t->n++] = v3(fr__v3x(a.x, b.x, (float)k / 16.0f), 0.0f, fr__v3x(a.z, b.z, (float)k / 16.0f)); }
    fr_even(t, 2.5f); for (int i = 0; i < t->n; i++) { X[i] = t->p[i].x; Z[i] = t->p[i].z; } fr_blur(X, t->n, 500, 0.0f); fr_blur(Z, t->n, 500, 0.0f); for (int i = 0; i < t->n; i++) t->p[i] = v3(X[i], 0.0f, Z[i]); fr_even(t, 2.5f);
    for (int pass = 0; pass < 60; pass++) {             // a place at the end of a spur makes a hairpin: such bends are drawn out until they are 30 m wide
        const int n = t->n; bool any = false; memset(lift, 0, sizeof *lift * (size_t)n);
        for (int i = 0; i < n; i++) { const vec3 a = v3_norm(v3_sub(t->p[i], t->p[(i + n - 3) % n])), b = v3_norm(v3_sub(t->p[(i + 3) % n], t->p[i])); if (v3_len(v3_sub(b, a)) / 7.5f > 1.0f / 30.0f) { any = true; for (int k = -24; k <= 24; k++) { float *q = &lift[(i + k + n) % n]; *q = fmaxf(*q, 1.0f - fabsf((float)k) / 25.0f); } } }
        if (!any) break;
        for (int q = 0; q < 60; q++) { const vec3 first = t->p[0]; vec3 was = t->p[n - 1]; for (int i = 0; i < n; i++) { const vec3 me = t->p[i], nx = i + 1 < n ? t->p[i + 1] : first; t->p[i] = v3_add(v3_scale(me, 1.0f - 0.5f * lift[i]), v3_scale(v3_add(was, nx), 0.25f * lift[i])); was = me; } }
        fr_even(t, 2.5f);
    }
    memset(lift, 0, sizeof lift); const int m = t->n;
    for (int i = 0; i < m; i++) { const float x = t->p[i].x, z = t->p[i].z, g = ft_ground(x, z); need[i] = g + 7.0f; if (fl_near_tree(x, z, R_VEG0.tree_density) < 5.0f) need[i] = g + 17.0f; if (fl__great_near(x, z) < 9.0f) need[i] = g + 30.0f; }
    for (int j = 0; f && j < wy_nthing; j++) { const WyThing *th = &wy_thing[j]; const int id = f->thing[th->name]; if (id < 0) continue; const float r = f->p[id].radius * th->scale + 4.0f, top = th->y + f->p[id].height * th->scale + 3.5f; for (int i = 0; i < m; i++) { const float dx = t->p[i].x - th->x, dz = t->p[i].z - th->z; if (dx * dx + dz * dz < r * r) need[i] = fmaxf(need[i], top); } }
    for (int pass = 0; pass < 6; pass++) {              // up before a ridge and down after it, no steeper than one can look at; then rounded; what that has cut off is given back all along
        for (int i = 0; i < m; i++) y[i] = need[i] + lift[i];
        for (int i = 1; i < 2 * m; i++) y[i % m] = fmaxf(y[i % m], y[(i - 1) % m] - 1.4f); for (int i = 2 * m - 1; i > 0; i--) y[(i - 1) % m] = fmaxf(y[(i - 1) % m], y[i % m] - 1.4f);
        fr_blur(y, m, 700, 0.0f); float worst = 0.0f; for (int i = 0; i < m; i++) { const float d = need[i] - 2.0f - y[i]; if (d > 0.0f) { lift[i] += d * 1.3f + 0.5f; worst = fmaxf(worst, d); } } if (worst <= 0.0f) break;
    }
    for (int i = 0; i < t->n; i++) t->p[i].y = y[i];
    fr_even(t, 2.6f); const int n = t->n;
    t->walls = 0; for (int i = 0; i < n; i++) { FtNear w; ft_near(f, &w, t->p[i], 1.5f); t->walls += ft_hit(f, &w, t->p[i], 1.0f) || t->p[i].y < ft_ground(t->p[i].x, t->p[i].z) + 1.0f; }
    // the bends: how fast one may go through each
    t->len = 0.0f; for (int i = 0; i < n; i++) t->len += v3_len(v3_sub(t->p[(i + 1) % n], t->p[i])); const float step = t->len / (float)n;
    for (int i = 0; i < n; i++) { const vec3 a = v3_norm(v3_sub(t->p[i], t->p[(i + n - 4) % n])), b = v3_norm(v3_sub(t->p[(i + 4) % n], t->p[i])); bend[i] = v3_len(v3_sub(b, a)) / (4.0f * step); } fr_blur(bend, n, 30, 0.0f);
    // one looks to where one will be in a moment
    float yw = 0.0f, y0 = 0.0f; for (int i = 0; i <= n; i++) { const int c = i % n, a = (c + (int)(42.0f / step)) % n; const vec3 d = v3_sub(t->p[a], t->p[c]); const float h = atan2f(d.x, -d.z); yw = i ? yw + ft_turn(yw, h) : h; if (i == n) { t->turns = 6.2831853f * floorf((yw - y0) / 6.2831853f + 0.5f); break; } if (!i) y0 = yw; t->yaw[i] = yw; t->pitch[i] = fmaxf(-0.55f, fminf(0.35f, 0.8f * atan2f(d.y, hypotf(d.x, d.z)) - 0.10f)); }
    fr_blur(t->yaw, n, 90, t->turns); fr_blur(t->pitch, n, 120, 0.0f);
    float side = 45.0f; static float cap[FR_N]; for (int q = 0; q < 12; q++, side *= 1.25f) { for (int i = 0; i < n; i++) { const float w = ((i + 1 < n ? t->yaw[i + 1] : t->yaw[0] + t->turns) - (i ? t->yaw[i - 1] : t->yaw[n - 1] - t->turns)) / (2.0f * step); cap[i] = fminf(sqrtf(side / fmaxf(bend[i], 1e-5f)), sqrtf(side / 45.0f) * 1.5f / fmaxf(fabsf(w), 1e-4f)); } if (fr_time(t, cap, 420.0f, step) < FR_TIME) break; }
    float lo = 30.0f, hi = 420.0f; for (int q = 0; q < 20; q++) { const float m = 0.5f * (lo + hi); if (fr_time(t, cap, m, step) < FR_TIME) hi = m; else lo = m; } t->T = fr_time(t, cap, hi, step); t->top = hi;
    for (int i = 0; i < n; i++) { const float w = (i + 1 < n ? t->yaw[i + 1] : t->yaw[0] + t->turns) - (i ? t->yaw[i - 1] : t->yaw[n - 1] - t->turns); t->roll[i] = wk_soft(atanf(t->v[i] * t->v[i] * w / (2.0f * step) / 60.0f), 0.50f); } fr_blur(t->roll, n, 60, 0.0f);
    for (int q = 0; q < ns; q++) { float m = 1e9f; for (int i = 0; i < n; i++) { const float d = hypotf(t->p[i].x - ring->s[q].pos.x, t->p[i].z - ring->s[q].pos.z); if (d < m) { m = d; t->by[q] = i; } } t->off[q] = m; }
    t->made = true;
}
static int fr_at(const FtRun *t, float sec, vec3 *pos, float *yaw, float *pitch, float *roll) {
    const int n = t->n; sec -= t->T * floorf(sec / t->T); int lo = 0, hi = n - 1; while (lo < hi) { const int m = (lo + hi + 1) / 2; if (t->when[m] <= sec) lo = m; else hi = m - 1; }
    const int i = lo, a = (i + n - 1) % n, b = (i + 1) % n, c = (i + 2) % n; const float h = t->when[i + 1] - t->when[i], q = sec - t->when[i], e = fmaxf(fminf((t->v[i] * q + 0.5f * (t->v[b] - t->v[i]) / h * q * q) / (t->len / (float)n), 1.0f), 0.0f), e2 = e * e, e3 = e2 * e;
    const float w0 = -0.5f * e3 + e2 - 0.5f * e, w1 = 1.5f * e3 - 2.5f * e2 + 1.0f, w2 = -1.5f * e3 + 2.0f * e2 + 0.5f * e, w3 = 0.5f * e3 - 0.5f * e2; *pos = v3_add(v3_add(v3_scale(t->p[a], w0), v3_scale(t->p[i], w1)), v3_add(v3_scale(t->p[b], w2), v3_scale(t->p[c], w3)));
    *yaw = w0 * (t->yaw[a] - (i < 1 ? t->turns : 0.0f)) + w1 * t->yaw[i] + w2 * (t->yaw[b] + (i + 1 >= n ? t->turns : 0.0f)) + w3 * (t->yaw[c] + (i + 2 >= n ? t->turns : 0.0f)); *pitch = w0 * t->pitch[a] + w1 * t->pitch[i] + w2 * t->pitch[b] + w3 * t->pitch[c]; *roll = t->roll[i] + (t->roll[b] - t->roll[i]) * e; return i;
}
// once a frame; the name of the place one goes by, or NULL. It begins where the line is nearest: near by one is drawn onto it, from far off one is put there
static const char *fr_step(FtRun *t, const R *r, const Anchor *an, int nan_, float dt, float pace, vec3 *pos, float *yaw, float *pitch, float *roll) {
    if (!t->made) { if (!ft_.n) ft_ring(&ft_, r, an, nan_); if (ft_.n < 3) return NULL; fr_make(t, r->flora, &ft_); }
    if (!t->on || v3_len(v3_sub(*pos, t->at)) > 0.05f) {
        float m = 1e9f, y, p, o; int b = 0; vec3 q; for (int i = 0; i < t->n; i++) { const float d = v3_len(v3_sub(t->p[i], *pos)); if (d < m) { m = d; b = i; } }
        t->t = t->when[b]; fr_at(t, t->t, &q, &y, &p, &o); const bool near_ = m < 70.0f; t->d = near_ ? v3_sub(*pos, q) : v3(0, 0, 0); t->dy = near_ ? ft_turn(y, *yaw) : 0.0f; t->dp = near_ ? *pitch - p : 0.0f; t->in = 0.0f; t->run = t->gone = 0.0f; t->laps = 0; t->last = -1; t->on = true;
    }
    t->t += dt * pace; t->gone += dt * pace; t->run += dt; t->in += dt; float y, p, o; vec3 q; const int i = fr_at(t, t->t, &q, &y, &p, &o); const float k = 1.0f - ft_ease(t->in / 2.0f); *pos = v3_add(q, v3_scale(t->d, k)); *yaw = y + t->dy * k; *pitch = p + t->dp * k; *roll = o * (1.0f - k); t->at = *pos; if (t->t > t->T) t->t -= t->T;
    if (t->gone >= t->T) { t->gone -= t->T; t->run = 0.0f; t->laps++; }
    int s = -1; for (int j = 0; j < ft_.n; j++) { const int d = (i - t->by[j] + t->n) % t->n; if (d < 60 && (s < 0 || d < (i - t->by[s] + t->n) % t->n)) s = j; }
    if (s >= 0 && s != t->last) { t->last = s; return ft_.s[s].name; } return NULL;
}
