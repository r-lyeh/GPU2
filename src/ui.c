// ui.c: a few words in the corner of the window that can be clicked: season, weather, wind, hour, place, quality (part of demo.c). They are there from the start, whenever the mouse is free;
// Esc turns them off and on. SDL's own small font on a surface, handed to the renderer as a picture (r_set_overlay): it is not in the screenshots.
enum { UI_SEASON, UI_WEATHER, UI_WIND, UI_TIME, UI_PLACE, UI_WATER, UI_SEA, UI_FIRE, UI_PEOPLE, UI_RUINS, UI_CASTLES, UI_WILD, UI_BUILT, UI_WORK, UI_MOVE, UI_QUALITY, UI_WOODS, UI_AA, UI_DITHER, UI_CAUSTICS, UI_SYNC, UI_VIEW, UI_ROWS };
static const struct { const char *name; const char *item[20]; } UI[UI_ROWS] = {
    { "season",  { "spring", "summer", "autumn", "winter" } },
    { "weather", { "dry", "rainbow", "rain", "hail", "fog", "mist", "haze", "dew", "frost", "snow", "low cloud", "spells", "sandstorm", "changing" } },
    { "wind",    { "calm", "breeze", "strong", "storm" } },
    { "time",    { "dawn", "day", "sunset", "night" } },
    { "place",   { "box", "glade", "cliff", "forest", "oldwood", "meadowpond", "spruces", "vista" } },
    { "water",   { "beach", "lake", "stream", "slowriver", "island", "lilies", "falls", "tarn", "pond", "mudpond", "peat", "dunes", "arch", "shelf", "rockpool", "dive", "kelp" } },
    { "sea",     { "opensea", "storm", "cliffs" } },
    { "deep",    { "cave", "hall", "deepmouth", "deephall", "skylight", "deephall2", "cavelake", "sinkhole", "cenote", "volcano", "crater", "lava", "springs", "geyser" } },      // (what is under the ground, or comes out of it)
    { "people",  { "farm", "corn", "harvest", "orchard", "vineyard", "flax", "cabbages", "ploughed", "hamlet", "bridge", "jetty", "sheep", "shepherd", "cows", "mill", "threshing" } },      // (places too: what they have built)
    { "ruins",   { "castle", "abbey", "crypt", "crypt_in", "tower", "chapel", "pillars", "corner", "cottage", "croft", "stones" } },
    { "castles", { "fort", "bailey", "fortress", "fort2", "keep_hall", "keep_room", "keep_top", "lighthouse" } },
    { "wild",    { "gorge", "ropebridge", "terraces", "basalt", "glacier", "icecave", "swamp", "heath", "alp", "downs", "desert", "pan", "oasis", "longoasis", "redrock", "redarch", "duneshore" } },      // (the places of src/place.c)
    { "town",    { "village", "market", "tavern", "monastery", "church", "cloister", "herbs", "graves", "gallows", "windmill", "millstones" } },
    { "work",    { "harbour", "mine", "gallery", "charcoal", "limekiln", "forge", "hammer", "aqueduct", "bath" } },
    { "move",    { "fly", "walk", "steady walk", "tour", "speedrun" } },
    { "quality", { "auto", "1", "3", "5", "7", "9" } },
    { "woods",   { "flat light", "leaf map" } },
    { "aa",      { "off", "fxaa", "smaa", "taa", "taa+fxaa", "taa+smaa", "ssaa" } },      // (r_set_aa)
    { "dither",  { "off", "on" } },                        // (r_set_dither)
    { "caustics", { "painted", "traced" } },               // (r_set_caustics)
    { "vsync",   { "on", "fast", "off" } },                // (r_set_vsync)
    { "view",    { "off", "cost", "overdraw", "quads", "triangles", "lod", "textures", "programs", "collision" } },      // (r_set_view: what the picture costs. F5, Shift+F5)
};
// and sliders under them, dragged with the mouse. The hour moves the sun over the sky of the middle of Europe (as high as the season has it), the moon by its age
enum { UI_DRY, UI_RAINBOW, UI_RAIN, UI_HAIL, UI_FOG, UI_MIST, UI_HAZE, UI_DEW, UI_FROST, UI_SNOW, UI_LOW, UI_SPELLS, UI_SAND, UI_CHANGING };                 // the words of the weather's row, from dry to white
enum { UI_S_SPEED, UI_S_HOUR, UI_S_DATE, UI_S_MOON, UI_S_MIST, UI_S_HEIGHT, UI_S_TORN, UI_S_HAZE, UI_S_WAVES, UI_S_RANGE, UI_S_FOLIAGE, UI_S_TREES, UI_S_LAMPS, UI_S_COLOUR,
#if GPU2_SOUND
    UI_S_SOUND,
#endif
    UI_S_SWELL, UI_S_CHOP, UI_S_FOAM, UI_S_SPRAY, UI_SLIDERS };
#define UI_WAVES 2.0f                                   // the highest sea (r_water.waves): waves of six metres from trough to crest, the highest of them ten
static const struct { const char *name; float lo, hi; } UIS[UI_SLIDERS] = { { "speed", 1.0f, 200.0f }, { "hour", 0.0f, 24.0f }, { "date", 0.0f, 364.0f }, { "moon", 0.0f, 29.5f }, { "mist", 0.0f, 1.0f }, { "mist: height", 0.0f, 30.0f }, { "mist: torn", 0.0f, 1.0f }, { "haze", 0.0f, 1.0f }, { "waves", 0.0f, UI_WAVES }, { "range", 100.0f, 430.0f }, { "foliage", 25.0f, 300.0f }, { "trees", 25.0f, 300.0f }, { "lamps", 25.0f, 300.0f }, { "colour", 0.0f, 200.0f },
#if GPU2_SOUND
    { "sound", 0.0f, 1.0f },
#endif
    { "swell", 40.0f, 250.0f }, { "chop", 0.0f, 250.0f }, { "foam", 0.0f, 200.0f }, { "spray", 0.0f, 200.0f },      // (r_water, in percent of what the wind gives)
};
#define UI_TRACK 24                                     // columns
#define UI_AT 13                                        // the columns before a slider
#define UI_LABEL 8                                      // the columns before the first link
#define UI_GAP 2                                     // between two links
#define R_COLOUR 1.25f                                  // the slider `colour` as it starts
typedef struct UiSky { r_weather w; float wind, waves, clouds, dark; } UiSky;      // what fades over a few seconds after a click
typedef struct Ui {
    SDL_Surface *s; SDL_Renderer *sr;
    int now[UI_ROWS], hot_r, hot_i, scale, drawn;       // now: the word that is on in each row (-1: none); hot: the one under the mouse
    float alpha; bool off;
    vec3 at;                                            // where the last place put the camera
    float x, y;                                         // the mouse, in the window's pixels
    int drag; bool cust;                                // the slider held by the mouse (-1: none); the mist was set by hand
    UiSky from, to; float t;                            // t < 1: on the way from one to the other
    int kept[2]; bool kept_own, stormy; // the words for the weather and the wind before the storm (kept while one is at the place `storm`)
    bool waved, gale;                   // the slider `waves` was moved by hand; the wind's word `storm` has brought rain
    bool steady;                        // on foot, and the camera does not shake (wk_hand in src/walk.c)
    float colour;                       // how strong the colours are, 0 .. 2: the slider `colour`
    float pace;                         // how fast every camera goes, 0.01 .. 2: the slider `speed`
    bool run;                           // and that as fast as it goes
    bool tour;                          // the camera flies from place to place by itself (src/flight.c)
    bool walk;                          // on foot (demo.c, src/walk.c): the G key and the row of words set it
} Ui;

static void ui_init(Ui *u) {
    memset(u, 0, sizeof *u); u->pace = 1.0f; u->colour = R_COLOUR;
    u->now[UI_SEASON] = 1; u->now[UI_WIND] = 1; u->now[UI_TIME] = 1; u->now[UI_PLACE] = u->now[UI_WATER] = u->now[UI_SEA] = u->now[UI_FIRE] = u->now[UI_PEOPLE] = u->now[UI_RUINS] = u->now[UI_CASTLES] = u->now[UI_WILD] = u->now[UI_BUILT] = u->now[UI_WORK] = -1;
    u->walk = true; u->now[UI_MOVE] = 1;                        // (on foot from the start)
    u->hot_r = -1; u->t = 1.0f; u->drawn = -1; u->drag = -1; u->now[UI_WEATHER] = UI_CHANGING;
}
static void ui_free(Ui *u) { if (u->sr) SDL_DestroyRenderer(u->sr); if (u->s) SDL_DestroySurface(u->s); u->sr = NULL; u->s = NULL; }
static bool ui_goes(int row) { return row >= UI_PLACE && row <= UI_WORK; }      // (the rows whose words are places)
static bool ui_sync[3] = { true, true, true };          // (what the driver can do)
static bool ui_has(int row, int i, const Anchor *an, int nan_) {      // (a world without that place does not offer it)
    if (row == UI_SYNC) return ui_sync[i];
    if (!ui_goes(row)) return true;
    for (int k = 0; k < nan_; k++) if (!strcmp(an[k].name, UI[row].item[i])) return true;
    return false;
}
static void ui_arrive(Ui *u, const char *name, vec3 pos) {      // the word of the place where the tour has stopped
    for (int k = 0; k < UI_ROWS; k++) if (ui_goes(k)) { u->now[k] = -1; for (int i = 0; UI[k].item[i]; i++) if (!strcmp(UI[k].item[i], name)) u->now[k] = i; }
    u->at = pos; u->drawn = -1;
}
static UiSky ui_sky(const R *r) { UiSky s = { *r_get_weather(r), r_get_veg(r)->wind_strength, r_get_water(r)->waves, r_get_clouds(r)->coverage, r_get_clouds(r)->shadow }; return s; }
#if GPU2_SOUND
#define UI_SOUND(s) (s) == UI_S_SOUND ? snd_user :
#else
#define UI_SOUND(s)
#endif
// time goes on: the hour, the date, the leaves and, unless a weather was asked for, the weather
static void ui_time(Ui *u, R *r, float dt, float *sun_az) {
    if (u->t < 1.0f) { dy_show_sun(r, sun_az); return; }
    dy_pass(r, dy.speed * dt / 3600.0f, dt); dy_show(r, sun_az, false); if (dy.speed > 0.0f) { const int s = dy_season(dy.date); if (s != u->now[UI_SEASON]) { u->now[UI_SEASON] = s; u->drawn = -1; } if (dy.speed > 30.0f && u->now[UI_TIME] >= 0) { u->now[UI_TIME] = -1; u->drawn = -1; } if (dy.own && dy.total > 0.5 && u->now[UI_WIND] >= 0) { u->now[UI_WIND] = -1; u->drawn = -1; } }
}
// the lines under the words: at sea, or in a storm, four of them are the sea's own, in the place of the moon and the mist
#define UI_LINES (UI_SLIDERS - 4)
static int ui_slot(const Ui *u, int line) {
    const bool sea = u->now[UI_SEA] >= 0 || u->now[UI_WIND] == 3 || u->stormy; return !sea ? line : line == UI_S_MOON ? UI_S_SWELL : line == UI_S_MIST ? UI_S_CHOP : line == UI_S_HEIGHT ? UI_S_FOAM : line == UI_S_TORN ? UI_S_SPRAY : line;
}
static float ui_sea(const r_water *w, int s) { return 100.0f * (s == UI_S_SWELL ? w->swell : s == UI_S_CHOP ? w->chop : s == UI_S_FOAM ? w->foam : w->spray); }
static float ui_value(const Ui *u, const R *r, int s) { const r_weather *w = r_get_weather(r); return s >= UI_S_SWELL ? ui_sea(r_get_water(r), s) : s == UI_S_SPEED ? u->pace * 100.0f : s == UI_S_COLOUR ? u->colour * 100.0f : s == UI_S_DATE ? dy.date : s == UI_S_HOUR ? dy.hour : s == UI_S_MOON ? r_get_night(r)->day : s == UI_S_MIST ? w->fog : s == UI_S_HEIGHT ? w->fog_top : s == UI_S_RANGE ? r_get_range(r) / 0.43f : s == UI_S_FOLIAGE ? 100.0f * r_get_foliage_far(r) : s == UI_S_LAMPS ? 100.0f * r_get_lamp_far(r) : s == UI_S_TREES ? 100.0f * r_get_tree_far(r) : s == UI_S_WAVES ? r_get_water(r)->waves : s == UI_S_HAZE ? w->haze : UI_SOUND(s) w->torn; }
static void ui_colour(R *r, float c) { r_grade g = *r_get_grade(r); g.saturation = R_GRADE0.saturation * (c < 1.0f ? c : 1.0f + 0.85f * (c - 1.0f)); g.split = R_GRADE0.split * fminf(c, 1.0f + 0.4f * (c - 1.0f)); r_set_grade(r, &g); }      // 0: grey; 1: as it is made; past it: stronger
static void ui_slide(Ui *u, R *r, int s, float v) {
    v = v < UIS[s].lo ? UIS[s].lo : v > UIS[s].hi ? UIS[s].hi : v; u->drawn = -1;
    if (s == UI_S_SPEED) { v = floorf(v + 0.5f); u->pace = (fabsf(v - 100.0f) < 3.0f ? 100.0f : fabsf(v - 125.0f) < 3.0f ? 125.0f : v) * 0.01f; return; }      // (it holds a little at 100: the middle)
    if (s == UI_S_HOUR) { dy.hour = fminf(v, 23.99f); dy.az_off = 0.0f; u->now[UI_TIME] = -1; return; }
    if (s == UI_S_DATE) { dy.date = floorf(v); u->now[UI_SEASON] = dy_season(v); return; }
#if GPU2_SOUND
    if (s == UI_S_SOUND) { snd_user = v; return; }
#endif
    if (s == UI_S_COLOUR) { v = floorf(v + 0.5f); u->colour = (fabsf(v - 100.0f) < 5.0f ? 100.0f : v) * 0.01f; ui_colour(r, u->colour); return; }      // (0: grey; 100, the middle: as it is made; past it: stronger)
    if (s == UI_S_WAVES) { r_water w = *r_get_water(r); w.waves = u->from.waves = u->to.waves = v; r_set_water(r, &w); u->waved = dy_waved = true; return; }      // (until the wind is set anew)
    if (s >= UI_S_SWELL) { v = floorf(v + 0.5f); if (fabsf(v - 100.0f) < 6.0f) v = 100.0f; r_water w = *r_get_water(r); *(s == UI_S_SWELL ? &w.swell : s == UI_S_CHOP ? &w.chop : s == UI_S_FOAM ? &w.foam : &w.spray) = v * 0.01f; r_set_water(r, &w); return; }
    if (s == UI_S_FOLIAGE || s == UI_S_TREES || s == UI_S_LAMPS) { v = floorf(v + 0.5f); if (fabsf(v - 100.0f) < 6.0f) v = 100.0f; if (s == UI_S_TREES) r_set_tree_far(r, v * 0.01f); else if (s == UI_S_LAMPS) r_set_lamp_far(r, v * 0.01f); else r_set_foliage_far(r, v * 0.01f); return; }      // (against what the planner gives them; it holds a little at 100)
    if (s == UI_S_RANGE) { v = floorf(v + 0.5f); r_set_range(r, (v < 106.0f ? 100.0f : v) * 0.43f); return; }      // (how far the full detail goes: 100 is 43 m)
    if (s == UI_S_MOON) { r_night n = *r_get_night(r); n.on = true; n.day = v; r_set_night(r, &n); return; }
    r_weather w = *r_get_weather(r); float *o[4] = { &w.fog, &w.fog_top, &w.torn, &w.haze }, *a[4] = { &u->from.w.fog, &u->from.w.fog_top, &u->from.w.torn, &u->from.w.haze }, *b[4] = { &u->to.w.fog, &u->to.w.fog_top, &u->to.w.torn, &u->to.w.haze };
    *o[s - UI_S_MIST] = *a[s - UI_S_MIST] = *b[s - UI_S_MIST] = v; u->cust = dy_misted = true; dy.w.fog = w.fog; dy.w.fog_top = w.fog_top; dy.w.torn = w.torn; dy.w.haze = w.haze;      // (until a word of the weather is chosen)
    r_set_weather(r, &w);
}
// what the words that are on stand for (the numbers of the readme's matrix)
static UiSky ui_want(const Ui *u, const R *r) {
    UiSky s = ui_sky(r);
    r_weather w = { 0 };
    const int se = u->now[UI_SEASON], we = u->now[UI_WEATHER], wi = u->now[UI_WIND];
    w.fog_top = 9.0f;
    if (se == 0) w.bloom = 1.0f;
    if (se == 2) w.autumn = 1.0f;
    if (se == 3) { w.autumn = 1.0f; w.bare = 1.0f; w.ice = 1.0f; }
    if (we == UI_RAIN) { w.rain = 1.0f; w.wet = 1.0f; }
    if (we == UI_HAIL) { w.rain = 0.45f; w.wet = 0.8f; w.hail = 1.0f; }
    if (u->stormy) { w.rain = 0.85f; w.wet = 1.0f; }
    if (we == UI_SNOW) { w.snow = 0.35f; w.lying = 1.0f; }
    if (we == UI_MIST) { w.fog = 0.8f; w.fog_top = 9.0f; w.torn = 0.9f; }      // (torn banks low on the water)
    if (we == UI_FOG) { w.fog = 0.45f; w.fog_top = 24.0f; }      // (thick, and higher than the eye)
    if (we == UI_LOW) { w.cling = 1.0f; w.wet = 0.25f; }
    if (we == UI_HAZE) { w.haze = 1.0f; w.wet = 0.15f; }
    if (we == UI_SAND) w.sand = 1.0f;      // (in the desert)
    if (we == UI_DEW) w.dew = 1.0f;
    if (we == UI_FROST) w.frost = 1.0f;
    if (we == UI_RAINBOW) { w.rainbow = 1.0f; w.rain = 0.10f; w.wet = 0.9f; }
    if (u->cust) { w.fog = s.w.fog; w.fog_top = s.w.fog_top; w.torn = s.w.torn; w.haze = s.w.haze; }
    if (dy.own || we < 0) { r_weather q = s.w; q.autumn = w.autumn; q.bare = w.bare; q.bloom = w.bloom; if (se == 3) { q.ice = 1.0f; } else q.ice = 0.0f; if (se != 3) q.lying = 0.0f; w = q; }      // (a weather that changes by itself goes on from where it is)
    s.w = w;
    static const float WIND[4] = { 0.1f, 0.6f, 1.4f, 2.4f }, WAVES[4] = { 0.18f, 0.70f, 1.1f, 1.6f }, CLOUDS[4] = { 0.30f, 0.38f, 0.55f, 0.80f };
    if (wi >= 0) { s.wind = WIND[wi]; s.waves = WAVES[wi]; s.clouds = CLOUDS[wi]; }
    if (we == UI_SAND) s.wind = fmaxf(s.wind, 1.9f);
    s.dark = we == UI_SPELLS ? 0.95f : R_CLOUDS0.shadow; if (we == UI_SPELLS) s.clouds = 0.64f; if (we == UI_LOW) s.clouds = fmaxf(s.clouds, 0.58f);      // (sunny spells: large clouds, and dark under them, so that the sun picks out a hill)
    if (wi == 3) s.waves = UI_WAVES; if (u->gale) { w.rain = fmaxf(w.rain, 0.85f); w.wet = 1.0f; s.w = w; }      // (a storm: the highest sea there is, and rain)
    if (u->waved) s.waves = r_get_water(r)->waves;
    if (u->stormy) s.clouds = 0.90f;
    if (we == UI_RAIN || we == UI_HAIL || we == UI_SNOW) s.clouds = fmaxf(s.clouds, 0.62f);
    return s;
}
static void ui_step(Ui *u, R *r, float dt) {            // the way there: about three seconds
    if (u->t >= 1.0f) return;
    u->t = fminf(u->t + dt / 3.0f, 1.0f); dy.begun = false;                // (the time that runs takes up what this leaves)
    const float k = u->t * u->t * (3.0f - 2.0f * u->t);
    r_weather w; r_veg v = *r_get_veg(r); r_water wa = *r_get_water(r); r_clouds c = *r_get_clouds(r);
    const float *a = (const float *)&u->from.w, *b = (const float *)&u->to.w; float *o = (float *)&w;      // (r_weather is all floats)
    for (size_t i = 0; i < sizeof w / sizeof(float); i++) o[i] = a[i] + (b[i] - a[i]) * k;
    v.wind_strength = u->from.wind + (u->to.wind - u->from.wind) * k; wa.waves = u->from.waves + (u->to.waves - u->from.waves) * k; c.coverage = u->from.clouds + (u->to.clouds - u->from.clouds) * k; c.shadow = u->from.dark + (u->to.dark - u->from.dark) * k;
    r_set_weather(r, &w); r_set_veg(r, &v); r_set_water(r, &wa); r_set_clouds(r, &c);
}
// where each word stands (columns and lines): a row that is longer than the window goes on in the next line, under its first word
static struct { uint8_t x[UI_ROWS][20], y[UI_ROWS][20], top[UI_ROWS]; bool any[UI_ROWS]; int cols, sliders, lines; } ui_at;
static void ui_layout(const Anchor *an, int nan_, int cols) {
    int line = 0; ui_at.cols = cols;
    for (int k = 0; k < UI_ROWS; k++) {
        int at = UI_LABEL; ui_at.top[k] = (uint8_t)line; ui_at.any[k] = false;
        for (int i = 0; UI[k].item[i]; i++) {
            if (!ui_has(k, i, an, nan_)) continue;
            const int n = (int)strlen(UI[k].item[i]); if (at > UI_LABEL && at + n + 2 > cols) { at = UI_LABEL; line++; }
            ui_at.x[k][i] = (uint8_t)at; ui_at.y[k][i] = (uint8_t)line; ui_at.any[k] = true; at += n + UI_GAP;
        }
        if (ui_at.any[k]) line++;
    }
    ui_at.sliders = line; ui_at.lines = line + UI_LINES;
}
static bool ui_find(const Ui *u, const Anchor *an, int nan_, float x, float y, int *row, int *item) {      // the link under a point
    const float c = 8.0f * (float)u->scale, px = (x - c) / c, py = (y - c) / (c * 1.75f);
    const int line = (int)floorf(py); if (line < 0 || px < 0.0f) return false;
    for (int k = 0; k < UI_ROWS; k++) for (int i = 0; UI[k].item[i]; i++) {
        if (ui_at.y[k][i] != line || !ui_has(k, i, an, nan_)) continue;
        const float at = (float)ui_at.x[k][i], n = (float)strlen(UI[k].item[i]);
        if (px >= at - 0.5f && px < at + n + 0.5f) { *row = k; *item = i; return true; }
    }
    return false;
}
// a click: true if it was on a link (and then not one that captures the mouse)
static void ui_move(Ui *u, int i) {      // which camera: 0 fly, 1 walk, 2 steady walk, 3 tour, 4 speedrun
    u->now[UI_MOVE] = i; u->walk = i == 1 || i == 2; u->tour = i >= 3; u->run = i == 4; if (i < 3) u->steady = i == 2;
    u->drawn = -1;
}
static bool ui_do(Ui *u, R *r, const Anchor *an, int nan_, int ro, int i, vec3 *pos, float *yaw, float *pitch, float *sun_az);
static bool ui_click(Ui *u, R *r, const Anchor *an, int nan_, vec3 *pos, float *yaw, float *pitch, float *sun_az) {
    int ro, i;
    if (u->off || u->alpha < 0.2f) return false;
    { const float c = 8.0f * (float)u->scale, px = (u->x - c) / c, py = (u->y - c) / (c * 1.75f); const int l_ = (int)floorf(py) - ui_at.sliders, s = l_ >= 0 && l_ < UI_LINES ? ui_slot(u, l_) : -1;
      if (s >= 0 && px >= UI_AT - 1.0f && px <= UI_AT + UI_TRACK + 1.0f) { u->drag = s; ui_slide(u, r, s, UIS[s].lo + (UIS[s].hi - UIS[s].lo) * (px - UI_AT) / UI_TRACK); return true; } }
    return ui_find(u, an, nan_, u->x, u->y, &ro, &i) && ui_do(u, r, an, nan_, ro, i, pos, yaw, pitch, sun_az);
}
// the next place in the order of the words (by: 1), or the one before (-1): from the one where the camera was put last. Its name
static const char *ui_hop(Ui *u, R *r, const Anchor *an, int nan_, int by, vec3 *pos, float *yaw, float *pitch, float *sun_az) {
    static int last = -1; int at[256][2], n = 0, cur = -1; for (int k = 0; k < UI_ROWS; k++) if (ui_goes(k)) for (int i = 0; UI[k].item[i] && n < 256; i++) if (ui_has(k, i, an, nan_)) { if (u->now[k] == i) cur = n; at[n][0] = k; at[n++][1] = i; }
    if (!n) return NULL; if (cur < 0) cur = last; last = cur < 0 ? (by > 0 ? 0 : n - 1) : (cur + by + n) % n;
    ui_do(u, r, an, nan_, at[last][0], at[last][1], pos, yaw, pitch, sun_az); return UI[at[last][0]].item[at[last][1]];
}
// what a click on a word does
static bool ui_do(Ui *u, R *r, const Anchor *an, int nan_, int ro, int i, vec3 *pos, float *yaw, float *pitch, float *sun_az) {
    u->now[ro] = i; u->drawn = -1;
    if (ro == UI_WEATHER) u->cust = dy_misted = false;
    if (ro == UI_WEATHER || ro == UI_WIND) u->stormy = false;
    if (ro == UI_WIND) { u->waved = dy_waved = false; const int we = u->now[UI_WEATHER]; const bool g = i == 3 && we != UI_SNOW && we != UI_FROST; if (u->gale && !g && we < 0) { r_weather w0 = *r_get_weather(r); w0.rain = 0.0f; r_set_weather(r, &w0); } u->gale = g; } if (ro == UI_WEATHER) u->gale = false;
    if (ro == UI_WEATHER && i == UI_RAINBOW) { float az, el; dy_sun(dy.hour, dy.date, &az, &el); if (el > 28.0f || el < 6.0f) { dy.hour = dy_hour_of(dy.date, 16.0f, true); dy.az_off = 0.0f; u->now[UI_TIME] = -1; } }      // (a high sun has its bow under the horizon)
    if (ro == UI_SEASON) {                                  // the light stays as it is, a sunset a sunset: it is the hour that follows, the one when the sun of this season stands that high (or comes nearest to it)
        float d[3]; r_get_sun(r, d); const float y = -d[1] / fmaxf(sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), 1e-6f);
        dy.date = DY_MID[i]; dy_from_sun(*sun_az, asinf(fmaxf(fminf(y, 1.0f), -1.0f)) * 57.2957795f, d[0] > 0.0f);      // (the sun is in the west after noon)
    }
    if (ro == UI_SEASON || ro == UI_WEATHER || ro == UI_WIND) { if (ro == UI_WEATHER) dy.own = i == UI_CHANGING; else if (ro == UI_WIND) { dy.own = false; if (u->now[UI_WEATHER] == UI_CHANGING) u->now[UI_WEATHER] = -1; } if (dy.own) u->now[UI_WIND] = -1; u->from = ui_sky(r); u->to = ui_want(u, r); u->t = 0.0f; }
    else if (ro == UI_TIME) {
        static const float SUN[4][2] = { { 80.0f, 12.0f }, { 60.0f, 40.0f }, { 298.0f, 5.0f }, { 298.0f, -22.0f } };
        r_night n = *r_get_night(r); n.on = true; n.moon_light = 3.0f; r_set_night(r, &n);
        *sun_az = SUN[i][0]; r_set_sun(r, SUN[i][0], SUN[i][1]); dy_from_sun(SUN[i][0], SUN[i][1], i > 1);
    } else if (ui_goes(ro)) {
        for (int k = 0; k < UI_ROWS; k++) if (ui_goes(k) && k != ro) u->now[k] = -1;
        for (int k = 0; k < nan_; k++) if (!strcmp(an[k].name, UI[ro].item[i])) { *pos = an[k].pos; *yaw = an[k].yaw; *pitch = an[k].pitch; break; }
        if (u->stormy && !(ro == UI_SEA && i == 1)) { u->stormy = false; u->now[UI_WEATHER] = u->kept[0]; u->now[UI_WIND] = u->kept[1]; dy.own = u->kept_own; r_weather w0 = *r_get_weather(r); w0.rain = 0.0f; r_set_weather(r, &w0); if (u->now[UI_WIND] < 0 && !dy.own) u->now[UI_WIND] = 1; u->from = ui_sky(r); u->to = ui_want(u, r); u->t = 0.0f; }      // (away from the storm: the weather there was before)
        u->at = *pos; if (ro == UI_SEA && i == 1 && !u->stormy) { u->kept[0] = u->now[UI_WEATHER]; u->kept[1] = u->now[UI_WIND]; u->kept_own = dy.own; u->stormy = true; u->waved = dy_waved = false; u->now[UI_WEATHER] = UI_RAIN; dy.own = false; u->now[UI_WIND] = 3; u->from = ui_sky(r); u->to = ui_want(u, r); u->t = 0.0f; }      // (a storm needs its wind, and its rain)
    } else if (ro == UI_MOVE) { ui_move(u, i); } else if (ro == UI_WOODS) r_set_leaf_map(r, i == 1); else if (ro == UI_AA) r_set_aa(r, i); else if (ro == UI_DITHER) r_set_dither(r, i == 1); else if (ro == UI_CAUSTICS) r_set_caustics(r, i == 1);
    else if (ro == UI_SYNC) u->now[ro] = r_set_vsync(r, i);
    else if (ro == UI_VIEW) u->now[ro] = r_set_view(r, i);
    else r_set_quality(r, SDL_atoi(UI[ro].item[i]));       // ("auto" is 0)
    return true;
}
static void ui_text(SDL_Renderer *q, float o, float x, float y, const char *t, int g, int b) {      // o: the rim's width
    SDL_SetRenderDrawColor(q, 0, 0, 0, 255);            // (a dark rim: it has to be read on snow too)
    for (int k = 0; k < 4; k++) SDL_RenderDebugText(q, x + (k == 0 ? -o : k == 1 ? o : 0.0f), y + (k == 2 ? -o : k == 3 ? o : 0.0f), t);
    SDL_SetRenderDrawColor(q, (Uint8)g, (Uint8)g, (Uint8)b, 255);
    SDL_RenderDebugText(q, x, y, t);
}
// a few words about the picture that was just taken (Enter, Shift+Enter): typed in the window, kept in the file beside the camera's place (a chunk iTXt, keyword Comment; tools/shotinfo.py shows it)
static struct { bool on, grab, go; char path[96], t[600]; int drawn; Uint64 due; char job[96], text[600]; SDL_Surface *s; SDL_Renderer *sr; int w, h; } note_;
static bool note_put(const char *path, const char *text) {      // false: the picture is not there yet
    size_t n = 0; uint8_t *d = (uint8_t *)SDL_LoadFile(path, &n); if (!d) return false; static const uint8_t END[8] = { 0, 0, 0, 0, 'I', 'E', 'N', 'D' };
    if (n < 45 || memcmp(d + n - 12, END, 8)) { SDL_free(d); return false; }
    const size_t tl = strlen(text), body = 12 + tl; uint8_t *o = (uint8_t *)malloc(n + 12 + body), *c = o + n - 12; bool ok = false;      // (after the keyword: a 0, not packed, no language, no other keyword)
    if (o) { memcpy(o, d, n - 12); for (int i = 0; i < 4; i++) c[i] = (uint8_t)(body >> (24 - 8 * i)); memcpy(c + 4, "iTXtComment\0\0\0\0\0", 16); memcpy(c + 20, text, tl); const Uint32 k = SDL_crc32(0, c + 4, 4 + body); for (int i = 0; i < 4; i++) c[8 + body + (size_t)i] = (uint8_t)(k >> (24 - 8 * i)); memcpy(c + 12 + body, d + n - 12, 12);
        ok = SDL_SaveFile(path, o, n + 12 + body); free(o); }
    SDL_free(d); if (!ok) SDL_Log("gpu2: no comment in %s: %s", path, SDL_GetError()); return true;
}
static void note_begin(SDL_Window *win, const char *path, bool grab) { snprintf(note_.path, sizeof note_.path, "%s", path); note_.t[0] = 0; note_.on = true; note_.go = false; note_.grab = grab; note_.drawn = -1; if (grab) SDL_SetWindowRelativeMouseMode(win, false); SDL_StartTextInput(win); }
static void go_ended(bool keep); static void look_yp(vec3 from, vec3 to, float *yaw, float *pitch);
static void note_end(SDL_Window *win, bool keep) {
    note_.on = false; SDL_StopTextInput(win); if (note_.grab) SDL_SetWindowRelativeMouseMode(win, true);
    if (note_.go) { go_ended(keep); return; }
    if (keep && note_.t[0]) { snprintf(note_.job, sizeof note_.job, "%s", note_.path); snprintf(note_.text, sizeof note_.text, "%s", note_.t); note_.due = SDL_GetTicks() + 20000; }
}
// where to: the same line of text asks for a place (the key G). Every word in the window that is a place, every other place that has a name, and everything that is built or lies about: what fits best what was typed comes first
#define GO_HITS 6
typedef struct GoHit { char name[40]; int score, row, item, an, thing; } GoHit;      // (one of: a word's row and item, an anchor, a kind of thing; -1: not)
static struct { GoHit hit[GO_HITS]; int n, sel; bool fire; Uint64 at; char was[600]; } go_;
static int go_score(const char *name, const char *q) {
    char a[48], b[48]; int n = 0, m = 0; for (const char *p = name; *p && n < 47; p++) if (isalnum((unsigned char)*p)) a[n++] = (char)tolower((unsigned char)*p); a[n] = 0; for (const char *p = q; *p && m < 47; p++) if (isalnum((unsigned char)*p)) b[m++] = (char)tolower((unsigned char)*p); b[m] = 0;
    if (!m || !n) return 0; if (!strcmp(a, b)) return 100; const int more = n > m ? SDL_min(n - m, 12) : 0; if (!strncmp(a, b, (size_t)m)) return 86 - more; if (strstr(a, b)) return 66 - more; if (m > 3 && n > 2 && strstr(b, a)) return 34;
    int k = 0; for (int i = 0; i < n && k < m; i++) if (a[i] == b[k]) k++; int best = k == m && m > 2 ? 30 - more : 0;
    if (m > 3) { int d[49]; for (int i = 0; i <= n; i++) d[i] = 0; int least = 99; for (int j = 1; j <= m; j++) { int prev = d[0]; d[0] = j; for (int i = 1; i <= n; i++) { const int t = d[i], c = SDL_min(SDL_min(d[i] + 1, d[i - 1] + 1), prev + (a[i - 1] != b[j - 1])); prev = t; d[i] = c; } } for (int i = 0; i <= n; i++) least = SDL_min(least, d[i]); if (least <= (m > 5 ? 2 : 1)) best = SDL_max(best, 48 - 8 * least - more); }      // (a slip of the finger or two)
    return best;
}
static void go_put(GoHit h) {
    if (h.score <= 0) return; for (int i = 0; i < go_.n; i++) if (!strcmp(go_.hit[i].name, h.name)) { if (h.score > go_.hit[i].score) go_.hit[i] = h; return; }
    int i = go_.n < GO_HITS ? go_.n++ : GO_HITS - 1; if (i == GO_HITS - 1 && go_.n == GO_HITS && go_.hit[i].name[0] && go_.hit[i].score >= h.score) return; go_.hit[i] = h; for (; i > 0 && go_.hit[i].score > go_.hit[i - 1].score; i--) { const GoHit t = go_.hit[i]; go_.hit[i] = go_.hit[i - 1]; go_.hit[i - 1] = t; }
}
static void go_find(const Anchor *an, int nan_, const char *q) {
    static const char *const LIKE[][2] = { { "ocean", "opensea" }, { "sea", "opensea" }, { "wood", "forest" }, { "waterfall", "falls" }, { "cascade", "falls" }, { "river", "stream" }, { "brook", "stream" }, { "mountain", "alp" }, { "namib", "desert" }, { "sand sea", "desert" }, { "deadvlei", "pan" }, { "palms", "oasis" }, { "wadi rum", "redrock" }, { "town", "village" }, { "house", "cottage" }, { "port", "harbour" }, { "harbor", "harbour" }, { "cornell", "box" }, { "garden", "herbs" }, { "pub", "tavern" }, { "inn", "tavern" }, { "coast", "beach" }, { "moor", "heath" }, { "glider", "windmill" }, { "ice", "glacier" }, { "marsh", "swamp" }, { "bog", "swamp" }, { "roman", "aqueduct" }, { "columns", "basalt" }, { "viaduct", "aqueduct" }, { "arches", "aqueduct" }, { "rooks", "ploughed" }, { "birds", "ploughed" }, { "plough", "ploughed" } };
    memset(go_.hit, 0, sizeof go_.hit); go_.n = go_.sel = 0;
    #define GO_SCORE(NAME, OUT) { OUT = go_score(NAME, q); for (int a_ = 0; a_ < (int)(sizeof LIKE / sizeof LIKE[0]); a_++) if (!strcmp(LIKE[a_][1], NAME)) { const int s_ = go_score(LIKE[a_][0], q) - 6; if (s_ > OUT) OUT = s_; } }
    for (int k = 0; k < UI_ROWS; k++) if (ui_goes(k)) for (int i = 0, first = 1; UI[k].item[i]; i++) if (ui_has(k, i, an, nan_)) { GoHit h = { .row = k, .item = i, .an = -1, .thing = -1 }; GO_SCORE(UI[k].item[i], h.score) if (h.score) h.score += 2; if (first) { const int s = go_score(UI[k].name, q) - 30; if (s > h.score) h.score = s; first = 0; } snprintf(h.name, sizeof h.name, "%s", UI[k].item[i]); go_put(h); }
    for (int i = 0; i < nan_; i++) { GoHit h = { .row = -1, .item = -1, .an = i, .thing = -1 }; GO_SCORE(an[i].name, h.score) snprintf(h.name, sizeof h.name, "%s", an[i].name); bool word = false; for (int k = 0; k < go_.n; k++) word |= !strcmp(go_.hit[k].name, h.name); if (!word) go_put(h); }
    bool seen[WT_NAMES] = { false }; for (int i = 0; i < wy_nthing; i++) { const int w = wy_thing[i].name; if (seen[w]) continue; seen[w] = true; GoHit h = { .row = -1, .item = -1, .an = -1, .thing = w }; snprintf(h.name, sizeof h.name, "%s", WT_NAME[w]); const size_t n = strlen(h.name); if (n > 2 && h.name[n - 2] == ' ') h.name[n - 2] = 0; GO_SCORE(h.name, h.score) h.score -= 4; go_put(h); }
}
// a place to stand and look at a thing from: the nearest of that kind; round it, where the ground is as high as at its foot, dry and free, with the sun on the side that is seen
static bool go_stand(const R *r, int name, const vec3 *from, vec3 *pos, float *yaw, float *pitch) {
    const Flora *f = r->flora; const WyThing *t = NULL; float near_ = 1e18f; char a[40]; snprintf(a, sizeof a, "%s", WT_NAME[name]); size_t n = strlen(a); if (n > 2 && a[n - 2] == ' ') n -= 2;
    for (int i = 0; i < wy_nthing; i++) { const WyThing *q = &wy_thing[i]; if (strncmp(WT_NAME[q->name], a, n) || (WT_NAME[q->name][n] && WT_NAME[q->name][n] != ' ')) continue; const float dx = q->x - from->x, dz = q->z - from->z, d = dx * dx + dz * dz; if (d > 36.0f && d < near_) { near_ = d; t = q; } }      // (not the one that one stands at already: the next)
    const int id = t && f ? f->thing[t->name] : -1; if (id < 0) return false; const float R_ = f->p[id].radius * t->scale, hi = f->p[id].height * t->scale, lo = f->low[id] * t->scale, wl = r->water.on ? r->water.level : -1e9f; float sun[3], best = -1e9f; r_get_sun(r, sun);
    for (int i = 0; i < 72; i++) {
        const float an = 0.2618f * (float)(i % 24), d = R_ * (1.15f + 0.25f * (float)(i / 24)) + 2.5f + 0.5f * hi, x = t->x + d * cosf(an), z = t->z + d * sinf(an), h = geo_terrain_height(x, z), foot = t->y - lo; if (h < wl + 0.1f && foot > wl - 0.2f) continue;
        float v = -fabsf(h - foot) * 0.5f - 0.6f * (float)(i / 24) - 0.4f * (cosf(an) * sun[0] + sinf(an) * sun[2]); for (int k = 1; k < 8; k++) { const float u = (float)k / 8.0f, gx = x + (t->x - x) * u, gz = z + (t->z - z) * u; if (geo_terrain_height(gx, gz) > h + 1.4f + (foot + 0.5f * (hi + lo) - h - 1.4f) * u) v -= 1.0f; } if (geo_work_dist(x, z) < 1.0f) v -= 3.0f; if (fl_wood(x, z) > 0.55f) v -= 1.0f;
        if (v > best) { best = v; *pos = v3(x, fmaxf(h, wl) + 1.7f, z); }
    }
    if (best < -1e8f) return false; look_yp(*pos, v3(t->x, t->y + 0.5f * (hi - lo) * 0.9f, t->z), yaw, pitch); return true;
}
static void go_ended(bool keep) { go_.fire = keep && go_.n > 0; }
static void go_begin(SDL_Window *win, bool grab) { note_begin(win, "", grab); note_.go = true; go_.n = go_.sel = 0; go_.fire = false; go_.was[0] = 1; go_.at = SDL_GetTicks(); }
static void note_add(const char *t) { const size_t a = strlen(note_.t), n = strlen(t); if (a + n < sizeof note_.t) { memcpy(note_.t + a, t, n + 1); for (char *p = note_.t + a; *p; p++) if (*p == '\r' || *p == '\n' || *p == '\t') *p = ' '; note_.drawn = -1; } }
static bool note_event(SDL_Window *win, const SDL_Event *e) {      // true: it was for the comment
    if (!note_.on) return false;
    if (e->type == SDL_EVENT_TEXT_INPUT) { if (note_.go && !note_.t[0] && SDL_GetTicks() - go_.at < 150 && (e->text.text[0] | 32) == 'g') return true;      /* (the key that asked) */ note_add(e->text.text); return true; }
    if (e->type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode k = e->key.key; if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !e->key.repeat) note_end(win, true); else if (k == SDLK_ESCAPE) note_end(win, false);
        else if (note_.go && (k == SDLK_TAB || k == SDLK_DOWN || k == SDLK_UP)) { if (go_.n) go_.sel = (go_.sel + (k == SDLK_UP || (e->key.mod & SDL_KMOD_SHIFT) ? go_.n - 1 : 1)) % go_.n; note_.drawn = -1; }
        else if (k == SDLK_BACKSPACE) { size_t n = strlen(note_.t); while (n && ((uint8_t)note_.t[n - 1] & 0xC0) == 0x80) n--; if (n) n--; note_.t[n] = 0; note_.drawn = -1; }
        else if (k == SDLK_V && (e->key.mod & SDL_KMOD_CTRL)) { char *c = SDL_GetClipboardText(); if (c) note_add(c); SDL_free(c); }
        return true;
    }
    return e->type == SDL_EVENT_KEY_UP || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN || e->type == SDL_EVENT_MOUSE_WHEEL || e->type == SDL_EVENT_MOUSE_MOTION;
}
static bool note_frame(R *r, SDL_Window *win, const Anchor *an, int nan_) {      // once a frame: writes what waits for its picture; true: it is being typed, and drawn in place of the words
    if (note_.job[0] && (note_put(note_.job, note_.text) || SDL_GetTicks() > note_.due)) note_.job[0] = 0;
    if (!note_.on) return false;
    int W = 0, H = 0; SDL_GetWindowSizeInPixels(win, &W, &H); int sc = (int)((float)H / 450.0f + 0.5f); if (sc < 1) sc = 1; const int cols = SDL_max(W / (8 * sc), 24), wide = cols - 4;
    if (note_.go && strcmp(go_.was, note_.t)) { snprintf(go_.was, sizeof go_.was, "%s", note_.t); go_find(an, nan_, note_.t); note_.drawn = -1; }
    const char *head = note_.go ? "go where? Enter: go, Tab: the next one, Esc: stay" : "what is it about? Enter: keep, Esc: the picture alone"; char line[128]; int rows = 1; { int k = 0; for (const char *p = note_.t; *p; p++) if (((uint8_t)*p & 0xC0) != 0x80) k++; rows = k / wide + 1; }
    const int blink = (int)(SDL_GetTicks() / 500 & 1), w = cols * 8 * sc, h = (14 * (rows + 1 + (note_.go ? 1 : 0)) + 12) * sc; const uint8_t *px = NULL;
    if (note_.w != w || note_.h != h) { if (note_.sr) SDL_DestroyRenderer(note_.sr); if (note_.s) SDL_DestroySurface(note_.s); note_.s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32); note_.sr = note_.s ? SDL_CreateSoftwareRenderer(note_.s) : NULL; note_.w = w; note_.h = h; note_.drawn = -1; }
    if (note_.sr && note_.drawn != blink) {
        SDL_SetRenderDrawBlendMode(note_.sr, SDL_BLENDMODE_NONE); SDL_SetRenderDrawColor(note_.sr, 12, 12, 16, 190); SDL_RenderClear(note_.sr); SDL_SetRenderScale(note_.sr, (float)sc, (float)sc); const float rim = sc > 1 ? 0.5f : 1.0f;
        ui_text(note_.sr, rim, 8.0f, 8.0f, head, 175, 185); const char *p = note_.t;
        for (int y = 0; y < rows; y++) { int n = 0, b = 0; while (*p && n < wide && b < (int)sizeof line - 6) { do line[b++] = *p++; while (((uint8_t)*p & 0xC0) == 0x80); n++; } if (y == rows - 1 && blink) line[b++] = '_'; line[b] = 0; if (b) ui_text(note_.sr, rim, 8.0f, 8.0f + 14.0f * (float)(y + 1), line, 255, 110); }
        if (note_.go) { float x = 8.0f; for (int i = 0; i < go_.n && x + 8.0f * (float)strlen(go_.hit[i].name) < (float)(cols * 8 - 8); i++) { ui_text(note_.sr, rim, x, 8.0f + 14.0f * (float)(rows + 1), go_.hit[i].name, i == go_.sel ? 255 : 160, i == go_.sel ? 110 : 170); x += 8.0f * (float)(strlen(go_.hit[i].name) + 2); } if (!go_.n && note_.t[0]) ui_text(note_.sr, rim, x, 8.0f + 14.0f * (float)(rows + 1), "nothing of that name", 160, 170); }
        SDL_FlushRenderer(note_.sr); SDL_RenderPresent(note_.sr); px = (const uint8_t *)note_.s->pixels; note_.drawn = blink;
    }
    r_set_overlay(r, px, w, h, 0.0f, (float)(H - h), 1.0f); return true;
}
// what a key does just here: a line at the foot of the window while there is something to say, under the words when they are shown
static const char *hint_;                               // (demo.c sets it each frame; NULL: nothing)
static bool hint_frame(R *r, SDL_Window *win) {
    static SDL_Surface *s; static SDL_Renderer *sr; static char was[96]; static int ws; if (!hint_) return false;
    int W = 0, H = 0; SDL_GetWindowSizeInPixels(win, &W, &H); int sc = (int)((float)H / 400.0f + 0.5f); if (sc < 1) sc = 1; const int w = ((int)strlen(hint_) * 8 + 16) * sc, h = 20 * sc;
    if (ws != sc || strcmp(was, hint_)) { if (sr) SDL_DestroyRenderer(sr); if (s) SDL_DestroySurface(s); ws = sc; snprintf(was, sizeof was, "%s", hint_); s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32); sr = s ? SDL_CreateSoftwareRenderer(s) : NULL;
        if (sr) { SDL_SetRenderDrawBlendMode(sr, SDL_BLENDMODE_NONE); SDL_SetRenderDrawColor(sr, 12, 12, 16, 150); SDL_RenderClear(sr); SDL_SetRenderScale(sr, (float)sc, (float)sc); ui_text(sr, sc > 1 ? 0.5f : 1.0f, 8.0f, 6.0f, hint_, 255, 110); SDL_FlushRenderer(sr); SDL_RenderPresent(sr); }
        if (s && sr) r_set_overlay(r, (const uint8_t *)s->pixels, w, h, 0.5f * (float)(W - w), (float)(H - h - 10 * sc), 1.0f); }
    else r_set_overlay(r, s ? (const uint8_t *)s->pixels : NULL, w, h, 0.5f * (float)(W - w), (float)(H - h - 10 * sc), 1.0f);
    return true;
}
// once a frame. free_: the mouse is free and nothing else (a ticket, the tour, the screenshots) holds the camera
static void ui_frame(Ui *u, R *r, SDL_Window *win, const Anchor *an, int nan_, bool free_, vec3 pos, float dt) {
    { const int q = r_get_stats(r)->quality; int k = -1; for (int i = 0; UI[UI_QUALITY].item[i]; i++) if (SDL_atoi(UI[UI_QUALITY].item[i]) == q) k = i;      // (keys change these too)
      if (k != u->now[UI_QUALITY]) { u->now[UI_QUALITY] = k; u->drawn = -1; } }
    if (u->now[UI_AA] != r_get_aa(r)) { u->now[UI_AA] = r_get_aa(r); u->drawn = -1; }
    if (u->now[UI_CAUSTICS] != (int)r_get_caustics(r)) { u->now[UI_CAUSTICS] = (int)r_get_caustics(r); u->drawn = -1; }
    if (u->now[UI_DITHER] != (int)r_get_dither(r)) { u->now[UI_DITHER] = (int)r_get_dither(r); u->drawn = -1; }
    if (u->now[UI_WOODS] != (int)r_get_leaf_map(r)) { u->now[UI_WOODS] = (int)r_get_leaf_map(r); u->drawn = -1; }
    if ((u->now[UI_PLACE] >= 0 || u->now[UI_WATER] >= 0 || u->now[UI_SEA] >= 0 || u->now[UI_FIRE] >= 0 || u->now[UI_PEOPLE] >= 0 || u->now[UI_RUINS] >= 0 || u->now[UI_CASTLES] >= 0 || u->now[UI_WILD] >= 0 || u->now[UI_BUILT] >= 0 || u->now[UI_WORK] >= 0) && v3_len(v3_sub(pos, u->at)) > 5.0f) { u->now[UI_PLACE] = u->now[UI_WATER] = u->now[UI_SEA] = u->now[UI_FIRE] = u->now[UI_PEOPLE] = u->now[UI_RUINS] = u->now[UI_CASTLES] = u->now[UI_WILD] = u->now[UI_BUILT] = u->now[UI_WORK] = -1; u->drawn = -1; }
    { static bool asked; if (!asked) { asked = true; for (int i = 0; i < 3; i++) ui_sync[i] = r_can_vsync(r, i); } }
    int W = 0, H = 0;
    SDL_GetWindowSizeInPixels(win, &W, &H);
    int sc = (int)((float)H / 450.0f + 0.5f); if (sc < 1) sc = 1;
    static int had_n = -1, had_w, had_h;
    if (nan_ != had_n || W != had_w || H != had_h || u->drawn < 0) {      // (the largest letters with which all of it fits into the window)
        had_n = nan_; had_w = W; had_h = H; const int was = ui_at.cols, lines = ui_at.lines, old = u->scale;
        for (;; sc--) { const int c = W / (8 * sc); ui_layout(an, nan_, c > 120 ? 120 : c < 32 ? 32 : c); if (sc == 1 || (c >= 60 && (ui_at.lines * 14 + 8) * sc <= H)) break; }
        if (sc != old || was != ui_at.cols || lines != ui_at.lines) { u->scale = sc; u->drawn = -1; ui_free(u); }
    }
    sc = u->scale;
    int ro = -1, it = -1;
    if (free_ && !u->off && u->alpha > 0.2f) (void)(ui_find(u, an, nan_, u->x, u->y, &ro, &it) || (ro = -1));
    const bool show = free_ && !u->off;
    u->alpha += ((show ? 1.0f : 0.0f) - u->alpha) * fminf(dt * (show ? 12.0f : 4.0f), 1.0f);
    if (!show && u->alpha < 0.02f) u->alpha = 0.0f;
    if (u->alpha <= 0.0f || (hint_ && !show)) { if (hint_frame(r, win)) { u->drawn = -1; return; } r_set_overlay(r, NULL, 0, 0, 0.0f, 0.0f, 0.0f); return; }
    { static float was[UI_SLIDERS]; for (int s = 0; s < UI_SLIDERS; s++) { float v = ui_value(u, r, s); if (fabsf(v - was[s]) > (UIS[s].hi - UIS[s].lo) * 0.002f) { was[s] = v; u->drawn = -1; } } }
    if (ro != u->hot_r || it != u->hot_i) {
        if ((ro >= 0) != (u->hot_r >= 0)) { static SDL_Cursor *cur[2]; int k = ro >= 0; if (!cur[k]) cur[k] = SDL_CreateSystemCursor(k ? SDL_SYSTEM_CURSOR_POINTER : SDL_SYSTEM_CURSOR_DEFAULT); if (cur[k]) SDL_SetCursor(cur[k]); }
        u->hot_r = ro; u->hot_i = it; u->drawn = -1;
    }
    const int w = ui_at.cols * 8 * sc, h = (ui_at.lines * 14 + 8) * sc;
    const uint8_t *px = NULL;
    if (u->drawn < 0) {
        if (!u->s) { u->s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32); u->sr = u->s ? SDL_CreateSoftwareRenderer(u->s) : NULL; }
        if (!u->sr) { u->off = true; SDL_Log("gpu2: no links in the window: %s", SDL_GetError()); return; }
        SDL_SetRenderDrawColor(u->sr, 0, 0, 0, 0); SDL_RenderClear(u->sr);
        SDL_SetRenderScale(u->sr, (float)sc, (float)sc);
        const float rim = sc > 1 ? 0.5f : 1.0f;
        for (int y = 0; y < UI_ROWS; y++) {
            if (!ui_at.any[y]) continue;                    // (a world with none of them)
            ui_text(u->sr, rim, 8.0f, 8.0f + 14.0f * (float)ui_at.top[y], UI[y].name, 175, 185);
            for (int i = 0; UI[y].item[i]; i++) {
                if (!ui_has(y, i, an, nan_)) continue;
                const bool on = u->now[y] == i, hot = y == u->hot_r && i == u->hot_i; const float n = 8.0f * (float)strlen(UI[y].item[i]), x = 8.0f + 8.0f * (float)ui_at.x[y][i], ty = 8.0f + 14.0f * (float)ui_at.y[y][i];
                ui_text(u->sr, rim, x, ty, UI[y].item[i], on || hot ? 255 : 205, on ? 110 : 255);
                if (hot) { SDL_FRect f = { x, ty + 9.0f, n - 1.0f, 1.0f }; SDL_RenderFillRect(u->sr, &f); }
            }
        }
        for (int l = 0; l < UI_LINES; l++) {
            const int s = ui_slot(u, l); const float x = 8.0f + 8.0f * UI_AT, y = 8.0f + 14.0f * (float)(ui_at.sliders + l), v = ui_value(u, r, s), k = fminf(fmaxf((v - UIS[s].lo) / (UIS[s].hi - UIS[s].lo), 0.0f), 1.0f), wd = 8.0f * UI_TRACK;
            char t[24];
            ui_text(u->sr, rim, 8.0f, y, UIS[s].name, 175, 185);
            static const char *const MON[12] = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" }; static const int MD[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
            if (s == UI_S_SPEED || s == UI_S_COLOUR || s == UI_S_FOLIAGE || s == UI_S_TREES || s == UI_S_LAMPS || s == UI_S_RANGE || s >= UI_S_SWELL) snprintf(t, sizeof t, "%.0f%%", (double)v);
            else if (s == UI_S_DATE) { int d = (int)v, m = 0; while (m < 11 && d >= MD[m]) d -= MD[m++]; snprintf(t, sizeof t, "%d %s", d + 1, MON[m]); }
            else if (s == UI_S_HOUR) snprintf(t, sizeof t, "%02d:%02d", (int)v % 24, (int)(v * 60.0f) % 60);
            else if (s == UI_S_MOON) snprintf(t, sizeof t, "%s", v < 1.5f || v > 28.0f ? "new" : v < 5.9f ? "waxing" : v < 8.9f ? "half" : v < 13.3f ? "waxing" : v < 16.3f ? "full" : v < 20.6f ? "waning" : v < 23.6f ? "half" : "waning");
            else snprintf(t, sizeof t, s == UI_S_HEIGHT ? "%.0f m" : s == UI_S_WAVES ? "%.1f" : "%.2f", (double)v);
            SDL_FRect a = { x - rim, y + 3.0f - rim, wd + 2.0f * rim, 1.0f + 2.0f * rim }, b = { x, y + 3.0f, wd, 1.0f }, kn = { x + wd * k - 2.0f - rim, y - rim, 4.0f + 2.0f * rim, 7.0f + 2.0f * rim }, kk = { x + wd * k - 2.0f, y, 4.0f, 7.0f };
            SDL_SetRenderDrawColor(u->sr, 0, 0, 0, 255); SDL_RenderFillRect(u->sr, &a); SDL_RenderFillRect(u->sr, &kn);
            SDL_SetRenderDrawColor(u->sr, 205, 205, 255, 255); SDL_RenderFillRect(u->sr, &b);
            SDL_SetRenderDrawColor(u->sr, 255, 255, 110, 255); SDL_RenderFillRect(u->sr, &kk);
            ui_text(u->sr, rim, x + wd + 10.0f, y, t, 205, 255);
        }
        SDL_FlushRenderer(u->sr); SDL_RenderPresent(u->sr);
        px = (const uint8_t *)u->s->pixels; u->drawn = 1;
    }
    r_set_overlay(r, px, w, h, 0.0f, 0.0f, 0.85f * u->alpha);
}
