// flora.c: the terrain's trees and bushes (part of gpu.c's unit). The plants come from assets/flora.bin (library/scene/flora.c2: recipes baked as a near mesh, a light mesh and sixteen pictures each, eight from the side and eight from above).
// The CPU decides where they stand (a cell of a grid holds one or none, by its hash and the woods' noise), of what kind (woods of their own: spruce and pine up the slopes, oak and beech lower, birches
// at the edges), and each frame which are in view and how finely each is drawn (by its height in pixels); shaders/tree.vert reads the ground under them and drops those on bare ground.
typedef struct { char name[24]; float height, radius, cy, ry, rr; uint32_t kind, first[2], num[2], base[2]; } FlPlant;       // = Plant in flora.c2
typedef struct { float x, z, scale, rad, id, yaw, y, need; } FlInst;                                                          // = tree.vert's a_i0, a_i1
#define FL_MAX 65536                    // plants listed around the camera
#define FL_CAN 1024                     // the canopy map's size, and the metres it covers (both four times that with no limit on the time: r_set_ultra)
#define FL_CAN_M 640.0f
#define FL_NEARS 16384
#define FL_PLANTS 384
#define FL_SIDES 16
#define FL_COLS 32
#define FL_KIN 4                        // individuals of a kind besides the first ones ("oak c", "oak d", ..)
#define FL_LIES 16
#define FL_LIE 64
typedef struct { float *tri; int n; int *at, *list; float x0, z0, reach; int nx, nz; } FlCol;      // a built thing's triangles, and which of them lie over each square metre: src/walk.c
#define FL_PANES 64
#define FL_GLAZED 12
static const int FL_GLASS[FL_GLAZED] = { WT_COTTAGE_A, WT_COTTAGE_B, WT_COTTAGE_C, WT_COTTAGE_D, WT_LONGHOUSE, WT_CHAPEL, WT_TIMBER_A, WT_TIMBER_B, WT_TIMBER_C, WT_MILL, WT_CLOISTER, WT_TAVERN };      // the houses with rooms behind their windows
static int fl_glazed(int name) { for (int i = 0; i < FL_GLAZED; i++) if (FL_GLASS[i] == name) return i; return -1; }
typedef struct Flora {
    float lie[FL_LIES][FL_LIE][3]; int nlie, lies[FL_PLANTS];      // the trunks that lie on the ground: in FL_LIE pieces from -radius to +radius, how high each is, its middle and half its width; which one a plant is, from 1: src/walk.c
    FlCol col[FL_PLANTS]; float *wall[FL_PLANTS];      // (wall: fl__massive)
    float room[FL_PLANTS][6];               // what is hollow (the great tower, the church, the tavern ..): the box of its rooms, x, y, z from and to
    SDL_GPUBuffer *vb, *ib, *inst;
    SDL_GPUTransferBuffer *tb;
    SDL_GPUTexture *tile, *bump, *pic, *picn;
    SDL_GPUSampler *smp, *smp2;      // smp2: one level sharper (fl_still)
    SDL_GPUGraphicsPipeline *pipe, *cpipe, *npipe; SDL_GPUGraphicsPipeline *zpipe, *lpipe, *lzpipe; SDL_GPUComputePipeline *kpipe; SDL_GPUBuffer *know;
    SDL_GPUBuffer *ninst; SDL_GPUTransferBuffer *ntb; FlInst *nl; int nnear;      // what stands in the near part of the canopy map
    SDL_GPUTexture *can; SDL_GPUBuffer *cinst; SDL_GPUTransferBuffer *ctb;      // the canopy map (shaders/canopy.glsl), and its crowns
    float can0[4], can1[4], ckey[9]; int ncan;
    FlPlant p[FL_PLANTS]; int np;
    FlInst *all; int nall;              // all that stand around the camera, near to far
    float key[12];
    int n[FL_PLANTS][2], first[FL_PLANTS][2], npic, fpic;       // this frame's draws: meshes per plant and level, pictures
    int tris, nhid;                     // the triangles drawn, the plants that the land hides
    float web[32][4]; int nweb;         // the spiders' webs near the camera (web.vert)
    struct FlDeer { float ox, oz, hx, hz, x, z, yaw, phase, speed, head, clock; uint32_t seed; int seen, act; } deer[48]; float boat[24][8]; int nboat; int ndeer, deer_frame; float deer_key;      // the deer that have been seen lately (fl__deer)
    float top[FL_PLANTS][3]; float pane[FL_GLAZED][FL_PANES][8]; int npane[FL_GLAZED];      /* the windows of the houses: the middle, where it looks (x, z), half its width and height, which room (shaders/room.glsl) */                                    // each one's highest place (a house's chimney): src/fire.c
    bool live[FL_PLANTS];               // an animal or somebody: one looks for them, so they stay until they are two or three pixels high
    float low[FL_PLANTS];               // how far its mesh goes down under its place (m)
    int skin[FL_PLANTS];                 // the skin of bark that a trunk within reach wears (library/scene/flora.c2: skin), -1: none
    bool tall[FL_PLANTS];                // of kind 3, but with pictures: dead trees that stand, saplings, juniper
    uint8_t big[FL_PLANTS]; int alder, thing[WT_NAMES];         // the first alder; what a thing of the farm is called here (src/ways.c)
    float dear[FL_PLANTS];              // from how many times the usual size on its picture will do: a light mesh with many triangles makes way for it sooner
    int pics;                           // the first of them have pictures for far away
    int kin[FL_PLANTS][FL_KIN], nkin[FL_PLANTS];      // the other individuals of the same kind (fl__kin)
    int bare[FL_PLANTS], ripe[FL_PLANTS], white[FL_PLANTS], bloom[3];      // the same plant in winter (itself: it keeps its leaves), and the three that blossom: a cherry, a crab apple, a hawthorn (-1: none)
    int csz; float cm;                  // the canopy map's size and metres now: FL_CAN, FL_CAN_M, or four times that. Its right half covers cm / 8, with the plants' own meshes (canopy.glsl)
} Flora;

static float fl__sails(float w) { w = fminf(fmaxf(w - 0.16f, 0.0f), 2.5f); return w * (0.45f + 0.09f * w); }      // how fast a windmill turns (rad/s): in a calm it stands. (= shaders/tree_vs.glsl)
static float fl__autumn(const char *n) {
    if (!strncmp(n, "bark ", 5)) return fl__autumn(n + 5);
    if (!strncmp(n, "winter", 6)) return 10.0f;                 // (no leaves: tree.frag lets the light through)
    if (!strncmp(n, "bloom", 5)) return 11.0f;
    if (!strcmp(n, "bare vines")) return 15.0f;
    if (!strncmp(n, "ripe ", 5)) return fl__autumn(n + 5);
    if (!strncmp(n, "litter", 6) || !strcmp(n, "needles") || !strcmp(n, "shells") || !strcmp(n, "starfish") || !strcmp(n, "wrack") || !strcmp(n, "crop") || !strcmp(n, "furrows")) return 12.0f;      // (lies on the ground, whatever its slope)
    if (!strncmp(n, "reeds", 5)) return 6.0f;                   // (brown in autumn as an oak, 3, and they bend from the foot: tree_vs.glsl)
    if (!strncmp(n, "hang", 4)) return 15.0f;                   // (turned as the wall is: the fifth number of tree_vs.glsl)
    if (!strncmp(n, "tuft", 4) || !strncmp(n, "petals", 6)) return 13.0f;                   // (they cast no shade on each other: too small for the map of the crowns)
    if (!strncmp(n, "palm", 4)) return 7.0f;                    // (needles to the eye; its fronds stream in the wind: tree_lean.glsl)
    { static const char *const F[] = { "log a", "log b", "stump", "agaric", "bolete", "foxglove", "lilies", "deer a", "driftwood a", "driftwood b", "parsley", "nettles" }; for (int i = 0; i < 12; i++) if (!strcmp(n, F[i])) return 13.0f; if (!strncmp(n, "deer", 4) || !strncmp(n, "sheep", 5) || !strncmp(n, "cow", 3) || !strcmp(n, "horse")) return 14.0f; if (!strncmp(n, "thrown", 6)) return 15.0f; if (!strncmp(n, "snag", 4) || !strncmp(n, "dead camel", 10) || !strcmp(n, "branches")) return 13.0f; if (!strcmp(n, "oar") || !strcmp(n, "torch")) return 15.0f; for (int i = 0; i < WT_HEDGE_A; i++) if (!strcmp(n, WT_NAME[i])) return 15.0f; }      // (14: it moves its legs and its neck: tree.vert)
                             // the colour a plant turns (tree.frag): birch yellow, beech orange, oak brown, bramble red; needles stay
    static const struct { const char *n; float k; } K[] = { { "birch", 1 }, { "hazel", 1 }, { "broom", 1 }, { "beech", 2 }, { "sapling a", 2 }, { "great oak", 3 }, { "great beech", 2 }, { "oak", 3 }, { "fern", 3 }, { "maple", 2 }, { "linden", 1 },  { "bramble", 4 }, { "hawthorn", 4 }, { "alder", 5 }, { "cherry", 2 }, { "apple a", 1 }, { "apple b", 3 }, { "pear", 2 }, { "plum", 1 }, { "pollard", 1 } };      // (5: leaves that fall green, but leaves: with 0 they were taken for needles, and a card seen from its edge stayed a smear)
    for (int i = 0; i < (int)(sizeof K / sizeof K[0]); i++) if (!strncmp(n, K[i].n, strlen(K[i].n))) return K[i].k;
    return 0.0f;
}
static SDL_GPUGraphicsPipeline *fl__pipe(SDL_GPUDevice *dev, SDL_GPUTextureFormat depth_fmt, int which) {      // depth: the first of their two draws, the depth alone (treez.frag); then the light where that depth is (tree.frag). Hidden leaves cost no light: 14.1 ms before, 12.3 now (forest), 16.1 and 12.6 (old forest)
#if R_HAVE_SHADERS
    const bool depth = which & 1;
#define FL_VS(N) r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, N##_vert_spv, sizeof N##_vert_spv, N##_vert_msl, sizeof N##_vert_msl, 1, 5)
    SDL_GPUShader *vs = which == 0 ? FL_VS(tree) : which == 1 ? FL_VS(treez) : which == 2 ? FL_VS(treel) : FL_VS(treelz);      // (2, 3: what grows and has branches, shaders/tree_lean.glsl)
    SDL_GPUShader *fs = depth ? r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, treez_frag_spv, sizeof treez_frag_spv, treez_frag_msl, sizeof treez_frag_msl, 2, 2)
                              : which == 2 ? r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, treel_frag_spv, sizeof treel_frag_spv, treel_frag_msl, sizeof treel_frag_msl, 3, 8) : r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, tree_frag_spv, sizeof tree_frag_spv, tree_frag_msl, sizeof tree_frag_msl, 3, 8);
    SDL_GPUGraphicsPipeline *pipe = NULL;
    if (vs && fs) {
        SDL_GPUColorTargetDescription ct[2];
        SDL_zero(ct);
        ct[0].format = R_SCENE_FMT; ct[1].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUVertexBufferDescription vb[2];
        SDL_zero(vb);
        vb[0].slot = 0; vb[0].pitch = 20; vb[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        vb[1].slot = 1; vb[1].pitch = 48; vb[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
        const SDL_GPUVertexAttribute at[5] = { { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, 0 }, { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT, 16 },
            { 2, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 }, { 3, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, 16 }, { 4, 1, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, 32 } };
        SDL_GPUGraphicsPipelineCreateInfo pi;
        SDL_zero(pi);
        pi.vertex_input_state.vertex_buffer_descriptions = vb; pi.vertex_input_state.num_vertex_buffers = 2;
        pi.vertex_input_state.vertex_attributes = at; pi.vertex_input_state.num_vertex_attributes = depth ? 4 : 5;
        pi.vertex_shader = vs; pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pi.depth_stencil_state.enable_depth_test = true; pi.depth_stencil_state.enable_depth_write = true; pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        pi.target_info.color_target_descriptions = ct; pi.target_info.num_color_targets = 2;
        pi.target_info.has_depth_stencil_target = true; pi.target_info.depth_stencil_format = depth_fmt;
        if (depth) for (int k = 0; k < 2; k++) { ct[k].blend_state.enable_color_write_mask = true; ct[k].blend_state.color_write_mask = 0; }
        else { pi.depth_stencil_state.enable_depth_write = false; pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_EQUAL; }
        pipe = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }
    if (vs) SDL_ReleaseGPUShader(dev, vs);
    if (fs) SDL_ReleaseGPUShader(dev, fs);
    if (!pipe) SDL_Log("gpu2: could not make the trees' pipeline: %s", SDL_GetError());
    return pipe;
#else
    (void)dev; (void)depth_fmt;
    return NULL;
#endif
}

// the canopy map's pipeline: each crown's shade, the darkest wins (never darker where two overlap: a leaf in the shade takes no light)
static SDL_GPUGraphicsPipeline *fl__canpipe(SDL_GPUDevice *dev, bool near_) {      // near_: the plants' meshes, for the right half
#if R_HAVE_SHADERS
    SDL_GPUShader *vs = near_ ? r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, treeshadow_vert_spv, sizeof treeshadow_vert_spv, treeshadow_vert_msl, sizeof treeshadow_vert_msl, 1, 1) : r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, canopy_vert_spv, sizeof canopy_vert_spv, canopy_vert_msl, sizeof canopy_vert_msl, 1, 1);
    SDL_GPUShader *fs = near_ ? r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, treeshadow_frag_spv, sizeof treeshadow_frag_spv, treeshadow_frag_msl, sizeof treeshadow_frag_msl, 0, 1) : r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, canopy_frag_spv, sizeof canopy_frag_spv, canopy_frag_msl, sizeof canopy_frag_msl, 1, 0);
    SDL_GPUGraphicsPipeline *pipe = NULL;
    if (vs && fs) {
        SDL_GPUColorTargetDescription ct;
        SDL_zero(ct);
        ct.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
        ct.blend_state.enable_blend = true;
        ct.blend_state.src_color_blendfactor = ct.blend_state.dst_color_blendfactor = ct.blend_state.src_alpha_blendfactor = ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        ct.blend_state.color_blend_op = ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_MAX;
        SDL_GPUVertexBufferDescription vb;
        SDL_zero(vb);
        vb.pitch = 48; vb.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
        const SDL_GPUVertexAttribute at[3] = { { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 }, { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 }, { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, 32 } };
        SDL_GPUGraphicsPipelineCreateInfo pi;
        SDL_zero(pi);
        pi.vertex_input_state.vertex_buffer_descriptions = &vb; pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = at; pi.vertex_input_state.num_vertex_attributes = 3;
        SDL_GPUVertexBufferDescription nb[2]; SDL_zero(nb);
        nb[0].slot = 0; nb[0].pitch = 20; nb[1].slot = 1; nb[1].pitch = sizeof(FlInst); nb[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
        const SDL_GPUVertexAttribute na[6] = {
            { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_SHORT4_NORM, 0 }, { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM, 8 }, { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_SHORT2_NORM, 12 },
            { 3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 16 }, { 4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 }, { 5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 } };
        if (near_) { pi.vertex_input_state.vertex_buffer_descriptions = nb; pi.vertex_input_state.num_vertex_buffers = 2; pi.vertex_input_state.vertex_attributes = na; pi.vertex_input_state.num_vertex_attributes = 6; }
        pi.vertex_shader = vs; pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL; pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pi.target_info.color_target_descriptions = &ct; pi.target_info.num_color_targets = 1;
        pipe = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }
    if (vs) SDL_ReleaseGPUShader(dev, vs);
    if (fs) SDL_ReleaseGPUShader(dev, fs);
    if (!pipe) SDL_Log("gpu2: could not make the canopy map's pipeline: %s", SDL_GetError());
    return pipe;
#else
    (void)dev;
    return NULL;
#endif
}

// a texture array with its mips made here. cut: the alpha is a cover (leaves): each mip's alpha is scaled until as much of it passes the shader's test (0.42) as in the first, or far leaves would thin out. soft: the layers of bare twigs, which are thinner than a pixel: their alpha stays what it is, and tree.frag draws as many pixels as it says
typedef struct FlMips { const uint8_t *px; uint8_t *map; int n, layers, mips; size_t total; bool cut; const uint8_t *soft; SDL_AtomicInt next; } FlMips;
static int SDLCALL fl__mips(void *arg) {                // the layers one by one, on as many threads as there are
    FlMips *f = (FlMips *)arg; const uint8_t *px = f->px, *soft = f->soft; uint8_t *map = f->map; const int n = f->n, mips = f->mips; const bool cut = f->cut; int l;
    uint8_t *a = (uint8_t *)SDL_malloc((size_t)n * n * 4); if (!a) return 1;
        while ((l = SDL_AddAtomicInt(&f->next, 1)) < f->layers) {
            size_t at = (size_t)l * f->total;
            memcpy(a, px + (size_t)l * n * n * 4, (size_t)n * n * 4);
            int pass0 = 0;
            for (int i = 0; i < n * n; i++) pass0 += a[i * 4 + 3] >= 107;
            const float want = (float)pass0 / (float)(n * n);
            for (int m = 0, s = n; m < mips; m++, s >>= 1) {
                if (m) for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) {      // (in place: a texel is written after the four it is made of were read)
                    const uint8_t *q[4] = { a + ((y * 2) * s * 2 + x * 2) * 4, a + ((y * 2) * s * 2 + x * 2 + 1) * 4, a + ((y * 2 + 1) * s * 2 + x * 2) * 4, a + ((y * 2 + 1) * s * 2 + x * 2 + 1) * 4 };
                    int w = 0, c[3] = { 0, 0, 0 }, al = 0;
                    for (int k = 0; k < 4; k++) { int v = cut && pass0 < n * n ? q[k][3] + 1 : 1; w += v; al += q[k][3]; for (int e = 0; e < 3; e++) c[e] += q[k][e] * v; }
                    uint8_t *o = a + (y * s + x) * 4;
                    for (int e = 0; e < 3; e++) o[e] = (uint8_t)(c[e] / w);
                    o[3] = (uint8_t)((al + 2) / 4);
                }
                uint8_t *dst = map + at;
                memcpy(dst, a, (size_t)s * s * 4);
                if (cut && !(soft && soft[l]) && m && want > 0.0f && want < 1.0f) {
                    int hist[256] = { 0 }, need = (int)(want * (float)(s * s) + 0.5f), sum = 0, th = 255;
                    for (int i = 0; i < s * s; i++) hist[a[i * 4 + 3]]++;
                    while (th > 1 && (sum += hist[th]) < need) th--;
                    for (int i = 0; i < s * s; i++) { int v = a[i * 4 + 3] * 107 / th; dst[i * 4 + 3] = (uint8_t)(v > 255 ? 255 : v); }
                }
                at += (size_t)s * s * 4;
            }
        }
    SDL_free(a); return 0;
}
static SDL_GPUTexture *fl__tex(SDL_GPUDevice *dev, const uint8_t *px, int n, int layers, bool srgb, bool cut, const uint8_t *soft) {
    int mips = 1;
    while ((n >> mips) >= 4) mips++;
    SDL_GPUTextureCreateInfo ti;
    SDL_zero(ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D_ARRAY; ti.format = srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = ti.height = (Uint32)n; ti.layer_count_or_depth = (Uint32)layers; ti.num_levels = (Uint32)mips; ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *t = SDL_CreateGPUTexture(dev, &ti);
    size_t total = 0;
    for (int m = 0; m < mips; m++) total += (size_t)(n >> m) * (n >> m) * 4;
    SDL_GPUTransferBufferCreateInfo bi;
    SDL_zero(bi);
    bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = (Uint32)(total * (size_t)layers);
    SDL_GPUTransferBuffer *tb = t ? SDL_CreateGPUTransferBuffer(dev, &bi) : NULL;
    uint8_t *map = tb ? (uint8_t *)SDL_MapGPUTransferBuffer(dev, tb, false) : NULL;
    if (map) {
        FlMips w = { px, map, n, layers, mips, total, cut, soft, { 0 } }; SDL_Thread *th[8] = { NULL };
        int nt = SDL_GetNumLogicalCPUCores(); nt = nt < 1 ? 1 : nt > 8 ? 8 : nt;
        for (int k = 1; k < nt; k++) th[k] = SDL_CreateThread(fl__mips, "mips", &w);
        fl__mips(&w); for (int k = 1; k < nt; k++) if (th[k]) SDL_WaitThread(th[k], NULL);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        size_t at = 0;
        for (int l = 0; l < layers; l++) for (int m = 0, s = n; m < mips; m++, s >>= 1) {
            SDL_GPUTextureTransferInfo src;
            SDL_GPUTextureRegion dr;
            SDL_zero(src); SDL_zero(dr);
            src.transfer_buffer = tb; src.offset = (Uint32)at; src.pixels_per_row = (Uint32)s; src.rows_per_layer = (Uint32)s;
            dr.texture = t; dr.mip_level = (Uint32)m; dr.layer = (Uint32)l; dr.w = dr.h = (Uint32)s; dr.d = 1;
            SDL_UploadToGPUTexture(cp, &src, &dr, false);
            at += (size_t)s * s * 4;
        }
        SDL_EndGPUCopyPass(cp);
        SDL_UnmapGPUTransferBuffer(dev, tb);
        SDL_SubmitGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev, tb);
    return t;
}

static void fj_free(void);
static void fl_still(Flora *f) { SDL_GPUSampler *t = f->smp; f->smp = f->smp2; f->smp2 = t; }      // (while frames are averaged, and back: r_set_accumulate)
static void fl__free(SDL_GPUDevice *dev, Flora *f) {
    if (!f) return;
    if (f->vb) SDL_ReleaseGPUBuffer(dev, f->vb);
    if (f->ib) SDL_ReleaseGPUBuffer(dev, f->ib);
    if (f->inst) SDL_ReleaseGPUBuffer(dev, f->inst);
    if (f->tb) SDL_ReleaseGPUTransferBuffer(dev, f->tb);
    if (f->tile) SDL_ReleaseGPUTexture(dev, f->tile);
    if (f->bump) SDL_ReleaseGPUTexture(dev, f->bump);
    if (f->pic) SDL_ReleaseGPUTexture(dev, f->pic);
    if (f->picn) SDL_ReleaseGPUTexture(dev, f->picn);
    if (f->smp) SDL_ReleaseGPUSampler(dev, f->smp);
    if (f->smp2) SDL_ReleaseGPUSampler(dev, f->smp2);
    if (f->pipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->pipe);
    if (f->kpipe) SDL_ReleaseGPUComputePipeline(dev, f->kpipe);
    if (f->know) SDL_ReleaseGPUBuffer(dev, f->know);
    if (f->zpipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->zpipe);
    if (f->lpipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->lpipe);
    if (f->lzpipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->lzpipe);
    if (f->npipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->npipe);
    if (f->ninst) SDL_ReleaseGPUBuffer(dev, f->ninst);
    if (f->ntb) SDL_ReleaseGPUTransferBuffer(dev, f->ntb);
    SDL_free(f->nl);
    if (f->cpipe) SDL_ReleaseGPUGraphicsPipeline(dev, f->cpipe);
    if (f->can) SDL_ReleaseGPUTexture(dev, f->can);
    if (f->cinst) SDL_ReleaseGPUBuffer(dev, f->cinst);
    if (f->ctb) SDL_ReleaseGPUTransferBuffer(dev, f->ctb);
    for (int i = 0; i < FL_PLANTS; i++) { SDL_free(f->col[i].tri); SDL_free(f->col[i].at); SDL_free(f->wall[i]); }
    fj_free(); SDL_free(f->all);
    SDL_free(f);
}

static void fl__canopy_size(SDL_GPUDevice *dev, Flora *f, bool ultra) {
    f->csz = ultra ? FL_CAN * 4 : FL_CAN; f->cm = ultra ? FL_CAN_M * 4.0f : FL_CAN_M;
    if (f->can) SDL_ReleaseGPUTexture(dev, f->can);
    SDL_GPUTextureCreateInfo ci;
    SDL_zero(ci);
    ci.type = SDL_GPU_TEXTURETYPE_2D; ci.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT; ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = (Uint32)f->csz * 2; ci.height = (Uint32)(f->csz + f->csz / 2); ci.layer_count_or_depth = ci.num_levels = 1; ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    f->can = SDL_CreateGPUTexture(dev, &ci);
    memset(f->ckey, 0, sizeof f->ckey); f->can0[3] = 0.0f;
}

// the plants' file, as c2 wrote it ("FLR2") or packed by tools/pack.py ("FLRZ", the size, then zlib): less than half as big
extern int stbi_zlib_decode_buffer(char *out, int nout, const char *in, int nin);      // (3rd/stb/stb_image.h, in gltf.c)
// erosion.bin ("EROZ", tools/pack.py): each height is kept as how far it is from what its neighbours to the left, above and above left say, the high bytes and the low ones apart; how wet, likewise. To "ERO1" again
static uint8_t *fl__ero(uint8_t *b, size_t size, const char *path) {
    uint32_t side = 0; if (b && size > 8) memcpy(&side, b + 4, 4); const size_t n = side, F = n * n; uint8_t *o = NULL; if (side >= 2 && side <= 8192 && size >= 8 + F * 3) o = (uint8_t *)SDL_malloc(size); if (!o) { SDL_Log("gpu2: %s is damaged", path); SDL_free(b); return NULL; }
    memcpy(o, "ERO1", 4); memcpy(o + 4, &side, 4); memcpy(o + 8 + F * 3, b + 8 + F * 3, size - 8 - F * 3); const uint8_t *hi = b + 8, *lo = hi + F, *w = lo + F; uint16_t *h = (uint16_t *)(void *)(o + 8); uint8_t *wet = o + 8 + F * 2;
    for (size_t y = 0, c = 0; y < n; y++) for (size_t x = 0; x < n; x++, c++) {
        const uint32_t z = (uint32_t)hi[c] << 8 | lo[c], d = (z >> 1) ^ (0u - (z & 1u));
        h[c] = (uint16_t)(d + (x ? h[c - 1] : 0u) + (y ? h[c - n] : 0u) - (x && y ? h[c - n - 1] : 0u)); wet[c] = (uint8_t)(w[c] + (x ? wet[c - 1] : 0) + (y ? wet[c - n] : 0) - (x && y ? wet[c - n - 1] : 0));
    }
    SDL_free(b); return o;
}
static uint8_t *fl_file(const char *path, size_t *size) {
    uint8_t *d = (uint8_t *)SDL_LoadFile(path, size); uint32_t n;
    const bool ero = d && *size >= 12 && !memcmp(d, "EROZ", 4); if (!d || *size < 12 || (memcmp(d, "FLRZ", 4) && !ero)) return d;
    memcpy(&n, d + 4, 4);
    uint8_t *o = n < 512u << 20 ? (uint8_t *)SDL_malloc(n) : NULL;
    if (!o || stbi_zlib_decode_buffer((char *)o, (int)n, (const char *)d + 8, (int)(*size - 8)) != (int)n) { SDL_Log("gpu2: %s is damaged", path); SDL_free(o); o = NULL; n = 0; }
    SDL_free(d); *size = n; if (ero && o) { o = fl__ero(o, n, path); if (!o) *size = 0; } return o;
}
static void fl__solid(FlCol *c, const FlPlant *p, const uint8_t *q, size_t nv) {
    const int n = (int)(p->num[0] / 3); if (n < 1) return; c->tri = (float *)SDL_malloc((size_t)n * 36); float hi[2] = { -1e9f, -1e9f }; c->x0 = c->z0 = 1e9f;
    for (int k = 0; k < n * 3; k++) { uint32_t v; memcpy(&v, q + nv * 20 + (size_t)(p->first[0] + (uint32_t)k) * 4, 4); v += p->base[0]; int16_t a[3] = { 0, 0, 0 }; if (v < nv) memcpy(a, q + (size_t)v * 20, 6); if (v < nv && q[(size_t)v * 20 + 19] == 1) a[0] = a[1] = a[2] = 0;      /* (water holds nobody) */ { int16_t wd_ = 0; if (v < nv) memcpy(&wd_, q + (size_t)v * 20 + 6, 2); if (wd_ > 16000) a[0] = a[1] = a[2] = 0; }      /* (nor do flowers) */ for (int i = 0; i < 3; i++) c->tri[k * 3 + i] = (float)a[i] * 32.0f / 32767.0f; const float x = c->tri[k * 3], z = c->tri[k * 3 + 2]; c->x0 = fminf(c->x0, x); c->z0 = fminf(c->z0, z); hi[0] = fmaxf(hi[0], x); hi[1] = fmaxf(hi[1], z); c->reach = fmaxf(c->reach, sqrtf(x * x + z * z)); }
    c->n = n; c->nx = (int)(hi[0] - c->x0) + 1; c->nz = (int)(hi[1] - c->z0) + 1; const int cells = c->nx * c->nz; int sum = 0;
    for (int pass = 0; pass < 2; pass++) { if (!pass) c->at = (int *)SDL_calloc((size_t)cells + 2, 4);
        for (int k = 0; k < n; k++) { const float *t = &c->tri[k * 9]; const int a = (int)(fminf(t[0], fminf(t[3], t[6])) - c->x0), b = (int)(fmaxf(t[0], fmaxf(t[3], t[6])) - c->x0), d = (int)(fminf(t[2], fminf(t[5], t[8])) - c->z0), e = (int)(fmaxf(t[2], fmaxf(t[5], t[8])) - c->z0); for (int z = d; z <= e; z++) for (int x = a; x <= b; x++) { if (!pass) { c->at[z * c->nx + x + 2]++; sum++; } else c->list[c->at[z * c->nx + x + 1]++] = k; } }
        if (!pass) { for (int i = 2; i < cells + 2; i++) c->at[i] += c->at[i - 1]; c->at = (int *)SDL_realloc(c->at, ((size_t)cells + 2 + (size_t)sum) * 4); c->list = c->at + cells + 2; } }
}
// a trunk that lies: its shape seen from above, without the stubs of its branches. (It was a wall as long as the tree and as high as one likes: nobody got over it, not even at its thin end)
static void fl__lying(Flora *f, int id, const uint8_t *q, size_t nv) {
    const FlPlant *p = &f->p[id]; FlCol c; SDL_zero(c); if (f->nlie == FL_LIES) return; fl__solid(&c, p, q, nv); if (!c.n) return; enum { Z = 25 }; float (*o)[3] = f->lie[f->nlie], top[FL_LIE][Z];
    for (int i = 0; i < FL_LIE; i++) for (int j = 0; j < Z; j++) {
        const float x = p->radius * (((float)i + 0.5f) * 2.0f / FL_LIE - 1.0f), z = 0.1f * (float)(j - Z / 2); const int bx = (int)floorf(x - c.x0), bz = (int)floorf(z - c.z0); top[i][j] = 0.0f; if (bx < 0 || bz < 0 || bx >= c.nx || bz >= c.nz) continue;
        for (int k = c.at[bz * c.nx + bx]; k < c.at[bz * c.nx + bx + 1]; k++) { const float *t = &c.tri[c.list[k] * 9], d = (t[3] - t[0]) * (t[8] - t[2]) - (t[6] - t[0]) * (t[5] - t[2]); if (fabsf(d) < 1e-7f) continue;
            const float u = ((x - t[0]) * (t[8] - t[2]) - (t[6] - t[0]) * (z - t[2])) / d, v = ((t[3] - t[0]) * (z - t[2]) - (x - t[0]) * (t[5] - t[2])) / d; if (u >= 0 && v >= 0 && u + v <= 1) top[i][j] = fmaxf(top[i][j], t[1] + u * (t[4] - t[1]) + v * (t[7] - t[1])); }
    }
    for (int i = 0; i < FL_LIE; i++) {      // (what is no longer than two pieces is a stub or a twig)
        float m[Z]; o[i][0] = o[i][1] = o[i][2] = 0.0f; for (int j = 0; j < Z; j++) { float best = 0.0f; for (int a = i - 2; a <= i; a++) { float low = 1e9f; for (int b = a; b < a + 3; b++) low = fminf(low, b >= 0 && b < FL_LIE ? top[b][j] : 0.0f); best = fmaxf(best, low); } m[j] = best; o[i][0] = fmaxf(o[i][0], best); }
        if (o[i][0] < 0.12f) { o[i][0] = 0.0f; continue; } int a = -1, b = 0; for (int j = 0; j < Z; j++) if (m[j] > 0.5f * o[i][0]) { if (a < 0) a = j; b = j; } o[i][1] = 0.05f * (float)(a + b - 2 * (Z / 2)); o[i][2] = 0.05f * (float)(b - a + 1);
    }
    for (int i = FL_LIE / 6; i < FL_LIE; i++) o[i][0] = fminf(o[i][0], o[i - 1][0] * 1.02f);      // (past its roots a trunk only gets thinner: what stands up there is a branch)
    SDL_free(c.tri); SDL_free(c.at); f->lies[id] = ++f->nlie;
    if (SDL_getenv("FL_LOG")) for (int i = 0; i < FL_LIE; i++) SDL_Log("LIE %s r%.1f %.2f: high %.2f at %.2f wide %.2f", p->name, p->radius, p->radius * (((float)i + 0.5f) * 2.0f / FL_LIE - 1.0f), o[i][0], o[i][1], o[i][2]);
}
// how high a built thing is without a gap, seen level from FL_SIDES sides (half a turn; from the other half it is the same mirrored) in FL_COLS strips from its middle -reach to +reach: what stands behind and lower cannot be seen (fl__skyline)
static void fl__massive(float *o, const FlPlant *p, float reach, const uint8_t *q, size_t nv) {
    enum { FC = FL_COLS * 4, FR = 128 }; uint8_t bit[FC][FR]; const int n = (int)(p->num[1] / 3); const float du = 2.0f * reach / FC, dv = p->height / FR;
    for (int a = 0; a < FL_SIDES; a++) {
        const float t = (float)a * (3.14159265f / FL_SIDES), ux = -sinf(t), uz = cosf(t); memset(bit, 0, sizeof bit);
        for (int k = 0; k < n; k++) {
            float x[3], y[3]; int e = 0;
            for (; e < 3; e++) { uint32_t v; memcpy(&v, q + nv * 20 + (size_t)(p->first[1] + (uint32_t)(k * 3 + e)) * 4, 4); v += p->base[1]; if (v >= nv) break; const uint8_t *c = q + (size_t)v * 20; if (c[19] >= 128 || c[19] == 1) break;      // (leaves, water)
                int16_t s[3]; memcpy(s, c, 6); x[e] = ((float)(s[0] * ux + s[2] * uz) * (32.0f / 32767.0f) + reach) / du - 0.5f; y[e] = (float)s[1] * (32.0f / 32767.0f) / dv - 0.5f; }
            if (e < 3) continue; const float det = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (fabsf(det) < 1e-4f) continue; const float id = 1.0f / det;
            const int x0 = (int)fmaxf(ceilf(fminf(x[0], fminf(x[1], x[2]))), 0.0f), x1 = (int)fminf(floorf(fmaxf(x[0], fmaxf(x[1], x[2]))), FC - 1.0f), y0 = (int)fmaxf(ceilf(fminf(y[0], fminf(y[1], y[2]))), 0.0f), y1 = (int)fminf(floorf(fmaxf(y[0], fmaxf(y[1], y[2]))), FR - 1.0f);
            for (int i = x0; i <= x1; i++) for (int j = y0; j <= y1; j++) { const float dx = (float)i - x[0], dy = (float)j - y[0], b = (dx * (y[2] - y[0]) - (x[2] - x[0]) * dy) * id, c = ((x[1] - x[0]) * dy - dx * (y[1] - y[0])) * id; if (b >= -1e-4f && c >= -1e-4f && b + c <= 1.0002f) bit[i][j] = 1; }
        }
        for (int i = 0; i < FL_COLS; i++) { int m = FR; for (int e = 0; e < 4; e++) { int j = (int)(0.25f / dv) + 1; while (j < FR && bit[i * 4 + e][j]) j++; m = j < m ? j : m; } o[a * FL_COLS + i] = (float)m * dv < 1.2f ? 0.0f : (float)m * dv - dv; }
    }
}
typedef struct { Flora *f; const uint8_t *q; size_t nv; } FlWalls;
static int SDLCALL fl__walls(void *arg) {
    const FlWalls *w = (const FlWalls *)arg; Flora *f = w->f;
    for (int i = 0; i < f->np; i++) if (f->col[i].n && f->p[i].height > 2.5f && strcmp(f->p[i].name, "stilt") && strcmp(f->p[i].name, "red arch") && f->p[i].num[1] > 0 && (f->wall[i] = (float *)SDL_malloc(FL_SIDES * FL_COLS * 4))) fl__massive(f->wall[i], &f->p[i], f->col[i].reach, w->q, w->nv);
    return 0;
}
static Flora *fl__load(R *r, SDL_GPUDevice *dev, const char *path) {
    size_t size = 0;
    uint8_t *d = fl_file(path, &size);
    uint32_t h[8];
    if (!d || size < sizeof h) { SDL_Log("gpu2: no plants (%s): the terrain grows grass only", path); SDL_free(d); return NULL; }
    memcpy(h, d, sizeof h);
    const size_t np = h[1], nv = h[2], ni = h[3], nt = h[4], tn = h[5], nw = h[6] & 0xffffu, npic = h[6] >> 16, pn = h[7], tiles = nt * tn * tn * 4, pics = npic * nw * pn * pn * 4;
    if (memcmp(d, "FLR2", 4) || np < 1 || np > FL_PLANTS || nw != 16 || npic < 1 || npic > np || size != sizeof h + np * sizeof(FlPlant) + nv * 20 + ni * 4 + tiles * 2 + pics * 2) { SDL_Log("gpu2: %s is not a plants file of this version", path); SDL_free(d); return NULL; }
    Flora *f = (Flora *)SDL_calloc(1, sizeof *f);
    f->np = (int)np; f->pics = (int)npic;
    const uint8_t *q = d + sizeof h;
    memcpy(f->p, q, np * sizeof(FlPlant)); q += np * sizeof(FlPlant);
    for (int i = 0; i < f->np; i++) { FlPlant *p = &f->p[i]; if (!(p->rr > 0.0f && p->rr < 1e3f && p->ry > 0.0f)) { p->rr = p->radius; p->cy = p->height * 0.5f; p->ry = p->height * 0.5f; } }      // (a trunk has no crown)
    for (int i = 0; i < f->np; i++) {
        f->bare[i] = i;
        for (int k = 0; k < f->np; k++) if (!strncmp(f->p[k].name, "winter ", 7) && !strcmp(f->p[k].name + 7, f->p[i].name)) f->bare[i] = k;
    }
    for (int i = 0; i < f->np; i++) { f->ripe[i] = i; f->white[i] = i; for (int k = 0; k < f->np; k++) { const char *n = f->p[k].name; if (!strncmp(n, "ripe ", 5) && !strcmp(n + 5, f->p[i].name)) f->ripe[i] = k; if (!strncmp(n, "bloom ", 6) && !strcmp(n + 6, f->p[i].name)) f->white[i] = k; if (!strcmp(n, "bare vines") && !strcmp(f->p[i].name, "vine row")) f->bare[i] = k; } }      // (the orchards)
    for (int i = 0; i < f->np; i++) {                                         // "oak a" and "oak b" have "oak c", "oak d"; the hazel "hazel b"
        const char *n = f->p[i].name; const char *sp = strchr(n, ' '); const size_t len = sp ? (size_t)(sp - n) : strlen(n);
        if (i > 12 || (sp && strlen(sp) != 2)) continue;
        for (int k = 26; k < f->np && f->nkin[i] < FL_KIN; k++) if (i == 11 && !strcmp(f->p[k].name, "hawthorn")) f->kin[i][f->nkin[i]++] = k;      // (by the woods a hawthorn as well as a hazel)
        else if (!strncmp(f->p[k].name, n, len) && f->p[k].name[len] == ' ' && strlen(f->p[k].name) == len + 2) f->kin[i][f->nkin[i]++] = k;
    }
    for (int i = 0; i < 3; i++) { f->bloom[i] = -1; for (int k = 0; k < f->np; k++) if (!strcmp(f->p[k].name, i == 0 ? "bloom white" : i == 1 ? "bloom pink" : "bloom bush")) f->bloom[i] = k; }
    for (int i = 0; i < f->np; i++) { f->skin[i] = -1; const char *n = f->p[i].name; if (f->p[i].kind == 3) continue; for (const char *const *w = (const char *const[]){ "winter ", "bloom ", "ripe ", NULL }; *w; w++) if (!strncmp(n, *w, strlen(*w))) { n += strlen(*w); break; } for (int k = 0; k < f->np; k++) if (!strncmp(f->p[k].name, "bark ", 5) && !strcmp(f->p[k].name + 5, n)) f->skin[i] = k; }      // (in winter and in flower it is the same trunk)
    f->alder = -1; for (int k = 0; k < f->np; k++) if (!strcmp(f->p[k].name, "alder a")) f->alder = k;
    for (int k = 0; k < f->np; k++) { const float c = fl__autumn(f->p[k].name); f->big[k] = !strncmp(f->p[k].name, "thrown", 6) ? 4 : !strncmp(f->p[k].name, "hang ivy", 8) ? 1 : !strncmp(f->p[k].name, "hang", 4) ? 0 : c == 15.0f ? 10 : 0; }
    for (int k = 0; k < f->np; k++) { float lo = 0.0f; for (uint32_t i = 0; i < f->p[k].num[0]; i++) { uint32_t v_; int16_t y_ = 0; memcpy(&v_, q + nv * 20 + (size_t)(f->p[k].first[0] + i) * 4, 4); v_ += f->p[k].base[0]; if (v_ < nv) memcpy(&y_, q + (size_t)v_ * 20 + 2, 2); lo = fminf(lo, (float)y_ * 32.0f / 32767.0f); } f->low[k] = -lo; }
    for (int k = 0; k < f->np; k++) { f->dear[k] = fminf(fmaxf(sqrtf((float)f->p[k].num[1] / 3.0f / 800.0f), 1.0f), 1.45f); }
    for (int k = 0; k < f->np; k++) { static const char *const N[] = { "sheep", "cow ", "horse", "deer", "traveller", "dog", "hen ", "cock", "marmot" }; f->live[k] = false; for (int i = 0; i < 9; i++) f->live[k] |= !strncmp(f->p[k].name, N[i], strlen(N[i])); }
    for (int i = 0; i < WT_NAMES; i++) { f->thing[i] = -1; for (int k = 0; k < f->np; k++) if (!strcmp(f->p[k].name, WT_NAME[i])) f->thing[i] = k; }
    for (int i = 0; i < f->np; i++) if (f->big[i] == 10 && strncmp(f->p[i].name, "heather", 7) && strcmp(f->p[i].name, "sails")) fl__solid(&f->col[i], &f->p[i], q, nv);
    for (int i = 0; i < f->np; i++) if (!strncmp(f->p[i].name, "thrown", 6) || !strncmp(f->p[i].name, "log ", 4)) fl__lying(f, i, q, nv);
    FlWalls fw = { f, q, nv }; SDL_Thread *walls = SDL_CreateThread(fl__walls, "walls", &fw); if (!walls) fl__walls(&fw);
    static const char *const HOLLOW[] = { "donjon", "windmill", "hut", "forge", "church", "tavern", "stilt", "threshing barn", "hammer mill" };      // (not the cloister: its garden is open to the sky)
    for (int i = 0; i < f->np; i++) for (int k = 0; k < (int)SDL_arraysize(HOLLOW); k++) if (!strcmp(f->p[i].name, HOLLOW[k])) {      // (a corner in a room is darker than any outside: library/scene/flora.c2)
        float *b = f->room[i]; b[0] = b[2] = b[4] = 1e9f; b[1] = b[3] = b[5] = -1e9f;
        for (uint32_t j = 0; j < f->p[i].num[0]; j++) {
            uint32_t v; memcpy(&v, q + nv * 20 + (size_t)(f->p[i].first[0] + j) * 4, 4); v += f->p[i].base[0]; if (v >= nv) continue;
            const uint8_t *c = q + (size_t)v * 20; int16_t a[3]; memcpy(a, c, 6); const float y = (float)a[1] / 1024.0f; b[2] = fminf(b[2], y); if (c[11] >= 75 || c[19] >= 128) continue;
            b[3] = fmaxf(b[3], y); for (int e = 0; e < 3; e += 2) { const float x = (float)a[e] / 1024.0f; b[e * 2] = fminf(b[e * 2], x); b[e * 2 + 1] = fmaxf(b[e * 2 + 1], x); }
        }
    }
    for (int i = 0; i < f->np; i++) {                                         // (q: the vertices, 20 bytes each, then the indices)
        const FlPlant *p = &f->p[i]; float hi = -1e9f, hx = 0.0f, hz = 0.0f, sum[4] = { 0 };      // (one chimney, not the mean of two: the smoke came out of the middle of the roof)
        for (int pass = 0; pass < 2; pass++) for (uint32_t k = 0; k < p->num[0]; k++) { uint32_t v; memcpy(&v, q + nv * 20 + (size_t)(p->first[0] + k) * 4, 4); v += p->base[0]; if (v >= nv) continue; int16_t a[3]; memcpy(a, q + (size_t)v * 20, 6); const float y = (float)a[1] * 32.0f / 32767.0f; const float x_ = (float)a[0] * 32.0f / 32767.0f, z_ = (float)a[2] * 32.0f / 32767.0f; if (!pass) { if (y > hi) { hi = y; hx = x_; hz = z_; } } else if (y > hi - 0.08f && hypotf(x_ - hx, z_ - hz) < 0.9f) { sum[0] += (float)a[0] * 32.0f / 32767.0f; sum[2] += (float)a[2] * 32.0f / 32767.0f; sum[3] += 1.0f; } }
        if (sum[3] > 0.0f) { f->top[i][0] = sum[0] / sum[3]; f->top[i][1] = hi; f->top[i][2] = sum[2] / sum[3]; }
    }
    for (int w = 0; w < FL_GLAZED; w++) {                    // the panes of the houses, two triangles each, known by their uv (pane in library/farm/dress.c2)
        const int i = f->thing[FL_GLASS[w]]; if (i < 0) continue; const FlPlant *p = &f->p[i];
        for (uint32_t k = 0; k + 5 < p->num[0] && f->npane[w] < FL_PANES; k += 3) {
            float P[3][3], uv[3][2]; int16_t a[4]; const uint8_t *c = NULL; bool in = true;
            for (int e = 0; e < 3 && in; e++) { uint32_t v; memcpy(&v, q + nv * 20 + (size_t)(p->first[0] + k + (uint32_t)e) * 4, 4); v += p->base[0]; if (v >= nv) { in = false; break; } c = q + (size_t)v * 20; memcpy(a, c, 8); for (int d_ = 0; d_ < 3; d_++) P[e][d_] = (float)a[d_] * 32.0f / 32767.0f; memcpy(a, c + 12, 4); uv[e][0] = (float)a[0] * 16.0f / 32767.0f; uv[e][1] = (float)a[1] * 16.0f / 32767.0f; if (uv[e][0] < 10.9f || uv[e][0] > 13.1f || c[16] > 44 || (float)c[18] < 1.14f * (float)c[16]) in = false; }
            if (!in) continue; float *o = f->pane[w][f->npane[w]]; const float wx = P[1][0] - P[0][0], wz = P[1][2] - P[0][2], l = sqrtf(wx * wx + wz * wz), h_ = P[2][1] - P[0][1]; if (l < 0.1f || h_ < 0.1f) continue;      // (the first of the two: along the sill and up)
            o[0] = 0.5f * (P[0][0] + P[2][0]); o[1] = 0.5f * (P[0][1] + P[2][1]); o[2] = 0.5f * (P[0][2] + P[2][2]); o[3] = -wz / l; o[4] = wx / l; o[5] = 0.5f * l; o[6] = 0.5f * h_; o[7] = floorf(uv[0][1] * 0.5f + 0.02f); f->npane[w]++; k += 3;
        }
    }
    SDL_GPUBufferCreateInfo bi;
    SDL_zero(bi);
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX; bi.size = (Uint32)(nv * 20); f->vb = SDL_CreateGPUBuffer(dev, &bi);
    bi.usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ; bi.size = FL_MAX * sizeof(FlInst); f->inst = SDL_CreateGPUBuffer(dev, &bi);
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE; bi.size = FL_MAX * 48; f->know = SDL_CreateGPUBuffer(dev, &bi);
    bi.usage = SDL_GPU_BUFFERUSAGE_INDEX; bi.size = (Uint32)(ni * 4); f->ib = SDL_CreateGPUBuffer(dev, &bi);
    SDL_GPUTransferBufferCreateInfo ti;
    SDL_zero(ti);
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; ti.size = FL_MAX * sizeof(FlInst); f->tb = SDL_CreateGPUTransferBuffer(dev, &ti);
    ti.size = (Uint32)(nv * 20 + ni * 4);
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(dev, &ti);
    uint8_t *map = tb ? (uint8_t *)SDL_MapGPUTransferBuffer(dev, tb, false) : NULL;
    if (map && f->vb && f->ib) {
        memcpy(map, q, nv * 20 + ni * 4);
        SDL_UnmapGPUTransferBuffer(dev, tb);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation s0 = { tb, 0 }, s1 = { tb, (Uint32)(nv * 20) };
        SDL_GPUBufferRegion d0 = { f->vb, 0, (Uint32)(nv * 20) }, d1 = { f->ib, 0, (Uint32)(ni * 4) };
        SDL_UploadToGPUBuffer(cp, &s0, &d0, false);
        SDL_UploadToGPUBuffer(cp, &s1, &d1, false);
        SDL_EndGPUCopyPass(cp);
        SDL_SubmitGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev, tb);
    q += nv * 20 + ni * 4;
    static uint8_t soft[FL_PLANTS * 16];
    memset(soft, 0, sizeof soft);
    for (size_t i = 0; i < nt; i++) { size_t c = 0; for (size_t k = 0; k < tn * tn; k++) c += q[(i * tn * tn + k) * 4 + 3] >= 107; soft[i] = c * 7 < tn * tn; }      // (twigs cover less of their tile than any leaves do)
    f->tile = fl__tex(dev, q, (int)tn, (int)nt, true, true, soft);
    for (size_t i = 0; i < npic * nw; i++) soft[i] = !strncmp(f->p[i / nw].name, "winter", 6) || !strncmp(f->p[i / nw].name, "dead", 4);
    for (size_t i = 0; i < npic; i++) f->tall[i] = f->p[i].kind == 3 && strncmp(f->p[i].name, "fern", 4);
    q += tiles;
    f->bump = fl__tex(dev, q, (int)tn, (int)nt, false, false, NULL); q += tiles;      // (what the relief does with light from three sides: tree.frag)
    f->pic = fl__tex(dev, q, (int)pn, (int)(npic * nw), true, true, soft); q += pics;
    f->picn = fl__tex(dev, q, (int)pn, (int)(npic * nw), false, false, NULL);
    SDL_WaitThread(walls, NULL); SDL_free(d);
    SDL_GPUSamplerCreateInfo si;
    SDL_zero(si);
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR; si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR; si.max_lod = 16.0f; si.mip_lod_bias = -0.5f;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    f->smp = SDL_CreateGPUSampler(dev, &si); si.mip_lod_bias = -1.5f; f->smp2 = SDL_CreateGPUSampler(dev, &si);
    f->pipe = r__pipe(r, P_FLORA); f->zpipe = r__pipe(r, P_FLORAZ); f->lpipe = r__pipe(r, P_FLORAL); f->lzpipe = r__pipe(r, P_FLORALZ); f->kpipe = r__pipe(r, P_PLANT);
    f->cpipe = r__pipe(r, P_CANOPY); f->npipe = r__pipe(r, P_CANOPY_NEAR);
    fl__canopy_size(dev, f, false);
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX; bi.size = FL_MAX * 48; f->cinst = SDL_CreateGPUBuffer(dev, &bi);
    ti.size = FL_MAX * 48; f->ctb = SDL_CreateGPUTransferBuffer(dev, &ti);
    bi.size = FL_NEARS * sizeof(FlInst); f->ninst = SDL_CreateGPUBuffer(dev, &bi); ti.size = bi.size; f->ntb = SDL_CreateGPUTransferBuffer(dev, &ti); f->nl = (FlInst *)SDL_malloc(FL_NEARS * sizeof(FlInst));
    f->all = (FlInst *)SDL_malloc(FL_MAX * sizeof(FlInst));
    if (!f->vb || !f->ib || !f->inst || !f->tb || !f->tile || !f->bump || !f->pic || !f->picn || !f->smp || !f->pipe || !f->zpipe || !f->lpipe || !f->lzpipe || !f->kpipe || !f->know || !f->cpipe || !f->can || !f->cinst || !f->ctb || !f->all) { SDL_Log("gpu2: the plants: %s", SDL_GetError()); fl__free(dev, f); return NULL; }
    return f;
}

static float fl_old(float x, float z) {                                       // 1 in the wood that nobody has ever cut, 0 outside
    if (fl_oldw[3] < 0.5f) return 0.0f;
    const float dx = x - fl_oldw[0], dz = z - fl_oldw[1], d2 = dx * dx + dz * dz, R = fl_oldw[2]; if (d2 > (R + 16.0f) * (R + 16.0f)) return 0.0f;
    return vg_smooth(R, R - 14.0f, sqrtf(d2) + 26.0f * (vg_vnoise(x * 0.03f, z * 0.03f, 87u) - 0.5f));
}
static float fl__off_path(float x, float z);
#define FL_GREAT 17.0f                   // metres between its giants, about
static bool fl__gap(float x, float z) { return vg_vnoise(x * 0.034f, z * 0.034f, 83u) > 0.67f; }      // where one has fallen and the light comes in
float fl_wood(float x, float z);
static bool fl__great(int cx, int cz, float *x, float *z) {                   // the giant of a cell, if one still stands there
    const uint32_t h = vg_ih(cx, cz, 401u); *x = ((float)cx + 0.12f + 0.76f * vg_h01(h)) * FL_GREAT; *z = ((float)cz + 0.12f + 0.76f * vg_h01(h ^ 0x9e3779b9u)) * FL_GREAT;
    return vg_h01(h ^ 0x51ed270bu) < 0.88f && fl_old(*x, *z) > 0.5f && fl_wood(*x, *z) > 0.50f && !fl__gap(*x, *z) && fl__off_path(*x, *z) > 0.95f && geo_river_dist(*x, *z, NULL) > 3.0f && geo_terrain_height(*x, *z) > 0.8f && !wy_yard(*x, *z);
}
static float fl__great_near(float x, float z) {                               // metres to the nearest one
    const int cx = (int)floorf(x / FL_GREAT), cz = (int)floorf(z / FL_GREAT); float m = 1e9f;
    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { float gx, gz; if (fl__great(cx + a, cz + b, &gx, &gz)) m = fminf(m, hypotf(gx - x, gz - z)); }
    return m;
}
static bool fl__fallen(float x, float z, float d) {                           // one of the great fallen trunks may lie within d metres (= fl__floor's)
    const float C = 19.0f; const int cx = (int)floorf(x / C), cz = (int)floorf(z / C);
    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { const uint32_t h = vg_ih(cx + a, cz + b, 91u + 12u); const float px = ((float)(cx + a) + 0.1f + 0.8f * vg_h01(h)) * C, pz = ((float)(cz + b) + 0.1f + 0.8f * vg_h01(h * 747796405u + 1u)) * C; if (hypotf(px - x, pz - z) < d && vg_h01(h ^ 0x68bc21ebu) < (fl__gap(px, pz) ? 0.95f : 0.30f)) return true; }
    return false;
}
float fl_wood(float x, float z) { return 0.7f * vg_vnoise(x * 0.0065f, z * 0.0065f, 7u) + 0.3f * vg_vnoise(x * 0.021f, z * 0.021f, 17u) - 0.4f * geo_burnt(x, z) - 0.26f * wo.moor - 0.5f * geo_erg_at(x, z); }      // where the woods are: above about 0.54
static float fl_near_tree(float x, float z, float density) {              // metres to the nearest trunk (a camera that wants to stand among trees asks)
    const float C = 7.0f;
    float best = 99.0f;
    int c0 = (int)floorf(x / C), d0 = (int)floorf(z / C);
    for (int cz = d0 - 1; cz <= d0 + 1; cz++) for (int cx = c0 - 1; cx <= c0 + 1; cx++) {
        uint32_t h = vg_ih(cx, cz, 31u);
        float px = ((float)cx + 0.1f + 0.8f * vg_h01(h)) * C, pz = ((float)cz + 0.1f + 0.8f * vg_h01(h * 747796405u + 1u)) * C, d = hypotf(px - x, pz - z);
        if (d < best && vg_h01(h ^ 0x68bc21ebu) <= (0.95f * vg_smooth(0.50f, 0.58f, fl_wood(px, pz)) + 0.018f) * density) best = d;
    }
    return best;
}
static SDL_GPUTextureSamplerBinding lm_bind(const R *r);
static SDL_GPUTexture *fl__canopy_tex(const R *r) { return r->flora ? r->flora->can : NULL; }
static float fl__cam[2], fl_under = 1.0f;      // (fl_under: the planner's dial for the undergrowth)
static int SDLCALL fl__near(const void *a, const void *b) {
    const FlInst *p = (const FlInst *)a, *q = (const FlInst *)b;
    float dp = (p->x - fl__cam[0]) * (p->x - fl__cam[0]) + (p->z - fl__cam[1]) * (p->z - fl__cam[1]), dq = (q->x - fl__cam[0]) * (q->x - fl__cam[0]) + (q->z - fl__cam[1]) * (q->z - fl__cam[1]);
    return dp < dq ? -1 : dp > dq;
}
// the plant of a wood's place: f picks the wood, h the place's own number, y the height above the sea
static int fl__pick(const Flora *f, float wood, float h, float h2, float y, bool bush, float edge) {
    int lo = bush ? 11 : 0, hi = bush ? 13 : 10;
    if (f->np < 14) return (int)(h * (float)f->np);
    if (bush) return lo + (int)(h * 2.999f);
    float up = wood + (y - 18.0f) * 0.012f;                                  // (conifers climb higher)
    int a;
    if (edge > 0.5f && h2 < 0.45f) a = 4 + (h > 0.5f);                       // birches first, where a wood ends
    else if (up > 0.56f) a = h < 0.42f ? 6 : h < 0.74f ? 7 : h < 0.86f ? 8 : h < 0.93f ? 9 : 10;
    else if (up > 0.48f) a = h < 0.25f ? 9 : h < 0.5f ? 10 : h < 0.62f ? 6 : h < 0.75f ? 4 : h < 0.88f ? 2 : 0;
    else a = h < 0.30f ? 0 : h < 0.55f ? 1 : h < 0.74f ? 2 : h < 0.92f ? 3 : 5;
    return a > hi ? hi : a;
}
// Which tree stands where: by the place (by a brook, in a ravine, on dry rock, in a beech wood, a spruce wood, where a wood begins, at its edge), by the light it wants and how high it climbs; each kind in groups of its own.
// In a wood they are tall with a long bare trunk, outside they have the room to be wide. (After Miriquidi's vegetation/habitat.c, The Unlicense: docs/ROADMAP-MIRIQUIDI.md)
enum { FH_BROOK, FH_RAVINE, FH_ROCK, FH_BEECH, FH_SPRUCE, FH_PIONEER, FH_MANTLE, FH_KINDS };
static int fl__named(const Flora *f, const char *n);
static int fl__habitat(const Flora *f, float x, float z, float y, float treeline, float in, float edge, float conifers, float ny, float sunny, float bank, float h, float h2) {
    static const struct { const char *wood[2], *open[2]; bool needles; float need, top; unsigned char share[FH_KINDS]; } K[] = {      // need: the light it wants (0.1: it grows in deep shade); top: where it ends, a share of the tree line
        { { "spruce e", "spruce f" }, { "spruce a", "spruce c" }, true,  0.45f, 1.10f, {  8,  6,  6, 26, 90, 14,  5 } },
        { { "spruce d", "spruce d" }, { "spruce d", "spruce b" }, true,  0.10f, 0.72f, {  2, 10,  3, 24,  8,  1,  1 } },      // (silver fir)
        { { "beech c", "beech a" },   { "beech a", "beech b" },   false, 0.10f, 0.74f, {  2, 14,  8, 48,  4,  2,  4 } },
        { { "oak w", "oak w" },       { "oak a", "oak b" },       false, 0.80f, 0.55f, {  1,  2, 30, 12,  0,  8, 14 } },
        { { "linden w", "linden w" }, { "oak d", "oak d" },       false, 0.40f, 0.50f, {  0, 12,  4,  3,  0,  1,  2 } },
        { { "maple w", "maple w" },   { "beech d", "beech d" },   false, 0.40f, 0.72f, {  6, 30,  1,  6,  1,  3,  6 } },
        { { "birch d", "birch d" },   { "birch d", "birch d" },   false, 0.55f, 1.10f, {  3,  4,  6,  2,  7,  9, 16 } },      // (rowan)
        { { "birch w", "birch w" },   { "birch a", "birch b" },   false, 0.90f, 1.10f, {  3,  1, 16,  3,  2, 34, 14 } },
        { { "pine a", "pine b" },     { "pine a", "pine c" },     true,  1.00f, 0.80f, {  0,  0, 26,  2,  2,  9,  3 } },
        { { "birch c", "birch c" },   { "birch c", "birch c" },   false, 0.80f, 0.72f, {  3,  1,  2,  1,  0, 16,  6 } },      // (aspen)
        { { "alder a", "alder a" },   { "alder a", "alder a" },   false, 0.60f, 0.55f, { 45,  3,  0,  0,  0,  0,  0 } },
        { { "alder b", "alder b" },   { "alder b", "alder b" },   false, 1.00f, 0.50f, { 14,  0,  0,  0,  0,  0,  0 } } };      // (willow)
    enum { N = (int)(sizeof K / sizeof K[0]) }; static int ids[N][4]; static const Flora *of; if (of != f) { for (int i = 0; i < N; i++) for (int j = 0; j < 4; j++) ids[i][j] = fl__named(f, j < 2 ? K[i].wood[j] : K[i].open[j - 2]); of = f; }
    const float jit = vg_vnoise(x * 0.03f, z * 0.03f, 340u) - 0.5f, light = fminf(1.0f, 1.6f * (1.0f - in)), poor = vg_vnoise(x * 0.006f, z * 0.006f, 331u) + 0.3f * jit;
    const int place = bank < 7.0f + 8.0f * jit ? FH_BROOK : in < 0.25f || (poor > 0.72f && edge < 0.3f) ? FH_PIONEER : edge > 0.45f ? FH_MANTLE : ny + 0.10f * jit < 0.80f ? (sunny + jit > 0.0f ? FH_ROCK : FH_RAVINE) : conifers > 0.75f ? FH_SPRUCE : FH_BEECH;
    float w[N], sum = 0.0f;
    for (int i = 0; i < N; i++) {
        w[i] = ids[i][0] < 0 || ids[i][2] < 0 ? 0.0f : (float)K[i].share[place]; if (w[i] <= 0.0f) continue;
        w[i] *= vg_smooth(K[i].top + 0.05f, K[i].top - 0.06f, y / fmaxf(treeline, 1.0f)) * (1.0f - 0.6f * K[i].need * (1.0f - light)); if (place == FH_BEECH) w[i] *= 0.04f + 2.0f * (K[i].needles ? conifers : 1.0f - conifers);
        w[i] *= expf(4.8f * (vg_vnoise(x * 0.03f + 17.3f * (float)i, z * 0.03f, 350u + (uint32_t)i) - 0.5f)); sum += w[i];      // (each kind in groups)
    }
    if (sum <= 0.0f) return -1; float r = h * sum; int i = 0; while (i < N - 1 && r >= w[i]) r -= w[i++];
    return ids[i][(in > 0.55f ? 0 : 2) + (h2 > 0.55f)];
}
// which individual of its kind: old and leaning ones stand alone and at the edges, where they had the room; the beech with the long trunk and the spruce that is bare below in the thick of the wood; young ones
// at the edges and in gaps. in: how deep in a wood (0..1), edge: how near its edge
static int fl__kin(const Flora *f, int id, float in, float edge, float gap, float h) {
    static const struct { const char *n; float deep, edge, alone; } K[] = { { "oak c", .12f, .22f, .45f }, { "oak d", .10f, .30f, .20f }, { "beech c", .40f, .08f, .0f }, { "beech d", .10f, .30f, .20f }, { "birch c", .10f, .30f, .30f }, { "birch d", .15f, .30f, .20f },
        { "spruce d", .16f, .10f, .20f }, { "spruce e", .35f, .02f, .0f }, { "pine c", .12f, .30f, .45f }, { "hazel b", .22f, .16f, .10f }, { "bramble b", .45f, .45f, .45f }, { "hawthorn", .10f, .45f, .60f }, { "oak e", .10f, .12f, .14f }, { "beech e", .14f, .26f, .16f }, { "pine d", .02f, .22f, .35f } };
    for (int k = 0; k < f->nkin[id]; k++) {
        const char *n = f->p[f->kin[id][k]].name; float w = 0.0f;
        for (int i = 0; i < (int)(sizeof K / sizeof K[0]); i++) if (!strcmp(n, K[i].n)) { const float deep = fmaxf(in - edge, 0.0f); w = K[i].deep * deep + K[i].edge * edge + K[i].alone * (1.0f - in); if (n[strlen(n) - 1] == 'd' && f->p[id].kind == 0) w += 0.35f * gap; }
        if (h < w) return f->kin[id][k];
        h -= w;
    }
    return id;
}
// a stand of spruce: where conifers grow and the wood is thick, they stand close, tall and narrow, a dark wall when seen across water or a meadow. 0..1. wood: fl_wood there, y: the height above the sea
static float fl_stand(float x, float z, float wood, float y) {
    float own = 0.0f; for (int i = 0; i < fl_nstand; i++) own = fmaxf(own, vg_smooth(1.15f, 0.80f, hypotf(x - fl_stands[i][0], z - fl_stands[i][1]) / fl_stands[i][2] + 0.5f * (vg_vnoise(x * 0.035f, z * 0.035f, 78u) - 0.5f)));      // (world.c: spruces)
    if (own >= 1.0f || wood < 0.52f) return own;
    const float up = vg_vnoise(x * 0.0032f, z * 0.0032f, 23u) + (y - 18.0f) * 0.012f; if (up < 0.52f) return own;
    return fmaxf(own, vg_smooth(0.52f, 0.56f, wood) * vg_smooth(0.52f, 0.58f, up) * vg_smooth(0.36f, 0.46f, vg_vnoise(x * 0.0075f, z * 0.0075f, 77u)));
}
// how near a way is, of people or animals (src/ways.c): 0 on it, 1 well beside it
static float fl__off_path(float x, float z) {
    const float a = fabsf(geo_way_dist(x, z, GEO_TRAIL, NULL)), b = fabsf(geo_way_dist(x, z, GEO_ROAD, NULL));
    return fminf(vg_smooth(0.5f, 1.3f, a), vg_smooth(2.0f, 3.4f, b));
}
// what lies on the floor of the woods and what grows by the water. Each kind has a grid of its own; what it wants of its place is in the table below
enum { FF_LITTER, FF_LOG, FF_STUMP, FF_MUSH, FF_FOX, FF_DEER, FF_REED, FF_LILY, FF_THROWN, FF_SNAG, FF_BRANCH, FF_SAPLING, FF_HERB, FF_GREAT, FF_HULK, FF_DRIFT, FF_SHELL, FF_WRACK, FF_MARRAM, FF_KELP, FF_BED, FF_TUFT, FF_LEDGE, FF_HANG, FF_KINDS };
#define FL_ON_WALL (-700.0f)            // FlInst.need: it holds on to a slope at .y, turned back by .rad (0: a wall that stands straight), on the near rocks' ledges as everything is; - 100: at .y exactly
static int fl__named(const Flora *f, const char *n) { for (int i = 0; i < f->np; i++) if (!strcmp(f->p[i].name, n)) return i; return -1; }
// what grows in the sea of sand (geo_erg): dead camel thorns on the pan of clay, a few living ones where the valleys have water far down, tussocks of dune grass in the valleys and low on the dunes, in loose crowds
static int fl__desert(Flora *f, const float cam[3], int n, float decor, float far_) {
    const float *e = geo_erg(), *p = geo_pan(); if (e[4] < 0.5f || hypotf(cam[0] - e[0], cam[2] - e[1]) > 1.5f * e[2] + 500.0f) return n;
    const int dead[3] = { fl__named(f, "dead camel a"), fl__named(f, "dead camel b"), fl__named(f, "dead camel c") }, thorn = fl__named(f, "camel thorn"), grass = fl__named(f, "dune grass"), dry_ = fl__named(f, "dry bush"), stick = fl__named(f, "branches"); if (dead[0] < 0 || dead[1] < 0 || dead[2] < 0) return n;
    #define PUT(ID, X, Z, S, TURN, DOWN) { FlInst *o = &f->all[n++]; *o = (FlInst){ X, Z, S, 0.0f, (float)(ID), TURN, geo_terrain_height(X, Z) - (DOWN), -1.0f }; o->rad = f->p[ID].rr * o->scale; }
    for (int i = 0; i < 46 && n < FL_MAX; i++) { const uint32_t h = vg_hash(0xCA3E1u + (uint32_t)i); const float a = 2.39996f * (float)i, r = 1.45f * p[2] * sqrtf(((float)i + 0.5f) / 46.0f), x = p[0] + r * cosf(a) + 9.0f * (vg_h01(h) - 0.5f), z = p[1] + r * sinf(a) + 9.0f * (vg_h01(h + 1u) - 0.5f), d = geo_pan_dist(x, z); if (d > -3.0f || vg_h01(h + 2u) > 0.62f) continue;
        if (stick >= 0 && vg_h01(h + 3u) < 0.25f) PUT(stick, x, z, 0.9f, 6.2832f * vg_h01(h + 4u), 0.0f) else PUT(dead[(int)(vg_h01(h + 5u) * 2.99f)], x, z, 0.8f + 0.5f * vg_h01(h + 6u), 6.2832f * vg_h01(h + 4u), 0.03f) }
    if (geo_oasis(1)[2] > 0.0f) {                       // the long one: palms in groups along both banks and round its ends, tamarisk-like bushes between them, reeds in its shallows
        const float *o = geo_oasis(1); const int pa = fl__named(f, "palm a"), pb = fl__named(f, "palm b"), ra = fl__named(f, "reeds a"), rb = fl__named(f, "reeds b"); const bool near_ = hypotf(cam[0] - o[0], cam[2] - o[1]) < 150.0f;
        for (int i = 0; i < 96 && n < FL_MAX && pa >= 0 && pb >= 0; i++) { const uint32_t h = vg_hash(0x10A5u + (uint32_t)i); const float g = vg_h01(vg_hash(0x6E0u + (uint32_t)(i / 4))), an = 6.2831853f * (((float)(i / 4) + 0.7f * g) / 24.0f) + 0.10f * (vg_h01(h) - 0.5f), b = cosf(an), a = sinf(an); float x = 0.0f, z = 0.0f, want = 1.3f + 8.0f * vg_h01(h + 1u) * vg_h01(h + 2u) + 3.0f * g, lo = 0.0f, hi = 2.0f;
            for (int e = 0; e < 11; e++) { const float m = 0.5f * (lo + hi), u = m * b * o[2], w = m * a * o[2] * o[4]; x = o[0] - 0.342f * u + 0.940f * w; z = o[1] + 0.940f * u + 0.342f * w; if (geo_pond_dist(x, z, NULL) < want) lo = m; else hi = m; } if (g > 0.80f || (fabsf(b) > 0.90f && i % 4)) continue;      // (few at its two ends: one looks along the water from there)
            PUT(vg_h01(h + 3u) < 0.6f ? pa : pb, x, z, 0.70f + 0.62f * vg_h01(h + 4u), 6.2832f * vg_h01(h + 5u), 0.05f) }
        for (int i = 0; near_ && i < 300 && n < FL_MAX && ra >= 0 && rb >= 0; i++) { const uint32_t h = vg_hash(0x9EEDu + (uint32_t)i); const float an = 6.2831853f * vg_h01(h); if (vg_vnoise(6.0f * cosf(an) + 9.0f, 6.0f * sinf(an), 0x77u) < 0.47f) continue; const float b = cosf(an), a = sinf(an); float x = 0.0f, z = 0.0f, lo = 0.0f, hi = 2.0f, want = -1.3f + 1.6f * vg_h01(h + 2u);      // (in beds, with open bank between them)
            for (int e = 0; e < 11; e++) { const float m = 0.5f * (lo + hi), u = m * b * o[2], w = m * a * o[2] * o[4]; x = o[0] - 0.342f * u + 0.940f * w; z = o[1] + 0.940f * u + 0.342f * w; if (geo_pond_dist(x, z, NULL) < want) lo = m; else hi = m; }
            PUT(vg_h01(h + 3u) < 0.5f ? ra : rb, x, z, 0.75f + 0.5f * vg_h01(h + 4u), 6.2832f * vg_h01(h + 5u), 0.04f) }
    }
    { const float *o = geo_oasis(0); const int pa = fl__named(f, "palm a"), pb = fl__named(f, "palm b"); if (o[2] > 0.0f && pa >= 0 && pb >= 0) for (int i = 0; i < 30 && n < FL_MAX; i++) {      // palms round the water
        const uint32_t h = vg_hash(0x0A515u + (uint32_t)i); const float a = 2.39996f * (float)i, r = o[2] + 1.4f + 10.5f * vg_h01(h) * vg_h01(h + 1u), x = o[0] + r * cosf(a), z = o[1] + r * sinf(a); if (geo_pond_dist(x, z, NULL) < 0.8f) continue; PUT(vg_h01(h + 2u) < 0.6f ? pa : pb, x, z, 0.72f + 0.45f * vg_h01(h + 3u), 6.2832f * vg_h01(h + 4u), 0.05f) } }
    { const float *oa = geo_oasis(0); const int ra = fl__named(f, "reeds a"), rb = fl__named(f, "reeds b"); if (oa[2] > 0.0f && ra >= 0 && rb >= 0 && hypotf(cam[0] - oa[0], cam[2] - oa[1]) < 130.0f) for (int i = 0; i < 120 && n < FL_MAX; i++) {      // and reeds, with their feet in it, on one side
        const uint32_t h = vg_hash(0x4EEDu + (uint32_t)i); const float a = 0.6f + 2.5f * vg_h01(h) + 2.9f * (vg_h01(h + 1u) > 0.72f ? 1.0f : 0.0f), c = cosf(a), s = sinf(a); float lo = 0.0f, hi = 2.0f * oa[2]; for (int e = 0; e < 10; e++) { const float m = 0.5f * (lo + hi); if (geo_pond_dist(oa[0] + m * c, oa[1] + m * s, NULL) < -0.9f + 1.1f * vg_h01(h + 2u)) lo = m; else hi = m; } PUT(vg_h01(h + 3u) < 0.5f ? ra : rb, oa[0] + lo * c, oa[1] + lo * s, 0.75f + 0.45f * vg_h01(h + 4u), 6.2832f * vg_h01(h + 5u), 0.04f) } }
    for (int w = 0; w < 3; w++) {                       // 0: trees, seen from everywhere; 1: tussocks, near; 2: dry bushes
        const int id = w == 2 ? dry_ : w ? grass : thorn; if (id < 0) continue; const float C = w == 2 ? 6.1f : w ? 2.1f : 38.0f, R = (w == 2 ? 170.0f * (0.5f + 0.5f * decor) : w ? 80.0f * (0.4f + 0.6f * decor) : 420.0f) * far_;
        for (int cz = (int)floorf((cam[2] - R) / C); cz <= (int)floorf((cam[2] + R) / C); cz++) for (int cx = (int)floorf((cam[0] - R) / C); cx <= (int)floorf((cam[0] + R) / C); cx++) {
            const uint32_t h = vg_ih(cx, cz, 881u + (uint32_t)w); const float x = ((float)cx + 0.1f + 0.8f * vg_h01(h)) * C, z = ((float)cz + 0.1f + 0.8f * vg_h01(h + 1u)) * C, dx = x - cam[0], dz = z - cam[2], r1 = vg_h01(h + 2u); if (dx * dx + dz * dz > R * R || n >= FL_MAX || r1 > (w == 2 ? 0.34f : w ? 0.75f : 0.16f)) continue;
            if (w == 1 && r1 > 2.2f * (vg_vnoise(x * 0.034f, z * 0.034f, 883u) - 0.42f)) continue; const float er = geo_erg_at(x, z); if (er < 0.5f) continue; const float up = geo_erg_up(x, z), y = geo_terrain_height(x, z), low = y - e[3]; if (y < 0.8f || geo_pan_dist(x, z) < (w ? 3.0f : 8.0f)) continue;
            if (fabsf(geo_terrain_height(x + 1.0f, z) - y) + fabsf(geo_terrain_height(x, z + 1.0f) - y) > 1.0f) continue; if (w ? low > (w == 2 ? 11.0f : 6.0f) + 5.0f * vg_h01(h + 3u) || (w == 1 && up < -0.5f) : low > 3.2f || fabsf(geo_terrain_height(x + 2.0f, z) - y) + fabsf(geo_terrain_height(x, z + 2.0f) - y) > 0.8f) continue;
            PUT(id, x, z, w ? 0.55f + 0.6f * vg_h01(h + 5u) : 0.8f + 0.45f * vg_h01(h + 5u), 6.2832f * vg_h01(h + 6u), 0.03f) }
    }
    #undef PUT
    return n;
}
// tall herbs, cow parsley and nettles: in drifts where a wood ends, and along the roads, where nobody mows
static float fl__herbs(float x, float z, float edge, float drift) {
    const float d = fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)), verge = vg_smooth(2.3f, 3.0f, d) * vg_smooth(6.5f, 4.2f, d);
    return (0.90f * edge + 0.85f * verge) * vg_smooth(0.36f, 0.56f, drift);
}
static bool fl__at_sea(float x, float z, float y, float level) { return level > -900.0f && y < level + 2.4f && (fmaxf(fabsf(x), fabsf(z)) > 1000.0f || geo_coast(x, z) < 1.0f); }      // (sand)
// what grows by the water comes in patches: a mother plant that has taken root, her children about her, so many in the middle and few at the rim, which is no circle; between two patches nothing. 0: no patch here .. 1: the middle of one.
// size: of the cells in which there is one mother at most (m), often: how many cells have one, seed: another one for each plant
static float fl__patch(float x, float z, float size, float often, uint32_t seed) {
    const int cx = (int)floorf(x / size), cz = (int)floorf(z / size); float best = 0.0f; const float rag = vg_vnoise(x * 0.55f, z * 0.55f, seed + 7u) - 0.5f + 0.6f * (vg_vnoise(x * 1.7f, z * 1.7f, seed + 9u) - 0.5f);
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        const uint32_t h = vg_ih(cx + i, cz + j, seed); if (vg_h01(h) > often) continue;
        const float dx = x - ((float)(cx + i) + 0.15f + 0.7f * vg_h01(h ^ 0x9e3779b9u)) * size, dz = z - ((float)(cz + j) + 0.15f + 0.7f * vg_h01(h ^ 0x51ed270bu)) * size, a = 3.1415927f * vg_h01(h ^ 0x2545f491u), lx = cosf(a) * dx + sinf(a) * dz, lz = (cosf(a) * dz - sinf(a) * dx) * 1.45f;
        const float R = size * (0.22f + 0.40f * vg_h01(h ^ 0x68bc21ebu)), k = 1.0f - sqrtf(lx * lx + lz * lz) / R + 0.75f * rag; if (k > best) best = k;
    }
    return best < 1.0f ? best : 1.0f;
}
static int fl__crop(float x, float z) { for (int i = 0; i < wy_nfield; i++) { const float *f = wy_field[i], dx = x - f[0], dz = z - f[1]; if ((int)f[6] >= WF_CABBAGE && fabsf(f[4] * dx + f[5] * dz) < f[2] && fabsf(f[4] * dz - f[5] * dx) < f[3]) return (int)f[6]; } return 0; }      // what is grown there, of the crops that are things and flowers
static bool fl__corn(float x, float z, float more) { for (int i = 0; i < wy_nfield; i++) { const float *f = wy_field[i], dx = x - f[0], dz = z - f[1]; if ((int)f[6] == WF_GRAIN && fabsf(f[4] * dx + f[5] * dz) < f[2] + more && fabsf(f[4] * dz - f[5] * dx) < f[3] + more) return true; } return false; }
// the flowers of early summer: each has patches of its own, one kind in a patch (NULL: none here, what else grows there has the place). Campion where a wood begins, poppies by the fields and the roads
static const char *fl__flower(float x, float z, float y, bool rim, const r_weather *w) {
    if (w->autumn > 0.3f) return NULL;
    if (rim) return fl__patch(x, z, 13.0f, 0.45f, 641u) > 0.12f ? "tuft campion" : NULL;
    if (y < 40.0f && (fl__corn(x, z, 4.0f) || fabsf(geo_way_dist(x, z, GEO_ROAD, NULL)) < 6.0f) && fl__patch(x, z, 11.0f, 0.55f, 643u) > 0.05f) return "tuft poppy";
    if (vg_h01(vg_ih((int)floorf(x * 3.0f), (int)floorf(z * 3.0f), 649u)) < 0.45f) return NULL;      // (never one kind alone)
    if (fl__patch(x, z, 17.0f, 0.42f, 647u) > 0.10f) return "tuft daisy";
    return fl__patch(x, z, 15.0f, 0.38f, 653u) > 0.10f ? "tuft buttercup" : NULL;
}
// What grows on rock. On ledges and in cracks (hang false): grass, harebells, ferns, cushions of campion, a young tree; on what is steeper (true): ivy down it in patches, ferns and moss where it is damp or turned away from the sun. False: nothing here
static bool fl__on_rock(const Flora *f, const r_veg *g, bool hang, float x, float z, uint32_t h, bool cold, float level, FlInst *o) {
    static const Flora *of; static int ID[12]; if (of != f) { of = f; static const char *const N[12] = { "hang ivy a", "hang ivy b", "hang fern a", "hang fern b", "hang moss", "tuft grass", "tuft grass b", "tuft harebell", "fern a", "campion", "sapling b", "tuft bilberry" }; for (int i = 0; i < 12; i++) ID[i] = fl__named(f, N[i]); }
    const float e = 1.0f, y = geo_terrain_height(x, z), gx = (geo_terrain_height(x + e, z) - geo_terrain_height(x - e, z)) / (2.0f * e), gz = (geo_terrain_height(x, z + e) - geo_terrain_height(x, z - e)) / (2.0f * e), s = sqrtf(gx * gx + gz * gz);
    if (s < (hang ? 0.95f : 0.68f) || s > (hang ? 9.0f : 2.2f) || y > g->treeline + (hang ? 14.0f : 14.0f) || (level > -900.0f && y < level + 0.3f)) return false;
    const float r1 = vg_h01(h ^ 0x68bc21ebu), r2 = vg_h01(h ^ 0x2545f491u), r3 = vg_h01(h ^ 0x7a3b9c15u), r4 = vg_h01(h ^ 0x1234567u);
    const float dmp = geo_damp(x, z), north = gz / s, wet = vg_smooth(-0.35f, 0.75f, north + 1.2f * (dmp >= 0.0f ? dmp - 0.3f : 0.0f) + 1.4f * (vg_vnoise(x * 0.04f, z * 0.04f, 661u) - 0.5f) + (geo_river_dist(x, z, NULL) < 25.0f ? 0.45f : 0.0f));      // (uphill to the south: it looks north. A gorge with a brook in it is damp all over)
    const float drift = vg_vnoise(x * 0.10f, z * 0.10f, 663u), dens = fminf(sqrtf(1.0f + s * s), 3.0f) * (0.25f + 0.75f * fl_under); int id;
    if (hang) {
        const float in_ = fl__patch(x + 0.37f * y, z - 0.29f * y, 15.0f, 0.50f, 667u); if (r1 > dens * (0.13f + 1.10f * fmaxf(in_, 0.0f) + 0.34f * wet * vg_smooth(0.35f, 0.65f, drift))) return false;
        id = in_ > 0.05f && r2 < 0.70f && y < g->treeline ? ID[r3 < 0.6f || s < 1.6f ? 0 : 1] : r2 < 0.45f + 0.3f * wet && !cold ? ID[2 + (r3 > 0.5f)] : ID[4];
    } else {
        if (r1 > dens * 0.95f * (0.20f + 1.6f * vg_smooth(0.30f, 0.70f, drift))) return false;
        id = r2 < 0.46f ? ID[5 + (r3 > 0.5f)] : r2 < 0.60f ? ID[cold ? 6 : 7] : r2 < 0.76f && wet > 0.4f ? ID[cold ? 6 : 8] : r2 < 0.86f && s < 1.2f ? ID[cold ? 5 : 9] : r2 > 0.86f && r2 < 0.866f ? ID[10] : ID[11];
    }
    if (id < 0 || geo_river_dist(x, z, NULL) < 0.4f || geo_burnt(x, z) > 0.3f || wy_yard(x, z) || fl__off_path(x, z) < 0.9f || (wo_nshaft && wo_open(x, z, 0.8f)) || geo_coast(x, z) < 1.0f) return false;
    if (geo_cave_count()) { GeoCavePt cp; if (geo_cave_dist(x, z, &cp) < 2.5f && y < cp.y + cp.h + 1.0f) return false; }
    { const float off = (hang ? id == ID[4] ? 0.10f : 0.34f : 0.12f) / s; x -= off * gx; z -= off * gz; }      // (a little out of the slope, at the same height: the near rock's surface is known by the foot, and half of them was in it)
    *o = (FlInst){ x, z, 0.75f + 0.6f * r4, 0.0f, (float)id, r3 * 6.2831853f, y - 0.03f, -1.0f }; if (!hang && id == ID[9]) o->scale *= 0.55f; o->rad = f->p[id].rr * o->scale;
    if (hang) { o->yaw = atan2f(gx, -gz) + 0.25f * (r2 - 0.5f); { const float E = 2.5f, Gx = geo_terrain_height(x + E, z) - geo_terrain_height(x - E, z), Gz = geo_terrain_height(x, z + E) - geo_terrain_height(x, z - E); o->rad = atanf(2.0f * E / fmaxf(sqrtf(Gx * Gx + Gz * Gz), 0.5f)); } o->need = FL_ON_WALL; o->y = y + 0.05f; }      // (+z of its mesh points out of the slope)
    return true;
}
// The walls of the cenotes and the mouths of the caves, which the height map knows nothing of: rays from the middle of the air to the rock (gd_air), once for each world. Each finds a place: x, y, z, the way out of the wall, how far it leans back, what (0 ivy, 1 ivy, long, 2 and 3 ferns, 4 moss), its size
static float gd_air(const float p[3]); static bool gd_dug(float x, float z);
static float fl_wall[420][7]; static int fl_nwall;
static void fl__wall_ray(const float from[3], const float d[3], float far_, int what, float foot, float size) {
    float p[3], t = 0.0f; if (fl_nwall >= 420) return; for (int i = 0; i < 60; i++) { for (int a = 0; a < 3; a++) p[a] = from[a] + d[a] * t; const float v = gd_air(p); if (v > -0.03f) break; t += fmaxf(-0.7f * v, 0.04f); if (t > far_) return; }
    if (t < 0.2f) return; const float v = gd_air(p), e = 0.12f; float n[3], l = 0.0f; for (int a = 0; a < 3; a++) { float q[3] = { p[0], p[1], p[2] }; q[a] += e; n[a] = v - gd_air(q); l += n[a] * n[a]; } l = sqrtf(l); if (l < 1e-5f) return; for (int a = 0; a < 3; a++) n[a] /= l;      // (out of the rock)
    if (p[1] > geo_terrain_height(p[0], p[2]) - 0.15f || n[1] > 0.9f) return; float h = hypotf(n[0], n[2]), ox = n[0], oz = n[2]; if (h < 0.25f) { if (what > 1) return; ox = -d[0]; oz = -d[2]; }      // (from a roof ivy hangs down free; nothing else holds on there)
    float *o = fl_wall[fl_nwall]; const float long_ = what == 0 ? 3.0f : what == 1 ? 4.6f : 0.6f; if (p[1] - foot < 0.5f * long_) { if (what > 1) return; what = 2 + (what & 1); if (h < 0.25f) return; } else size = fminf(size, (p[1] - foot) / long_);
    o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = atan2f(-ox, oz); o[4] = fmaxf(atan2f(n[1], h), what < 2 ? -0.06f : -0.7f); if (what < 2) o[4] = fminf(o[4], 0.08f); o[5] = (float)what; o[6] = size; fl_nwall++;
}
// What grows on what people have left behind: ivy in curtains that begin at the top of a wall and come down to the ground, ferns and moss in its joints. The walls are the triangles that one bumps into (f->col), in the thing's own space;
// found once for each world, kept as fl_wall is: x, y, z, the way out, how far it leans, what, its size
static float fl_ruin[5000][7]; static int fl_nruin;
static float fl__col_ray(const FlCol *c, const float o[3], const float d[3], float far_, float n[3]) {      // how far it is to the next wall along d (far_: none). For short rays: every triangle over the cells that it crosses is asked
    float best = far_; const float x1 = o[0] + d[0] * far_, z1 = o[2] + d[2] * far_; int a = (int)floorf(fminf(o[0], x1) - c->x0), b = (int)floorf(fmaxf(o[0], x1) - c->x0), e = (int)floorf(fminf(o[2], z1) - c->z0), g = (int)floorf(fmaxf(o[2], z1) - c->z0);
    if (a < 0) a = 0; if (e < 0) e = 0; if (b >= c->nx) b = c->nx - 1; if (g >= c->nz) g = c->nz - 1;
    for (int z = e; z <= g; z++) for (int x = a; x <= b; x++) { const int w = z * c->nx + x; for (int i = c->at[w]; i < c->at[w + 1]; i++) {
        const float *t = &c->tri[c->list[i] * 9], u[3] = { t[3] - t[0], t[4] - t[1], t[5] - t[2] }, v[3] = { t[6] - t[0], t[7] - t[1], t[8] - t[2] }, h[3] = { d[1] * v[2] - d[2] * v[1], d[2] * v[0] - d[0] * v[2], d[0] * v[1] - d[1] * v[0] }, det = u[0] * h[0] + u[1] * h[1] + u[2] * h[2]; if (fabsf(det) < 1e-9f) continue;
        const float s[3] = { o[0] - t[0], o[1] - t[1], o[2] - t[2] }, k = (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]) / det; if (k < 0.0f || k > 1.0f) continue; const float q[3] = { s[1] * u[2] - s[2] * u[1], s[2] * u[0] - s[0] * u[2], s[0] * u[1] - s[1] * u[0] }, m = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det; if (m < 0.0f || k + m > 1.0f) continue;
        const float l = (v[0] * q[0] + v[1] * q[1] + v[2] * q[2]) / det; if (l < 0.0f || l >= best) continue; best = l; if (n) { n[0] = u[1] * v[2] - u[2] * v[1]; n[1] = u[2] * v[0] - u[0] * v[2]; n[2] = u[0] * v[1] - u[1] * v[0]; const float r = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12f, f = n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0.0f ? -1.0f / r : 1.0f / r; for (int j = 0; j < 3; j++) n[j] *= f; } } }
    return best;
}
static bool fl__ruin_put(const FlCol *c, const WyThing *t, const float in[3], const float out[2], int what, float size) {      // in: a place before the wall, out: away from it, both the thing's
    if (fl_nruin >= 5000) return false; const float d[3] = { -out[0], 0.0f, -out[1] }, from[3] = { in[0] + 0.6f * out[0], in[1], in[2] + 0.6f * out[1] }; float n[3]; const float l = fl__col_ray(c, from, d, 1.6f, n); if (l < 0.05f || l > 1.55f || fabsf(n[1]) > 0.75f) return false;
    const float e = what < 2 ? 0.02f : 0.0f, p[3] = { from[0] + d[0] * l + e * out[0], in[1], from[2] + d[2] * l + e * out[1] }, cy = cosf(t->yaw), sy = sinf(t->yaw); const float W[3] = { t->x + t->scale * (p[0] * cy - p[2] * sy), t->y + t->scale * p[1] + p[0] * t->tilt, t->z + t->scale * (p[0] * sy + p[2] * cy) }, h = hypotf(n[0], n[2]) + 1e-6f, nx = (n[0] * cy - n[2] * sy) / h, nz = (n[0] * sy + n[2] * cy) / h;
    if (W[1] < geo_terrain_height(W[0], W[2]) + 0.10f) return false;
    float *o = fl_ruin[fl_nruin++]; o[0] = W[0]; o[1] = W[1]; o[2] = W[2]; o[3] = atan2f(-nx, nz); o[4] = what < 2 ? 0.0f : fminf(fmaxf(atan2f(n[1], h), -0.3f), 0.5f); o[5] = (float)what; o[6] = size; return true;
}
static void fl__ruins_make(const Flora *f) {
    static int of = -1; static float ox; if (of == wy_nthing && (!wy_nthing || ox == wy_thing[0].x)) return; of = wy_nthing; if (wy_nthing) ox = wy_thing[0].x; fl_nruin = 0; const uint64_t t0 = SDL_GetTicks();
    for (int i = 0; i < wy_nthing; i++) {
        const WyThing *t = &wy_thing[i]; const int N = t->name, id = f->thing[N]; if (id < 0 || !f->col[id].n || (N >= WT_RED_A && N <= WT_REDARCH)) continue; const FlCol *c = &f->col[id];      // (none in the desert)
        // how much ivy, and how much fern and moss: the ruins are full of it, the aqueduct has some, a bridge only what likes the damp, a castle that is lived in is kept clean but for its feet
        const float ivy = N == WT_KEEP ? 1.7f : N >= WT_ABBEY_A && N <= WT_ABBEY_C ? 0.70f : N == WT_CURTAIN_A || N == WT_CURTAIN_B || N == WT_CROFT || N == WT_STUMP ? 1.0f : N == WT_STUB || N == WT_PILLAR_A || N == WT_PILLAR_B ? 0.6f : N == WT_BAY_A || N == WT_BAY_B ? 0.85f : (N >= WT_RAMPART_A && N <= WT_TOWER_B) || (N >= WT_TOWER_C && N <= WT_TOWER_F) ? 0.14f : 0.0f, damp = ivy > 0.5f ? 1.0f : N == WT_BRIDGE ? 1.4f : N == WT_BAY_A || N == WT_BAY_B ? 0.8f : ivy > 0.0f || N == WT_BLOCKS_A || N == WT_BLOCKS_B ? 0.35f : 0.0f; if (damp <= 0.0f) continue;
        float *sum = (float *)SDL_malloc((size_t)c->n * 4), all = 0.0f; if (!sum) return;      // (walls only, by their size)
        for (int k = 0; k < c->n; k++) { const float *q = &c->tri[k * 9], u[3] = { q[3] - q[0], q[4] - q[1], q[5] - q[2] }, v[3] = { q[6] - q[0], q[7] - q[1], q[8] - q[2] }, n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] }, a = 0.5f * sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (2.0f * a > 1e-6f && fabsf(n[1]) < 0.5f * 2.0f * a) all += a; sum[k] = all; }
        const uint32_t h0 = vg_hash(61000u + (uint32_t)i * 7919u); const float S = t->scale, m2 = all * S * S; const int nc = ivy > 0.0f ? (int)fminf(ivy * (0.6f + m2 / 60.0f) + vg_h01(h0), 9.0f) : 0, nd = (int)fminf(damp * (2.0f + m2 / 7.0f), 60.0f);
        for (int g = 0; g < nc + nd; g++) {
            const uint32_t h = vg_hash(h0 + (uint32_t)g * 131u); float best[3] = { 0, -1e9f, 0 }, bo[2] = { 0, 0 }; const int tries = g < nc ? 5 : 1;      // (of five places the highest: ivy hangs from the top)
            for (int y = 0; y < tries; y++) {
                const float at = vg_h01(h + 11u * (uint32_t)y) * all; int lo = 0, hi = c->n - 1; while (lo < hi) { const int m = (lo + hi) / 2; if (sum[m] < at) lo = m + 1; else hi = m; } const float *q = &c->tri[lo * 9]; float r1 = vg_h01(h + 11u * (uint32_t)y + 1u), r2 = vg_h01(h + 11u * (uint32_t)y + 2u); if (r1 + r2 > 1.0f) { r1 = 1.0f - r1; r2 = 1.0f - r2; }
                float p[3], n[3]; for (int e = 0; e < 3; e++) p[e] = q[e] + r1 * (q[3 + e] - q[e]) + r2 * (q[6 + e] - q[e]); { const float u[3] = { q[3] - q[0], q[4] - q[1], q[5] - q[2] }, v[3] = { q[6] - q[0], q[7] - q[1], q[8] - q[2] }; n[0] = u[1] * v[2] - u[2] * v[1]; n[2] = u[0] * v[1] - u[1] * v[0]; } const float l = hypotf(n[0], n[2]); if (l < 1e-6f) continue; float o[2] = { n[0] / l, n[2] / l };
                const float a[3] = { p[0] + 0.03f * o[0], p[1], p[2] + 0.03f * o[1] }, b[3] = { p[0] - 0.03f * o[0], p[1], p[2] - 0.03f * o[1] }, da[3] = { o[0], 0, o[1] }, db[3] = { -o[0], 0, -o[1] }; const float fa = fl__col_ray(c, a, da, 1.5f, NULL), fb = fl__col_ray(c, b, db, 1.5f, NULL); if (fmaxf(fa, fb) < 0.9f) continue; if (fb > fa + 0.2f) { o[0] = -o[0]; o[1] = -o[1]; }      // (the free side is outside)
                if (p[1] > best[1]) { memcpy(best, p, sizeof best); bo[0] = o[0]; bo[1] = o[1]; } }
            if (best[1] < -1e8f) continue;
            if (g >= nc) { const float r = vg_h01(h + 91u); const float p[3] = { best[0], best[1] - (r < 0.5f ? 0.6f * vg_h01(h + 95u) : 0.0f), best[2] }; fl__ruin_put(c, t, p, bo, r < 0.55f ? 4 : r < 0.80f ? 2 : 3, (r < 0.55f ? 0.55f + 0.7f * vg_h01(h + 92u) : 0.35f + 0.45f * vg_h01(h + 92u))); continue; }
            const int arms = 5 + (int)(6.0f * fminf(ivy, 1.0f) * vg_h01(h + 71u)); const float ax = -bo[1], az = bo[0], wide = 0.36f + 0.16f * vg_h01(h + 72u);
            for (int k = 0; k < arms; k++) {                    // one plant: arms side by side, longest in the middle
                const float u = ((float)k - 0.5f * (float)(arms - 1)) * 1.7f * wide / S, r = vg_h01(h + 200u + (uint32_t)k * 3u), mid = 1.0f - fabsf(2.0f * (float)k / (float)(arms - 1) - 1.0f); float p[3] = { best[0] + ax * u, best[1], best[2] + az * u }, left = (1.5f + 9.0f * (0.35f + 0.65f * mid) * (0.35f + 0.65f * r)) / S;
                { const float top[3] = { p[0] + 0.10f * bo[0], p[1], p[2] + 0.10f * bo[1] }, in[3] = { -bo[0], 0, -bo[1] }; float y = 0.0f; for (int e = 0; e < 8; e++) { const float q[3] = { top[0], top[1] + 0.35f * (float)(e + 1), top[2] }; if (fl__col_ray(c, q, in, 0.6f, NULL) >= 0.6f) break; y = 0.35f * (float)(e + 1); } p[1] += y * (0.55f + 0.45f * r); }      // (up to the wall's edge, wherever that is here)
                for (int e = 0; e < 7 && left > 0.5f; e++) {
                    const bool long_ = r < 0.35f && e == 0; const float L = (long_ ? 4.6f : 3.0f); const float o[3] = { p[0] + 0.16f * bo[0], p[1] - 0.05f, p[2] + 0.16f * bo[1] }, down[3] = { 0, -1, 0 }; float room = fl__col_ray(c, o, down, L, NULL); { const float cy = cosf(t->yaw), sy = sinf(t->yaw), wx = t->x + S * (o[0] * cy - o[2] * sy), wz = t->z + S * (o[0] * sy + o[2] * cy), wy = t->y + S * o[1] + o[0] * t->tilt; room = fminf(room, (wy - geo_terrain_height(wx, wz)) / S + 0.3f); }
                    float size = fminf(fminf(room, left) * S / L, 1.05f); if (size < 0.22f) break; if (!fl__ruin_put(c, t, p, bo, long_ ? 1 : 0, fmaxf(size * (0.85f + 0.25f * vg_h01(h + 300u + (uint32_t)(k * 8 + e))), 0.24f))) break; const float step = 0.62f * size * L / S; p[1] -= step; left -= step; } } }
        SDL_free(sum); }
    SDL_Log("ivy on the ruins: %d plants, %d ms", fl_nruin, (int)(SDL_GetTicks() - t0));
}
static void fl__walls_make(void) {
    static uint32_t of; uint32_t k = 1u + (uint32_t)geo_cave_count() * 7u + (uint32_t)wo_ncen; const GeoCavePt *q = geo_cave_points(); for (int i = 0; i < geo_cave_count(); i++) k = vg_hash(k ^ (uint32_t)(int)(q[i].x * 16.0f) ^ (uint32_t)(int)(q[i].z * 16.0f) * 31u); for (int i = 0; i < wo_ncen; i++) k = vg_hash(k ^ (uint32_t)(int)(wo_cen[i][0] * 16.0f));
    if (of == k) return; of = k; fl_nwall = 0;
    for (int c = 0; c < wo_ncen; c++) { const float *w = wo_cen[c]; for (int i = 0; i < 230; i++) {
        const uint32_t h = vg_hash(26000u + 977u * (uint32_t)c + (uint32_t)i); const float a = 6.2831853f * vg_h01(h), u = vg_h01(h + 1u), r2 = vg_h01(h + 2u), r3 = vg_h01(h + 3u); const bool roof = i % 7 == 0; const float r = roof ? w[5] + 0.3f + 2.2f * u : 0.0f, up = roof ? 1.0f : 0.0f;
        const float from[3] = { w[0] + r * cosf(a), roof ? w[2] + 2.5f : w[2] + 0.4f + (w[4] - w[2] - 0.6f) * sqrtf(u), w[1] + r * sinf(a) }, d[3] = { roof ? 0.02f * cosf(a) : cosf(a), up, roof ? 0.02f * sinf(a) : sinf(a) }; const float drift = 0.5f + 0.5f * sinf(3.0f * a + 1.7f * (float)c + 2.0f * u);
        fl__wall_ray(from, d, 18.0f, roof || r2 < 0.40f * drift ? (r3 < 0.5f ? 0 : 1) : r2 < 0.72f ? 2 + (r3 < 0.4f) : 4, w[2], 0.65f + 0.6f * vg_h01(h + 4u)); } }
    for (int i = 0; i + 1 < geo_cave_count(); i++) for (int end = 0; end < 2; end++) {
        const GeoCavePt *a = &q[end ? i + 1 : i], *b = &q[end ? i : i + 1]; if (q[i + 1].start || (end ? i + 2 < geo_cave_count() && !q[i + 2].start : !q[i].start && i > 0) || gd_dug(a->x, a->z) || (wo_arch[4] > 0.5f && hypotf(a->x - wo_arch[0], a->z - wo_arch[1]) < 40.0f)) continue;
        const float L = hypotf(b->x - a->x, b->z - a->z) + 1e-3f, ux = (b->x - a->x) / L, uz = (b->z - a->z) / L; if (geo_terrain_height(a->x, a->z) > a->y + a->h + 5.0f) continue;      // (an end deep in the hill)
        for (int j = 0; j < 34; j++) { const uint32_t h = vg_hash(29000u + 577u * (uint32_t)(2 * i + end) + (uint32_t)j); const float t = -2.0f + 10.0f * vg_h01(h), g = (vg_h01(h + 1u) - 0.5f) * 3.6f, r2 = vg_h01(h + 2u), in_ = vg_smooth(7.0f, 2.0f, t); if (vg_h01(h + 5u) > 0.25f + 0.75f * in_) continue;
            const float f = fminf(fmaxf(t / L, 0.0f), 1.0f), from[3] = { a->x + ux * t, a->y + (b->y - a->y) * f + 0.45f * a->h, a->z + uz * t }, d[3] = { -uz * sinf(g) - 0.02f * ux, cosf(g), ux * sinf(g) - 0.02f * uz };
            fl__wall_ray(from, d, 9.0f, cosf(g) > 0.5f && r2 < 0.75f * in_ ? 0 : r2 < 0.6f ? 2 + (r2 < 0.25f) : 4, a->y, 0.40f + 0.45f * vg_h01(h + 4u)); }
    }
    SDL_Log("gpu2: %d plants on the walls of caves and cenotes", fl_nwall);
}
static int fl__floor(Flora *f, const r_veg *g, const r_weather *w, const float cam[3], float reach, float level, const float *clear, int n) {
    static const struct { float cell, r; const char *a, *b; } K[FF_KINDS] = { { 1.9f, 17.0f, "litter a", "litter b" }, { 14.0f, 90.0f, "log a", "log b" }, { 11.0f, 60.0f, "stump", "stump" }, { 2.6f, 14.0f, "agaric", "bolete" }, { 2.4f, 45.0f, "foxglove", "foxglove" }, { 5.0f, 130.0f, "deer a", "deer b" }, { 1.1f, 80.0f, "reeds a", "reeds b" }, { 2.2f, 60.0f, "lilies", "lilies" }, { 26.0f, 170.0f, "thrown a", "thrown b" }, { 23.0f, 380.0f, "snag a", "snag b" }, { 5.0f, 34.0f, "branches", "branches" }, { 2.7f, 130.0f, "sapling a", "sapling b" }, { 1.45f, 42.0f, "parsley", "nettles" }, { 19.0f, 210.0f, "thrown great", "thrown log" }, { 27.0f, 420.0f, "snag hollow", "snag hollow" },
        { 9.0f, 130.0f, "driftwood a", "driftwood b" }, { 2.1f, 13.0f, "shells", "starfish" }, { 1.7f, 48.0f, "wrack", "wrack" }, { 1.25f, 62.0f, "marram", "marram" }, { 2.3f, 48.0f, "kelp a", "kelp b" }, { 1.6f, 24.0f, "starfish", "shells" }, { 0.85f, 28.0f, "tuft grass", "tuft grass b" }, { 1.15f, 46.0f, "tuft grass", "tuft grass b" }, { 1.9f, 75.0f, "hang ivy a", "hang ivy b" } };
    const int needles = fl__named(f, "needles"); const bool cold = w->bare > 0.6f || w->lying > 0.4f;
    for (int k = 0; k < FF_KINDS; k++) {
        const int ida = fl__named(f, K[k].a), idb = fl__named(f, K[k].b); const float C = K[k].cell, R = K[k].r * reach;
        if (ida < 0 || idb < 0 || ((k == FF_GREAT || k == FF_HULK) && fl_oldw[3] < 0.5f)) continue;
        if ((k == FF_LITTER && (w->lying > 0.5f || SDL_getenv("FL_NOLITTER"))) || (k == FF_MUSH && (cold || (w->autumn < 0.2f && w->wet < 0.3f))) || (k == FF_FOX && (cold || w->autumn > 0.4f)) || (k == FF_HERB && cold) || (k == FF_LILY && (cold || w->ice > 0.1f)) || ((k == FF_REED || k == FF_LILY) && level < -900.0f)) continue;
        if (k == FF_TUFT && (w->lying > 0.4f || w->bare > 0.6f)) continue;
        if (k >= FF_DRIFT && k < FF_TUFT && (level < -900.0f || fmaxf(fabsf(cam[0]), fabsf(cam[2])) < 900.0f || (k >= FF_KELP && cam[1] > level) || (w->lying > 0.5f && k < FF_KELP))) continue;      // (the sea is far, or one is not under it)
        for (int cz = (int)floorf((cam[2] - R) / C); cz <= (int)floorf((cam[2] + R) / C); cz++) for (int cx = (int)floorf((cam[0] - R) / C); cx <= (int)floorf((cam[0] + R) / C); cx++) {
            uint32_t h = vg_ih(cx, cz, 91u + (uint32_t)(k == FF_HERB ? 60 : k > FF_HERB ? k - 1 : k)); float px = ((float)cx + 0.1f + 0.8f * vg_h01(h)) * C, pz = ((float)cz + 0.1f + 0.8f * vg_h01(h * 747796405u + 1u)) * C, dx = px - cam[0], dz = pz - cam[2];
            if (dx * dx + dz * dz > R * R || n >= FL_MAX || fmaxf(fabsf(px), fabsf(pz)) > 0.5f * geo_terrain_world() - 2.0f) continue;      // (nothing past the edge of the world)
            if (clear && px > clear[0] && px < clear[2] && pz > clear[1] && pz < clear[3]) continue;
            if (geo_erg_at(px, pz) > 0.25f && geo_terrain_height(px, pz) > -2.5f && !(k == FF_REED && geo_oasis(0)[2] > 0.0f && (hypotf(px - geo_oasis(0)[0], pz - geo_oasis(0)[1]) < 16.0f || (geo_oasis(1)[2] > 0.0f && geo_oasis_at(1, px, pz) < 20.0f)))) continue;      // (the desert has its own few: fl__desert)
            const float r1 = vg_h01(h ^ 0x68bc21ebu), r2 = vg_h01(h ^ 0x2545f491u), r3 = vg_h01(h ^ 0x7a3b9c15u), r4 = vg_h01(h ^ 0x1234567u); float y, turn = r3 * 6.2831853f; int id = r2 < 0.5f ? ida : idb;
            if (k >= FF_LEDGE) { FlInst *o = &f->all[n]; if (fl__on_rock(f, g, k == FF_HANG, px, pz, h, cold, level, o)) n++; continue; }      // on steep ground, where no grass is
            if (k == FF_TUFT) {                                              // painted tufts among the blades of the meadows, sedge on wet banks, bilberries where a wood is light. Each flower has patches and places of its own (after Miriquidi's plants.c: docs/ROADMAP-MIRIQUIDI.md)
                const float wood = fl_wood(px, pz), clump = vg_vnoise(px * 0.13f, pz * 0.13f, 400u), fine = vg_vnoise(px * 0.8f, pz * 0.8f, 403u), river = geo_river_dist(px, pz, NULL); y = geo_terrain_height(px, pz);
                const int crop = fl__crop(px, pz);
                if (crop == WF_FLAX || crop == WF_ORCHARD) {      // flax in flower, close as a fur (its flowers open in the morning and have fallen by the evening: new ones the next day); daisies and buttercups under the fruit trees
                    const bool fx = crop == WF_FLAX; if (fx ? w->autumn > 0.4f : r1 > 0.42f || w->autumn > 0.5f) continue; const char *what = fx ? "tuft flax" : r2 < (w->bloom > 0.5f ? 0.80f : 0.45f) ? "tuft daisy" : r2 < 0.8f ? "tuft buttercup" : "tuft grass"; const int id_ = fl__named(f, what); if (id_ < 0) continue;
                    for (int e = 0; e < (fx ? 4 : 1) && n < FL_MAX; e++) { const float ex = fx ? 0.42f * (float)(e & 1) : 0.0f, ez = fx ? 0.42f * (float)(e >> 1) : 0.0f, X = px + ex, Z = pz + ez; if (fx && fl__crop(X, Z) != WF_FLAX) continue; FlInst *o = &f->all[n++]; *o = (FlInst){ X, Z, (fx ? 1.0f : 0.8f) + 0.35f * vg_h01(h + 7u + (uint32_t)e), 0.0f, (float)id_, 6.2831853f * vg_h01(h + 17u + (uint32_t)e), geo_terrain_height(X, Z) - 0.02f, -1.0f }; o->rad = f->p[id_].rr * o->scale; }
                    continue;
                }
                if (river < 0.25f || y > g->treeline || (level > -900.0f && y < level - 0.40f) || r1 > (0.40f + 1.0f * fine) * (0.35f + 0.65f * fl_under) || fl__off_path(px, pz) < 0.9f || wy_yard(px, pz) || geo_burnt(px, pz) > 0.3f || (wo_nshaft && wo_open(px, pz, 0.6f)) || fl__at_sea(px, pz, y, level)) continue;
                const float s = 0.9f, gx = geo_terrain_height(px + s, pz) - geo_terrain_height(px - s, pz), gz = geo_terrain_height(px, pz + s) - geo_terrain_height(px, pz - s); if (gx * gx + gz * gz > 1.1f) continue;
                const float n_ = vg_vnoise(px * 0.055f, pz * 0.055f, 405u) + 0.4f * (vg_vnoise(px * 0.35f, pz * 0.35f, 406u) - 0.5f); const bool shade = wood > 0.56f, rim = wood > 0.47f && !shade, lake = level > -900.0f && y < level + 1.5f, bank = river < 1.6f || lake; const char *what = NULL;
                if (level > -900.0f && y > level + 1.5f && y < level + 3.2f) continue;      // (a lake's sand)
                if (lake) { const float in_ = fl__patch(px, pz, 11.0f, 0.42f, 611u) - 0.9f * vg_smooth(0.5f, 1.5f, y - level); if (r1 > 2.2f * in_ || fl__patch(px, pz, 15.0f, 0.40f, 613u) > 0.35f) continue; }      // (sedge: some patches with their feet in the water, thinner up the bank; where the reeds are thick they have the place)
                if (bank) { what = "tuft sedge"; if (!lake || y > level + 0.15f) { const float mg = fl__patch(px, pz, 6.0f, 0.55f, 631u), fg = fl__patch(px, pz, 5.0f, 0.50f, 637u); if (w->autumn < 0.5f && mg > 0.15f && r2 < 0.75f) what = "tuft marigold"; else if (w->autumn < 0.5f && fg > 0.15f && r2 < 0.75f) what = "tuft forget"; else if (!lake && r2 > 0.80f) what = "fern a"; } }
                else if (shade) { if (clump < 0.60f) continue; what = "tuft bilberry"; }
                else if (r4 < 0.06f + 0.55f * fmaxf(clump - 0.45f, 0.0f) && w->autumn < 0.6f) what = fl__flower(px, pz, y, rim, w) ? fl__flower(px, pz, y, rim, w) : rim ? (n_ > 0.5f ? "tuft goldenrod" : "tuft harebell") : n_ > 0.58f ? "tuft knapweed" : n_ > 0.44f ? "tuft yarrow" : "tuft harebell";
                if (what) id = fl__named(f, what); if (id < 0) continue;
            } else if (k >= FF_DRIFT) {                                             // by the sea: what the last high water has left lies along one line, the dunes' grass stands behind it, the kelp on the bed
                y = geo_terrain_height(px, pz); const float u = y - level; if (k >= FF_KELP ? (u > (k == FF_BED ? -0.9f : -1.7f) || u < (k == FF_BED ? -14.0f : -10.0f)) : (u < -0.2f || u > 6.5f)) continue; if (fmaxf(fabsf(px), fabsf(pz)) < 1000.0f || geo_river_dist(px, pz, NULL) < 2.0f) continue;
                bool sea = false; for (int a = 0; a < 6 && !sea; a++) sea = geo_coast(px + 75.0f * cosf(1.0472f * (float)a), pz + 75.0f * sinf(1.0472f * (float)a)) < 0.80f; if (!sea) continue;
                const float drift = vg_vnoise(px * 0.045f, pz * 0.045f, 83u), ex = geo_terrain_height(px + 1.0f, pz) - geo_terrain_height(px - 1.0f, pz), ez = geo_terrain_height(px, pz + 1.0f) - geo_terrain_height(px, pz - 1.0f), sl = ex * ex + ez * ez;
                if (sl > (k == FF_MARRAM ? 1.0f : k == FF_KELP ? 4.0f : k == FF_BED ? 1.0f : 0.25f)) continue;
                if (k == FF_BED && r1 > 0.12f + 0.75f * drift) continue; if (k == FF_BED && r4 > 0.72f) { const int wr = fl__named(f, "wrack"); if (wr >= 0) id = wr; }      // (what lives on the bed: starfish, shells, low weed)
                if (k == FF_DRIFT && (u < 0.35f || u > 1.3f || r1 > 0.45f)) continue; if (k == FF_SHELL && (u < 0.0f || u > 0.75f || r1 > 0.55f)) continue;
                if (k == FF_WRACK && (fabsf(u - 0.52f - 0.10f * (drift - 0.5f)) > 0.075f || r1 > 0.35f + drift)) continue;
                if (k == FF_MARRAM && (u < 1.2f || r1 > 2.6f * (drift - 0.36f) * vg_smooth(1.2f, 2.2f, u) * (1.0f - vg_smooth(4.5f, 6.5f, u)))) continue;
                if (k == FF_KELP && r1 > 1.9f * (drift - 0.40f)) continue;
                if (k == FF_SHELL && r2 < 0.80f) id = ida; if (k == FF_KELP && u > -3.6f) id = idb; if (k == FF_KELP && id == ida && u > -5.0f) id = idb;
                if (k == FF_WRACK) turn = atan2f(-ex, ez) + 0.5f * (r3 - 0.5f); if (k == FF_SHELL || k == FF_BED) y += k == FF_BED ? 0.03f : 0.015f;      // (flat things: a ripple in the sand must not bury them)
            } else if (k == FF_REED || k == FF_LILY) {                                              // by the water: in stands, where the ground is flat enough
                const float drift = vg_vnoise(px * 0.035f, pz * 0.035f, 61u); GeoRiverPt q; float e = geo_river_dist(px, pz, &q); const bool slow = e < 2.0f && q.slow && q.y > level + 0.05f, riv = e < 2.0f && q.y > level + 0.3f && !slow; const float lv = slow ? q.y : level;      // (a slow river: as by a lake, at its own level)
                if (riv && (q.lava || (q.pond && q.pond != GEO_POND_GREEN))) continue;       // (nothing grows in mud or in melt water)
                const bool lake = !riv; const float in_ = lake ? fl__patch(px, pz, k == FF_LILY ? 13.0f : 15.0f, k == FF_LILY ? 0.36f : 0.40f, k == FF_LILY ? 617u : 613u) + (slow ? k == FF_LILY ? 0.16f * vg_smooth(-4.0f, -1.0f, e) : 0.10f : 0.0f) : 0.0f; const bool petal = k == FF_LILY && lake && r1 > 2.4f * in_ && r1 < 1.2f * fl__patch(px, pz, 8.0f, 0.45f, 673u) + 0.5f && fl__patch(px, pz, 8.0f, 0.45f, 673u) > 0.1f; if (petal) { const int p_ = fl__named(f, w->autumn > 0.4f ? "petals autumn" : "petals"); if (p_ < 0) continue; id = p_; }
                if (lake ? r1 > 2.4f * in_ && !petal : drift < (k == FF_LILY ? 0.60f : 0.47f) - (q.pond ? 0.10f : 0.0f)) continue;      // (on a lake: patches, fl__patch)
                y = geo_terrain_height(px, pz);
                if (k == FF_REED) { if (riv ? (e < -0.35f || e > 0.55f || q.slope > 0.06f || r1 > 0.8f) : (y < lv - 1.05f || y > lv + 0.22f || r1 > 2.4f * (in_ - 0.5f * vg_smooth(0.55f, 1.05f, lv - y)))) continue; if (riv && r1 > 0.45f + 2.6f * (drift - 0.47f)) continue;
                } else if (riv && q.pond) { if (y > q.y - 0.35f || y < q.y - 1.6f || r1 > 0.45f) continue;
                } else if (riv || y > lv - 0.30f || y < lv - 2.2f || fl__patch(px, pz, 15.0f, 0.40f, 613u) > 0.30f) continue;
                if (!riv && geo_coast(px, pz) < 1.0f) continue;               // (nor by the salt sea)
                if (!riv && !slow) {                                                  // (not in the surf: where the wind has a long way over open water, waves break)
                    int open_ = 0; for (int a = 0; a < 8; a++) { const float c = cosf(0.785398f * (float)a), s = sinf(0.785398f * (float)a); if (geo_terrain_height(px + 45.0f * c, pz + 45.0f * s) < level - 1.0f && geo_terrain_height(px + 110.0f * c, pz + 110.0f * s) < level - 1.0f) open_++; }
                    if (open_ >= (k == FF_LILY ? 2 : 3)) continue;
                }
                if (k == FF_LILY) y = (riv ? q.y : lv) + 0.024f;      // (flat on it: at 7 cm their mirror image was a hand away from them)
            } else if (k == FF_DEER) {                                       // two to five together, where a meadow meets the woods
                const float G = 62.0f; const int gx = (int)floorf(px / G), gz = (int)floorf(pz / G); const uint32_t q = vg_ih(gx, gz, 311u);
                const float mx = ((float)gx + 0.2f + 0.6f * vg_h01(q)) * G, mz = ((float)gz + 0.2f + 0.6f * vg_h01(q ^ 0x9e3779b9u)) * G, wd = fl_wood(mx, mz), far_ = (px - mx) * (px - mx) + (pz - mz) * (pz - mz);
                if (w->rain > 0.5f || vg_h01(q ^ 0x51ed270bu) > 0.7f || wd < 0.30f || wd > 0.60f || far_ > 90.0f || r1 > 0.42f || pl_walled(px, pz) || pl_walled(mx, mz) || fl_wood(px, pz) > 0.54f || geo_river_dist(px, pz, NULL) < 1.5f) continue;
                y = geo_terrain_height(px, pz); const float ex = geo_terrain_height(px + 1.5f, pz) - geo_terrain_height(px - 1.5f, pz), ez = geo_terrain_height(px, pz + 1.5f) - geo_terrain_height(px, pz - 1.5f);
                if (y < 1.0f || y > g->treeline || ex * ex + ez * ez > 1.7f) continue;
                id = r2 > 0.82f ? fl__named(f, "deer c") : idb; if (id < 0) id = ida;
                turn = 6.2831853f * vg_h01(q ^ 0x2545f491u) + 2.2f * (r3 - 0.5f);      // (they face about the same way: into the wind)
            } else {
                const float wood = fl_wood(px, pz), in = vg_smooth(0.50f, 0.58f, wood), edge = in * (1.0f - vg_smooth(0.58f, 0.64f, wood)), drift = vg_vnoise(px * 0.11f, pz * 0.11f, 71u + (uint32_t)k);
                const float old = in > 0.0f ? fl_old(px, pz) : 0.0f; const bool gap = old > 0.5f && fl__gap(px, pz);
                const float want = old > 0.5f ? (k == FF_LITTER ? 0.95f : k == FF_LOG ? 0.70f : k == FF_STUMP ? 0.10f : k == FF_MUSH ? 0.60f * vg_smooth(0.40f, 0.60f, drift) : k == FF_THROWN ? 0.35f : k == FF_SNAG ? 0.50f : k == FF_BRANCH ? 0.85f : k == FF_SAPLING ? (gap ? 0.75f : 0.10f) : k == FF_HERB ? (gap ? 0.45f : 0.04f) : k == FF_GREAT ? (gap ? 0.95f : 0.30f) : k == FF_HULK ? 0.42f : (gap ? 0.5f : 0.0f)) * (k == FF_MUSH || k == FF_HULK || k == FF_GREAT ? 1.0f : in)
                    : k >= FF_GREAT ? 0.0f : k == FF_LITTER ? 0.85f * in : k == FF_LOG ? 0.42f * in : k == FF_STUMP ? 0.28f * in : k == FF_MUSH ? 0.30f * in * vg_smooth(0.45f, 0.65f, drift) : k == FF_THROWN ? 0.42f * in * vg_smooth(0.56f, 0.62f, wood) : k == FF_SNAG ? 0.38f * in : k == FF_BRANCH ? 0.55f * in : k == FF_SAPLING ? 0.62f * in * vg_smooth(0.52f, 0.68f, vg_vnoise(px * 0.045f, pz * 0.045f, 81u)) + 0.05f * in : k == FF_HERB ? fl__herbs(px, pz, edge, drift) : 0.60f * edge * vg_smooth(0.50f, 0.70f, drift);      // (young trees where an old one fell: the light comes in there)
                const float lap = (k == FF_LOG || k == FF_BRANCH) && level > -900.0f && in < 0.5f && fmaxf(fabsf(px), fabsf(pz)) < 1000.0f ? geo_terrain_height(px, pz) - level : -1.0f; const bool cast = lap > 0.42f && lap < 0.95f;      // (what the lake has thrown up)
                if (r1 > fmaxf(want, cast ? (k == FF_LOG ? 0.65f : 0.50f) : 0.0f) * (k == FF_GREAT || k == FF_HULK || k == FF_THROWN || k == FF_SNAG ? 1.0f : 0.35f + 0.65f * fl_under)) continue;
                y = geo_terrain_height(px, pz);
                if (old > 0.5f && k != FF_LITTER && k != FF_MUSH && k != FF_BRANCH && fl__great_near(px, pz) < (k == FF_GREAT || k == FF_HULK ? 3.4f : 1.9f)) continue;
                if (k == FF_MUSH && geo_coast(px, pz) < 1.0f) continue;      // (they belong to the woods inland)
                if (y > g->treeline - 4.0f || y < 0.4f || geo_burnt(px, pz) > 0.3f || geo_river_dist(px, pz, NULL) < 0.6f || (k != FF_LITTER && fl__off_path(px, pz) < (k == FF_THROWN ? 1.0f : 0.8f)) || wy_yard(px, pz) || (wo_nshaft && wo_open(px, pz, 0.6f))) continue;
                const float s = 1.2f, gx = geo_terrain_height(px + s, pz) - geo_terrain_height(px - s, pz), gz = geo_terrain_height(px, pz + s) - geo_terrain_height(px, pz - s);
                if (k == FF_SAPLING && geo_pond_count() && geo_pond_dist(px, pz, NULL) < 8.0f) continue;      // (they would hide the pond)
                if (gx * gx + gz * gz > (k == FF_LITTER || k == FF_SAPLING ? 5.0f : 2.2f)) continue;
                if (cast) { const int d = fl__named(f, r2 < 0.5f ? "driftwood a" : "driftwood b"); if (d >= 0) id = d; }
                if (k == FF_SAPLING) id = vg_vnoise(px * 0.0032f, pz * 0.0032f, 23u) + (y - 18.0f) * 0.012f > 0.52f ? idb : cold ? -1 : ida;
                if (id < 0) continue;
                if (k == FF_LITTER && needles >= 0 && vg_vnoise(px * 0.0032f, pz * 0.0032f, 23u) + (y - 18.0f) * 0.012f > 0.56f) id = needles;      // (= fl__pick: where pine and spruce stand)
                if ((k == FF_LOG || k == FF_THROWN || k == FF_GREAT) && gx * gx + gz * gz > 0.02f) turn = atan2f(-gx, gz) + 0.5f * (r3 - 0.5f);      // (a trunk comes to rest across the slope)
            }
            FlInst *o = &f->all[n++];
            o->x = px; o->z = pz; o->scale = 0.75f + 0.5f * r4; o->rad = k == FF_LILY ? -1.0f : f->p[id].rr * o->scale; o->id = (float)id; o->yaw = turn; o->y = y + (k == FF_LILY ? 0.0f : k == FF_LITTER ? 0.025f : k == FF_LOG ? -0.10f * f->p[id].height : -0.02f);
            if (k == FF_TUFT) o->scale = 0.95f + 0.65f * r4;
            if (k == FF_GREAT || k == FF_HULK) o->scale = 0.85f + 0.3f * r4;
            if (k == FF_THROWN || k == FF_GREAT) {      // (it lies as the slope does, on whatever is highest under it; over a hollow it would hang in the air: none there)
                const float R_ = f->p[id].radius * o->scale, c = cosf(turn), s = sinf(turn); float g[9], up = -1e9f, gap = 0.0f; for (int e = 0; e < 9; e++) { const float d = R_ * 0.92f * ((float)e - 4.0f) / 4.0f; g[e] = wy_mesh(px + d * c, pz + d * s); }
                const float tilt = (g[7] + g[8] - g[0] - g[1]) / (2.0f * R_ * 0.92f * 1.75f); for (int e = 0; e < 9; e++) up = fmaxf(up, g[e] - tilt * R_ * 0.92f * ((float)e - 4.0f) / 4.0f); for (int e = 0; e < 9; e++) gap = fmaxf(gap, up + tilt * R_ * 0.92f * ((float)e - 4.0f) / 4.0f - g[e]);
                if (gap > 0.62f) { n--; continue; } o->rad = tilt; o->y = up - 0.45f * gap; }
            o->need = -1.0f;
            if (k == FF_GREAT && id == idb) {                    // young trees that have come up on the rotting trunk: there they are out of the leaves and have the first light
                const float c = cosf(turn), s = sinf(turn), L = f->p[id].radius * o->scale, tilt = o->rad, up = 1.10f * o->scale, ty = o->y; const int sp = cold ? fl__named(f, "sapling b") : r1 < 0.4f ? fl__named(f, "sapling b") : fl__named(f, "sapling a");
                for (int i = 0; i < 5 && n < FL_MAX && sp >= 0; i++) { const uint32_t q = vg_hash(h + 60u + (uint32_t)i); const float t = (vg_h01(q) - 0.5f) * 1.5f * L; if (geo_pond_count() && geo_pond_dist(px + t * c, pz + t * s, NULL) < 3.0f) continue; FlInst *b = &f->all[n++]; b->scale = 0.35f + 0.55f * vg_h01(q + 1u); b->x = px + t * c; b->z = pz + t * s; b->y = ty + tilt * t + up * (0.86f - 0.12f * t / L); b->rad = f->p[sp].rr * b->scale; b->id = (float)sp; b->yaw = 6.28f * vg_h01(q + 2u); b->need = -1.0f; }
            }
        }
    }
    if (SDL_getenv("FL_COUNT")) for (int q = 0; q < f->np; q++) { int c = 0, at = 0; for (int i = 0; i < n; i++) if ((int)f->all[i].id == q) { c++; at = i; } if (c && strchr("dskwmpnth", f->p[q].name[0])) SDL_Log("count %s %d, last at %.1f %.1f %.1f", f->p[q].name, c, (double)f->all[at].x, (double)f->all[at].y, (double)f->all[at].z); }
    return n;
}
static void fl__make(Flora *f, const r_veg *g, const r_weather *season, float level, float decor, float far_, const float cam[3], float Rt, float Rb, float sc, bool painted, const float *clear) {      // everything that stands around the camera
    const float Ct = 7.0f, Cb = 3.2f;
    const float *key = f->key;
    int n = 0;
    if (!painted) for (int i = 0; i < wy_nthing && n < FL_MAX; i++) {        // what people have built: first, for the list has an end, and with the foliage slider far up its last ones, the houses, were not in it any more
        const WyThing *t = &wy_thing[i]; const float dx = t->x - cam[0], dz = t->z - cam[2], far2 = t->far_ * (0.6f + 0.4f * decor) * far_; int id = f->thing[t->name]; if (id < 0 || dx * dx + dz * dz > far2 * far2) continue;
        if (t->name == WT_CROP && (dx * dx + dz * dz + (t->y - cam[1]) * (t->y - cam[1]) < 58.0f * 58.0f || season->bare > 0.5f || season->bloom > 0.5f)) continue;      // (nearer, the blades themselves stand there)
        if (t->name >= WT_HEDGE_A || t->name == WT_VINES) {      // (hedges, fruit trees and vines go with the seasons)
            if (season->bloom > 0.5f && (t->name == WT_HEDGE_B || f->white[id] != id)) id = t->name == WT_HEDGE_B ? (f->bloom[2] >= 0 ? f->bloom[2] : id) : f->white[id]; else if (season->bare > 0.5f && f->bare[id] >= 0) id = f->bare[id]; else if (season->autumn > 0.25f) id = f->ripe[id]; }
        if ((t->name == WT_CABBAGES || t->name == WT_WINDFALLS || t->name == WT_BASKETS || t->name == WT_LADDER || t->name == WT_FURROWS) && (season->bare > 0.5f || season->lying > 0.4f || (season->bloom > 0.5f && t->name != WT_CABBAGES && t->name != WT_FURROWS))) continue;      // (no apples in blossom time)
        FlInst *o = &f->all[n++]; o->x = t->x; o->z = t->z; o->scale = t->scale; o->rad = t->name >= WT_HEDGE_A ? f->p[id].rr * t->scale : t->tilt; o->id = (float)id; o->yaw = t->yaw; o->y = t->y; o->need = t->name == WT_BOAT ? -400.0f : t->name == WT_WHEEL ? -200.0f : t->name == WT_SAILS ? -300.0f : f->live[id] && f->big[id] == 10 ? -900.0f : -1.0f;      // (a wheel turns: tree.vert)
    }
    if (!painted && decor > 0.02f) {
        fl__walls_make(); static const char *const N[5] = { "hang ivy a", "hang ivy b", "hang fern a", "hang fern b", "hang moss" }; int id[5]; for (int i = 0; i < 5; i++) id[i] = fl__named(f, N[i]); const float R = 70.0f * (0.5f + 0.5f * decor) * far_;
        for (int i = 0; i < fl_nwall && n < FL_MAX; i++) { const float *o = fl_wall[i], dx = o[0] - cam[0], dz = o[2] - cam[2]; const int w = (int)o[5]; if (dx * dx + dz * dz > R * R || id[w] < 0 || (w > 1 && w < 4 && season->bare > 0.6f)) continue; f->all[n++] = (FlInst){ o[0], o[2], o[6], o[4], (float)id[w], o[3], o[1], FL_ON_WALL - 100.0f }; }
        fl__ruins_make(f); const float Ri = 170.0f * (0.4f + 0.6f * decor) * far_;      // (ivy is seen from afar: a wall must not lose it while one looks on)
        for (int i = 0; i < fl_nruin && n < FL_MAX; i++) { const float *o = fl_ruin[i], dx = o[0] - cam[0], dz = o[2] - cam[2]; const int w = (int)o[5]; const float r_ = w < 2 ? Ri : R; if (dx * dx + dz * dz > r_ * r_ || id[w] < 0 || (w > 1 && w < 4 && season->bare > 0.6f)) continue; f->all[n++] = (FlInst){ o[0], o[2], o[6], o[4], (float)id[w], o[3], o[1], FL_ON_WALL - 100.0f }; }
    }
    n = fl__desert(f, cam, n, decor, far_);
    const int spire = fl__named(f, "spruce f"), dwarf = fl__named(f, "dwarf pine"), tall = fl__named(f, "spruce d");
    for (int kd = 0; kd < 3; kd++) {                                          // trees, bushes, the undergrowth of the woods (ferns, near only)
        const float C = kd == 2 ? 1.7f : kd ? Cb : Ct, dens = kd ? key[5] : key[4]; float R = kd == 2 ? Rb * 0.42f : kd ? Rb : Rt; const int n0 = n, most = FL_MAX * (kd == 2 ? 13 : kd ? 11 : 8) / 16;      // (most: what the next ones still need)
        if (kd == 2 && f->np < 16) continue;
        if (R < C || dens <= 0.0f) continue;
    again:;
        const int c0 = (int)floorf((cam[0] - R) / C), c1 = (int)floorf((cam[0] + R) / C), d0 = (int)floorf((cam[2] - R) / C), d1 = (int)floorf((cam[2] + R) / C);
        for (int cz = d0; cz <= d1; cz++) for (int cx = c0; cx <= c1; cx++) {
            uint32_t h = vg_ih(cx, cz, 31u + (uint32_t)kd);
            float px = ((float)cx + 0.1f + 0.8f * vg_h01(h)) * C, pz = ((float)cz + 0.1f + 0.8f * vg_h01(h * 747796405u + 1u)) * C, dx = px - cam[0], dz = pz - cam[2];
            if (dx * dx + dz * dz > R * R || n >= most || fmaxf(fabsf(px), fabsf(pz)) > 0.5f * geo_terrain_world() - 2.0f) continue;      // (nothing past the edge of the world)
            if (clear && kd == 0 && px > clear[0] && px < clear[2] && pz > clear[1] && pz < clear[3]) continue;
            if (geo_erg_at(px, pz) > 0.15f) continue;
            float r1 = vg_h01(h ^ 0x68bc21ebu), r2 = vg_h01(h ^ 0x2545f491u), r3 = vg_h01(h ^ 0x7a3b9c15u), r4 = vg_h01(h ^ 0x1234567u), r5 = vg_h01(h ^ 0x51ed270bu);
            float wood = fl_wood(px, pz);
            float in = vg_smooth(0.50f, 0.58f, wood), edge = in * (1.0f - vg_smooth(0.58f, 0.64f, wood));
            float want = kd ? 0.03f + 0.10f * vg_vnoise(px * 0.012f, pz * 0.012f, 9u) + 0.55f * edge : 0.95f * in + 0.018f;       // (a lone tree here and there; bushes along the edge of a wood)
            if (kd == 1) want = fmaxf(want, 0.80f * vg_smooth(0.468f, 0.492f, wood) * (1.0f - vg_smooth(0.545f, 0.575f, wood)) * vg_smooth(0.24f, 0.44f, vg_vnoise(px * 0.045f, pz * 0.045f, 611u)));      // (a wood ends in a belt of bushes, on both sides of its first trees: hazel, thorn, bramble, open where beasts and people go in. After llm-arzgebirg-1's forest.c)
            else if (kd == 0) want = fmaxf(want, 0.90f * vg_smooth(0.505f, 0.535f, wood));      // (and its first row is a full one)
            if (kd == 2) want = (0.75f * in + 0.10f * vg_smooth(0.42f, 0.52f, wood)) * vg_smooth(0.22f, 0.52f, vg_vnoise(px * 0.09f, pz * 0.09f, 51u));      // (in drifts)
            const float old = in > 0.2f ? fl_old(px, pz) : 0.0f; const bool ancient = old > 0.5f, gap = ancient && fl__gap(px, pz);      // (the forest that nobody has cut: few trees and old ones, dark between them; where one fell, a crowd of young ones)
            if (ancient) want = kd == 0 ? (gap ? 0.45f : 0.34f) : kd == 1 ? (gap ? 0.40f : 0.02f) : fminf(want * (gap ? 1.6f : 1.15f) + (gap ? 0.25f : 0.04f), 0.95f);
            if (kd == 2) want *= 0.35f + 0.65f * fl_under;
            const float downs = geo_downs_at(px, pz); if (downs > 0.0f) want *= 1.0f - 0.985f * vg_smooth(0.2f, 0.8f, downs);      // (sheep leave no trees)
            float y = geo_terrain_height(px, pz), e = 1.5f; const float stand = kd == 0 && !ancient && spire >= 0 ? fl_stand(px, pz, wood, y) : 0.0f, fringe = kd == 0 && !ancient ? vg_smooth(0.40f, 0.49f, wood) * (1.0f - in) : 0.0f;
            if (stand > 0.0f && downs < 0.2f) want = fmaxf(want, 0.98f * stand); if (downs < 0.2f) want += 0.15f * fringe;      // (before a wood come single small trees: it has no edge like a hedge's)
            const bool ledge = kd == 1 && dwarf >= 0 && y > g->treeline - 12.0f && y < g->treeline + 15.0f && downs <= 0.0f;      // (dwarf pine: a belt of it where the trees give up)
            if (ledge) want = 0.85f * vg_smooth(0.40f, 0.56f, vg_vnoise(px * 0.030f, pz * 0.030f, 83u)) * (1.0f - vg_smooth(g->treeline + 4.0f, g->treeline + 15.0f, y)) * vg_smooth(g->treeline - 12.0f, g->treeline - 5.0f, y);
            const float wet = kd == 2 || ancient ? -1.0f : geo_wet(px, pz); float room = 1.0f;
            if (wet >= 0.0f) {                                                // a land that knows its water: more grows where it is damp, and in a wood each tree has to win its place
                want *= 0.55f + 1.1f * vg_smooth(0.12f, 0.45f, wet);
                if (kd == 0 && in > 0.3f && stand < 0.5f) {
                    const float me = vg_h01(h ^ 0x68bc21ebu ^ 0x3c6ef372u) + 0.5f * wet; float shade = 0.0f;
                    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                        if (!a && !b) continue;
                        const uint32_t g2 = vg_ih(cx + a, cz + b, 31u); const float ox = ((float)(cx + a) + 0.1f + 0.8f * vg_h01(g2)) * C - px, oz = ((float)(cz + b) + 0.1f + 0.8f * vg_h01(g2 * 747796405u + 1u)) * C - pz, them = vg_h01(g2 ^ 0x68bc21ebu ^ 0x3c6ef372u) + 0.5f * wet - me;
                        if (them > 0.0f) shade += them * vg_smooth(9.0f, 3.5f, sqrtf(ox * ox + oz * oz)) * (vg_h01(g2 ^ 0x68bc21ebu) < 0.95f * in ? 1.0f : 0.0f);
                    }
                    if (shade > 1.05f) continue;                              // (it did not make it)
                    room = 1.18f - 0.62f * vg_smooth(0.05f, 0.95f, shade);
                }
            }
            if (stand > 0.0f && downs < 0.2f) want = fmaxf(want, 0.98f * stand);
            float wil = 0.0f, wy = 0.0f; if (kd < 2) { GeoRiverPt q; const float d = geo_river_dist(px, pz, &q); if (d < 9.0f && q.slow) { wil = (kd ? 0.65f : 0.80f) * vg_smooth(0.40f, 0.60f, vg_vnoise(px * 0.034f, pz * 0.034f, 919u)) * vg_smooth(9.0f, 5.0f, d); wy = q.y + 0.35f; want = fmaxf(want * 0.6f, wil); } }      // (willows lean over a slow river, in groups, and the view is open between them)
            if (r1 > want * dens) continue;
            if (geo_pond_count()) { int q = 0; const float d = geo_pond_dist(px, pz, &q); if (d < (geo_pond_get(q)->kind == GEO_POND_MUD ? 6.5f : 4.0f)) continue; }
            if (wo_nshaft && wo_open(px, pz, 1.2f)) continue;
            if (geo_cave_count()) { GeoCavePt cp; if (geo_cave_dist(px, pz, &cp) < 3.0f && geo_terrain_height(px, pz) < cp.y + cp.h + 1.5f) continue; }      // (a mouth stays open)
            if (geo_burnt(px, pz) > 0.3f || (wo.moor > 0.5f && kd < 2 && r3 > 0.3f)) continue;
            if ((!ledge && y > g->treeline - 8.0f * r2) || y < (wil > 0.0f ? wy : 0.4f) || geo_river_dist(px, pz, NULL) < (kd == 0 ? 1.6f : kd == 1 ? 0.8f : 0.3f)) continue;
            float gx = geo_terrain_height(px + e, pz) - geo_terrain_height(px - e, pz), gz = geo_terrain_height(px, pz + e) - geo_terrain_height(px, pz - e), ny = 2.0f * e / sqrtf(gx * gx + gz * gz + 4.0f * e * e);
            if (ancient && kd < 2 && fl__great_near(px, pz) < (kd ? 2.2f : 4.6f)) continue;
            if (wy_yard(px, pz)) continue;                                     // (the farm's: a paddock is grazed)
            if (ny < (stand > 0.5f ? 0.54f : ledge ? 0.62f : 0.70f) + 0.12f * r3) continue;                            // (too steep)
            if (!painted && fl__off_path(px, pz) < (kd == 0 ? 0.5f : 0.9f)) continue;      // (nobody walks through a tree: the path was there first)
            float kindn = vg_vnoise(px * 0.0032f, pz * 0.0032f, 23u);
            const float dmp = geo_damp(px, pz), bank = kd ? 99.0f : fminf(geo_river_dist(px, pz, NULL), level > -900.0f ? (y - level) * 6.0f : 99.0f); if (dmp >= 0.0f) kindn += (wet >= 0.0f ? 0.22f : 0.16f) * (0.34f - dmp);                 // (pine and spruce on the dry ridges, oak and beech in the damp hollows)
            int id = kd == 2 ? 14 + (r3 > 0.6f) : kd == 0 && f->alder >= 0 && y < 45.0f && (bank < 16.0f || dmp > 0.60f) && r2 < (bank < 9.0f ? 0.85f : 0.60f) ? f->alder + (r3 > 0.6f) : wet > 0.52f && kd == 0 && r2 < 0.55f ? 4 + (r3 > 0.5f) : fl__pick(f, kindn, r3, r2, y, kd == 1, edge);
            if (kd == 0 && !painted && !ancient && stand < 0.3f) {       // (sunny: a slope that looks south, where the rock is dry)
                const float up = kindn + (y - 18.0f) * 0.012f; const int t = fl__habitat(f, px, pz, y, g->treeline, in, edge, vg_smooth(0.44f, 0.60f, up), ny, -0.3f * gz, bank, r3, r2); if (t >= 0) id = t;
            }
            if (wil > 0.2f && kd == 0 && f->alder >= 0 && r2 < 0.85f) id = f->alder + 1;
            if (id >= f->np) id = f->np - 1;
            const float code = kd < 2 ? fl__autumn(f->p[id].name) : 0.0f; const bool beech = code == 2.0f;
            if (kd < 2 && f->nkin[id] && (kd == 1 || painted || (in < 0.4f && r5 < 0.35f))) id = fl__kin(f, id, in, edge, vg_smooth(0.60f, 0.75f, vg_vnoise(px * 0.045f, pz * 0.045f, 81u)), vg_h01(h ^ (kd == 1 ? 0x27d4eb2fu : 0x5bd1e995u)));      // (the young ones in patches: where an old tree fell)
            if (ancient && kd == 0) { const char *const N[4] = { "beech c", "beech d", "oak d", "birch d" }; const int w = gap ? (r2 < 0.35f ? 1 : r2 < 0.6f ? 2 : 3) : r2 < 0.62f ? 0 : 1, t = fl__named(f, N[w]); if (t >= 0) id = t; }
            if (stand > 0.0f && r5 < 1.3f * stand) id = r3 < 0.36f ? spire : r3 < 0.60f ? spire + 2 : r3 < 0.72f ? spire + 1 : r3 < 0.86f ? tall : stand < 0.7f ? 8 : tall + 1;      // (spire, a ragged one, a middling one: "spruce f", "g", "h"; tall: "spruce d", "e")
            if (ledge) id = dwarf;
            // the time of the year: a tree has its own day to lose its leaves (some beeches keep theirs, brown, till spring), and some of the birches, the lone trees and the bushes at the edge of a wood are the ones that blossom
            float day = vg_h01(h ^ 0x3c6ef372u);
            if (key[9] > 0.0f && kd < 2 && day < key[9] * (beech ? 0.85f : 1.0f) + (key[9] >= 1.0f && !beech ? 1.0f : 0.0f)) id = f->bare[id];
            else if (key[10] > 0.0f && kd < 2 && (kd == 1 ? r5 < 0.62f && id != 12 : f->p[id].kind == 0 && r4 < 0.10f + 0.50f * fmaxf(edge, 1.0f - in)) && day < key[10] * 1.05f) { int b = f->bloom[kd == 1 ? 2 : r2 > 0.6f]; if (b >= 0) id = b; }
            float s = room * (0.72f + 0.45f * r4) * g->tree_size * (1.0f - 0.35f * vg_smooth(g->treeline - 22.0f, g->treeline, y)) * (!kd && in > 0.9f ? 1.12f : 1.0f);      // (smaller toward the tree line, taller in the thick of a wood)
            if (stand > 0.3f) s = (0.52f + 0.62f * r4 * (0.55f + 0.45f * r2) + 0.18f * (r1 < 0.12f ? 1.0f : 0.0f)) * g->tree_size;      // (of every height: the wall's top is a row of teeth)
            if (fringe > 0.25f && in < 0.35f && r4 < 0.75f) s *= 0.42f + 0.30f * r2;
            if (ledge) s = (0.55f + 0.65f * r4) * g->tree_size;
            if (kd == 2) s *= 1.7f + 0.9f * r2;                                 // (the recipe's fern is a young one: bracken stands knee to hip high)
            FlInst *o = &f->all[n++];
            o->x = px; o->z = pz; o->scale = s; o->rad = f->p[id].rr * s; o->id = (float)id; o->yaw = r5 * 6.2831853f; o->y = (kd == 2 ? fminf(y, wy_mesh(px, pz)) : y) - 0.06f; o->need = painted ? r2 * 0.9f : -1.0f;      // (a painted world says itself where it is green)
            if (stand > 0.45f && !painted && n < FL_MAX && fl_under > 0.3f && r2 < stand) {      // and close beside it two that stay smaller in its shade
                for (int two = 0; two < 2 && n < FL_MAX; two++) { const uint32_t q = vg_hash(h ^ (two ? 0x7f4a7c15u : 0x9e3779b9u)); const float an = 6.2831853f * vg_h01(q), d2 = 2.6f + 1.5f * vg_h01(q + 1u), x2 = px + d2 * cosf(an), z2 = pz + d2 * sinf(an), y2 = geo_terrain_height(x2, z2);
                if (fabsf(y2 - y) < 3.0f && y2 > 0.4f && geo_river_dist(x2, z2, NULL) > 1.6f && fl__off_path(x2, z2) > 0.6f && !(geo_pond_count() && geo_pond_dist(x2, z2, NULL) < 4.0f) && !(wo_nshaft && wo_open(x2, z2, 1.2f))) { FlInst *c = &f->all[n++]; *c = *o; c->x = x2; c->z = z2; c->y = y2 - 0.08f; c->id = (float)(vg_h01(q + 2u) < 0.5f ? spire + 2 : vg_h01(q + 2u) < 0.7f ? spire + 1 : tall + 1); c->scale = s * (0.50f + 0.45f * vg_h01(q + 3u)); c->rad = f->p[(int)c->id].rr * c->scale; c->yaw = 6.2831853f * vg_h01(q + 4u); } }
            }
        }
        if (n >= most && R > 8.0f * C) { n = n0; R *= 0.85f; goto again; }      // (more than there is room for: not a part of them, all of them less far)
    }
    if (!painted && fl_oldw[3] > 0.5f && Rt > 1.0f && g->tree_density > 0.0f) {      // the giants
        const int go = fl__named(f, "great oak"), gb = fl__named(f, "great beech"), m = (int)ceilf((fl_oldw[2] + 16.0f) / FL_GREAT), x0 = (int)floorf(fl_oldw[0] / FL_GREAT), z0 = (int)floorf(fl_oldw[1] / FL_GREAT);
        if (go >= 0 && gb >= 0) for (int cz = z0 - m; cz <= z0 + m; cz++) for (int cx = x0 - m; cx <= x0 + m; cx++) {
            float x, z; if (!fl__great(cx, cz, &x, &z)) continue; const float dx = x - cam[0], dz = z - cam[2]; if (dx * dx + dz * dz > Rt * Rt || n >= FL_MAX) continue;
            const float e = 1.5f, gx = geo_terrain_height(x + e, z) - geo_terrain_height(x - e, z), gz = geo_terrain_height(x, z + e) - geo_terrain_height(x, z - e); if (gx * gx + gz * gz > 5.5f) continue;
            const uint32_t h = vg_ih(cx, cz, 409u); const bool oak = vg_h01(h) < 0.46f; int id = oak ? go : gb; if (key[9] > 0.0f && vg_h01(h + 3u) < key[9] * (oak ? 1.0f : 0.85f) + (key[9] >= 1.0f && oak ? 1.0f : 0.0f)) id = f->bare[id];
            FlInst *o = &f->all[n++]; o->x = x; o->z = z; o->scale = (oak ? 0.95f : 0.80f) + 0.25f * vg_h01(h + 1u); o->rad = f->p[id].rr * o->scale; o->id = (float)id; o->yaw = 6.2831853f * vg_h01(h + 2u); o->y = geo_terrain_height(x, z) - 0.10f - 0.12f * sqrtf(gx * gx + gz * gz); o->need = -1.0f;
        }
    }
    if (!painted && decor > 0.02f && Rb > 1.0f) n = fl__floor(f, g, season, cam, (0.5f + 0.5f * decor) * far_, level, clear, n);
    if (SDL_getenv("FL_AT")) { float q[4] = { 0, 0, 0, 3 }; sscanf(SDL_getenv("FL_AT"), "%f %f %f %f", &q[0], &q[1], &q[2], &q[3]); for (int i = 0; i < n; i++) if (hypotf(f->all[i].x - q[0], f->all[i].z - q[2]) < q[3]) SDL_Log("AT %s %.1f %.2f %.1f scale %.2f need %.0f rad %.2f", f->p[(int)f->all[i].id].name, (double)f->all[i].x, (double)f->all[i].y, (double)f->all[i].z, (double)f->all[i].scale, (double)f->all[i].need, (double)f->all[i].rad); }
    fl__cam[0] = cam[0]; fl__cam[1] = cam[2];
    SDL_qsort(f->all, (size_t)n, sizeof(FlInst), fl__near);                 // near to far: what is behind is hidden sooner
    f->nall = n;
    if (SDL_getenv("FL_LOG")) for (int i = 0; i < n; i++) { const FlInst *q = &f->all[i]; if (f->p[(int)q->id].kind < 3 || !strncmp(f->p[(int)q->id].name, "deer", 4) || !strncmp(f->p[(int)q->id].name, "thrown", 6) || !strncmp(f->p[(int)q->id].name, "snag", 4)) SDL_Log("TREE %s %.1f %.2f %.1f s%.2f", f->p[(int)q->id].name, q->x, q->y, q->z, q->scale); }
    // a web is hung in a corner between two things, never in the open air: between a fence's post and two of its rails, and among a bush's twigs, at the edge of its leaves
    f->nweb = 0;
    if (season->bare < 0.6f) for (int i = 0; i < wy_nthing && f->nweb < 20; i++) {
        const WyThing *t = &wy_thing[i]; if (t->name != WT_FENCE_A) continue;
        const float dx = t->x - cam[0], dz = t->z - cam[2]; if (dx * dx + dz * dz > 26.0f * 26.0f) continue;
        const uint32_t h = vg_hash((uint32_t)(int)(t->x * 97.0f) ^ vg_hash((uint32_t)(int)(t->z * 89.0f)));
        for (int k = 0; k < 2 && f->nweb < 20; k++) {           // (library/farm/yard.c2, build_fence: the post at -1.55, rails at 0.32, 0.66 and 1.00)
            const uint32_t g = vg_hash(h + (uint32_t)k * 77u); if (vg_h01(g) > (k ? 0.35f : 0.65f)) continue;
            const float u = (k ? 1.37f : -1.33f) * t->scale; float *w = f->web[f->nweb++]; w[0] = t->x + u * cosf(t->yaw) - 0.03f * sinf(t->yaw); w[2] = t->z + u * sinf(t->yaw) + 0.03f * cosf(t->yaw);
            w[1] = t->y + t->tilt * u + (vg_h01(g + 2u) < 0.6f ? 0.83f : 0.49f) * t->scale; float a = fmodf(t->yaw, 6.2831853f); if (a < 0.0f) a += 6.2831853f; w[3] = 14.0f * 10.0f + a; if (SDL_getenv("FL_LOG")) SDL_Log("WEB fence %.2f %.2f %.2f a%.2f", (double)w[0], (double)w[1], (double)w[2], (double)a);
        }
    }
    if (season->bare < 0.6f) for (int i = 0; i < n && f->nweb < 32; i++) {
        const FlInst *q = &f->all[i]; const FlPlant *p = &f->p[(int)q->id]; const float dx = q->x - cam[0], dz = q->z - cam[2]; const uint32_t h = vg_hash((uint32_t)(int)(q->x * 97.0f) ^ vg_hash((uint32_t)(int)(q->z * 89.0f)));
        if (dx * dx + dz * dz > 24.0f * 24.0f) break;
        if (p->kind != 2) continue;
        for (int k = 0; k < 3 && f->nweb < 32; k++) {
            const uint32_t g = vg_hash(h + (uint32_t)k * 77u); if (vg_h01(g) > 0.45f) continue;
            const float a = 6.2831853f * vg_h01(g + 1u), o = 0.86f * q->rad, y = (0.35f + 0.45f * vg_h01(g + 2u)) * p->height * q->scale, cm = floorf(12.0f + 11.0f * vg_h01(g + 3u));
            float *w = f->web[f->nweb++]; w[0] = q->x + o * cosf(a); w[2] = q->z + o * sinf(a); w[1] = fmaxf(q->y + y, geo_terrain_height(w[0], w[2]) + 0.35f + 0.3f * vg_h01(g + 4u)); w[3] = cm * 10.0f + a; if (SDL_getenv("FL_LOG")) SDL_Log("WEB %s %.2f %.2f %.2f a%.2f cm%.0f", p->name, w[0], w[1], w[2], a, cm);
        }
    }
}
// making that list takes 10 to 20 ms, and one that flies needs a new one several times a second: each was a hitch. So a thread makes it, from a copy of what it needs, while the old one is still drawn; the frame after it is
// ready takes it. At once (and waited for) only at the start, after a jump, and for tickets, whose pictures must not depend on how fast the machine is
typedef struct FlJob { SDL_Thread *th; SDL_Semaphore *go; SDL_AtomicInt done, quit; bool busy; Flora *f; FlInst *spare; r_veg g; r_weather w; float level, decor, far_, cam[3], Rt, Rb, sc, clear[4]; bool painted, has; } FlJob;
static FlJob fj_;
static int SDLCALL fj_run(void *arg) { FlJob *j = (FlJob *)arg; for (;;) { SDL_WaitSemaphore(j->go); if (SDL_GetAtomicInt(&j->quit)) return 0; fl__make(j->f, &j->g, &j->w, j->level, j->decor, j->far_, j->cam, j->Rt, j->Rb, j->sc, j->painted, j->has ? j->clear : NULL); SDL_SetAtomicInt(&j->done, 1); } }
static void fj_take(Flora *f) { FlJob *j = &fj_; FlInst *q = f->all; f->all = j->f->all; j->spare = q; f->nall = j->f->nall; f->nweb = j->f->nweb; memcpy(f->web, j->f->web, sizeof f->web); memcpy(f->key, j->f->key, sizeof f->key); j->busy = false; }
static void fj_wait(void) { while (fj_.busy && !SDL_GetAtomicInt(&fj_.done)) SDL_Delay(0); fj_.busy = false; }
static void fj_free(void) { FlJob *j = &fj_; if (j->th) { fj_wait(); SDL_SetAtomicInt(&j->quit, 1); SDL_SignalSemaphore(j->go); SDL_WaitThread(j->th, NULL); } if (j->go) SDL_DestroySemaphore(j->go); SDL_free(j->f); SDL_free(j->spare); memset(j, 0, sizeof *j); }
static void fl__list(Flora *f, const r_veg *g, const r_weather *season, float level, float decor, float far_, const float cam[3], float Rt, float Rb, float sc, bool painted, const float *clear, bool wait) {
    FlJob *j = &fj_; if (j->busy && SDL_GetAtomicInt(&j->done)) fj_take(f);
    float key[12] = { floorf(cam[0] / 8.0f), floorf(cam[2] / 8.0f), Rt, Rb, g->tree_density * sc, g->bush_density * sc, g->tree_size, g->treeline, geo_terrain_world(), floorf(season->bare * 32.0f + 0.5f) / 32.0f, floorf(season->bloom * 32.0f + 0.5f) / 32.0f,
        (float)((season->autumn > 0.4f) + 2 * (season->autumn > 0.2f) + 4 * (season->wet > 0.3f) + 8 * (season->lying > 0.4f) + 16 * (season->lying > 0.5f) + 32 * (season->ice > 0.1f) + 64 * (int)(decor * 4.0f + 0.5f) + 1024 * (int)(fl_under * 2.0f + 0.5f) + 8192 * (cam[1] < level)) + level * 0.01f };
    if (f->nall >= 0 && !memcmp(key, f->key, sizeof key)) return;
    const bool far_off = f->nall < 0 || fmaxf(fabsf(key[0] - f->key[0]), fabsf(key[1] - f->key[1])) > 6.0f;      // (over 48 m: put somewhere else)
    if (!wait && !far_off && !painted) {
        if (j->busy) return;                                               // (it is at it: the next one after that)
        if (!j->th) { j->f = (Flora *)SDL_malloc(sizeof *j->f); j->spare = (FlInst *)SDL_malloc(FL_MAX * sizeof(FlInst)); j->go = SDL_CreateSemaphore(0); j->th = j->f && j->spare && j->go ? SDL_CreateThread(fj_run, "plants", j) : NULL; }
        if (j->th) { memcpy(j->f, f, sizeof *f); j->f->all = j->spare; memcpy(j->f->key, key, sizeof key); j->g = *g; j->w = *season; j->level = level; j->decor = decor; j->far_ = far_; memcpy(j->cam, cam, sizeof j->cam); j->Rt = Rt; j->Rb = Rb; j->sc = sc; j->painted = painted; j->has = clear != NULL; if (clear) memcpy(j->clear, clear, sizeof j->clear); SDL_SetAtomicInt(&j->done, 0); j->busy = true; SDL_SignalSemaphore(j->go); return; }
    }
    if (j->busy) { fj_wait(); j->spare = j->f->all; }
    memcpy(f->key, key, sizeof key); fl__make(f, g, season, level, decor, far_, cam, Rt, Rb, sc, painted, clear);
}
// the canopy map: drawn again when the plants around the camera were listed again or the sun moved. Called before the frame's light block is used: it needs can0 and can1
static bool fl__in_model(const R *r, const FlInst *q) { return r->has_model && q->x > r->rk_mlo[0] - 4.0f && q->z > r->rk_mlo[1] - 4.0f && q->x < r->rk_mhi[0] + 4.0f && q->z < r->rk_mhi[1] + 4.0f; }      // (plant.comp draws none there, so none may throw a shade)
static bool slen_ok(float sy) { return sy > 0.232f; }                   // (13 degrees)
static void fl__canopy(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v) {
    Flora *f = r->flora;
    if (!f || !v) return;
    float l = sqrtf(r->sun[0] * r->sun[0] + r->sun[1] * r->sun[1] + r->sun[2] * r->sun[2]), sx = -r->sun[0] / l, sy = -r->sun[1] / l, sz = -r->sun[2] / l;
    const bool shapes = r->near_shadows && r->fl_decor > 0.25f && slen_ok(sy), low = sy < 0.06f;                                            // (no sun to speak of: the woods still close off the sky)
    if (f->nall < 1 || (!r->veg.trees && !r->veg.bushes) || (r->dbg & 2097152)) { f->can0[3] = 0.0f; return; }
    float kx = low ? 0.0f : sx / sy, kz = low ? 0.0f : sz / sy, slen = sqrtf(kx * kx + kz * kz), key[9] = { shapes ? floorf(v->cam_pos[0] * 0.4f) : f->key[0], shapes ? floorf(v->cam_pos[2] * 0.4f) + f->key[0] * 0.013f + f->key[1] * 0.0017f : f->key[1], sx, sy, sz, (float)f->nall, r->veg.trees, shapes ? -1.0f : r->veg.bushes };
    if (f->nall && f->all[0].need >= 0.0f) for (int l = 0; l < VT_LEVELS; l++) key[8] = key[8] * 1.7f + r->vt_c[l][0] * 0.013f + r->vt_c[l][1] * 0.029f + (r->vt_ok[l] ? 1.0f : 0.0f);      // (what grows depends on the ground's paint: once more when that has been painted)
    key[8] += sp_key();      // (sprites that walk: their shadows with them)
    if (f->can0[3] > 0.5f && !memcmp(key, f->ckey, sizeof key)) return;
    memcpy(f->ckey, key, sizeof key);
    const float tx = f->cm / (float)f->csz, gy = geo_terrain_height(v->cam_pos[0], v->cam_pos[2]);
    f->can0[0] = floorf((v->cam_pos[0] - gy * kx) / tx) * tx; f->can0[1] = floorf((v->cam_pos[2] - gy * kz) / tx) * tx; f->can0[2] = 1.0f / f->cm; f->can0[3] = gy + 200.0f;
    f->can1[0] = kx; f->can1[1] = kz; f->can1[2] = GEO_HMIN; f->can1[3] = 1.0f / (GEO_HRANGE + 40.0f);
    float (*map)[4] = (float (*)[4])SDL_MapGPUTransferBuffer(r->dev, f->ctb, true);
    if (!map) { f->can0[3] = 0.0f; return; }
    int n = 0;
    for (int i = 0; i < f->nall; i++) {
        const FlInst *q = &f->all[i];
        const FlPlant *p = &f->p[(int)q->id];
        if (p->kind == 3 || fl__in_model(r, q)) continue;                      // (a fern shades nothing that matters)
        float cy = q->y + p->cy * q->scale, ry = p->ry * q->scale, a = sqrtf(q->rad * q->rad + ry * ry * slen * slen), x = q->x - cy * kx, z = q->z - cy * kz;
        if ((low || fabsf(x - f->can0[0]) > f->cm * 0.5f + a || fabsf(z - f->can0[1]) > f->cm * 0.5f + a) &&
            (fabsf(q->x - f->can0[0] - gy * kx) > f->cm * 0.5f + q->rad * 2.6f || fabsf(q->z - f->can0[1] - gy * kz) > f->cm * 0.5f + q->rad * 2.6f)) continue;      // (in neither map)
        float *o = map[n * 3], *e = map[n * 3 + 1];
        map[n * 3 + 2][0] = q->need; map[n * 3 + 2][1] = map[n * 3 + 2][2] = map[n * 3 + 2][3] = 0.0f;
        o[0] = x; o[1] = z; o[2] = a * 1.05f; o[3] = q->rad * 1.10f;
        e[0] = cy + ry * 0.25f; e[1] = (p->kind == 2 ? 0.85f : 0.95f) * (p->name[0] == 'w' ? 0.34f : p->name[0] == 'b' && p->name[1] == 'l' ? 0.80f : 1.0f); e[2] = q->yaw; e[3] = cy;
        n++;
    }
    SDL_UnmapGPUTransferBuffer(r->dev, f->ctb);
    // the near part: whatever's shadow falls on the ground around the camera. Not under a low sun: then that is a whole wood, each tree so far off that its shadow is a blur
    int nn = 0, nk[FL_PLANTS][2] = { { 0 } }, nf[FL_PLANTS][2] = { { 0 } };
    if (shapes && f->npipe && r->veg.trees > 0.0f) {
        static uint8_t lev[FL_NEARS]; static FlInst tmp[FL_NEARS];
        for (int i = 0; i < f->nall && nn < FL_NEARS; i++) {
            const FlInst *q = &f->all[i]; const FlPlant *p = &f->p[(int)q->id];
            if (!strncmp(p->name, "litter", 6) || !strcmp(p->name, "needles") || !strcmp(p->name, "lilies") || fl__in_model(r, q)) continue;
            const float top = p->height * q->scale, wd = p->radius * q->scale, x0 = q->x - q->y * kx - f->can0[0], z0 = q->z - q->y * kz - f->can0[1], x1 = x0 - top * kx, z1 = z0 - top * kz, H = (f->cm * 0.125f) * 0.5f + wd;
            if (fminf(x0, x1) > H || fmaxf(x0, x1) < -H || fminf(z0, z1) > H || fmaxf(z0, z1) < -H) continue;
            const float dx = q->x - v->cam_pos[0], dz = q->z - v->cam_pos[2]; const int l = 1.4f * fmaxf(top, wd * 1.8f) * r->lod_px < r->fl_k0 * sqrtf(dx * dx + dz * dz + 1.0f) && p->num[1] ? 1 : 0;      // (about the mesh that is drawn)
            tmp[nn] = *q; tmp[nn].id = q->id; lev[nn] = (uint8_t)l; nk[(int)q->id][l]++; nn++;
        }
        int at = 0, w[FL_PLANTS][2]; for (int l = 0; l < 2; l++) for (int k = 0; k < f->np; k++) { nf[k][l] = w[k][l] = at; at += nk[k][l]; }
        FlInst *o = nn ? (FlInst *)SDL_MapGPUTransferBuffer(r->dev, f->ntb, true) : NULL;
        if (o) { for (int i = 0; i < nn; i++) o[w[(int)tmp[i].id][lev[i]]++] = tmp[i]; SDL_UnmapGPUTransferBuffer(r->dev, f->ntb); } else nn = 0;
    }
    f->nnear = nn;
    if (shapes && f->npipe) f->can0[2] = -f->can0[2];      // (the shaders: the near map holds something; even when that is nothing but sun)
    if (n) {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src = { f->ctb, 0 };
        SDL_GPUBufferRegion dst = { f->cinst, 0, (Uint32)n * 48 };
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
        if (nn) { SDL_GPUTransferBufferLocation s2 = { f->ntb, 0 }; SDL_GPUBufferRegion d2 = { f->ninst, 0, (Uint32)nn * (Uint32)sizeof(FlInst) }; SDL_UploadToGPUBuffer(cp, &s2, &d2, true); }
        SDL_EndGPUCopyPass(cp);
    }
    SDL_GPUColorTargetInfo ct;
    SDL_zero(ct);
    ct.texture = f->can; ct.load_op = SDL_GPU_LOADOP_CLEAR; ct.store_op = SDL_GPU_STOREOP_STORE; ct.cycle = true;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &ct, 1, NULL);
    if (pass && n) {
        struct { float c0[4], c1[4], dir[4], lv[VT_LEVELS + 2][4]; } u;
        r__vt_block(r, u.lv);
        SDL_GPUTextureSamplerBinding cs = { r->vt, r->smp_vt ? r->smp_vt : r->smp_lin };
        SDL_BindGPUVertexSamplers(pass, 0, &cs, 1);
        memcpy(u.c0, f->can0, sizeof u.c0); memcpy(u.c1, f->can1, sizeof u.c1);
        u.dir[0] = slen > 1e-4f ? kx / slen : 1.0f; u.dir[1] = slen > 1e-4f ? kz / slen : 0.0f; u.dir[2] = u.dir[3] = 0.0f;
        SDL_GPUBufferBinding vb = { f->cinst, 0 };
        SDL_BindGPUGraphicsPipeline(pass, f->cpipe);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_GPUViewport vp = { 0.0f, 0.0f, (float)f->csz, (float)f->csz, 0.0f, 1.0f };
        SDL_SetGPUViewport(pass, &vp);
        SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u);
        const float fu[4] = { slen, 0.0f, 0.0f, 0.0f };
        SDL_PushGPUFragmentUniformData(cmd, 0, fu, sizeof fu);
        if (!low) SDL_DrawGPUPrimitives(pass, 6, (Uint32)n, 0, 0);
        vp.y = (float)f->csz; vp.w = vp.h = (float)(f->csz / 2);            // below it, half as large: the crowns from straight above (canopy_sky)
        SDL_SetGPUViewport(pass, &vp);
        u.dir[2] = 1.0f;
        SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u);
        SDL_DrawGPUPrimitives(pass, 6, (Uint32)n, 0, 0);
    }
    if (pass && nn) {
        struct { float c0[4], c1[4], dir[4], lv[VT_LEVELS + 2][4]; } u;
        r__vt_block(r, u.lv); memcpy(u.c0, f->can0, sizeof u.c0); memcpy(u.c1, f->can1, sizeof u.c1); u.dir[0] = 1.0f / (f->cm * 0.125f); u.dir[1] = u.dir[2] = u.dir[3] = 0.0f;
        SDL_GPUTextureSamplerBinding cs = { r->vt, r->smp_vt ? r->smp_vt : r->smp_lin }, ts = { f->tile, f->smp };
        SDL_GPUBufferBinding vb[2] = { { f->vb, 0 }, { f->ninst, 0 } }, ib = { f->ib, 0 };
        SDL_GPUViewport vp = { (float)f->csz, 0.0f, (float)f->csz, (float)f->csz, 0.0f, 1.0f }; SDL_Rect sc = { f->csz, 0, f->csz, f->csz };
        SDL_BindGPUGraphicsPipeline(pass, f->npipe); SDL_SetGPUViewport(pass, &vp); SDL_SetGPUScissor(pass, &sc);
        SDL_BindGPUVertexSamplers(pass, 0, &cs, 1); SDL_BindGPUFragmentSamplers(pass, 0, &ts, 1);
        SDL_BindGPUVertexBuffers(pass, 0, vb, 2); SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u);
        for (int l = 0; l < 2; l++) for (int k = 0; k < f->np; k++) if (nk[k][l]) SDL_DrawGPUIndexedPrimitives(pass, f->p[k].num[l], (Uint32)nk[k][l], f->p[k].first[l], (Sint32)f->p[k].base[l], (Uint32)nf[k][l]);
    }
    if (pass && shapes) sp_shade(r, cmd, pass, f);
    if (pass) SDL_EndGPURenderPass(pass);
}
// this frame's instances: what is in view, sorted by plant and level
// the deer: each grazes near the place where it was put, takes some steps, looks up; it watches who comes nearer than 38 m and trots off from who comes nearer than 13. Told by the clock that the wind goes by
static bool fl__trunk(const Flora *f, float x, float z, bool built) {          // a trunk, a wall or a fallen tree right there
    for (int i = 0; i < f->nall; i++) {
        const FlInst *q = &f->all[i]; const float dx = q->x - x, dz = q->z - z, d2 = dx * dx + dz * dz; if (d2 > 60.0f) continue;
        const FlPlant *p = &f->p[(int)q->id]; if (!built && f->big[(int)q->id] == 10) continue; if (p->kind < 2 ? d2 < (built ? 1.1f : 0.55f) : p->kind == 2 ? d2 < 0.8f : (p->name[0] == 't' && p->name[1] != 'u') || (p->name[0] == 'w' && p->name[1] != 'r') || !strncmp(p->name, "fen", 3) || !strcmp(p->name, "barn")) {
            if (p->kind < 3) return true; const float c = cosf(q->yaw), s = sinf(q->yaw), u = -(dx * c + dz * s), v = dx * s - dz * c, L = p->name[0] == 'b' || p->name[0] == 'c' ? 7.0f : p->radius * q->scale, W = p->name[0] == 'b' ? 4.5f : 0.8f; if (fabsf(u) < L && fabsf(v) < W) return true; }
    }
    return false;
}
static float rp_height(float x, float z, float y);      // src/sea.c
// does something built stand there? (for the beasts of the farm)
static bool fl__barred(float x, float z) { for (int i = 0; i < wy_nthing; i++) { const WyThing *t = &wy_thing[i]; if (fabsf(t->x - x) > 14.0f || fabsf(t->z - z) > 14.0f || t->name == WT_HORSE || t->name == WT_SHEEP_A || t->name == WT_SHEEP_B || t->name == WT_COW_A || t->name == WT_COW_B || wt_soft(t->name)) continue; if (wy_from(t, x, z) < 0.45f) return true; } return false; }
static struct { float p[3], yaw, lean, on; bool want; } tc_;      // the torch in one's hand: where the hand is, how the stick leans, 0 .. 1: how far it is up (r_set_torch; the key F)
static void bt_step(R *r, const Flora *f, const float cam[3], float dt, float wl); static bool bt_apply(const WyThing *t, FlInst *q); static bool bt_is(const WyThing *t); static bool bt_rowing(void); static void bt_moved(const WyThing *t, float o[3]); static int bt_oars(const R *r, const Flora *f, const float cam[3], float o[12][7]); static bool bt_is_rowed(const WyThing *t);      // src/boat.c
static void rook_step(const R *r, const float cam[3], float dt); static bool rook_up(const FlInst *q); static float rook_ground(const FlInst *q);      // src/rook.c
static void fl__deer(R *r, Flora *f, const r_view *v) {
    const float dt = fminf(r->frame_dt, 0.1f), wl = r->water.on ? r->water.level : -1e3f; float key = 0.0f; f->deer_frame++; f->nboat = 0; if (r->weather.ice < 0.1f) bt_step(r, f, v->cam_pos, dt, wl);
    int bo[32], nbo = 0, at_ = 0; uint32_t taken = 0; for (int k = 0; k < f->nall && nbo < 32; k++) if ((int)f->all[k].id == f->thing[WT_BOAT]) bo[nbo++] = k;
    for (int i = 0; i < wy_nthing && !r->hm_stream && r->weather.ice < 0.1f; i++) {      // the boats rise and tip with the water
        const WyThing *t = &wy_thing[i]; if (t->name != WT_BOAT || f->nboat >= 24 || (!bt_is(t) && geo_terrain_height(t->x, t->z) > wl - 0.3f)) continue; const float dx = t->x - v->cam_pos[0], dz = t->z - v->cam_pos[2]; if (dx * dx + dz * dz > 160.0f * 160.0f) continue;
        FlInst *q = NULL; float near_ = 3.0f; for (int k = 0; k < nbo; k++) { FlInst *c = &f->all[bo[k]]; const float e = c->id < 0.0f ? 9.0f : hypotf(c->x - t->x, c->z - t->z); if (e < near_ && !(taken & 1u << k)) { near_ = e; q = c; at_ = k; } }      // (the nearest, not the one that is right there: the thread that makes the list began it when the boat was still a hand's breadth further back, and such a boat stayed where it was while its oars went on)
        if (q) { taken |= 1u << at_; if (bt_apply(t, q)) f->ckey[2] = 1e9f;
            const float c = cosf(t->yaw), s = sinf(t->yaw), a = sw_height(r, t->x + 1.6f * c, t->z + 1.6f * s), b = sw_height(r, t->x - 1.6f * c, t->z - 1.6f * s), T = r__secs(r), own = 1.25f * T + (float)f->nboat * 2.1f;
            q->y = t->y + 0.5f * (a + b) - wl + 0.028f * sinf(own); q->rad = t->tilt + (a - b) / 3.2f + 0.020f * cosf(own * 0.83f); float *o = f->boat[f->nboat++]; o[0] = t->x; o[1] = t->z; o[2] = t->yaw; o[3] = q->y; o[4] = q->rad; bt_moved(t, o + 5); q->need = bt_is_rowed(t) ? -500.0f : -400.0f; }
    }
    {   // the oars: things like any other, last in the list, put there anew each frame
        const int oar = fl__named(f, "oar"); const int torch = fl__named(f, "torch"); while (f->nall > 0 && ((int)f->all[f->nall - 1].id == oar || (int)f->all[f->nall - 1].id == torch)) f->nall--; float o[12][7]; const int n = oar < 0 || r->hm_stream || r->weather.ice > 0.1f ? 0 : bt_oars(r, f, v->cam_pos, o);
        for (int i = 0; i < n && f->nall < FL_MAX - 1; i++) { FlInst *q = &f->all[f->nall++]; q->x = o[i][0]; q->y = o[i][1]; q->z = o[i][2]; q->yaw = o[i][3]; q->rad = o[i][4]; q->scale = o[i][5]; q->need = o[i][6]; q->id = (float)oar; }
        if (tc_.on > 0.01f && torch >= 0 && f->nall < FL_MAX - 1) { FlInst *q = &f->all[f->nall++]; q->x = tc_.p[0]; q->y = tc_.p[1]; q->z = tc_.p[2]; q->yaw = tc_.yaw; q->rad = tc_.lean; q->scale = 1.0f; q->need = -400.0f; q->id = (float)torch; }
    }
    {   // the sails turn as the wind blows; how far they have come is kept here (tree_vs.glsl has the same speed, for how they move from one frame to the next)
        static float turned; if (r->frame_dt > 0.0f) turned = fmodf(turned + r->frame_dt * fl__sails(r->veg.wind_strength), 6.2831853f);
        const int sails = f->thing[WT_SAILS]; for (int i = 0; i < f->nall && sails >= 0; i++) if ((int)f->all[i].id == sails) f->all[i].rad = turned;
    }
    {   // a rook that flies does not stand on the field
        const int a_ = f->thing[WT_ROOK_A], b_ = f->thing[WT_ROOK_B]; rook_step(r, v->cam_pos, dt);
        for (int i = 0; i < f->nall && a_ >= 0; i++) { FlInst *q = &f->all[i]; if ((int)q->id == a_ || (int)q->id == b_) q->y = rook_up(q) ? -9000.0f : rook_ground(q); }
    }
    const int petals_[2] = { fl__named(f, "petals"), fl__named(f, "petals autumn") }; for (int i = 0; i < f->nall; i++) { FlInst *q = &f->all[i]; if ((int)q->id == petals_[0] || (int)q->id == petals_[1]) q->rad = -1.0f - rp_height(q->x, q->z, q->y); }
    const int pads = fl__named(f, "lilies"); for (int i = 0; i < f->nall && pads >= 0; i++) { FlInst *q = &f->all[i]; if ((int)q->id == pads) q->rad = -1.0f - rp_height(q->x, q->z, q->y); }      // (tree_vs.glsl lifts the pads by it)
    for (int i = 0; i < f->nall; i++) {
        FlInst *q = &f->all[i]; const FlPlant *p = &f->p[(int)q->id];
        const float tame = !strncmp(p->name, "sheep", 5) ? 4.5f : !strncmp(p->name, "cow", 3) ? 3.0f : !strcmp(p->name, "horse") ? 2.6f : 0.0f;      // (the farm's: how near one may come)
        if (p->kind != 3 || (tame == 0.0f && (strncmp(p->name, "deer", 4) || p->name[5] == 'a'))) continue;
        struct FlDeer *d = NULL, *old = NULL;                       // (known by where it lives, which its yaw and size do not change)
        const uint32_t seed = vg_hash((uint32_t)(int)(q->scale * 65536.0f) * 31u ^ (uint32_t)(int)q->id);
        for (int k = 0; k < f->ndeer && !d; k++) { struct FlDeer *e = &f->deer[k]; if (e->seed == seed && ((e->ox - q->x) * (e->ox - q->x) + (e->oz - q->z) * (e->oz - q->z) < 0.01f || (e->x == q->x && e->z == q->z))) d = e; if (!old || e->seen < old->seen) old = e; }
        if (!d) {
            if (f->ndeer < 48) d = &f->deer[f->ndeer++]; else if (old && old->seen < f->deer_frame - 2) d = old; else continue;
            memset(d, 0, sizeof *d); d->seed = seed; d->ox = d->hx = d->x = q->x; d->oz = d->hz = d->z = q->z; d->yaw = q->yaw; d->head = 1.0f; d->clock = 20.0f * vg_h01(seed + 5u); d->act = 0;
        }
        d->seen = f->deer_frame;
        const float cx = d->x - v->cam_pos[0], cz = d->z - v->cam_pos[2], cy = v->cam_pos[1] - geo_terrain_height(d->x, d->z) - 1.5f, far_ = sqrtf(cx * cx + cz * cz + (cy > 0.0f ? cy * cy : 0.0f));      // (up in the air one is not near: they turned round and round under who flew over them)
        float want = 0.0f, head = 1.0f, aim = d->yaw; bool turn = false;
        if (dt > 0.0f) {
            if (far_ < (tame > 0.0f ? tame : 13.0f) && d->act != 3) { d->act = 3; d->clock = 3.0f; }
            d->clock -= dt;
            if (d->act == 3) {                                      // off, away from who came
                want = tame > 0.0f ? 1.3f : 4.2f; head = 0.0f; aim = atan2f(cz, cx) + 0.5f * (vg_h01(d->seed) - 0.5f); turn = true;
                if (far_ > (tame > 0.0f ? tame + 3.0f : 34.0f) && d->clock < 0.0f) { d->act = 2; d->clock = 5.0f + 5.0f * vg_h01(d->seed + (uint32_t)d->seen); if (tame == 0.0f) { d->hx = d->x; d->hz = d->z; } }      // (that is where it lives now)
            } else if (far_ < 38.0f && d->act != 2 && far_ < (tame > 0.0f ? 2.6f * tame : 26.0f + 12.0f * vg_h01(d->seed + 3u))) { d->act = 2; d->clock = 3.0f; }
            else if (d->clock < 0.0f) { const float u = vg_h01(d->seed + (uint32_t)d->seen * 7u); d->act = d->act == 0 ? (u < 0.65f ? 1 : 2) : 0; d->clock = d->act == 0 ? 6.0f + 10.0f * u : d->act == 1 ? 1.6f + 2.2f * u : 2.0f + 3.0f * u; }
            if (d->act == 0) head = 1.0f;
            else if (d->act == 1) { want = 0.55f; head = 0.45f; const float ex = d->hx - d->x, ez = d->hz - d->z; if (ex * ex + ez * ez > 25.0f) { aim = atan2f(ez, ex); turn = true; } else { aim = d->yaw + 0.6f * sinf((float)d->seen * 0.01f + (float)(d->seed & 7u)); turn = true; } }
            else if (d->act == 2) head = 0.0f;
            if (want > 0.0f) {                                      // not into the water, nor up a cliff
                const float X = d->x + 1.6f * cosf(d->yaw), Z = d->z + 1.6f * sinf(d->yaw), h0 = geo_terrain_height(d->x, d->z), h1 = geo_terrain_height(X, Z);
                if (h1 < wl + 0.15f || fabsf(h1 - h0) > 1.5f || geo_river_dist(X, Z, NULL) < 0.5f || (fl__trunk(f, X, Z, true) || (tame > 0.0f ? fl__barred(X, Z) : geo_work_dist(X, Z) < 1.0f))) {      // the way that is free and nearest to where it wants to go; none: it stays. (It turned on and on, and on the levelled ground of a forge every way counted as barred: the horse there spun round)
                    bool past = false; for (int k = 1; k < 9 && !past; k++) { const float y_ = aim + (k & 1 ? 0.45f : -0.45f) * (float)((k + 1) / 2), x1 = d->x + 1.9f * cosf(y_), z1 = d->z + 1.9f * sinf(y_), h2 = geo_terrain_height(x1, z1); if (h2 < wl + 0.15f || fabsf(h2 - h0) > 1.5f || geo_river_dist(x1, z1, NULL) < 0.5f || fl__trunk(f, x1, z1, true) || (tame > 0.0f ? fl__barred(x1, z1) : geo_work_dist(x1, z1) < 1.0f)) continue; aim = y_; past = true; }
                    if (past) turn = true; else { aim = d->yaw; turn = false; } const float off_ = aim - d->yaw - 6.2831853f * floorf((aim - d->yaw) / 6.2831853f + 0.5f); if (!past || fabsf(off_) > 0.5f) want *= past ? 0.15f : 0.0f; }
            }
            if (turn) { float a = aim - d->yaw; a -= 6.2831853f * floorf(a / 6.2831853f + 0.5f); const float most = (d->act == 3 ? tame > 0.0f ? 1.7f : 3.5f : 0.8f) * dt; d->yaw += a > most ? most : a < -most ? -most : a; }
            d->speed += (want - d->speed) * (1.0f - expf(-dt * 3.0f)); if (d->speed < 0.02f && want == 0.0f) d->speed = 0.0f;
            d->head += (head - d->head) * (1.0f - expf(-dt * (d->act == 3 ? 7.0f : 2.2f)));
            d->x += cosf(d->yaw) * d->speed * dt; d->z += sinf(d->yaw) * d->speed * dt;
            d->phase += 6.2831853f * d->speed / ((0.55f + 0.33f * d->speed) * (tame > 0.0f ? q->scale : 1.0f)) * dt; if (d->phase > 6.2831853f) d->phase -= 6.2831853f;
        }
        if (tame > 0.0f && d->head < 0.40f) d->head = 0.40f;      // (they carry it level with their back, not up as a deer does)
        q->x = d->x; q->z = d->z; q->y = geo_terrain_height(d->x, d->z) - 0.02f; q->yaw = d->yaw; q->rad = d->phase;
        q->need = -(1.0f + floorf(fmaxf(fminf(d->head, 1.0f), 0.0f) * 60.0f + 0.5f) + 0.9f * fminf(d->speed / (tame > 0.0f ? 3.2f : 4.2f), 1.0f));      // (tree.vert takes it apart)
        if (far_ < 45.0f) key += floorf(d->x * 5.0f) + 0.37f * floorf(d->z * 5.0f);
    }
    if (key != f->deer_key) { f->deer_key = key; f->ckey[2] = 1e9f; }      // (one near by has moved: its shadow too)
}
// the skyline: how high the land stands all round, as seen from the camera. For each direction the greatest slope of a line of sight that the ground up to a distance still stops: what stands behind and lies lower is not drawn
#define SK_DIRS 512
#define SK_RINGS 40
static float sk_land[SK_DIRS][SK_RINGS], sk_wall[SK_DIRS][SK_RINGS], sk_at[SK_RINGS], sk_cam[3]; static bool sk_on, sk_have[SK_DIRS];
static void fl__skyline(const float cam[3]) {
    const float g = geo_terrain_seen_height(cam[0], cam[2]);
    sk_on = g > -1e5f && cam[1] > g + 0.3f; if (!sk_on) return;             // (under the ground there is another way to look out)
    if (memcmp(sk_cam, cam, sizeof sk_cam) || sk_at[0] <= 0.0f) memset(sk_have, 0, sizeof sk_have);
    memcpy(sk_cam, cam, sizeof sk_cam); for (int k = 0; k < SK_RINGS; k++) if (sk_at[k] <= 0.0f) sk_at[k] = 6.0f * powf(1.115f, (float)k);      // (6 m to 420 m)
    for (int a = 0; a < SK_DIRS; a++) for (int k = 0; k < SK_RINGS; k++) sk_wall[a][k] = -1e9f;
}
static const float *fl__skydir(int a) {                                    // (only the directions that something stands in)
    float *o = sk_land[a]; if (sk_have[a]) return o; sk_have[a] = true;
    const float t = ((float)a + 0.5f) * (6.2831853f / SK_DIRS), c = cosf(t), s = sinf(t); float top = -1e9f;
    for (int k = 0; k < SK_RINGS; k++) { const float d = sk_at[k], e = (geo_terrain_seen_height(sk_cam[0] + c * d, sk_cam[2] + s * d) - 0.4f - 0.006f * d - sk_cam[1]) / d; if (e > top) top = e; o[k] = top; }
    return o;
}
// a building hides what is behind it as well, as high as it has no gap (fl__massive)
static void fl__skywall(const float *wall, float reach, const FlInst *q) {
    const float dx = q->x - sk_cam[0], dz = q->z - sk_cam[2], d = sqrtf(dx * dx + dz * dz), R = reach * q->scale; if (!wall || !sk_on || d < R + 2.0f || d > 260.0f) return;
    const float far_ = d + R, a0 = atan2f(dz, dx), half = asinf(R / d), da = 6.2831853f / SK_DIRS; int k0 = 0; while (k0 < SK_RINGS && sk_at[k0] < far_) k0++; if (k0 == SK_RINGS) return;
    for (int i = (int)ceilf((a0 - half) / da), i1 = (int)floorf((a0 + half) / da) - 1; i <= i1; i++) {      // (the strip between two directions is hidden when both of its sides are)
        float h = 1e9f;
        for (int e = 0; e < 3 && h > 0.0f; e++) {
            const float a = ((float)i + 0.5f * (float)e) * da, c = cosf(a), s = sinf(a), u = (s * dx - c * dz) / q->scale; float t = (a - q->yaw) * (FL_SIDES / 3.14159265f); t -= floorf(t / (2.0f * FL_SIDES)) * 2.0f * FL_SIDES; const int v = (int)t;
            for (int w = 0; w < 2 && h > 0.0f; w++) {
                const int side = (v + w) % (2 * FL_SIDES), m = side >= FL_SIDES; const float x = ((m ? -u : u) / reach * 0.5f + 0.5f) * FL_COLS - 0.5f; const int j = (int)floorf(x); if (j < 0 || j + 1 >= FL_COLS) { h = 0.0f; break; }
                const float *o = wall + (side - (m ? FL_SIDES : 0)) * FL_COLS; h = fminf(h, fminf(o[j], o[j + 1]));
            }
        }
        if (h < 1.0f) continue;
        const float dy = q->y + (h - 0.3f) * q->scale - sk_cam[1], e = dy / (dy > 0.0f ? far_ : d - R); float *o = sk_wall[(i + 2 * SK_DIRS) % SK_DIRS];
        for (int k = k0; k < SK_RINGS && o[k] < e; k++) o[k] = e;
    }
}
// true: all of a thing that stands at x, z from y up to y + h, w wide either side, is behind the land
static bool fl__hidden(float x, float y, float z, float h, float w) {
    const float dx = x - sk_cam[0], dz = z - sk_cam[2], d = sqrtf(dx * dx + dz * dz), near_ = d - w * 1.1f; if (!sk_on || near_ < 12.0f || w > 0.5f * d) return false;
    const float dy = y + h - sk_cam[1], e = dy / (dy > 0.0f ? near_ : d + w);
    int k = (int)(logf(near_ / 6.0f) * 9.1861f); if (k < 0) return false; if (k > SK_RINGS - 1) k = SK_RINGS - 1; while (k > 0 && sk_at[k] > near_) k--;
    const float a = atan2f(dz, dx), half = asinf(fminf(w * 1.1f / d, 0.9f)); const int i0 = (int)floorf((a - half) * (SK_DIRS / 6.2831853f)) + SK_DIRS * 2, i1 = (int)ceilf((a + half) * (SK_DIRS / 6.2831853f)) + SK_DIRS * 2;
    for (int i = i0; i <= i1; i++) if (sk_wall[i % SK_DIRS][k] < e && fl__skydir(i % SK_DIRS)[k] < e) return false;
    return true;
}

// some water of the level `y` can be seen: along each direction in view, is there a place under it that no nearer hill hides (its plane is a grid of 55 000 corners)
static bool fl__water(const r_view *v, float y) {
    if (!sk_on) return true; const float *m = v->view_proj, *c = sk_cam; if (geo_terrain_seen_height(c[0], c[2]) < y + 0.3f) return true;
    static int seen_; for (int a_ = 0; a_ < SK_DIRS; a_++) {      // (first where some was seen a frame ago)
        const int a = (seen_ + a_) % SK_DIRS; const float t = ((float)a + 0.5f) * (6.2831853f / SK_DIRS), dx = cosf(t), dz = sinf(t); float top = -1e9f, d = 4.0f; int w = 0;
        for (; d < 6000.0f; d *= 1.115f) {
            const float x = c[0] + dx * d, z = c[2] + dz * d, h[2] = { m[0] * x + m[4] * y + m[8] * z + m[12], m[3] * x + m[7] * y + m[11] * z + m[15] }, side = 0.06f * d + 4.0f; if (h[1] < 0.2f || fabsf(h[0]) > h[1] + side * 2.0f) { if (d > 40.0f) break; }
            const float g = geo_terrain_seen_height(x, z), e = (y + 1.0f - c[1]) / d; if (g < y + 0.4f && e >= top) { seen_ = a; return true; }
            const float s = (g - 0.4f - 0.006f * d - c[1]) / d; if (s > top) top = s; while (w < SK_RINGS - 1 && sk_at[w + 1] <= d) w++; if (sk_at[w] <= d && sk_wall[a][w] > top) top = sk_wall[a][w]; if (top > e && c[1] >= y && top >= 0.0f) break;      // (nothing at that level shows past this)
        }
    }
    return false;
}

// From one level to the next a plant fades over in half a second, from the moment it has come near or gone far enough, not over a stretch of the way: with a stretch many stood half in the one and half in
// the other (both drawn, and seen as dots), and without the TAA they had to change at once. Which level each stands in is kept by its place; one that was not in view in the last frame has no past: it is at once what it should be
#define FL_FADE 0.5f
typedef struct FlWas { uint32_t key, frame; float t; uint8_t at, to; } FlWas; static FlWas fl_was[1u << 16]; static uint32_t fl_frame; static float fl_dt;
static int fl__level(const FlInst *q, float size, const float edge[2], int levels, bool jump, float *share) {      // the finer of the levels it is drawn with now; share: how much the coarser one after it has (0: only the one)
    int want = 0; while (want < levels - 1 && size < edge[want]) want++;
    const uint32_t key = vg_hash((uint32_t)(int)(q->x * 32.0f) * 73856093u ^ (uint32_t)(int)(q->z * 32.0f) * 19349663u ^ (uint32_t)q->id ^ (q->need < FL_ON_WALL + 1.0f && q->need > FL_ON_WALL - 150.0f ? (uint32_t)(int)(q->y * 32.0f + 32768.0f) * 83492791u : 0u)) | 1u;      /* (ivy hangs over ivy at the same place: they had one memory between them, and flickered) */ FlWas *w = NULL; *share = 0.0f;
    for (uint32_t k = 0; k < 4 && !w; k++) { FlWas *e = &fl_was[(key + k) & 0xffffu]; if (e->key == key || fl_frame - e->frame > 2u) w = e; } if (!w) return want;
    if (w->key != key || fl_frame - w->frame > 2u || jump) { w->key = key; w->at = w->to = (uint8_t)want; w->t = 0.0f; } w->frame = fl_frame;
    if (w->at == w->to && want != w->at) { const int n = want > w->at ? w->at + 1 : w->at - 1; const float e = edge[n > w->at ? w->at : n]; if (n > w->at ? size < 0.93f * e : size > 1.07f * e) { w->to = (uint8_t)n; w->t = 0.0f; } }      // (a little further than the edge, or one on it would go to and fro)
    if (w->at == w->to) return w->at;
    w->t += fl_dt / FL_FADE; if (w->t >= 1.0f) { w->at = w->to; return w->at; }
    *share = w->to > w->at ? w->t : 1.0f - w->t; *share = fminf(fmaxf(*share, 0.02f), 0.98f); return w->to > w->at ? w->at : w->to;
}
static void fl__prepare(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v, const FramePlan *plan) {
    Flora *f = r->flora;
    if (!f) return;
    memset(f->n, 0, sizeof f->n);
    f->npic = f->tris = 0;
    if (!v || (!r->veg.trees && !r->veg.bushes) || (r->dbg & 2097152)) return;
    const float wide = r__wide(r), sc = 1.0f - (plan->veg_error - 1.0f) / 3.0f * 0.5f;
    const float clear[4] = { r->rk_mlo[0] - 22.0f, r->rk_mlo[1] - 22.0f, r->rk_mhi[0] + 22.0f, r->rk_mhi[1] + 30.0f };      // (no tree in front of the model)
    fl_under = plan->under;
    fl__list(f, &r->veg, &r->weather, r->water.on ? r->water.level : -1e3f, plan->decor, r->ultra ? 3.0f : (1.0f + wide) * r->fol_far, v->cam_pos, r->veg.trees ? r->veg.tree_distance * (r->ultra ? 2.6f : (0.6f + 0.4f * sc) * (1.0f + 1.3f * wide) * r->tree_far) : 0.0f, r->veg.bushes ? r->veg.bush_distance * (r->ultra ? 4.0f : (0.6f + 0.4f * sc) * (1.0f + 3.0f * wide) * r->fol_far) : 0.0f, 1.0f, r->paint_world > 0.0f || r->pwin != NULL, r->has_model && r->rk_ready ? clear : NULL, r->wait_ground || r->ultra || r->hm_stream);
    if (plan->decor > 0.02f || bt_rowing() || tc_.on > 0.0f || tc_.want) fl__deer(r, f, v);
    static uint8_t lod[FL_MAX];                                             // 0 near, 1 light, 2 picture, 3 out of view
    static float wear[FL_MAX]; const float bark_ = (r->tune & 64) ? 0.0f : r->ultra ? 14.0f : 9.0f * fminf(plan->decor, 1.0f);      // how far off trunks wear their skin of bark (m): the planner's dial for small things. wear: 0 on, 1 and more: none
    static float fade[FL_MAX];                                              // the share the next level has already (0: none; both are drawn then: tree.frag)
    const float *m = v->view_proj;
    float pl[4][4];
    for (int i = 0; i < 4; i++) {                                            // left, right, bottom, top
        float sg = (i & 1) ? -1.0f : 1.0f, len = 0.0f;
        for (int c = 0; c < 4; c++) { pl[i][c] = m[c * 4 + 3] + sg * m[c * 4 + (i >> 1)]; if (c < 3) len += pl[i][c] * pl[i][c]; }
        len = 1.0f / sqrtf(len);
        for (int c = 0; c < 4; c++) pl[i][c] *= len;
    }
    const float px = r->lod_px, kw = plan->veg_error / (1.0f + 1.5f * wide), k0 = 100.0f * kw, k1 = 40.0f * kw;
    r->fl_k0 = k0; r->fl_decor = plan->decor;
    { static Uint64 was; const Uint64 now = SDL_GetTicksNS(); fl_dt = fminf((float)(now - was) * 1e-9f, 0.1f); was = now; fl_frame++; }
    int npic = 0, nin = 0; f->nhid = 0; for (int i = 0; i < f->nall; i++) { const FlInst *q = &f->all[i]; const int id = (int)q->id; if (f->wall[id]) fl__skywall(f->wall[id], f->col[id].reach, q); }
    for (int i = 0; i < f->nall; i++) {
        const FlInst *q = &f->all[i];
        const FlPlant *p = &f->p[(int)q->id];
        float H = p->height * q->scale, w = p->radius * q->scale, rad = 0.5f * sqrtf(H * H + 4.0f * w * w), in = 1e9f; if (q->need < FL_ON_WALL + 1.0f && q->need > FL_ON_WALL - 150.0f) rad += 4.6f * q->scale;      // (what hangs down is under its place, not over it)
       
        if (w > 1.2f * H) rad += fminf(fabsf(q->rad), 0.7f) * w;      // (a fallen tree on a slope leans with it: its far end stood in the picture, and it went when its middle was out)
        const float down = f->low[(int)q->id] * q->scale; if (down > 1.0f) rad = 0.5f * sqrtf((H + down) * (H + down) + 4.0f * w * w);      // (a bay of the aqueduct stands on what is far under its place: it went out of the picture with its top)
        for (int k = 0; k < 4; k++) { float d = pl[k][0] * q->x + pl[k][1] * (q->y + (H - (down > 1.0f ? down : 0.0f)) * 0.5f) + pl[k][2] * q->z + pl[k][3]; if (d < in) in = d; }
        float dx = q->x - v->cam_pos[0], dy = q->y + H * 0.5f - v->cam_pos[1], dz = q->z - v->cam_pos[2], d = sqrtf(dx * dx + dy * dy + dz * dz), hp = fmaxf(H, w * 1.8f) * px / (d > 1.0f ? d : 1.0f);      // (a bush is wider than it is high)
        if (p->kind == 3 && f->big[(int)q->id]) hp *= (float)f->big[(int)q->id];                   // (a wall or a fallen tree is long, not high: it keeps its stones and roots further out)
        if (in >= -rad && !(r->tune & 256) && q->y > geo_terrain_seen_height(q->x, q->z) - 2.0f && fl__hidden(q->x, q->y, q->z, H * 1.05f + 0.5f, w)) { f->nhid++; lod[i] = 3; fade[i] = 0.0f; continue; }
        if (in < -rad) { lod[i] = 3; fade[i] = 0.0f; continue; }
        float e = 0.0f, edge[2]; uint8_t l; const bool jump = r->ultra || r->acc_n > -9, room_ = nin + 2 <= FL_MAX - (f->nall - i);
        if (p->kind == 3 && (int)q->id >= f->pics) {                        // (no picture of these: they go when they are a few pixels)
            const float s = fmaxf(H, w * 1.3f) * px / (d > 1.0f ? d : 1.0f), least = (f->live[(int)q->id] ? 2.5f : f->big[(int)q->id] == 10 && H > 2.5f ? 2.8f : p->kind == 3 && H > 1.2f ? 4.5f : 8.0f) * plan->veg_error;      // (a house does not go away because the picture is small)
            edge[0] = f->big[(int)q->id] == 10 ? 0.42f * k0 : k0; edge[1] = least;      // (a building keeps its slates and its beams across a market square)
            if (edge[0] < edge[1]) edge[0] = edge[1]; l = (uint8_t)fl__level(q, s, edge, 3, jump, &e); if (r->fl_force >= 0) { l = (uint8_t)(r->fl_force > 1 ? 1 : r->fl_force); e = 0.0f; } if (l == 2) { lod[i] = 3; fade[i] = 0.0f; continue; }
        } else {
            edge[0] = p->kind == 2 ? 0.75f * k0 : k0;      // (a bush's light mesh is another bush, as it were: further out then)
            edge[1] = k1 * f->dear[(int)q->id]; if (edge[0] < edge[1]) edge[0] = edge[1];
            l = (uint8_t)fl__level(q, hp, edge, p->kind == 3 && !f->tall[(int)q->id] ? 2 : 3, jump, &e); if (r->fl_force >= 0) { l = (uint8_t)(p->kind == 3 && !f->tall[(int)q->id] && r->fl_force > 1 ? 1 : r->fl_force); e = 0.0f; }
        }
        if (l == 1 && (int)q->id >= f->pics) { fade[i] = e; f->n[(int)q->id][1]++; nin++; lod[i] = 1; continue; }
        fade[i] = e = room_ ? e : 0.0f;
        if (l < 2) { f->n[(int)q->id][l]++; nin++; } else if (l == 2) { npic++; nin++; }
        if (e > 0.0f) { if (l == 0) f->n[(int)q->id][1]++; else npic++; nin++; }
        lod[i] = l; wear[i] = 2.0f;
        if (l == 0 && bark_ > 2.0f && f->skin[(int)q->id] >= 0) { const float far_ = sqrtf(dx * dx + dz * dz), at_ = (far_ - bark_ + 1.5f) / 1.5f; if (at_ < 1.0f) { wear[i] = fmaxf(at_, 0.0f); f->n[f->skin[(int)q->id]][0]++; nin++; } }      // (its skin of bark comes in over the trunk, by the same dither as a mesh)
    }
    int at = 0, w[FL_PLANTS][2];
    for (int k = 0; k < f->np; k++) for (int l = 0; l < 2; l++) { f->first[k][l] = w[k][l] = at; at += f->n[k][l]; f->tris += f->n[k][l] * (int)f->p[k].num[l] / 3; }
    if (at + npic > FL_MAX) npic = FL_MAX - at;
    f->fpic = at; f->npic = npic; at += npic; f->tris += npic * 2;
    if (!at) return;
    FlInst *map = (FlInst *)SDL_MapGPUTransferBuffer(r->dev, f->tb, true);
    if (!map) { memset(f->n, 0, sizeof f->n); f->npic = 0; return; }
    int ip = f->fpic;
    for (int i = 0; i < f->nall; i++) {
        const FlInst *q = &f->all[i];
        int id = (int)q->id, l = lod[i];
        if (l > 2) continue;
        FlInst *a = l < 2 ? &map[w[id][l]++] : ip < f->fpic + npic ? &map[ip++] : NULL;
        if (l == 0 && wear[i] < 1.0f) { FlInst *b = &map[w[f->skin[id]][0]++]; *b = *q; b->id = (float)f->skin[id] + wear[i] * 0.25f; }
        if (a) { *a = *q; a->id += fade[i] * 0.25f; }                       // (the fraction of the plant's number: 0 to 1/4 leaving, 1/4 to 1/2 coming)
        if (fade[i] <= 0.0f || (l == 1 && id >= f->pics)) continue;
        a = l == 0 ? &map[w[id][1]++] : ip < f->fpic + npic ? &map[ip++] : NULL;
        if (a) { *a = *q; a->id += 0.25f + fade[i] * 0.25f; }
    }
    SDL_UnmapGPUTransferBuffer(r->dev, f->tb);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src = { f->tb, 0 };
    SDL_GPUBufferRegion dst = { f->inst, 0, (Uint32)((size_t)at * sizeof(FlInst)) };
    SDL_UploadToGPUBuffer(cp, &src, &dst, true);
    SDL_EndGPUCopyPass(cp);
}
// the kinds, two rows each: plant.comp, tree_vs.glsl
static void fl__kinds(const R *r, const Flora *f, float pl[768][4]) {
    memset(pl, 0, 768 * 16);
    for (int i = 0; i < f->np; i++) { const FlPlant *p = &f->p[i]; pl[i * 2][0] = p->height; pl[i * 2][1] = p->radius; pl[i * 2][2] = p->cy; pl[i * 2][3] = p->ry; pl[i * 2 + 1][0] = p->rr; float a = fl__autumn(p->name); pl[i * 2 + 1][1] = a == 4.0f && r->weather.bare > 0.6f ? 3.0f : !strcmp(p->name, "broom") && r->weather.bare > 0.6f ? 0.0f : a; }      // (a bramble keeps its leaves, but not their red)
}
// what is the same for all of a plant is worked out once (plant.comp), not at each of its vertices
static void fl__know(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v, const FramePlan *plan) {
    Flora *f = r->flora; if (!f) return; const int n = f->fpic + f->npic; if (n < 1 || !v) return;
    float vtu[VT_LEVELS + 2][4]; r__vt_block(r, vtu); VegBlock g; r__veg_block(r, v, plan, v->view_proj, vtu, &g); g.k[0] = (float)n; g.k[1] = (float)f->fpic; g.k[3] = r->has_model && !r->model_open ? 1.0f : 0.0f;
    SDL_GPUStorageBufferReadWriteBinding rw; SDL_zero(rw); rw.buffer = f->know; rw.cycle = true; SDL_GPUComputePass *cp = SDL_BeginGPUComputePass(cmd, NULL, 0, &rw, 1); if (!cp) return;
    memset(g.blades, 0, sizeof g.blades); const SDL_GPUTextureSamplerBinding rock_ = r__rock(r, g.blades); SDL_GPUTextureSamplerBinding sb[6] = { { r->hm, r->smp_hm }, { r->vt, r->smp_vt ? r->smp_vt : r->smp_lin }, { r->vtsky, r->smp_vt ? r->smp_vt : r->smp_lin }, r__ledge(r), r__ledge2(r), rock_ }; SDL_GPUBuffer *in[1] = { f->inst };
    SDL_BindGPUComputePipeline(cp, f->kpipe); SDL_BindGPUComputeSamplers(cp, 0, sb, 6); SDL_BindGPUComputeStorageBuffers(cp, 0, in, 1); SDL_PushGPUComputeUniformData(cmd, 0, &g, sizeof g); static float pl[768][4]; fl__kinds(r, f, pl); SDL_PushGPUComputeUniformData(cmd, 1, pl, 4096); SDL_PushGPUComputeUniformData(cmd, 2, pl[256], 4096); SDL_PushGPUComputeUniformData(cmd, 3, pl[512], 4096);      /* (three pieces: SDL takes no more than 4096 bytes at once) */ SDL_DispatchGPUCompute(cp, (Uint32)(n + 63) / 64, 1, 1); SDL_EndGPUComputePass(cp);
}
// the draws. gu: the vertex block it shares with the grass (veg.vert), whose fourth number of hp says: 1 a picture
static void fl__draw(R *r, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, void *gu, size_t gu_size, float *kind, int which) {      // which: 1 their depth, 2 their light, 3 both
    Flora *f = r->flora;
    if (!f) return;
    static float kd_[768][4]; fl__kinds(r, f, kd_);
    for (int light = 0; light < (r->tune & 1 ? 1 : 2); light++) {
    if (!(which & (1 << light))) continue;
    SDL_BindGPUGraphicsPipeline(pass, light > 0 ? f->pipe : f->zpipe);
    SDL_GPUBufferBinding vb[2] = { { f->vb, 0 }, { f->know, 0 } }, ib = { f->ib, 0 };
    SDL_BindGPUVertexBuffers(pass, 0, vb, 2);
    SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_GPUTextureSamplerBinding fs[8] = { { f->tile, f->smp }, { f->pic, f->smp }, { f->picn, f->smp }, { f->can, r->smp_lin }, { r->pls, r->smp_sm }, lm_bind(r), { f->bump, f->smp }, { r->rnd, r->smp_rnd } };
    SDL_BindGPUFragmentSamplers(pass, 0, fs, light > 0 ? 8 : 2);
   
    *kind = 0.0f;
    SDL_PushGPUVertexUniformData(cmd, 0, gu, (Uint32)gu_size);
    for (int l = 0; l < 2; l++) { if (r->tune & (2 << l)) continue; *kind = 0.25f * (float)l; SDL_PushGPUVertexUniformData(cmd, 0, gu, (Uint32)gu_size); for (int lean = 0; lean < 2; lean++) { bool bound = false; for (int k = 0; k < f->np; k++)
        if (f->n[k][l] && (lean == 1) == (kd_[k * 2 + 1][1] < 11.5f && !(r->tune & 536870912))) { if (!bound) { bound = true; SDL_BindGPUGraphicsPipeline(pass, lean ? light ? f->lpipe : f->lzpipe : light ? f->pipe : f->zpipe); } if (light) vw_lod(pass, l); SDL_DrawGPUIndexedPrimitives(pass, f->p[k].num[l], (Uint32)f->n[k][l], f->p[k].first[l], (Sint32)f->p[k].base[l], (Uint32)f->first[k][l]); } } }
    SDL_BindGPUGraphicsPipeline(pass, light > 0 ? f->pipe : f->zpipe);
    if (f->npic && !(r->tune & 8)) {
        *kind = 1.0f;
        SDL_PushGPUVertexUniformData(cmd, 0, gu, (Uint32)gu_size);
        if (light) vw_lod(pass, 2);
        SDL_DrawGPUPrimitives(pass, 6, (Uint32)f->npic, 0, (Uint32)f->fpic);
    }
    }
}
