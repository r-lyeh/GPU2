// view.c: the picture drawn as something else, to see where the time goes (part of gpu.c). r_set_view, F5 and Shift+F5, the row `view` in the window, `view NAME` in a ticket.
//   cost       the programs' instructions for each pixel, all layers added up, the pixels thrown away at triangles' edges too. The numbers are the UHD 630's, by Intel's own compiler (tools/cycles.py). White: 60000
//   overdraw   how many times each pixel was worked out (white: 16)
//   quads      what of that went to pixels outside the triangles: a GPU works in squares of 2 x 2 (white: 8 pixels thrown away for each one)
//   triangles  their edges, added up (white: 16 in one pixel): from yellow on there are more of them than pixels
//   lod        green, yellow, orange, red ..: the finest shape, the next, .. ; grey: what has no levels
//   textures   what the texture's finest level would give a pixel: green as many texels as pixels, blue too few (blurred), red too many (its smaller levels are taken)
//   programs   a colour for each program
//   collision  only what holds one up and what one bumps into on foot (src/solid.c)
// How: each pipeline of the scene has a twin, made when a view first asks for it: the same triangles against the same depth, but the pixels say 1, and the blending multiplies that by a constant and adds. So nothing here costs
// the ordinary picture anything. The ground leaves early in places, and near the camera it is a ray's work and decides its own depth: it keeps its programs, which answer for themselves (counts.z 20 to 22 in shaders/terrain.glsl)
#define VW_MAX 96
enum { VW_NONE, VW_COST, VW_OVERDRAW, VW_QUADS, VW_TRIANGLES, VW_LOD, VW_TEXTURES, VW_PROGRAMS, VW_COLLISION, VW_N };
static const char *const VW_NAME[VW_N] = { "off", "cost", "overdraw", "quads", "triangles", "lod", "textures", "programs", "collision" };
typedef struct VwPipe {
    SDL_GPUGraphicsPipeline *pipe, *twin[3];            // added up; its lines, added up; one colour
    SDL_GPUGraphicsPipelineCreateInfo ci; SDL_GPUColorTargetDescription ct[2]; SDL_GPUVertexBufferDescription vb[4]; SDL_GPUVertexAttribute at[8];
    float instr; const char *name; bool own; int id;
} VwPipe;
static struct { VwPipe p[VW_MAX]; int n; SDL_GPUShader *sh[256]; const unsigned char *spv[256]; int ns; SDL_SpinLock lock; int view; bool on; SDL_GPUShader *fs[2]; SDL_Thread *th; SDL_AtomicInt quit, first, ready[3]; int asked; } vw_;

// what a program costs: instructions for one pixel on the UHD 630 (tools/cycles.py; a loop counted once). The near ground's ray takes its steps several times
static float vw_cost(const unsigned char *spv, const char **name) {
#define VW(P, C) if (spv == P##_frag_spv) { *name = #P; return C; }
    VW(terrain, 9900.0f) VW(terrain_far, 5950.0f) VW(terrain_hole, 10380.0f) VW(sdf, 15000.0f) VW(tree, 4410.0f) VW(veg, 1470.0f) VW(water, 2510.0f) VW(sea, 9980.0f) VW(river, 6750.0f) VW(prop, 6640.0f)
    VW(small, 1380.0f) VW(spray, 280.0f) VW(sock, 810.0f) VW(plume, 580.0f) VW(vshadow, 195.0f)
#undef VW
    return 0.0f;
}
static void vw_shader(SDL_GPUShader *s, const unsigned char *spv) { if (!s) return; SDL_LockSpinlock(&vw_.lock); if (vw_.ns < 256) { vw_.sh[vw_.ns] = s; vw_.spv[vw_.ns++] = spv; } SDL_UnlockSpinlock(&vw_.lock); }
// a pipeline of the scene has been made: what it was made of is kept
static void vw_pipe(SDL_GPUGraphicsPipeline *p, const SDL_GPUGraphicsPipelineCreateInfo *ci) {
    const SDL_GPUGraphicsPipelineTargetInfo *t = &ci->target_info;
    if (!p || t->num_color_targets != 2 || !t->has_depth_stencil_target || t->color_target_descriptions[0].format != R_SCENE_FMT || t->color_target_descriptions[1].format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
        || (t->color_target_descriptions[0].blend_state.enable_color_write_mask && !t->color_target_descriptions[0].blend_state.color_write_mask)) return;      // (another pass; or its depth alone)
    SDL_LockSpinlock(&vw_.lock);
    VwPipe *q = NULL; for (int i = 0; i < vw_.n && !q; i++) if (!vw_.p[i].pipe || vw_.p[i].pipe == p) q = &vw_.p[i];
    if (!q && vw_.n < VW_MAX) q = &vw_.p[vw_.n++];
    if (q) {
        memset(q, 0, sizeof *q); q->pipe = p; q->ci = *ci; q->id = (int)(q - vw_.p); q->name = "?";
        memcpy(q->ct, t->color_target_descriptions, sizeof q->ct);
        const SDL_GPUVertexInputState *v = &ci->vertex_input_state;
        for (Uint32 i = 0; i < v->num_vertex_buffers && i < 4; i++) q->vb[i] = v->vertex_buffer_descriptions[i];
        for (Uint32 i = 0; i < v->num_vertex_attributes && i < 8; i++) q->at[i] = v->vertex_attributes[i];
        for (int i = 0; i < vw_.ns; i++) if (vw_.sh[i] == ci->fragment_shader) q->instr = vw_cost(vw_.spv[i], &q->name);
        q->own = !strcmp(q->name, "sdf") || !strncmp(q->name, "terrain", 7);
    }
    SDL_UnlockSpinlock(&vw_.lock);
}
static SDL_GPUGraphicsPipeline *vw_twin(R *r, VwPipe *q, int k) {
    if (q->twin[k]) return q->twin[k];
    if (!vw_.fs[0]) { vw_.fs[0] = r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, view_frag_spv, sizeof view_frag_spv, view_frag_msl, sizeof view_frag_msl, 0, 0); vw_.fs[1] = r__shader(r->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, viewl_frag_spv, sizeof viewl_frag_spv, viewl_frag_msl, sizeof viewl_frag_msl, 0, 0); }
    SDL_GPUGraphicsPipelineCreateInfo ci = q->ci; SDL_GPUColorTargetDescription ct[2]; memcpy(ct, q->ct, sizeof ct);
    ci.vertex_input_state.vertex_buffer_descriptions = q->vb; ci.vertex_input_state.vertex_attributes = q->at; ci.target_info.color_target_descriptions = ct;
    if (!q->own) ci.fragment_shader = vw_.fs[k == 2];
    SDL_GPUColorTargetBlendState *b = &ct[0].blend_state; SDL_zerop(b); b->enable_blend = true; b->color_blend_op = b->alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    b->src_color_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR; b->dst_color_blendfactor = k == 2 ? SDL_GPU_BLENDFACTOR_ZERO : SDL_GPU_BLENDFACTOR_ONE; b->src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO; b->dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    SDL_zero(ct[1].blend_state); ct[1].blend_state.enable_color_write_mask = true;
    if (k == 1) { ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_LINE; ci.depth_stencil_state.enable_depth_write = false; ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        ci.rasterizer_state.enable_depth_bias = true; ci.rasterizer_state.depth_bias_constant_factor = -40.0f; ci.rasterizer_state.depth_bias_slope_factor = -2.0f; }      // (a line's depth is not quite its triangle's)
    q->twin[k] = SDL_CreateGPUGraphicsPipeline(r->dev, &ci);
    if (!q->twin[k]) { SDL_Log("gpu2: no view of %s: %s", q->name, SDL_GetError()); q->twin[k] = q->pipe; }
    return q->twin[k];
}
// In a window all twins are made by a thread of their own right after the start, so that a view is there when it is asked for (one after the other when first looked at they took up to 20 s, and the picture stood still).
// Asked for earlier than that, its own come next, and until then the picture stays the ordinary one
static int vw_kind(int view) { return view == VW_TRIANGLES ? 1 : view >= VW_LOD ? 2 : 0; }
static int SDLCALL vw_run(void *arg) {
    R *r = (R *)arg; SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); const Uint64 t0 = SDL_GetTicks(); int made = 0;
    for (;;) {
        int k = SDL_GetAtomicInt(&vw_.first); if (k < 0 || SDL_GetAtomicInt(&vw_.ready[k])) for (k = 0; k < 3 && SDL_GetAtomicInt(&vw_.ready[k]); k++) {} if (k >= 3) break;
        const int f = SDL_GetAtomicInt(&vw_.first); bool all = true;
        for (int i = 0; i < vw_.n && all; i++) { if (SDL_GetAtomicInt(&vw_.quit)) return 0; if (f != SDL_GetAtomicInt(&vw_.first)) { all = false; break; } if (!vw_.p[i].pipe || vw_.p[i].twin[k] || (k == 1 && !strcmp(vw_.p[i].name, "sdf"))) continue; vw_twin(r, &vw_.p[i], k); made++; }
        if (all) SDL_SetAtomicInt(&vw_.ready[k], 1);
    }
    SDL_Log("gpu2: the debug views are ready: %d programs in %llu ms, beside the picture", made, (unsigned long long)(SDL_GetTicks() - t0)); return 0;
}
void r_prepare_views(R *r) {
    if (vw_.th || !vw_.n) return; SDL_SetAtomicInt(&vw_.first, -1); (void)vw_twin(r, &vw_.p[0], 0);      // (the two short programs that all of them share)
    const SDL_PropertiesID q = SDL_CreateProperties(); SDL_SetPointerProperty(q, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)vw_run); SDL_SetStringProperty(q, SDL_PROP_THREAD_CREATE_NAME_STRING, "views");
    SDL_SetPointerProperty(q, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, r); SDL_SetNumberProperty(q, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 8 << 20); vw_.th = SDL_CreateThreadWithProperties(q); SDL_DestroyProperties(q);
}
static bool vw_wait(int view) { return vw_.th && view != VW_NONE && view != VW_COLLISION && !SDL_GetAtomicInt(&vw_.ready[vw_kind(view)]); }
static void vw_tick(void) { if (vw_.asked && !vw_wait(vw_.asked)) { vw_.view = vw_.asked; vw_.on = vw_.view != VW_NONE && vw_.view != VW_COLLISION; vw_.asked = 0; } }
static const float VW_HUE[8][3] = { { 0.20f, 0.85f, 0.30f }, { 0.85f, 0.85f, 0.20f }, { 0.95f, 0.55f, 0.15f }, { 0.95f, 0.22f, 0.18f }, { 0.80f, 0.25f, 0.85f }, { 0.35f, 0.35f, 0.95f }, { 0.25f, 0.80f, 0.90f }, { 0.50f, 0.50f, 0.50f } };
static void vw_lod(SDL_GPURenderPass *pass, int l) { if (vw_.on && vw_.view == VW_LOD) { l = l < 0 ? 7 : l > 6 ? 6 : l; SDL_SetGPUBlendConstants(pass, (SDL_FColor){ VW_HUE[l][0], VW_HUE[l][1], VW_HUE[l][2], 1.0f }); } }
static void vw_bind(R *r, SDL_GPURenderPass *pass, SDL_GPUGraphicsPipeline *p) {
    VwPipe *q = NULL; if (vw_.on) for (int i = 0; i < vw_.n && !q; i++) if (vw_.p[i].pipe == p) q = &vw_.p[i];
    if (!q || (vw_.view == VW_TEXTURES && (q->own || !strcmp(q->name, "tree")))) { SDL_BindGPUGraphicsPipeline(pass, p); return; }
    const int k = vw_kind(vw_.view);
    if (k == 1 && !strcmp(q->name, "sdf")) { SDL_BindGPUGraphicsPipeline(pass, vw_twin(r, q, 0)); SDL_SetGPUBlendConstants(pass, (SDL_FColor){ 0, 0, 0, 1 }); return; }      // (no triangles: a ray for each pixel)
    SDL_BindGPUGraphicsPipeline(pass, vw_twin(r, q, k)); SDL_FColor c = { fminf(4.0f * q->instr / 60000.0f, 1.0f), 1.0f / 16.0f, 0.5f, 1.0f };
    if (vw_.view == VW_LOD) c = (SDL_FColor){ VW_HUE[7][0], VW_HUE[7][1], VW_HUE[7][2], 1.0f };
    else if (vw_.view == VW_TEXTURES) c = (SDL_FColor){ 0.0f, 0.0f, 0.35f, 1.0f };
    else if (vw_.view == VW_PROGRAMS) { const float h = (float)q->id * 0.618034f; for (int i = 0; i < 3; i++) (&c.r)[i] = 0.55f + 0.40f * cosf(6.2832f * (h + (float)i / 3.0f)); }
    SDL_SetGPUBlendConstants(pass, c);
}
static void vw_stop(void) { if (vw_.th) { SDL_SetAtomicInt(&vw_.quit, 1); SDL_WaitThread(vw_.th, NULL); vw_.th = NULL; } }
static void vw_free(SDL_GPUDevice *dev) {      // (the shaders were kept for the twins)
    vw_stop();
    for (int i = 0; i < vw_.n; i++) for (int k = 0; k < 3; k++) if (vw_.p[i].twin[k] && vw_.p[i].twin[k] != vw_.p[i].pipe) SDL_ReleaseGPUGraphicsPipeline(dev, vw_.p[i].twin[k]);
    for (int i = 0; i < vw_.ns; i++) (SDL_ReleaseGPUShader)(dev, vw_.sh[i]);
    memset(&vw_, 0, sizeof vw_);
}
#define SDL_BindGPUGraphicsPipeline(pass, p) vw_bind(r, pass, p)
