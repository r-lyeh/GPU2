// solid.c: the view "collision" (src/view.c): only what holds one up and what one bumps into on foot, as src/walk.c asks for it, and nothing else (part of gpu.c).
//   green    the land; orange where it is too steep to go up. In a cave its floor
//   blue     what people have built, where one can stand on it; violet: its walls and its roofs too steep to stand on
//   brown    trunks of trees that stop one, two metres of them; yellow: logs that lie, as high as they are taken for, and fences
//   red      the caves' rock, in blocks of 0.6 m: how near to it one gets
// Made anew when one has gone 1.5 m, for 40 m around, on the CPU. What is missing here lets one through, and what is here and not in the picture stops one for no reason.
#define SO_MOST (3 * 900000)
typedef struct SoVert { float p[3]; uint8_t c[4]; } SoVert;
static struct { SDL_GPUGraphicsPipeline *pipe; SDL_GPUBuffer *vb; SDL_GPUTransferBuffer *tb; SoVert *v; int n; float at[3]; bool bad, ok; int thing; } so_;
static void so_tri(const float a[3], const float b[3], const float c[3], uint32_t rgb, bool lines) {
    if (so_.n + 3 > SO_MOST) return; const float *q[3] = { a, b, c }; for (int i = 0; i < 3; i++) { SoVert *o = &so_.v[so_.n++]; memcpy(o->p, q[i], 12); o->c[0] = (uint8_t)(rgb >> 16); o->c[1] = (uint8_t)(rgb >> 8); o->c[2] = (uint8_t)rgb; o->c[3] = lines ? 255 : 90; } }
static void so_quad(const float a[3], const float b[3], const float c[3], const float d[3], uint32_t rgb, bool lines) { so_tri(a, b, c, rgb, lines); so_tri(a, c, d, rgb, lines); }
static void so_post(float x, float z, float r, float y, float h, uint32_t rgb) {
    enum { N = 9 }; float p[2][N + 1][3]; for (int k = 0; k < 2; k++) for (int i = 0; i <= N; i++) { const float a = 6.2831853f * (float)(i % N) / N; p[k][i][0] = x + r * cosf(a); p[k][i][1] = y + (k ? h : 0.0f); p[k][i][2] = z + r * sinf(a); }
    const float top[3] = { x, y + h, z }; for (int i = 0; i < N; i++) { so_quad(p[0][i], p[0][i + 1], p[1][i + 1], p[1][i], rgb, false); so_tri(p[1][i], p[1][i + 1], top, rgb, false); }
}
static void so_make(const R *r, const float cam[3]) {
    const Flora *f = r->flora; const float R_ = 40.0f; so_.n = 0;
    const bool in = geo_cave_count() && cam[1] < geo_terrain_height(cam[0], cam[2]) + 0.3f && gd_air(cam) < 0.0f;
    {   // the land
        enum { N = 104 }; static float h[N + 1][N + 1]; const float C = 0.5f, x0 = floorf(cam[0] / C) * C - C * N / 2, z0 = floorf(cam[2] / C) * C - C * N / 2;
        for (int k = 0; k <= N; k++) for (int i = 0; i <= N; i++) { const float x = x0 + C * (float)i, z = z0 + C * (float)k, g = geo_terrain_height(x, z), p[3] = { x, in ? cam[1] - 1.2f : g, z }, q[3] = { x, p[1] + 0.9f, z }; h[k][i] = in ? (gd_air(q) < -0.05f ? wk_land(p) : -1e9f) : wk_land(p); }
        for (int k = 0; k < N; k++) for (int i = 0; i < N; i++) {
            const float a = h[k][i], b = h[k][i + 1], c = h[k + 1][i], d = h[k + 1][i + 1]; if (a < -1e8f || b < -1e8f || c < -1e8f || d < -1e8f || fmaxf(fmaxf(a, b), fmaxf(c, d)) - fminf(fminf(a, b), fminf(c, d)) > 3.0f) continue;
            const float x = x0 + C * (float)i, z = z0 + C * (float)k, gx = 0.5f * (b - a + d - c) / C, gz = 0.5f * (c - a + d - b) / C, A[3] = { x, a, z }, B[3] = { x + C, b, z }, D[3] = { x, c, z + C }, E[3] = { x + C, d, z + C };
            so_quad(A, B, E, D, gx * gx + gz * gz > 1.35f * 1.35f ? 0xd07830u : 0x58a050u, (i | k) % 2 == 0);
        }
    }
    if (f) {
        for (int i = 0; i < wy_nthing; i++) {      // what is built
            const WyThing *t = &wy_thing[i]; if (!wk_near(f, t, cam, R_)) continue; const WyThing T = wk_now(f, t); const FlCol *c = &f->col[f->thing[T.name]]; const float cy = cosf(T.yaw), sy = sinf(T.yaw);
            for (int k = 0; k < c->n; k++) {
                float w[3][3]; const float *q = &c->tri[k * 9]; for (int e = 0; e < 3; e++) { const float *o = q + e * 3; w[e][0] = T.x + T.scale * (o[0] * cy - o[2] * sy); w[e][1] = T.y + T.scale * o[1] + o[0] * T.tilt; w[e][2] = T.z + T.scale * (o[0] * sy + o[2] * cy); }
                const float u[3] = { w[1][0] - w[0][0], w[1][1] - w[0][1], w[1][2] - w[0][2] }, v[3] = { w[2][0] - w[0][0], w[2][1] - w[0][1], w[2][2] - w[0][2] }, n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
                so_tri(w[0], w[1], w[2], n[0] * n[0] + n[2] * n[2] > 2.0f * n[1] * n[1] ? 0x9078c0u : 0x5090d8u, true);
            }
        }
        for (int i = 0; i < f->nall; i++) {        // what grows
            const FlInst *q = &f->all[i]; const int id = (int)q->id; const FlPlant *p = &f->p[id]; const float dx = q->x - cam[0], dz = q->z - cam[2], S = q->scale; if (dx * dx + dz * dz > R_ * R_ || p->kind == 2 || f->big[id] == 10) continue;
            if (p->kind < 2) { if (p->height * S > 2.4f) so_post(q->x, q->z, fminf(0.030f * p->height * S, 0.9f), geo_terrain_height(q->x, q->z) - 0.3f, 2.3f, 0x8a6038u); }
            else if (f->lies[id]) {
                const float c = cosf(q->yaw), s = sinf(q->yaw), W = 2.0f * p->radius * S / FL_LIE; for (int e = 0; e < FL_LIE; e++) {
                    const float *o = f->lie[f->lies[id] - 1][e]; if (o[0] <= 0.0f) continue; const float u0 = -p->radius * S + W * (float)e, v0 = S * (o[1] - o[2]), v1 = S * (o[1] + o[2]), y = q->y + S * o[0] + (f->big[id] ? (u0 + 0.5f * W) * q->rad : 0.0f), y0 = q->y - 0.3f; float k[4][3], m[4][3];
                    for (int g = 0; g < 4; g++) { const float u = u0 + (g == 1 || g == 2 ? W : 0.0f), v = g > 1 ? v1 : v0; k[g][0] = m[g][0] = q->x + u * c - v * s; k[g][2] = m[g][2] = q->z + u * s + v * c; k[g][1] = y; m[g][1] = y0; }
                    so_quad(k[0], k[1], k[2], k[3], 0xd8c048u, true); for (int g = 0; g < 4; g++) so_quad(m[g], m[(g + 1) % 4], k[(g + 1) % 4], k[g], 0xd8c048u, true); }
            } else if ((p->name[0] == 't' && p->name[1] != 'u') || (p->name[0] == 'w' && p->name[1] != 'r') || !strncmp(p->name, "fen", 3)) {
                const float c = cosf(q->yaw), s = sinf(q->yaw), L = p->radius * S; float k[4][3], m[4][3]; for (int g = 0; g < 4; g++) { const float u = g == 1 || g == 2 ? L : -L, v = g > 1 ? 0.6f : -0.6f; k[g][0] = m[g][0] = q->x + u * c - v * s; k[g][2] = m[g][2] = q->z + u * s + v * c; m[g][1] = q->y - 0.3f; k[g][1] = q->y + p->height * S; }
                so_quad(k[0], k[1], k[2], k[3], 0xd8c048u, true); for (int g = 0; g < 4; g++) so_quad(m[g], m[(g + 1) % 4], k[(g + 1) % 4], k[g], 0xd8c048u, true);
            }
        }
    }
    if (geo_cave_count() && gd_air(cam) < 6.0f) {  // the caves
        enum { N = 36, H = 16 }; static uint8_t air[N][H][N]; const float C = 0.6f, o[3] = { floorf(cam[0] / C) * C - C * N / 2, floorf(cam[1] / C) * C - C * H / 2, floorf(cam[2] / C) * C - C * N / 2 };
        for (int y = 0; y < H; y++) for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) { const float p[3] = { o[0] + C * ((float)x + 0.5f), o[1] + C * ((float)y + 0.5f), o[2] + C * ((float)z + 0.5f) }; air[z][y][x] = gd_air(p) < -0.35f || p[1] > geo_terrain_height(p[0], p[2]) ? 1 : 0; }
        for (int y = 1; y < H - 1; y++) for (int z = 1; z < N - 1; z++) for (int x = 1; x < N - 1; x++) if (air[z][y][x]) for (int d = 0; d < 6; d++) {
            const int X = x + (d == 0) - (d == 1), Y = y + (d == 2) - (d == 3), Z = z + (d == 4) - (d == 5); if (air[Z][Y][X] || d == 3) continue;      // (its floor is drawn as land)
            const int a = d / 2, b = (a + 1) % 3, c = (a + 2) % 3; const float base[3] = { o[0] + C * (float)x, o[1] + C * (float)y, o[2] + C * (float)z }; float q[4][3]; for (int g = 0; g < 4; g++) { memcpy(q[g], base, 12); q[g][a] += d & 1 ? 0.0f : C; q[g][b] += g == 1 || g == 2 ? C : 0.0f; q[g][c] += g > 1 ? C : 0.0f; }
            so_quad(q[0], q[1], q[2], q[3], 0xb05050u, false);
        }
    }
}
static void so_free(SDL_GPUDevice *dev) { if (so_.pipe) SDL_ReleaseGPUGraphicsPipeline(dev, so_.pipe); if (so_.vb) SDL_ReleaseGPUBuffer(dev, so_.vb); if (so_.tb) SDL_ReleaseGPUTransferBuffer(dev, so_.tb); SDL_free(so_.v); memset(&so_, 0, sizeof so_); }
static bool so_init(R *r) {
    if (so_.pipe || so_.bad) return !so_.bad; so_.bad = true; SDL_GPUDevice *dev = r->dev;
    SDL_GPUShader *vs = r__shader(dev, SDL_GPU_SHADERSTAGE_VERTEX, solid_vert_spv, sizeof solid_vert_spv, solid_vert_msl, sizeof solid_vert_msl, 1, 0), *fs = r__shader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT, solid_frag_spv, sizeof solid_frag_spv, solid_frag_msl, sizeof solid_frag_msl, 0, 0);
    if (vs && fs) {
        SDL_GPUColorTargetDescription ct; SDL_zero(ct); ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; const SDL_GPUVertexBufferDescription vb = { .slot = 0, .pitch = sizeof(SoVert), .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX };
        const SDL_GPUVertexAttribute at[2] = { { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 }, { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 12 } };
        SDL_GPUGraphicsPipelineCreateInfo pi; SDL_zero(pi); pi.vertex_shader = vs; pi.fragment_shader = fs; pi.vertex_input_state = (SDL_GPUVertexInputState){ &vb, 1, at, 2 }; pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.depth_stencil_state.enable_depth_test = pi.depth_stencil_state.enable_depth_write = true; pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        pi.target_info.color_target_descriptions = &ct; pi.target_info.num_color_targets = 1; pi.target_info.has_depth_stencil_target = true; pi.target_info.depth_stencil_format = r->depth_fmt; so_.pipe = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }
    if (vs) SDL_ReleaseGPUShader(dev, vs); if (fs) SDL_ReleaseGPUShader(dev, fs);
    SDL_GPUBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX; bi.size = SO_MOST * sizeof(SoVert); so_.vb = SDL_CreateGPUBuffer(dev, &bi);
    SDL_GPUTransferBufferCreateInfo ti; SDL_zero(ti); ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; ti.size = bi.size; so_.tb = SDL_CreateGPUTransferBuffer(dev, &ti); so_.v = (SoVert *)SDL_malloc(bi.size);
    so_.bad = !so_.pipe || !so_.vb || !so_.tb || !so_.v; if (so_.bad) SDL_Log("gpu2: no view of what one bumps into: %s", SDL_GetError()); return !so_.bad;
}
static void so_draw(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v) {      // into the picture that is shown
    if (!v || !so_init(r)) return;
    if (!so_.ok || so_.thing != wy_nthing || fabsf(v->cam_pos[0] - so_.at[0]) + fabsf(v->cam_pos[2] - so_.at[2]) > 1.5f || fabsf(v->cam_pos[1] - so_.at[1]) > 1.5f) {
        so_make(r, v->cam_pos); memcpy(so_.at, v->cam_pos, 12); so_.ok = true; so_.thing = wy_nthing; void *m = so_.n ? SDL_MapGPUTransferBuffer(r->dev, so_.tb, true) : NULL;
        if (m) { memcpy(m, so_.v, (size_t)so_.n * sizeof(SoVert)); SDL_UnmapGPUTransferBuffer(r->dev, so_.tb); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); const SDL_GPUTransferBufferLocation s = { so_.tb, 0 }; const SDL_GPUBufferRegion d = { so_.vb, 0, (Uint32)so_.n * sizeof(SoVert) }; SDL_UploadToGPUBuffer(cp, &s, &d, true); SDL_EndGPUCopyPass(cp); }
    }
    SDL_GPUColorTargetInfo ct; SDL_zero(ct); ct.texture = r->fin; ct.load_op = SDL_GPU_LOADOP_CLEAR; ct.store_op = SDL_GPU_STOREOP_STORE; ct.clear_color = (SDL_FColor){ 0.10f, 0.11f, 0.13f, 1.0f };
    SDL_GPUDepthStencilTargetInfo di; SDL_zero(di); di.texture = r->depth; di.clear_depth = 1.0f; di.load_op = SDL_GPU_LOADOP_CLEAR; di.store_op = SDL_GPU_STOREOP_DONT_CARE; di.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE; di.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE; di.cycle = true;
    SDL_GPURenderPass *p = r__port(r, SDL_BeginGPURenderPass(cmd, &ct, 1, &di), r->rt_w, r->rt_h); struct { float vp[16], cam[4]; } u; memcpy(u.vp, v->view_proj, 64); memcpy(u.cam, v->cam_pos, 12); u.cam[3] = 0.0f;
    if (so_.n) { SDL_BindGPUGraphicsPipeline(p, so_.pipe); const SDL_GPUBufferBinding b = { so_.vb, 0 }; SDL_BindGPUVertexBuffers(p, 0, &b, 1); SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u); SDL_DrawGPUPrimitives(p, (Uint32)so_.n, 1, 0, 0); }
    SDL_EndGPURenderPass(p);
}
