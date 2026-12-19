// fire.c: what burns, smokes and steams (part of gpu.c). A list of places, made once from what people have built and from the world file; shaders/plume.vert makes the puffs, flames and sparks from the time alone.
// The nearest and biggest are drawn, the far ones first; fires also give light to the ground, the plants and the model (the frame's list of lights, without shadows).
enum { FR_SMOKE, FR_FIRE, FR_STEAM, FR_GEYSER, FR_ASH, FR_LAVA, FR_BEAM, FR_FISH, FR_GLOW, FR_SAND };      // FR_GLOW: only light, from a stream of lava
#define FR_MOST 640
#define FR_DRAWN 24
typedef struct Fire { float x, y, z, size, strong, seed; int kind; bool hearth, row, shed, open; float wall[6]; } Fire;      // row: five sheets side by side across an opening (seed: the way they stand), yellow from the heat. hearth: smoke from a house: more of it in the morning, in the evening and in winter
static float fr_noise(float x, int s) { const float i = floorf(x), f = x - i; const uint32_t k = (uint32_t)(int)i; const float a = vg_h01(vg_hash(k * 31u + (uint32_t)s * 977u)), b = vg_h01(vg_hash((k + 1u) * 31u + (uint32_t)s * 977u)); return a + (b - a) * f * f * (3.0f - 2.0f * f); }
#define FR_HAZE 10                      // so many columns of haze at once
static Fire fr_all[FR_MOST + FR_HAZE]; static int fr_n = -1;
static void fr_add(int kind, float x, float y, float z, float size, float strong, bool hearth) { if (fr_n < FR_MOST) { fr_all[fr_n] = (Fire){ x, y, z, size, strong, 0.0f, kind, hearth, false, false, { 0 } }; fr_all[fr_n].seed = kind == FR_GEYSER ? 0.0f : vg_h01(vg_hash(9700u + (uint32_t)fr_n)) * 50.0f; fr_n++; } }
// the last one burns under a roof: yaw; from the light to the walls toward -x and +x, -z and +z; to the eaves (50: the room is closed to its ceiling). Below 0: a wall on that side too, else it is open there. lamps.glsl: shed_shuts
static void fr_shed(float S, float yaw, float x0, float x1, float z0, float z1, float up) { if (fr_n < 1) return; Fire *f = &fr_all[fr_n - 1]; f->shed = true; const float w[6] = { yaw, x0 * S, x1 * S, z0 * S, z1 * S, up * S }; memcpy(f->wall, w, sizeof w); }
static void fr_collect(R *r) {
    fr_n = 0; const Flora *f = r->flora;
    for (int i = 0; i < wy_nthing; i++) {
        const WyThing *t = &wy_thing[i]; const float c = cosf(t->yaw), s = sinf(t->yaw), h = vg_h01(vg_hash(9600u + (uint32_t)i));
        if (t->name == WT_FIRE) { fr_add(FR_FIRE, t->x, t->y + 0.12f, t->z, 0.62f * t->scale, 1.0f, false); if (fr_n > 0) fr_all[fr_n - 1].open = true; continue; }
        if (t->name == WT_BRAZIER) { fr_add(FR_FIRE, t->x, t->y + 1.18f * t->scale, t->z, 0.40f * t->scale, 1.0f, false); if (fr_n > 0) fr_all[fr_n - 1].open = true; continue; }
        if (t->name == WT_DONJON) { fr_add(FR_FIRE, t->x + 3.95f * c, t->y + 3.62f, t->z + 3.95f * s, 0.50f, 1.0f, false); fr_shed(1.0f, t->yaw, 9.15f, -1.25f, 5.2f, -5.2f, 50.0f); fr_add(FR_FIRE, t->x + 1.6f * c - 4.0f * s, t->y + 10.1f, t->z + 1.6f * s + 4.0f * c, 0.20f, 1.0f, false); fr_shed(1.0f, t->yaw, 6.8f, -3.6f, 9.2f, -1.2f, 50.0f); continue; }      // the hearth of its hall, a torch in the room over it
        if (t->name == WT_CRYPT) { for (int e = 0; e < 2; e++) { const float u = e ? -6.9f : -2.6f, v = e ? 0.55f : -2.15f; fr_add(FR_FIRE, t->x + u * c - v * s, t->y - 5.6f + (e ? 1.12f : 1.55f), t->z + u * s + v * c, e ? 0.16f : 0.24f, 1.0f, false); } continue; }
        #define AT(U, UP, V) t->x + ((U) * c - (V) * s) * t->scale, t->y + (UP) * t->scale, t->z + ((U) * s + (V) * c) * t->scale
        switch (t->name) {                                  // the places of src/sites.c
        case WT_FORGE: fr_add(FR_FIRE, AT(-1.85f, 0.95f, -1.40f), 0.34f, 1.0f, false); fr_shed(t->scale, t->yaw, 1.35f, 5.05f, 1.0f, 3.8f, 1.20f); fr_add(FR_SMOKE, AT(-1.85f, 5.6f, -1.40f), 0.8f, 0.9f, false); continue;
        case WT_HAMMER: fr_add(FR_FIRE, AT(-2.9f, 1.15f, 0.7f), 0.30f, 1.0f, false); fr_shed(t->scale, t->yaw + 3.14159265f, 8.1f, -2.3f, 2.15f, 3.6f, 1.5f); fr_add(FR_SMOKE, AT(-2.9f, 8.2f, 1.15f), 0.9f, 1.0f, false); continue;
        case WT_KILN: fr_add(FR_FIRE, AT(0.0f, 0.03f, 2.76f), 0.50f * t->scale, 1.0f, false); if (fr_n > 0) { Fire *w = &fr_all[fr_n - 1]; w->row = true; w->seed = t->yaw; } fr_add(FR_SMOKE, AT(0.0f, 4.0f, 0.0f), 1.5f, 1.1f, false); continue;
        case WT_TAVERN: fr_add(FR_FIRE, AT(-4.35f, 0.28f, 0.0f), 0.27f, 1.0f, false); fr_shed(t->scale, t->yaw, 0.85f, -9.55f, 3.55f, -3.55f, 50.0f); fr_add(FR_FIRE, AT(1.9f, 1.95f, 0.0f), 0.10f, 1.0f, false); fr_shed(t->scale, t->yaw, 7.1f, -3.3f, 3.55f, -3.55f, 50.0f); fr_add(FR_SMOKE, AT(-4.75f, 10.8f, 0.0f), 1.1f, 1.0f, true); continue;
        case WT_BATH: { static const float AT_[4][3] = { { -0.5f, 2.95f, 1.0f }, { 2.9f, 2.95f, 1.0f }, { 2.9f, -2.95f, 1.0f }, { 8.9f, 0.0f, 1.0f } }; for (int e = 0; e < 4; e++) { fr_add(FR_FIRE, AT(AT_[e][0] + 0.10f, 0.72f + 1.245f, AT_[e][1]), 0.055f, 1.5f, false); if (fr_n > 0) fr_all[fr_n - 1].open = true; } } continue;      // (the oil lamps on their stands: library/place/roman.c2)
        case WT_CHURCH: for (int e = 0; e < 2; e++) { fr_add(FR_FIRE, AT(-9.0f, 2.22f, e ? 0.85f : -0.85f), 0.07f, 1.0f, false); fr_shed(t->scale, t->yaw, 1.8f, -19.8f, e ? 5.0f : 3.3f, e ? -3.3f : -5.0f, 50.0f); } continue;
        case WT_CLOISTER: fr_add(FR_SMOKE, AT(0.55f * 17.9f, 12.0f, 14.7f), 0.9f, 0.9f, true); fr_add(FR_SMOKE, AT(-14.7f, 12.0f, 0.55f * 11.5f), 0.8f, 0.8f, true); continue;
        case WT_MOUND_A: fr_add(FR_SMOKE, AT(0.0f, 2.0f, 0.0f), 1.25f, 1.15f, false); fr_add(FR_SMOKE, AT(1.3f, 1.4f, 0.8f), 0.6f, 0.7f, false); continue;
        case WT_MOUND_B: fr_add(FR_SMOKE, AT(0.6f, 0.6f, 1.2f), 0.55f, 0.5f, false); continue;
        case WT_FRAME: fr_add(FR_FIRE, AT(1.0f, 1.75f, 1.12f), 0.13f, 1.0f, false); continue;
        case WT_TERRACE: for (int e = 0; e < 5; e++) fr_add(FR_STEAM, AT(-6.0f + 3.1f * (float)e, 6.3f - 3.2f * (float)((e * 3) % 5), -16.0f + 8.0f * (float)((e * 3) % 5)), 2.2f, 0.55f, false); continue;
        default: break; }
        #undef AT
        if (t->name == WT_BEACON) { fr_add(FR_FIRE, t->x, wy_light[2], t->z, 1.7f, 1.0f, false); fr_add(FR_SMOKE, t->x, wy_light[2] + 2.6f, t->z, 1.3f, 1.0f, false); continue; }
        if (t->name == WT_LIGHT) { fr_add(FR_BEAM, t->x, wy_light[2], t->z, 1.0f, 1.0f, false); continue; }
        const bool house = (t->name >= WT_COTTAGE_A && t->name <= WT_COTTAGE_D) || (t->name >= WT_HALL && t->name <= WT_TIMBER_C); if (!house || h > 0.80f || !f) continue;
        const int p = f->thing[t->name]; if (p < 0) continue; const float *o = f->top[p]; fr_add(FR_SMOKE, t->x + (o[0] * c - o[2] * s) * t->scale, t->y + (o[1] + 0.05f) * t->scale, t->z + (o[0] * s + o[2] * c) * t->scale, 0.85f + 0.5f * h, 0.75f + 0.35f * h, true);
    }
    for (int i = 0; i < 4; i++) if (wo_cave_at[i][3] > 0.5f) fr_add(FR_FIRE, wo_cave_at[i][0], wo_cave_at[i][2] + 0.55f, wo_cave_at[i][1], 0.55f, 1.0f, false);
    for (int i = 0; i < wo_nhall; i++) {                        // the deep caves: a fire in each hall, off the hole in the roof; torches on the way in
        const float *q = wo_hall[i], *s = wo_shaft[i / 2]; const bool big = i % 2 == 0; float x = 1.9f * q[0] - 0.9f * s[0], z = 1.9f * q[1] - 0.9f * s[1]; if (!big) { const float *p = wo_hall[i - 1], dx = p[0] - q[0], dz = p[1] - q[1], l = sqrtf(dx * dx + dz * dz); x = q[0] + (dx * 6.6f - dz * 2.2f) / l; z = q[1] + (dz * 6.6f + dx * 2.2f) / l; }      // (on the lake's shore)
        fr_add(FR_FIRE, x, q[2] + 0.45f, z, big ? 0.95f : 0.75f, 1.0f, false);
    }
    { const float *e = geo_erg(); if (e[4] > 0.5f) for (float b = -1.45f * e[2]; b < 1.45f * e[2]; b += 11.0f) { float was = 0.0f; for (float a = -1.45f * e[2]; a < 1.45f * e[2]; a += 1.0f) {      // along the crests of the dunes: sand that the wind takes off them
        const float x = e[0] + 0.940f * a - 0.342f * b, z = e[1] + 0.342f * a + 0.940f * b; if (geo_erg_at(x, z) < 0.8f) { was = 0.0f; continue; } const float up = geo_erg_up(x, z); const bool crest = was > 0.9f && up < 0.0f; was = up; if (!crest) continue;
        const float y = geo_terrain_height(x, z); if (y < e[3] + 9.0f || 1.0f / sqrtf(1.0f + powf(geo_terrain_height(x + 2.0f, z) - y, 2.0f)) < 0.5f || geo_pan_dist(x, z) < 30.0f) continue; fr_add(FR_SAND, x, y, z, 7.0f, 1.0f, false); } } }
    for (int i = 0; i < geo_vent_count(); i++) { const GeoVent *v = geo_vent_get(i); fr_add(v->kind == GEO_VENT_GEYSER ? FR_GEYSER : FR_STEAM, v->x, v->y, v->z, v->size, 1.0f, false); if (v->kind == GEO_VENT_GEYSER) fr_add(FR_STEAM, v->x, v->y, v->z, 2.6f, 0.8f, false); }
    if (wo_arch[4] > 0.5f) for (int i = 0, n = 0; i < 40 && n < 4; i++) { const float a = 2.4f * (float)i, d = 11.0f + 0.7f * (float)i, x = wo_arch[0] + d * cosf(a), z = wo_arch[1] + d * sinf(a), h = geo_terrain_height(x, z); if (h > -5.0f) continue; fr_add(FR_FISH, x, fmaxf(0.5f * (h - 2.0f), h + 1.8f), z, 3.0f, 1.0f, false); n++; SDL_Log("gpu2: a shoal at %.0f %.0f, the bed %.1f m", (double)x, (double)z, (double)h); }      // shoals round the arch
    { float last[2] = { 1e9f, 1e9f }; const GeoRiverPt *p = geo_river_points(); for (int i = 0; i < geo_river_count(); i++) if (p[i].lava && hypotf(p[i].x - last[0], p[i].z - last[1]) > 9.0f) { last[0] = p[i].x; last[1] = p[i].z; fr_add(FR_GLOW, p[i].x, p[i].y + 0.6f, p[i].z, 1.0f, 1.0f, false); } }
    const float *q = geo_volcano(); if (q[3] > 0.0f) { fr_add(FR_ASH, q[0], q[4] + 4.0f, q[1], q[5] * 1.05f, 1.0f, false); for (int i = 0; i < 2; i++) fr_add(FR_LAVA, q[0], q[4] + 1.0f, q[1], q[5] * 1.1f, 1.0f, false); }
}
// how much a place gives now. sun_y: the sun's height
static float fr_now(const R *r, const Fire *f, float sun_y) {
    const r_weather *w = &r->weather; float k = f->strong;
    if (f->hearth) k *= fminf(1.0f, 0.42f + 0.45f * (1.0f - r__sstep(0.15f, 0.55f, sun_y)) + 0.5f * w->lying + 0.35f * w->bare);
    if (f->kind == FR_BEAM) return 1.0f - r__sstep(-0.06f, 0.10f, sun_y);
    if (f->kind == FR_FIRE && geo_terrain_height(f->x, f->z) < f->y + 2.0f) k *= 1.0f - 0.75f * w->rain;      // (none under a hill)
    return k;
}
// the torch that one carries: its flame stands on the stick's end
static Fire fr_torch(void) { const float L = 0.50f; return (Fire){ .x = tc_.p[0] + L * sinf(tc_.lean) * cosf(tc_.yaw), .y = tc_.p[1] + L * cosf(tc_.lean), .z = tc_.p[2] + L * sinf(tc_.lean) * sinf(tc_.yaw), .size = 0.105f, .strong = 1.0f, .seed = 0.37f, .kind = FR_FIRE }; }
// where the hand is that holds it (world), which way the stick leans and how far; on: 0 .. 1
void r_set_torch(R *r, const float hand[3], float yaw, float lean, float on) { (void)r; memcpy(tc_.p, hand, sizeof tc_.p); tc_.yaw = yaw; tc_.lean = lean; tc_.on = on; }
// the fires' light, after the model's own lights: the nearest ones, as long as there is room
static void fr_lights(R *r, LtFrame *lf, const float cam[3], float sun_y) {
    if (fr_n < 0) return; const float t = r__secs(r), far_ = r->lamp_far, wide = sqrtf(far_); int n = lf->counts[0]; bool used[FR_MOST] = { false };
    if (tc_.on > 0.01f && n < LT_MAX_LIGHTS) {      // the torch comes first: it is the nearest of all
        const Fire f = fr_torch(); const float k = 1.45f * tc_.on * fr_now(r, &f, sun_y) * (0.84f + 0.20f * fr_noise(t * 4.0f + 0.4f, 71) + 0.10f * fr_noise(t * 11.0f, 72));
        lf->light_pos[n][0] = f.x; lf->light_pos[n][1] = f.y + 0.10f; lf->light_pos[n][2] = f.z; lf->light_pos[n][3] = 17.0f * wide; lf->light_rgb[n][0] = k; lf->light_rgb[n][1] = 0.45f * k; lf->light_rgb[n][2] = 0.14f * k; lf->light_rgb[n][3] = 0.0f; memset(lf->light_dir[n], 0, 16); lf->light_dir[n][3] = -1.0f; memset(lf->light_area[n], 0, 16); n++;
    }
    for (int k = 0; k < 8 && n < LT_MAX_LIGHTS; k++) {
        int best = -1; float bd = 1e18f; for (int i = 0; i < fr_n; i++) { const Fire *f = &fr_all[i]; if (used[i] || (f->kind != FR_FIRE && f->kind != FR_LAVA && f->kind != FR_GLOW)) continue; const float dx = f->x - cam[0], dy = f->y - cam[1], dz = f->z - cam[2], d = (dx * dx + dy * dy + dz * dz) / (f->size * f->size); if (d < bd) { bd = d; best = i; } }
        if (best < 0 || bd > 220.0f * 220.0f * far_ * far_) break; const Fire *f = &fr_all[best]; used[best] = true;
        const float fl = 0.80f + 0.28f * fr_noise(t * 5.0f + f->seed, best) + 0.16f * fr_noise(t * 13.0f + f->seed, best + 3) - 0.2f, k2 = fr_now(r, f, sun_y) * fl * (f->kind == FR_LAVA ? 60.0f : f->kind == FR_GLOW ? 7.0f : 9.0f * f->size / 0.6f * (0.42f - 0.14f * r__sstep(-0.05f, 0.25f, sun_y)));
        lf->light_pos[n][0] = f->x; lf->light_pos[n][1] = f->y + 0.9f * f->size + 0.3f; lf->light_pos[n][2] = f->z; lf->light_pos[n][3] = f->kind == FR_GLOW ? 15.0f : f->kind == FR_LAVA ? 12.0f * f->size : (24.0f * f->size + 4.0f) * wide;
        lf->light_rgb[n][0] = 1.0f * k2; lf->light_rgb[n][1] = 0.42f * k2; lf->light_rgb[n][2] = 0.12f * k2; lf->light_rgb[n][3] = 0.0f; memset(lf->light_dir[n], 0, 16); lf->light_dir[n][3] = -1.0f; memset(lf->light_area[n], 0, 16); if (f->open) lf->light_area[n][2] = 4.0f; if (f->shed) { const float *w = f->wall; lf->light_dir[n][0] = w[0]; lf->light_dir[n][1] = w[2]; lf->light_dir[n][2] = w[4]; lf->light_area[n][0] = w[1]; lf->light_area[n][1] = w[3]; lf->light_area[n][2] = 3.0f; lf->light_area[n][3] = w[5]; }
        if (f->open) for (int q = 0; q < wy_nfort; q++) if (hypotf(f->x - wy_fort[q][0], f->z - wy_fort[q][1]) < 58.0f) { memcpy(lf->light_dir[n], wy_fort[q], 12); lf->light_area[n][0] = WY_FORT_H; lf->light_area[n][1] = 1.9f; lf->light_area[n][3] = 1.0f; break; }      // (by a castle: its walls stand between inside and outside, but for the gate. lamps.glsl: fort_shuts)
        if (f->open) for (int q = 0; q < pl_n; q++) if (pl_all[q].ok && pl_all[q].kind == PL_VILLAGE && hypotf(f->x - pl_all[q].x, f->z - pl_all[q].z) < 52.0f) { float *o = lf->light_dir[n]; o[0] = pl_all[q].x; o[1] = pl_all[q].z; o[2] = pl_all[q].yaw; lf->light_area[n][0] = 31.0f; lf->light_area[n][1] = 1.9f; lf->light_area[n][3] = 2.0f; break; }      // (and by a town)
        if (f->kind == FR_FIRE && !f->shed && !f->open) { float gh = geo_terrain_height(f->x, f->z); if (gh > f->y + 2.2f) { for (int q = 0; q < 16; q++) gh = fminf(gh, geo_terrain_height(f->x + (q & 1 ? 8.0f : 4.0f) * cosf(0.3927f * (float)q), f->z + (q & 1 ? 8.0f : 4.0f) * sinf(0.3927f * (float)q))); gh = fmaxf(gh, f->y + 2.0f); lf->light_area[n][2] = 5.0f; lf->light_area[n][3] = gh - 0.35f; } }      // (under the ground: nothing over it is lit)
        n++;
    }
    lf->counts[0] = n;
}
#define FR_PANES 12                      // so many lit windows throw their light out at once
// when people put their lamps out: the lower the sun, the later. The share of the rooms that are dark (tree.frag asks the same)
static float fr_bed(const R *r) { return 0.16f + 0.72f * r__sstep(0.16f, 0.52f, r->sky_sun[1] / fmaxf(sqrtf(r->sky_sun[0] * r->sky_sun[0] + r->sky_sun[1] * r->sky_sun[1] + r->sky_sun[2] * r->sky_sun[2]), 1e-4f)); }
// the light that falls out of a lit window on the ground before it: the nearest ones, after the fires (shaders/lamps.glsl: window_light cuts the window's shape out of it). Which are lit must be what tree.frag says of the same pane
static void fr_windows(const R *r, LtFrame *lf, const float cam[3], float sun_y, float decor) {
    fr_nlit = 0;
    const Flora *f = r->flora; const float dark = 1.0f - r__sstep(-0.10f, 0.03f, sun_y), bed = fr_bed(r), t = r__secs(r); if (!f || dark < 0.02f || (r->tune & 67108864)) return; struct { float d, v[9]; } at[FR_PANES]; int have = 0; const float far_ = r->lamp_far, room = fminf(fminf(8.0f * far_, (float)FR_PANES) * fminf(0.5f + decor, 1.0f), (float)(LT_MAX_LIGHTS - lf->counts[0])); const int most = (int)ceilf(room - 0.01f); if (most < 1) return;      // (the planner's dial for small things: the farthest one comes and goes by and by)
    for (int i = 0; i < wy_nthing; i++) {
        const WyThing *h = &wy_thing[i]; const int w_ = fl_glazed(h->name); if (w_ < 0) continue; const float dx = h->x - cam[0], dz = h->z - cam[2]; if (dx * dx + dz * dz > 8100.0f * far_ * far_) continue;
        const float c = cosf(h->yaw), s = sinf(h->yaw), own = h->x * 0.7548f + h->z * 0.5698f, w = own - floorf(own);
        for (int k = 0; k < f->npane[w_]; k++) {
            const float *o = f->pane[w_][k]; float q = o[7] * 0.37f + w * 7.13f; q -= floorf(q); float l = q * 5.3f; l -= floorf(l); if (l < bed) continue;
            const float v[9] = { h->x + (o[0] * c - o[2] * s) * h->scale, h->y + o[1] * h->scale, h->z + (o[0] * s + o[2] * c) * h->scale, o[3] * c - o[4] * s, o[3] * s + o[4] * c, o[5] * h->scale, o[6] * h->scale, q, 0.0f }, x = v[0] - cam[0], y = v[1] - cam[1], z = v[2] - cam[2], near_ = x * x + y * y + z * z, d = near_ * (x * v[3] + z * v[4] < 0.0f ? 1.0f : 5.0f);      /* (one that looks the other way lights what the house hides: the six nearest were most of them on the back of the house one stood before, and the window in front threw no light) */
            int j = have < most ? have++ : most; if (j == most) { j = 0; for (int e = 1; e < most; e++) if (at[e].d > at[j].d) j = e; if (at[j].d <= d) continue; } at[j].d = d; memcpy(at[j].v, v, sizeof v);
        }
    }
    int last = 0; for (int j = 1; j < have; j++) if (at[j].d > at[last].d) last = j;
    for (int j = 0; j < have; j++) memcpy(fr_lit[fr_nlit++], at[j].v, sizeof fr_lit[0]);      // (for the moths: src/small.c)
    for (int j = 0, n = lf->counts[0]; j < have && n < LT_MAX_LIGHTS; j++) {
        const float *v = at[j].v, k = (have == most && j == last ? fminf(room - (float)(most - 1), 1.0f) : 1.0f) * 1.1f * dark * (1.0f - r__sstep(55.0f * far_, 85.0f * far_, hypotf(v[0] - cam[0], v[2] - cam[2]))) * (0.94f + 0.12f * fr_noise(t * 2.3f + v[7] * 50.0f, j));
        lf->light_pos[n][0] = v[0]; lf->light_pos[n][1] = v[1]; lf->light_pos[n][2] = v[2]; lf->light_pos[n][3] = 9.0f * sqrtf(far_); lf->light_rgb[n][0] = k; lf->light_rgb[n][1] = 0.47f * k; lf->light_rgb[n][2] = 0.14f * k; lf->light_rgb[n][3] = 0.0f;
        lf->light_dir[n][0] = v[3]; lf->light_dir[n][1] = 0.0f; lf->light_dir[n][2] = v[4]; lf->light_dir[n][3] = -1.0f; lf->light_area[n][0] = v[5]; lf->light_area[n][1] = v[6]; lf->light_area[n][2] = 2.0f; lf->light_area[n][3] = 0.10f / far_; lf->counts[0] = ++n;
    }
}
static SDL_GPUGraphicsPipeline *fr_pipe(R *r) {
#if R_HAVE_SHADERS
    return sm_pipe_of(r, r__shader(r->dev, SDL_GPU_SHADERSTAGE_VERTEX, plume_vert_spv, sizeof plume_vert_spv, plume_vert_msl, sizeof plume_vert_msl, 2, 2), r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, plume_frag_spv, sizeof plume_frag_spv, plume_frag_msl, sizeof plume_frag_msl, 1, 0));
#else
    return NULL;
#endif
}
// columns of haze: where the ground is damp (the woods, near a lake or a brook) it goes up here and there as thin white smoke, leans over with the wind and is gone. A place in every square of 13 m, and each has its turn: some
// seconds that it grows, a while, and then it thins out. They are not kept: the ones round the eye are worked out for each picture, and stand behind the places in fr_all. Smoke in all but its colour and how thin it is (row: that)
static int fr_columns(const R *r, const r_view *v, const float fwd[3], float decor) {
    const float haze = r__haze(r, v); const int most = (int)(FR_HAZE * decor + 0.5f); if (haze < 0.15f || most < 1 || !r->shore) return 0; const uint16_t *dm = r->shore->damp_at; const float G = 13.0f, t = r__secs(r); int n = 0; float key[FR_HAZE];
    const int ci = (int)floorf(v->cam_pos[0] / G), ck = (int)floorf(v->cam_pos[2] / G);
    for (int k = ck - 7; k <= ck + 7; k++) for (int i = ci - 7; i <= ci + 7; i++) {
        const uint32_t h = vg_hash((uint32_t)i * 0x9E3779B1u ^ vg_hash((uint32_t)k + 311u)); const float T = t / 46.0f + vg_h01(h), n_ = floorf(T), f = T - n_; const uint32_t q = vg_hash(h + (uint32_t)(int)n_ * 7u + 1u); if (vg_h01(q) > 0.55f * haze) continue;
        const float x = ((float)i + vg_h01(q + 1u)) * G, z = ((float)k + vg_h01(q + 2u)) * G, dx = x - v->cam_pos[0], dz = z - v->cam_pos[2], d = sqrtf(dx * dx + dz * dz); if (d < 9.0f || d > 85.0f || dx * fwd[0] + dz * fwd[2] < -4.0f) continue;
        float wet = r__sstep(0.49f, 0.57f, fl_wood(x, z)); { const int a = (int)(x / 8.0f + 256.0f), b = (int)(z / 8.0f + 256.0f); if (dm && a >= 0 && b >= 0 && a < 512 && b < 512) wet = fmaxf(wet, (float)dm[b * 512 + a] / 65535.0f); }
        const float on = haze * wet * r__sstep(0.0f, 0.30f, f) * (1.0f - r__sstep(0.62f, 1.0f, f)) * r__sstep(9.0f, 17.0f, d) * (1.0f - r__sstep(60.0f, 85.0f, d)), y = geo_terrain_height(x, z), w_ = r->water.on ? r->water.level : -1e9f; if (on < 0.06f || y < w_ - 9.0f) continue;
        const float vis = on / (d + 12.0f); int j = n < most ? n++ : n; if (j == n) { j = 0; for (int e = 1; e < n; e++) if (key[e] < key[j]) j = e; if (key[j] >= vis) continue; } key[j] = vis;
        fr_all[fr_n + j] = (Fire){ x, fmaxf(y, w_) - 0.15f, z, 2.4f + 2.2f * vg_h01(q + 3u), on, 40.0f * vg_h01(q + 4u), FR_SMOKE, false, true };
    }
    return n;
}
static void fr_draw(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const SmBlock *b, float decor, float sun_y) {
    if (fr_n < 0 || r->hm_stream) return;
    sun_y = -r->sky_sun[1];                                     // (the sun's, not the moon's when that one is the light)
    if (!r->plume && !r->plume_bad) { r->plume = r__pipe(r, P_PLUME); r->plume_bad = !r->plume; }
    if (!r->plume) return;
    r_view ev; SDL_zero(ev); memcpy(ev.cam_pos, b->cam, 12); const float ahead[3] = { b->up[1] * b->rt[2] - b->up[2] * b->rt[1], b->up[2] * b->rt[0] - b->up[0] * b->rt[2], b->up[0] * b->rt[1] - b->up[1] * b->rt[0] }; int all = fr_n + fr_columns(r, &ev, ahead, decor); if (tc_.on > 0.35f && all < FR_MOST) fr_all[all++] = fr_torch();
    int at[FR_DRAWN], n = 0; float px[FR_DRAWN], far_[FR_DRAWN];
    for (int i = 0; i < all; i++) {                             // the ones that look the biggest
        const Fire *f = &fr_all[i]; if (f->kind == FR_GLOW || (f->kind == FR_SAND && r->weather.wet > 0.25f) || (b->cam[1] < r->water.level && r->water.on && f->kind != FR_FISH && f->y > r->water.level && geo_terrain_height(b->cam[0], b->cam[2]) < b->cam[1] + 0.5f) || (f->kind == FR_FISH && b->cam[1] > r->water.level)) continue; const float dx = f->x - b->cam[0], dy = f->y - b->cam[1], dz = f->z - b->cam[2], d = sqrtf(dx * dx + dy * dy + dz * dz), S = f->size * (f->kind == FR_SMOKE ? f->row ? 5.0f : 13.0f : f->kind == FR_BEAM ? 40.0f : f->kind == FR_ASH ? 5.0f : f->kind == FR_FIRE ? 2.5f : 1.5f), p = S / (d + 0.1f) * b->rt[3]; if (p < (f->kind == FR_SAND ? 16.0f * (1.0f + 9.0f * r->sand_now) : 1.6f) || (f->kind == FR_ASH ? 0.0f : d) > 2500.0f) continue;
        const float fwd[3] = { b->rt[1] * b->up[2] - b->rt[2] * b->up[1], b->rt[2] * b->up[0] - b->rt[0] * b->up[2], b->rt[0] * b->up[1] - b->rt[1] * b->up[0] }; if (-(dx * fwd[0] + dy * fwd[1] + dz * fwd[2]) < -S * 1.6f) continue;      // (behind)
        { const float *m = b->vp; bool out = false; for (int k = 0; k < 4 && !out; k++) { float a[4], l = 0.0f; for (int c = 0; c < 4; c++) { a[c] = m[c * 4 + 3] + (k & 1 ? -1.0f : 1.0f) * m[c * 4 + (k >> 1)]; if (c < 3) l += a[c] * a[c]; } out = a[0] * f->x + a[1] * f->y + a[2] * f->z + a[3] < -S * 1.8f * sqrtf(l); } if (out && f->kind != FR_BEAM && f->kind != FR_ASH) continue; }      // (out of the picture)
        if (f->kind != FR_BEAM && f->kind != FR_ASH && f->kind != FR_FISH && f->y > geo_terrain_seen_height(f->x, f->z) - 1.0f && fl__hidden(f->x, f->y, f->z, S * 1.8f, S)) continue;      // (behind a hill)
        int k; if (n < FR_DRAWN) k = n++; else { k = 0; for (int j = 1; j < n; j++) if (px[j] < px[k]) k = j; if (px[k] >= p) continue; }
        at[k] = i; px[k] = p; far_[k] = d;
    }
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && far_[j] > far_[j - 1]; j--) { const int a = at[j]; at[j] = at[j - 1]; at[j - 1] = a; const float q = far_[j]; far_[j] = far_[j - 1]; far_[j - 1] = q; const float p = px[j]; px[j] = px[j - 1]; px[j - 1] = p; }
    if (!n) return;
    static const int MOST[10] = { 40, 48, 26, 72, 72, 48, 30, 64, 8, 44 }; float u[FR_DRAWN][8]; int most = 0;
    for (int i = 0; i < n; i++) { const Fire *f = &fr_all[at[i]]; int m = (int)((float)MOST[f->kind] * (0.45f + 0.55f * decor) * fminf(1.0f, 0.35f + px[i] / 60.0f)); if (m < 8) m = 8; if (f->kind == FR_SMOKE) m = 1;      /* (one square: plume.frag walks through it) */ if (m > most) most = m; const float q[8] = { f->x, f->y, f->z, (float)f->kind + (f->row ? 0.25f : 0.0f), f->size, fr_now(r, f, sun_y), f->seed, (float)m }; memcpy(u[i], q, sizeof q); }
    SDL_GPUTextureSamplerBinding vs[2] = { { r->hm, r->smp_lin }, { fl__canopy_tex(r) ? fl__canopy_tex(r) : r->hm, r->smp_lin } }; const float ft[20] = { b->cam[3], r->bare ? 1.0f : 0.0f, 24.0f + 32.0f * decor, 0.0f, b->cam[0], b->cam[1], b->cam[2], 0.0f, b->sun[0], b->sun[1], b->sun[2], 0.0f, b->sunc[0], b->sunc[1], b->sunc[2], b->sunc[3], b->amb[0], b->amb[1], b->amb[2], b->amb[3] };
    for (int i = 0; i < n; i++) u[i][7] += (float)most / 128.0f;      /* (its own number, and how many the longest has: that many squares are drawn for each) */ SDL_BindGPUGraphicsPipeline(pass, r->plume); SDL_BindGPUVertexSamplers(pass, 0, vs, 2); SDL_PushGPUVertexUniformData(cmd, 0, b, sizeof *b); SDL_PushGPUVertexUniformData(cmd, 1, u, sizeof u); SDL_PushGPUFragmentUniformData(cmd, 0, ft, sizeof ft);
    SDL_DrawGPUPrimitives(pass, 6, (Uint32)(n * most), 0, 0);
}
