// ways.h: the things people have left in the land (src/ways.c places them, src/flora.c draws them)
#define WY_THINGS 6144
typedef struct WyThing { float x, z, y, yaw, tilt, scale, far_; int name; } WyThing;      // tilt: how much it climbs per metre along its length; far_: drawn to so many metres
enum { WT_WALL_A, WT_WALL_B, WT_FENCE_A, WT_FENCE_B, WT_GATE, WT_BARN, WT_HAY, WT_COTTAGE_A, WT_COTTAGE_B, WT_COTTAGE_C, WT_COTTAGE_D, WT_LONGHOUSE, WT_CHAPEL, WT_BRIDGE, WT_WELL, WT_KEEP, WT_CURTAIN_A, WT_CURTAIN_B, WT_CROFT, WT_RUBBLE, WT_MENHIR, WT_JETTY, WT_BOAT, WT_NETS,
       WT_RAMPART_A, WT_RAMPART_B, WT_TOWER_A, WT_TOWER_B, WT_GATEHOUSE, WT_DONJON, WT_HALL, WT_TIMBER_A, WT_TIMBER_B, WT_TIMBER_C, WT_LIGHT, WT_WATCH,
       WT_BEACON, WT_ABBEY_A, WT_ABBEY_B, WT_ABBEY_C, WT_STUMP, WT_STUB, WT_PILLAR_A, WT_PILLAR_B, WT_BLOCKS_A, WT_BLOCKS_B, WT_FIRE, WT_BRAZIER, WT_CRYPT, WT_MILL, WT_WHEEL, WT_SHEEP_A, WT_SHEEP_B, WT_COW_A, WT_COW_B, WT_SEASTAR, WT_ANEMONE_A, WT_ANEMONE_B, WT_MUSSELS,
       WT_WINDMILL, WT_SAILS, WT_MOUND_A, WT_MOUND_B, WT_HUT, WT_CORD, WT_FORGE, WT_BAY_A, WT_BAY_B, WT_BATH, WT_TERRACE, WT_BASALT_A, WT_BASALT_B, WT_ICE, WT_CHURCH, WT_CLOISTER, WT_TAVERN, WT_CROSS, WT_STALL_A, WT_STALL_B, WT_STALL_C, WT_CART, WT_QUAY_A, WT_QUAY_B, WT_STILT, WT_CRANE, WT_CRATES, WT_ROPE, WT_PORTAL, WT_FRAME, WT_RAIL, WT_TRUCK, WT_SPOIL, WT_SHOCK, WT_CAIRN, WT_FAGGOTS, WT_DUNG, WT_OVEN, WT_GRAVE_A, WT_GRAVE_B, WT_GRAVE_C, WT_GRAVE_D, WT_YARDCROSS, WT_GALLOWS, WT_WHEELPOLE, WT_COURT, WT_PHYSIC, WT_GRANARY, WT_THRESH, WT_HAMMER, WT_HOPS, WT_KILN, WT_WEIR, WT_WINDLASS, WT_CHARNEL, WT_HEATHER_A, WT_HEATHER_B, WT_JUNIPER, WT_GENTIAN, WT_CAMPION, WT_ARNICA, WT_MARMOT_A, WT_MARMOT_B, WT_FROG, WT_HEN_A, WT_HEN_B, WT_COCK, WT_HORSE, WT_DOG, WT_ROOTS_A, WT_ROOTS_B, WT_WASHING, WT_PLOT, WT_CROP, WT_VINES, WT_CABBAGES, WT_FURROWS, WT_SCARECROW, WT_PLOUGH, WT_LADDER, WT_BASKETS, WT_WINDFALLS, WT_ROOK_A, WT_ROOK_B, WT_SHRINE, WT_HIVES, WT_PILE, WT_TUBS, WT_TRAVELLER, WT_STONE_A, WT_STONE_B,
       WT_RED_A, WT_RED_B, WT_REDARCH, WT_STAIR, WT_TOWER_C, WT_TOWER_D, WT_TOWER_E, WT_TOWER_F, WT_HEDGE_A, WT_HEDGE_B, WT_HEDGE_C, WT_APPLE, WT_APPLE_B, WT_CHERRY, WT_PEAR, WT_PLUM, WT_POLLARD, WT_BIRCH, WT_FERN, WT_ALDER, WT_NAMES };      // (from WT_HEDGE_A on: what grows)
static const char *const WT_NAME[WT_NAMES] = { "wall a", "wall b", "fence a", "fence b", "gate", "barn", "haycock", "cottage a", "cottage b", "cottage c", "cottage d", "longhouse", "chapel", "bridge", "well",
    "keep", "curtain a", "curtain b", "croft", "rubble", "menhir", "jetty", "boat", "nets",
    "rampart a", "rampart b", "tower a", "tower b", "gatehouse", "donjon", "hall", "timber a", "timber b", "timber c", "lighthouse", "watchtower", "beacon", "abbey a", "abbey b", "abbey c", "tower stump", "stub", "pillar a", "pillar b", "blocks a", "blocks b", "campfire", "brazier", "crypt", "mill", "wheel", "sheep a", "sheep b", "cow a", "cow b", "seastar", "anemone a", "anemone b", "mussels",
    "windmill", "sails", "mound a", "mound b", "hut", "cord", "forge", "bay a", "bay b", "bath", "terrace", "basalt a", "basalt b", "ice", "church", "cloister", "tavern", "cross", "stall a", "stall b", "stall c", "cart", "quay a", "quay b", "stilt", "crane", "crates", "rope bridge", "portal", "mine frame", "rail", "truck", "spoil", "shock", "cairn", "faggots", "dungheap", "oven", "grave a", "grave b", "grave c", "grave d", "yard cross", "gallows", "wheel pole", "court", "physic garden", "granary", "threshing barn", "hammer mill", "hops", "lime kiln", "weir", "windlass", "charnel house", "heather a", "heather b", "juniper", "gentian", "campion", "arnica", "marmot a", "marmot b", "frog", "hen a", "hen b", "cock", "horse", "dog", "roots a", "roots b", "washing", "plot", "crop", "vine row", "cabbages", "furrows", "scarecrow", "plough", "ladder", "apple baskets", "windfalls", "rook a", "rook b", "shrine", "hives", "woodpile", "tubs", "traveller", "river stone a", "river stone b",
    "red block a", "red block b", "red arch", "wall stair", "tower c", "tower d", "tower e", "tower f", "hazel", "hawthorn", "bramble", "apple a", "apple b", "cherry", "pear", "plum", "pollard", "birch d", "fern b", "swamp tree" };
static WyThing wy_thing[WY_THINGS]; static int wy_nthing;
static float wy_farm[4];                // the barn: x, z, which way it faces, 1 when there is one
static float wy_hamlet[4], wy_bridge[4]; // the well: x, z, which way the road goes there, 1; the first bridge: the same
#define WY_OLD 24
static float wy_old[WY_OLD][4];             // what is left of the castle, the old cottage and the stone circle, then the church, then the small ones (ruins): x, z, how far it reaches, 1 when there is one
#define WY_FORTS 4
static float wy_fort[WY_FORTS][4]; static int wy_nfort;      // the castles that are lived in: x, z, yaw (the gate looks along its z), how far they reach
static float wy_light[4];              // the lighthouse: x, z, how high its lamp is, 1 when there is one
#define WY_TOWERS 8
static float wy_tower[WY_TOWERS][3]; static int wy_ntower;
static float wy_pier[4];               // the jetty: x, z, which way it goes out, 1 when there is one
static float wy_shelf[7];               // the rock shelf that the tide covers and leaves: x, z, cos, sin of its long side, half its length, half its width (0: none), its height
static float wy_pool[8][5]; static int wy_npool;      // the pools in it: x, z, half the width, how high the water stands, how deep
static float wy_hammer[4];             // the hammer mill: the same
static float wy_mill[4];                // the water mill: x, z, yaw (the water is on its +z side), 1 when there is one
static float wy_crypt[5];               // the stair to the crypt: x, z, yaw, the height of the church's floor, 1 when there is one
static float wy_paddock[3];             // the walled meadow by the barn: x, z, its mean radius (0: none)
#define WY_WALL 160
static float wy_mesh(float x, float z);
// what people build comes before what lies there: they break the rock that is in the way. How far a place is from a thing's own ground (m, below 0: on it)
static void wy_half(int name, float *hl, float *hw) {     // half the length and the width of a thing
    //                                     walls        fences       gate  barn  hay   cottages                chapel bridge well  keep  curtains    croft rubble stone jetty boat nets hedges            apple birch fern
    static const float HL[WT_NAMES] = { 1.1f, 1.1f, 1.6f, 1.6f, 1.6f, 5.6f, 0.6f, 5.0f, 5.8f, 3.9f, 6.3f, 7.9f, 7.6f, 8.7f, 0.9f, 5.0f, 3.6f, 3.6f, 4.7f, 1.6f, 0.6f, 0.5f, 2.2f, 2.6f, 4.0f, 4.0f, 4.0f, 4.0f, 7.0f, 6.2f, 7.8f, 4.1f, 3.6f, 5.2f, 4.3f, 1.7f, 4.6f, 5.3f, 5.3f, 5.6f, 3.4f, 3.1f, 0.7f, 0.7f, 2.4f, 3.0f, 0.8f, 0.4f, 5.2f, 4.2f, 0.2f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 3.9f, 0.2f, 2.8f, 3.0f, 2.3f, 1.6f, 3.4f, 4.2f, 4.2f, 8.6f, 12.5f, 9.5f, 12.0f, 22.0f, 11.5f, 18.0f, 5.8f, 2.6f, 1.5f, 1.5f, 1.5f, 1.8f, 6.2f, 6.2f, 2.8f, 0.9f, 1.6f, 14.0f, 3.6f, 2.0f, 2.0f, 0.8f, 3.4f, 0.6f, 1.9f, 0.9f, 1.7f, 1.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.65f, 2.2f, 0.3f, 2.2f, 5.8f, 2.6f, 8.8f, 5.6f, 3.9f, 2.6f, 3.8f, 1.9f, 2.5f, 0.1f, 0.1f, 0.4f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.6f, 0.6f, 2.8f, 4.3f, 0.1f, 1.3f, 1.5f, 0.9f, 0.3f, 0.4f, 0.4f, 3.9f, 0.8f, 0.8f, 0.8f, 0.4f, 0.3f, 0.3f, 0.6f , 0.0f, 0.0f, 0.0f, 0.0f, 3.4f, 3.4f, 3.4f, 3.4f }, HW[WT_NAMES] = { 0.35f, 0.35f, 0.15f, 0.15f, 0.8f, 4.2f, 0.6f, 3.2f, 3.2f, 3.9f, 3.9f, 3.5f, 3.2f, 2.3f, 0.9f, 5.0f, 0.9f, 0.9f, 2.8f, 1.6f, 0.6f, 0.5f, 0.8f, 0.6f, 1.6f, 1.6f, 4.0f, 4.0f, 4.2f, 6.2f, 4.3f, 3.3f, 3.4f, 3.3f, 4.3f, 1.7f, 4.6f, 1.4f, 1.4f, 1.5f, 3.4f, 0.9f, 0.7f, 0.7f, 2.4f, 3.0f, 0.8f, 0.4f, 1.2f, 3.4f, 0.2f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 3.9f, 0.2f, 2.8f, 3.0f, 2.0f, 0.6f, 2.6f, 1.4f, 1.4f, 6.2f, 20.0f, 7.5f, 4.5f, 42.0f, 5.0f, 17.0f, 4.4f, 2.6f, 1.2f, 1.2f, 1.2f, 0.9f, 3.0f, 3.0f, 3.0f, 0.9f, 0.9f, 0.9f, 1.2f, 1.4f, 0.6f, 0.6f, 3.4f, 0.6f, 0.9f, 0.6f, 1.7f, 1.6f, 0.5f, 0.5f, 0.5f, 0.5f, 0.65f, 2.2f, 0.3f, 1.4f, 5.8f, 2.3f, 4.8f, 3.2f, 2.1f, 2.6f, 1.0f, 1.2f, 2.5f, 0.1f, 0.1f, 0.4f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.6f, 0.6f, 0.3f, 3.2f, 0.1f, 0.5f, 0.6f, 0.6f, 0.3f, 0.4f, 0.4f, 0.7f, 0.6f, 0.6f, 0.6f, 0.4f, 0.3f, 0.3f, 0.6f , 0.0f, 0.0f, 0.0f, 0.0f, 3.4f, 3.4f, 3.4f, 3.4f };
    *hl = HL[name]; *hw = HW[name];
}
static float wy_from(const WyThing *t, float x, float z) {
    float hl, hw; wy_half(t->name, &hl, &hw);
    const float c = cosf(t->yaw), s = sinf(t->yaw), dx = x - t->x, dz = z - t->z, u = fmaxf(fabsf(dx * c + dz * s) - hl, 0.0f), v = fmaxf(fabsf(-dx * s + dz * c) - hw, 0.0f); return sqrtf(u * u + v * v);
}
static bool wy_buried(const WyThing *t) { return t->name == WT_BRAZIER && t->y < geo_terrain_height(t->x, t->z) - 2.0f; }      // in a cave: nothing of it is seen on the hill over it
static bool wt_soft(int name) { return !(name >= WT_STAIR && name <= WT_TOWER_F) && ((name >= WT_SHEEP_A && name <= WT_MUSSELS) || name == WT_SAILS || name == WT_WHEEL || name == WT_STONE_A || name == WT_STONE_B || (name >= WT_GRAVE_A && name <= WT_GRAVE_D) || (name >= WT_HEATHER_A && (name < WT_HIVES || name > WT_TUBS) && name != WT_VINES && name != WT_PLOUGH && name != WT_SHRINE)); }      // (one walks through it)
static bool pl_walled(float x, float z);
static float pl_court[4];                               // where the court sat (src/sites.c): x, z, which way the judge looks, 1 when there is one
static bool wy_yard(float x, float z) {                 // worked land: no tree grows there by itself. Round what is old they do, only not in its walls
    if (wy_light[3] > 0.5f && hypotf(x - wy_light[0], z - wy_light[1]) < 26.0f) return true;
    if (pl_court[3] > 0.5f && hypotf(x - pl_court[0], z - pl_court[1]) < 19.0f + 6.0f * vg_vnoise(x * 0.09f, z * 0.09f, 9u)) return true;
    for (int k = 0; k < WY_OLD; k++) if (wy_old[k][3] > 0.5f && fabsf(x - wy_old[k][0]) < wy_old[k][2] && fabsf(z - wy_old[k][1]) < wy_old[k][2]) {
        for (int i = 0; i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; if (fabsf(t->x - x) < 12.0f && fabsf(t->z - z) < 12.0f && wy_from(t, x, z) < 1.7f) return true; }
        return false;
    }
    { const struct Place *a = pl_of(PL_AQUEDUCT); if (a) { const float dx = x - a->x, dz = z - a->z; if (fabsf(dx * a->c + dz * a->s) < 50.0f && fabsf(-dx * a->s + dz * a->c) < 30.0f + 8.0f * vg_vnoise(x * 0.05f, z * 0.05f, 9u)) return true; } }      // (grazed, so that one sees it)
    if (pl_n && (pl_in(PL_HEATH, x, z) > 0.4f || pl_in(PL_ALP, x, z) > 0.3f)) return true;
    { const struct Place *a = pl_of(PL_CHARCOAL); if (a) { float X, Z; pl_at(a, 14.0f, 1.0f, &X, &Z); if (hypotf(x - X, z - Z) < 14.0f + 4.0f * vg_vnoise(x * 0.09f, z * 0.09f, 9u)) return true; } }      // (what they felled, they burnt)
    return geo_work_dist(x, z) < 3.0f;
}
static bool wy_big(int name) { return name == WT_BARN || (name >= WT_COTTAGE_A && name <= WT_BRIDGE) || (name >= WT_KEEP && name <= WT_CROFT) || (name >= WT_RAMPART_A && name <= WT_STUB) || name == WT_MILL || (name >= WT_WINDMILL && name <= WT_ROPE && name != WT_SAILS); }      // a building
// what the ground's paint is told of them: the houses and towers around a place, the nearest first (x, z, half the length and width; cos, sin, how far people have worn a way from the door, on its +z side, a number of its own)
#define WY_FEET 40
static int wy_feet(float x, float z, float reach, float *out) {
    float far_[WY_FEET]; int n = 0;
    for (int i = 0; i < wy_nthing; i++) {
        const WyThing *t = &wy_thing[i]; if (!wy_big(t->name) || t->name == WT_BRIDGE || t->name == WT_ROPE || t->name == WT_TERRACE || t->name == WT_BASALT_A || t->name == WT_BASALT_B || t->name == WT_ICE || t->name == WT_STILT || t->name == WT_MILL || (t->name >= WT_QUAY_A && t->name <= WT_QUAY_B)) continue;
        float hl, hw; wy_half(t->name, &hl, &hw); const float d = fmaxf(fabsf(t->x - x), fabsf(t->z - z)) - hl * t->scale; if (d > reach || (n == WY_FEET && d >= far_[n - 1])) continue;
        int k = n < WY_FEET ? n++ : n - 1; while (k > 0 && far_[k - 1] > d) { far_[k] = far_[k - 1]; memcpy(out + k * 8, out + (k - 1) * 8, 32); k--; } far_[k] = d;
        const bool home = (t->name >= WT_COTTAGE_A && t->name <= WT_CHAPEL) || t->name == WT_BARN || (t->name >= WT_HALL && t->name <= WT_TIMBER_C) || t->name == WT_TAVERN || t->name == WT_FORGE; const float v[8] = { t->x, t->z, hl * t->scale, hw * t->scale, cosf(t->yaw), sinf(t->yaw), home ? 7.0f : 0.0f, (float)(i % 61) }; memcpy(out + k * 8, v, 32);
    }
    return n;
}
// the fields: x, z, yaw, half their length and width, and what is on them, for the ground's paint (vt_bake.frag)
#define WY_FIELDS 48
enum { WF_YARD, WF_PLOUGHED, WF_GRAIN, WF_HAY, WF_GREEN, WF_GARDEN, WF_COURT, WF_SHELF, WF_WHITE, WF_HEATH, WF_SCREE, WF_SNOW, WF_ASH, WF_TURF, WF_CABBAGE, WF_FLAX, WF_ORCHARD, WF_VINES };      // (from WF_WHITE to WF_TURF: round, with an uneven edge)
static float wy_field[WY_FIELDS][8]; static int wy_nfield;      // x, z, hx, hz, cos, sin, kind, a number of its own
static void wy_field_add(float x, float z, float hx, float hz, float yaw, int kind) { if (wy_nfield >= WY_FIELDS) return; float *f = wy_field[wy_nfield]; f[0] = x; f[1] = z; f[2] = hx; f[3] = hz; f[4] = cosf(yaw); f[5] = sinf(yaw); f[6] = (float)kind; f[7] = (float)wy_nfield++; }
