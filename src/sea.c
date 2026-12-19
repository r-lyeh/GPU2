// sea.c: the open sea, worked out once and then only looked up (part of gpu.c's unit). A square of it, SEA_L metres wide, over SEA_T seconds, both of which repeat: every wave fits into them a whole number of times.
// The waves are what a wind makes that has blown for long (JONSWAP's spectrum, wider spread the shorter they are). A sea's surface does not only go up and down, its water goes round in circles: that draws the crests
// together until they are sharp, and where they are drawn too far they fold and break. All of that is done here, so what is kept is simply how high the surface stands over each place, how it slopes, and the foam,
// which is made where it folds and takes some seconds to go. shaders/water_px.glsl looks it up in three sizes at once: the swell, the waves, the chop.
#define SEA_N 128
#define SEA_F 64                                        // moments
#define SEA_L 180.0f
#define SEA_T 32.0f
typedef struct { float r, i; } SeaC;
static void sea_fft(SeaC *a, int st, const SeaC *tw) {  // in place, SEA_N long, inverse, not scaled
    for (int i = 1, j = 0; i < SEA_N; i++) { int b = SEA_N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { const SeaC t = a[i * st]; a[i * st] = a[j * st]; a[j * st] = t; } }
    for (int n = 2; n <= SEA_N; n *= 2) for (int s = 0; s < SEA_N; s += n) for (int k = 0; k < n / 2; k++) {
        SeaC *u = &a[(s + k) * st], *v = &a[(s + k + n / 2) * st]; const SeaC w = tw[k * (SEA_N / n)], t = { v->r * w.r - v->i * w.i, v->r * w.i + v->i * w.r }; v->r = u->r - t.r; v->i = u->i - t.i; u->r += t.r; u->i += t.i; }
}
static void sea_fft2(SeaC *a, const SeaC *tw) { for (int y = 0; y < SEA_N; y++) sea_fft(a + y * SEA_N, 1, tw); for (int x = 0; x < SEA_N; x++) sea_fft(a + x, SEA_N, tw); }
static float sea_at(const float *f, float x, float y) { const int ix = (int)floorf(x), iy = (int)floorf(y), M = SEA_N - 1; const float fx = x - (float)ix, fy = y - (float)iy, a = f[(iy & M) * SEA_N + (ix & M)], b = f[(iy & M) * SEA_N + ((ix + 1) & M)], c = f[((iy + 1) & M) * SEA_N + (ix & M)], d = f[((iy + 1) & M) * SEA_N + ((ix + 1) & M)]; return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy; }
static float sea_rand(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return ((float)(*s >> 8) + 0.5f) / 16777216.0f; }
static float sea_gauss(uint32_t *s) { const float u = sea_rand(s), v = sea_rand(s); return sqrtf(-2.0f * logf(u)) * cosf(6.2831853f * v); }
// o: SEA_F x SEA_N x SEA_N x 4: the height (a fifth of it, in units of the waves' root mean square), its slopes along the wind and across it (at a height of 1 m, two thirds), the foam. most: the highest crest, in those units
static bool sea_make(int16_t *o, float *most) {
    enum { N = SEA_N, NN = SEA_N * SEA_N }; SeaC *m = (SeaC *)SDL_calloc(NN * 5, sizeof(SeaC)); float *f = (float *)SDL_calloc(NN * 6, sizeof(float)); if (!m || !f) { SDL_free(m); SDL_free(f); return false; }
    SeaC *h0 = m, *hm = m + NN, *A = m + 2 * NN, *B = m + 3 * NN, tw[N / 2]; float *w = f, *h = f + NN, *dx = f + 2 * NN, *dy = f + 3 * NN, *e = f + 4 * NN, *foam = f + 5 * NN; uint32_t seed = 4242u; double sum = 0.0;
    for (int k = 0; k < N / 2; k++) { tw[k].r = cosf(6.2831853f * (float)k / N); tw[k].i = sinf(6.2831853f * (float)k / N); }
    const float K = 6.2831853f / SEA_L, wp = 1.00f, w1 = 6.2831853f / SEA_T;      // wp: the sea's main waves: 6.3 s, 61 m long
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const int a = x < N / 2 ? x : x - N, b = y < N / 2 ? y : y - N, i = y * N + x; const float g1 = sea_gauss(&seed), g2 = sea_gauss(&seed); if ((!a && !b) || a == -N / 2 || b == -N / 2) continue; const float kx = K * (float)a, ky = K * (float)b, k = sqrtf(kx * kx + ky * ky), om = sqrtf(9.81f * k), q = om / wp; w[i] = w1 * floorf(om / w1 + 0.5f);
        const float sg = om < wp ? 0.07f : 0.09f, pk = expf(-(om - wp) * (om - wp) / (2.0f * sg * sg * wp * wp)), S = powf(om, -5.0f) * expf(-1.25f / (q * q * q * q)) * powf(2.6f, pk), sp = q < 1.0f ? 9.0f : fmaxf(9.0f * powf(q, -2.2f), 1.1f), c = fmaxf(0.5f + 0.5f * kx / k, 0.0f), D = powf(c, sp) * (0.35f + 0.18f * sp);      // (short waves run in all directions, few against the wind)
        const float P = S * D * 9.81f / (2.0f * om * k), am = sqrtf(P) * expf(-k * k * 0.10f); h0[i].r = am * g1; h0[i].i = am * g2; sum += (double)am * am * 2.0; }
    const float unit = 1.0f / sqrtf((float)sum * 1.0f); *most = 0.0f; for (int i = 0; i < NN; i++) { h0[i].r *= unit; h0[i].i *= unit; }
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) hm[y * N + x] = h0[((N - y) & (N - 1)) * N + ((N - x) & (N - 1))];
    const float chop = 1.15f, cell = SEA_L / N; double rms = 0.0; float scale = 1.0f;
    for (int turn = 0, fr = 0; turn < SEA_F + 14; turn++, fr = turn % SEA_F) {      // (once round and a little more: the first foam needs what came before it)
        const float t = SEA_T * (float)fr / SEA_F;
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const int i = y * N + x, a = x < N / 2 ? x : x - N, b = y < N / 2 ? y : y - N; const float c = cosf(w[i] * t), s = -sinf(w[i] * t), hr = h0[i].r * c - h0[i].i * s + hm[i].r * c - hm[i].i * s, hi = h0[i].r * s + h0[i].i * c - (hm[i].r * s + hm[i].i * c), k = sqrtf((float)(a * a + b * b)) + 1e-6f, ux = (float)a / k, uy = (float)b / k;
            // (two real fields in one transform: A = h + i dx, B = dy. The way sideways: i k/|k| h)
            const float xr = -ux * hi, xi = ux * hr; A[i].r = hr - xi; A[i].i = hi + xr; B[i].r = -uy * hi; B[i].i = uy * hr; }
        sea_fft2(A, tw); sea_fft2(B, tw); for (int i = 0; i < NN; i++) { h[i] = A[i].r; dx[i] = A[i].i; dy[i] = B[i].r; }
        if (!turn) { for (int i = 0; i < NN; i++) rms += h[i] * h[i]; scale = 1.0f / sqrtf((float)(rms / NN)); }
        const float go = chop * scale * 0.62f;                               // (as sharp as at waves of 0.62 m root mean square: a fresh breeze)
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {      // where did the water that now stands here come from
            float px = (float)x, py = (float)y; for (int n = 0; n < 7; n++) { const float ax = (float)x - go * sea_at(dx, px, py) / cell, ay = (float)y - go * sea_at(dy, px, py) / cell; px += 0.7f * (ax - px); py += 0.7f * (ay - py); }
            const int i = y * N + x; e[i] = scale * sea_at(h, px, py); const float g = 0.5f * go / cell, xx = 1.0f + g * (sea_at(dx, px + 1, py) - sea_at(dx, px - 1, py)), yy = 1.0f + g * (sea_at(dy, px, py + 1) - sea_at(dy, px, py - 1)), xy = g * (sea_at(dx, px, py + 1) - sea_at(dx, px, py - 1)), narrow = 0.5f * (xx + yy) - sqrtf(0.25f * (xx - yy) * (xx - yy) + xy * xy), J = 0.35f * (xx * yy - xy * xy) + 0.65f * narrow;      // (by how much a square of water shrinks, and by how much along the way it is squeezed most: the first alone puts round blobs where two waves cross, the second a thin line along the crest. After @_vulpes_velox)
           
            foam[i] = fmaxf(foam[i] * expf(-SEA_T / SEA_F / 2.4f), fminf(fmaxf((0.72f - J) * 1.7f, 0.0f), 1.0f)); if (e[i] > *most) *most = e[i]; }
        if (turn < 14) continue;
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const int i = y * N + x, M = N - 1; const float gx = (e[y * N + ((x + 1) & M)] - e[y * N + ((x - 1) & M)]) / (2.0f * cell), gy = (e[((y + 1) & M) * N + x] - e[((y - 1) & M) * N + x]) / (2.0f * cell), v[4] = { e[i] / 5.0f, gx / 1.5f, gy / 1.5f, foam[i] };
            int16_t *q = o + ((size_t)fr * NN + (size_t)i) * 4; for (int c = 0; c < 4; c++) q[c] = (int16_t)(fmaxf(fminf(v[c], 1.0f), -1.0f) * 32767.0f); }
    }
    SDL_free(m); SDL_free(f); return true;
}
static int16_t *sw_px;                                  // the same, for the processor
static SDL_GPUTexture *swell_tex(SDL_GPUDevice *dev, float *most) {
    const Uint32 size = SEA_N * SEA_N * SEA_F * 8; SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_3D; ti.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_SNORM; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.width = ti.height = SEA_N; ti.layer_count_or_depth = SEA_F; ti.num_levels = 1; ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *t = SDL_CreateGPUTexture(dev, &ti); SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = size; const double t0 = r__now();
    SDL_GPUTransferBuffer *tb = t ? SDL_CreateGPUTransferBuffer(dev, &bi) : NULL; int16_t *px = tb ? (int16_t *)SDL_MapGPUTransferBuffer(dev, tb, false) : NULL;
    if (px) {
        // (kept in .cache once it is made: the waves are the same every time)
        const int32_t key[6] = { SEA_N, SEA_F, (int32_t)SEA_L, (int32_t)SEA_T, 4, 0 }; char path[96]; SDL_snprintf(path, sizeof path, ".cache/sea_%08x.bin", (unsigned)cc_hash(0, key, sizeof key)); size_t got = 0; uint8_t *d = (uint8_t *)SDL_LoadFile(path, &got);
        if (d && got == size + 4u) { memcpy(px, d, size); memcpy(most, d + size, 4); }
        else { uint8_t *w = (uint8_t *)SDL_calloc(1, size + 4u); if (w && sea_make((int16_t *)w, most)) { memcpy(px, w, size); memcpy(w + size, most, 4); SDL_CreateDirectory(".cache"); SDL_SaveFile(path, w, size + 4u); SDL_Log("gpu2: the sea made in %.0f ms, highest crest %.2f", r__now() - t0, (double)*most); } else memset(px, 0, size); SDL_free(w); }
        if (!sw_px) sw_px = (int16_t *)SDL_malloc(size); if (sw_px) memcpy(sw_px, d && got == size + 4u ? (void *)d : (void *)px, size);
        SDL_free(d); SDL_UnmapGPUTransferBuffer(dev, tb); SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); SDL_GPUTextureTransferInfo src; SDL_GPUTextureRegion dst; SDL_zero(src); SDL_zero(dst);
        src.transfer_buffer = tb; src.pixels_per_row = SEA_N; src.rows_per_layer = SEA_N; dst.texture = t; dst.w = dst.h = SEA_N; dst.d = SEA_F; SDL_UploadToGPUTexture(cp, &src, &dst, false); SDL_EndGPUCopyPass(cp); SDL_SubmitGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev, tb);
    return t;
}

// ---- how high the water stands at a place just now: the same sums as in shaders/water_px.glsl (sea_h), for the eye, for swimmers and for boats
static float sw_h01(float x, float y) { const uint32_t a = (uint32_t)(int32_t)floorf(x + 0.5f), b = (uint32_t)(int32_t)floorf(y + 0.5f); uint32_t h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (float)((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f; }
static float sw_noise(float x, float y) { const float ix = floorf(x), iy = floorf(y); float fx = x - ix, fy = y - iy; fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy); const float a = sw_h01(ix, iy), b = sw_h01(ix + 1, iy), c = sw_h01(ix, iy + 1), d = sw_h01(ix + 1, iy + 1); return (a + (b - a) * fx) * (1.0f - fy) + (c + (d - c) * fx) * fy; }
// the square is drawn in three sizes: 410 m for the swell, 180 m for the waves, 37 m for the chop. High waves are long ones: in a storm the big two are drawn larger, and run slower for their size. sw_sq: 1 / a size (1/m), where
// its corner is, and which moment it shows; sw_w: 1 / how long it lasts (s), a moment's own start. When a size or the wind's way changes, the corners are moved so that the sea by the eye stays as it was: about the world's middle it would rush past
static float sw_w[3][2], sw_wind[2]; static bool sw_set;
static const float sw_A[3] = { -0.62f, 0.0f, 0.47f };
static void sw_uv(int i, const float K, const float wd[2], float x, float z, float o[2]) { const float c = cosf(sw_A[i]), s = sinf(sw_A[i]), a = x * wd[0] + z * wd[1], b = z * wd[0] - x * wd[1]; o[0] = (c * a + s * b) * K; o[1] = (c * b - s * a) * K; }
static void sw_step(const R *r, const float cam[3]) {
    static const float L[3] = { 410.0f, 180.0f, 37.0f }, T[3] = { 48.3f, 32.0f, 14.51f }; const float t = r__secs(r), a = r->veg.wind_deg * 0.0174532925f, wd[2] = { cosf(a), sinf(a) }, ww = r->water.waves, own = fminf(fmaxf(r->water.swell, 0.4f), 2.5f);
    const float big = r->hm_stream ? 1.0f : (1.0f + 0.9f * r__sstep(1.05f, 2.0f, ww)) * own, grow[3] = { r->hm_stream ? 1.0f : (1.0f + 0.45f * r__sstep(1.05f, 2.0f, ww)) * own, big, r->hm_stream ? 1.0f : 1.0f + 0.25f * r__sstep(1.05f, 2.0f, ww) };
    for (int i = 0; i < 3; i++) {
        const float K = 1.0f / (L[i] * grow[i]), W = 1.0f / (T[i] * sqrtf(grow[i]));
        if (!sw_set || r->hm_stream) { sw_sq[i][1] = sw_sq[i][2] = 0.37f * (float)i; sw_w[i][1] = 0.0f; }
        else if (K != sw_sq[i][0] || wd[0] != sw_wind[0] || wd[1] != sw_wind[1]) { float p[2], q[2]; sw_uv(i, sw_sq[i][0], sw_wind, cam[0], cam[2], p); sw_uv(i, K, wd, cam[0], cam[2], q); for (int c = 0; c < 2; c++) { float *o = &sw_sq[i][1 + c]; *o += p[c] - q[c]; *o -= floorf(*o); } float *o = &sw_w[i][1]; *o += t * (sw_w[i][0] - W); *o -= floorf(*o); }
        sw_sq[i][0] = K; sw_w[i][0] = W; const float z = t * W + sw_w[i][1]; sw_sq[i][3] = z - floorf(z);
    }
    sw_wind[0] = wd[0]; sw_wind[1] = wd[1]; sw_set = true; sw_sq[3][0] = fminf(fmaxf(r->water.foam, 0.0f), 2.0f); sw_sq[3][1] = sw_sq[3][2] = sw_sq[3][3] = 0.0f;
}
static float sw_look(int i, float x, float y, float t) {
    const float c = cosf(sw_A[i]), s = sinf(sw_A[i]), K = sw_sq[i][0];
    const float u = ((c * x + s * y) * K + sw_sq[i][1]) * SEA_N - 0.5f, v = ((c * y - s * x) * K + sw_sq[i][2]) * SEA_N - 0.5f; float z = t * sw_w[i][0] + sw_w[i][1]; z = (z - floorf(z)) * SEA_F - 0.5f;
    const int iu = (int)floorf(u), iv = (int)floorf(v), iz = (int)floorf(z), M = SEA_N - 1; const float fu = u - (float)iu, fv = v - (float)iv, fz = z - (float)iz; float o = 0.0f;
    for (int k = 0; k < 8; k++) o += (k & 1 ? fu : 1.0f - fu) * (k & 2 ? fv : 1.0f - fv) * (k & 4 ? fz : 1.0f - fz) * (float)sw_px[(((size_t)((iz + (k >> 2)) & (SEA_F - 1)) * SEA_N + (size_t)((iv + ((k >> 1) & 1)) & M)) * SEA_N + (size_t)((iu + (k & 1)) & M)) * 4];
    return o / 32767.0f * 5.0f;
}
static void sw_shore(const Shore *s, float x, float z, float m[4], float *sea) {
    const float u = (x / GEO_WINDOW + 0.5f) * SH_N - 0.5f, v = (z / GEO_WINDOW + 0.5f) * SH_N - 0.5f; float cu = fminf(fmaxf(u, 0.0f), SH_N - 1.001f), cv = fminf(fmaxf(v, 0.0f), SH_N - 1.001f); const int iu = (int)cu, iv = (int)cv; cu -= (float)iu; cv -= (float)iv; m[0] = m[1] = m[2] = m[3] = *sea = 0.0f;
    for (int k = 0; k < 4; k++) { const float w = (k & 1 ? cu : 1.0f - cu) * (k & 2 ? cv : 1.0f - cv); const size_t at = ((size_t)(iv + (k >> 1)) * SH_N + (size_t)(iu + (k & 1))) * 4; for (int c = 0; c < 4; c++) m[c] += w * geo_f16_unpack(s->cpu[at + (size_t)c]); *sea += w * (float)s->kcpu[at] / 255.0f; }
    const float o = r__sstep(-330.0f, -10.0f, fmaxf(fabsf(x), fabsf(z)) - 0.5f * GEO_WINDOW); m[0] += (500.0f - m[0]) * o; m[2] += (1.0f - m[2]) * o; m[3] += (40.0f - m[3]) * o; if (fmaxf(fabsf(x), fabsf(z)) > 0.5f * GEO_WINDOW) *sea = 1.0f;
}
static void sw_sizes(const R *r, float s[3]) {          // how high (root mean square, m) the swell, the waves and the chop are. They grow faster than the wind; the chop is there with the first breeze
    const float ww = fmaxf(r->water.waves, 0.0f); s[1] = 0.62f * powf(ww, 1.3f); s[0] = (0.55f + 0.15f * r__sstep(1.2f, 2.0f, ww)) * s[1]; s[2] = 0.115f * fminf(powf(ww, 0.7f), 1.3f) * (1.0f + 0.75f * r__sstep(1.2f, 2.0f, ww)) * fminf(fmaxf(r->water.chop, 0.0f), 2.5f);
}
static float sw_mix(float a, float b, float t) { return a + (b - a) * t; }
static float sw_height(const R *r, float x, float z) {
    const float level = r->water.level; const Shore *s = r->shore; if (!s || !s->have || !s->cpu || !sw_px || r->hm_stream) return level;
    float m[4], sea, S[3]; sw_shore(s, x, z, m, &sea); sw_sizes(r, S); const float t = r__secs(r), a = r->veg.wind_deg * 0.0174532925f, wx = cosf(a), wz = sinf(a), tide = r->water.tide * sea, ice = fminf(fmaxf(r->weather.ice, 0.0f), 1.0f); m[3] += tide; m[0] += tide * 12.0f;
    const float near = 1.0f - r__sstep(50.0f, 170.0f, m[0]), f = 1.0f - near, o = fmaxf(sw_mix(0.03f, 1.0f, m[2]) - 0.25f * fminf(1.2f * ice, 1.0f), 0.0f), wide = r__sstep(0.25f, 0.55f, m[2]);
    const float K1 = o * fmaxf(f, 0.34f * wide * r__sstep(0.6f, 6.0f, m[3])), K2 = o * fmaxf(f, wide * r__sstep(0.2f, 1.8f, m[3])), q[2] = { x * wx + z * wz, z * wx - x * wz }, g = 0.72f + 0.56f * sw_noise(x / 330.0f + 5.0f, z / 330.0f + 5.0f);
    float h = sw_look(1, q[0], q[1], t) * S[1] * g * K1 + sw_look(2, q[0], q[1], t) * S[2] * g * K2 + (f > 0.0f ? sw_look(0, q[0], q[1], t) * S[0] * o * f : 0.0f);
    if (near > 0.0f) {      // the train by the shore
        const float ww = fminf(fmaxf(r->water.waves, 0.0f), 2.5f), d = fmaxf(m[3], 0.0f), H0 = 1.6f * ww * o * (0.55f + 0.75f * sw_noise(x * 0.028f + t * 0.045f, z * 0.028f + 3.0f)), grow = H0 * (1.0f + 0.55f * expf(-d * 0.5f)), lim = 0.8f * d + 0.05f * fminf(H0 * 4.0f, 1.0f), rel = grow / fmaxf(lim, 1e-3f), H = fminf(grow, lim), sharp = expf(-d * 0.35f), steepen = r__sstep(0.45f, 0.95f, rel);
        float th = SH_OMEGA * (t - m[1]) - q[0] * SH_OMEGA / SH_SPEED + (sw_noise(x * 0.06f, z * 0.06f) - 0.5f) * 1.6f; th += (0.35f * sharp + 0.30f * steepen) * sinf(th);
        const float rock = r__sstep(0.55f, 1.1f, d / fmaxf(m[0], 1.5f)) * r__sstep(1.2f, 2.5f, d) * (1.0f - r__sstep(1.0f, 11.0f, m[0]));
        h += near * H * (powf(0.5f + 0.5f * cosf(th), 1.0f + 3.0f * sharp + 1.5f * steepen) - 0.32f) * (1.0f + 0.9f * rock);
    }
    return level + tide + h;
}
// for an eye under the surface: the wind, how high the waves and the chop are over it, and the level that they stand on, so that they are where the eye went under
static void sw_over(const R *r, float x, float z, float o[4], float *level) {
    const Shore *s = r->shore; if (!s || !s->have || !s->cpu || !sw_px) return; float m[4], sea, S[3]; sw_shore(s, x, z, m, &sea); sw_sizes(r, S); const float a = r->veg.wind_deg * 0.0174532925f, wx = cosf(a), wz = sinf(a), t = r__secs(r), near = 1.0f - r__sstep(50.0f, 170.0f, m[0]), op = sw_mix(0.03f, 1.0f, m[2]), wide = r__sstep(0.25f, 0.55f, m[2]), g = 0.72f + 0.56f * sw_noise(x / 330.0f + 5.0f, z / 330.0f + 5.0f);
    o[0] = wx; o[1] = wz; o[2] = fmaxf(S[1] * g * op * fmaxf(1.0f - near, 0.34f * wide), 1e-3f); o[3] = S[2] * g * op * fmaxf(1.0f - near, wide); const float q[2] = { x * wx + z * wz, z * wx - x * wz };
    *level = sw_height(r, x, z) - sw_look(1, q[0], q[1], t) * o[2] - sw_look(2, q[0], q[1], t) * o[3];
}
// where the waves strike rock: cells of the shore map by a steep bed, open to the wind, with the way that is off the rock. Looked for once for each map
#define SW_ROCKS 4096
static struct { float x, z, nx, nz, T, open; } sw_rock[SW_ROCKS]; static int sw_nrock; static const uint16_t *sw_rock_of;
static void sw_rocks(const Shore *s) {
    if (sw_rock_of == s->cpu) return; sw_rock_of = s->cpu; sw_nrock = 0; if (!s->cpu) return;
    #define M(i, k, c) geo_f16_unpack(s->cpu[((size_t)(k) * SH_N + (size_t)(i)) * 4 + (c)])
    for (int k = 2; k < SH_N - 2; k++) for (int i = 2; i < SH_N - 2; i++) {
        const size_t at = ((size_t)k * SH_N + (size_t)i) * 4; if (s->kcpu[at] < 200 || ((i ^ k) & 1)) continue; const float d = M(i, k, 0), e = M(i, k, 3), o = M(i, k, 2); if (d <= 0.0f || d > 5.0f || e < 1.6f || e < 0.62f * fmaxf(d, 1.5f) || o < 0.22f) continue;
        float gx = M(i + 1, k, 0) - M(i - 1, k, 0), gz = M(i, k + 1, 0) - M(i, k - 1, 0); const float l = sqrtf(gx * gx + gz * gz); if (l < 1.0f || sw_nrock == SW_ROCKS) continue; gx /= l; gz /= l;
        const float x = ((float)i + 0.5f) * SH_C - 0.5f * GEO_WINDOW, z = ((float)k + 0.5f) * SH_C - 0.5f * GEO_WINDOW; if (geo_terrain_height(x - gx * (d + 3.0f), z - gz * (d + 3.0f)) < s->level + 0.8f) continue;
        sw_rock[sw_nrock].x = x - gx * (d - 0.4f); sw_rock[sw_nrock].z = z - gz * (d - 0.4f); sw_rock[sw_nrock].nx = gx; sw_rock[sw_nrock].nz = gz; sw_rock[sw_nrock].T = M(i, k, 1); sw_rock[sw_nrock].open = o; sw_nrock++;
    }
    #undef M
}
// the bursts near an eye, the largest first: for each two rows of spray.vert's block: the foot and how high it goes (m) | the way off the rock, half its width (m), -1 - the seconds since it struck
static int sw_bursts(const R *r, const float cam[3], float o[][8], int most) {
    const Shore *s = r->shore; if (!s || !s->have || !s->cpu || !sw_px || r->hm_stream || r->water.waves < 0.2f) return 0; sw_rocks(s);
    const float t = r__secs(r), a = r->veg.wind_deg * 0.0174532925f, wx = cosf(a), wz = sinf(a), ww = fminf(r->water.waves, 2.5f), per = 6.2831853f / SH_OMEGA; int n = 0; float key[64];
    for (int i = 0; i < sw_nrock; i++) {
        const float x = sw_rock[i].x, z = sw_rock[i].z, dx = x - cam[0], dz = z - cam[2], dd = dx * dx + dz * dz; if (dd > 170.0f * 170.0f) continue;
        const float th = SH_OMEGA * (t - sw_rock[i].T) - (x * wx + z * wz) * SH_OMEGA / SH_SPEED + (sw_noise(x * 0.06f, z * 0.06f) - 0.5f) * 1.6f, turn = th / 6.2831853f, age = (turn - floorf(turn)) * per; if (age > 2.6f) continue;
        const float H0 = 1.6f * ww * sw_rock[i].open * (0.55f + 0.75f * sw_noise(x * 0.028f + t * 0.045f, z * 0.028f + 3.0f)), luck = sw_h01((float)(i % 977) + 3.0f * floorf(turn), (float)i * 0.25f), E = 2.3f * H0 * (0.35f + 1.15f * luck * luck) * (1.0f + 0.5f * H0); if (E < 0.45f) continue;
        const float v = E * E / (dd + 60.0f); int k = n < most ? n++ : n; if (k == n) { k = 0; for (int j = 1; j < n; j++) if (key[j] < key[k]) k = j; if (key[k] >= v) continue; } key[k] = v;
        o[k][0] = x; o[k][1] = r->water.level + r->water.tide + 0.15f * H0; o[k][2] = z; o[k][3] = fminf(E, 11.0f); o[k][4] = sw_rock[i].nx; o[k][5] = sw_rock[i].nz; o[k][6] = 4.2f; o[k][7] = -1.0f - age;
    }
    return n;
}
// a storm tears the crests off: for the places round the eye where the sea breaks just now, veils that the wind takes along (the same rows; -10 - the seconds since). Every place has its turn of 1.5 s, looked at when it begins
static int sw_torn(const R *r, const float cam[3], const float fwd[2], float o[][8], int most) {
    const Shore *s = r->shore; const float gale = r__sstep(1.05f, 1.6f, r->water.waves) * fminf(fmaxf(r->water.spray, 0.0f), 2.0f); if (gale <= 0.0f || !s || !s->have || !s->cpu || !sw_px || r->hm_stream) return 0; const float t = r__secs(r), a = r->veg.wind_deg * 0.0174532925f, wx = cosf(a), wz = sinf(a), G = 9.0f; int n = 0; float key[64];
    // near by single tufts; from 60 to 240 m whole sheets, along ten and more metres of a crest and as large as that: what makes a sea look torn is the far ones (far_: which of the two)
    for (int far_ = 0; far_ < 2; far_++) {
        const float g = far_ ? 24.0f : G, d0 = far_ ? 60.0f : 4.0f, d1 = far_ ? 240.0f : 75.0f, life = far_ ? 2.6f : 1.5f, need = far_ ? 1.35f : 1.5f; const int R = far_ ? 10 : 8, from = n, room = far_ ? most : most - most * 2 / 5, ci = (int)floorf(cam[0] / g), ck = (int)floorf(cam[2] / g);
        for (int k = ck - R; k <= ck + R; k++) for (int i = ci - R; i <= ci + R; i++) {
            const uint32_t h = vg_hash((uint32_t)i * 0x9E3779B1u ^ vg_hash((uint32_t)k + 71u + 900u * (uint32_t)far_)); const float T = t / life + vg_h01(h), age = (T - floorf(T)) * life, x = ((float)i + vg_h01(h + (uint32_t)(int)floorf(T) + 1u)) * g, z = ((float)k + vg_h01(h + (uint32_t)(int)floorf(T) + 2u)) * g, dx = x - cam[0], dz = z - cam[2], dd = dx * dx + dz * dz; if (dx * fwd[0] + dz * fwd[1] < 0.55f * far_ * sqrtf(dd) || dd < d0 * d0 || dd > d1 * d1) continue;
            float m[4], sea; sw_shore(s, x, z, m, &sea); if (sea < 0.8f || m[0] < 90.0f || m[2] < 0.5f) continue; const float q[2] = { x * wx + z * wz, z * wx - x * wz }, h1 = sw_look(1, q[0], q[1], t - age); if (h1 < need) continue;
            const float v = h1 * gale / sqrtf(dd); int j = n < room ? n++ : n; if (j == n) { j = from; for (int e = from + 1; e < n; e++) if (key[e] < key[j]) j = e; if (j >= n || key[j] >= v) continue; } key[j] = v;
            o[j][0] = x + wx * 9.0f * age; o[j][2] = z + wz * 9.0f * age; o[j][1] = sw_height(r, o[j][0], o[j][2]); o[j][3] = (0.5f + 0.7f * gale) * (far_ ? 1.6f : 1.0f); o[j][4] = wx; o[j][5] = wz; o[j][6] = far_ ? 9.0f : 2.6f; o[j][7] = -10.0f - age * 1.5f / life;      // (the shader's own clock runs to 1.5)
        }
    }
    return n;
}
float r_water_height(const R *r, float x, float z) { return r->water.on ? sw_height(r, x, z) : -1e9f; }

// ---- ripples: a small square of water round the eye (17 m) that is really moved: who wades or swims pushes it, boats rock in it, ducks and swans draw their wakes. Out of it, only the baked ripples
#define RP_N 128
#define RP_C 0.13f
static struct { SDL_GPUTexture *tex; SDL_GPUTransferBuffer *tb; float h[RP_N * RP_N], v[RP_N * RP_N]; int ox, oz; bool on, bad; float live, x, z, left, level, y, fall; bool thick; } rp;      // thick: mud
static void rp_free(R *r) { if (rp.tex) SDL_ReleaseGPUTexture(r->dev, rp.tex); if (rp.tb) SDL_ReleaseGPUTransferBuffer(r->dev, rp.tb); memset(&rp, 0, sizeof rp); }
static struct { uint8_t m[RP_N * RP_N]; int n, ox, oz; float x, z, level; } rk_;      // what stands in the water there: posts, piers, walls, the stones of a brook. Ripples run up to it and back
static void rk_find(const Flora *f, float cx, float cz, float L) {
    if (rk_.n >= 0 && fabsf(rk_.x - cx) + fabsf(rk_.z - cz) < 0.9f && fabsf(rk_.level - L) < 0.2f && rk_.ox == rp.ox && rk_.oz == rp.oz) return; memset(rk_.m, 0, sizeof rk_.m); rk_.n = 0; rk_.x = cx; rk_.z = cz; rk_.level = L; rk_.ox = rp.ox; rk_.oz = rp.oz;
    for (int i = 0; f && i < wy_nthing; i++) {
        const WyThing *t = &wy_thing[i]; const bool stone = t->name == WT_STONE_A || t->name == WT_STONE_B; if (t->name == WT_BOAT || (wt_soft(t->name) && !stone)) continue; const int id = f->thing[t->name]; if (id < 0) continue; const FlCol *c = &f->col[id]; const float dx = t->x - cx, dz = t->z - cz;
        if (stone) { const float R_ = 0.40f * t->scale; if (dx * dx + dz * dz > 90.0f || fabsf(t->y - L) > 0.8f) continue; const int a0 = (int)floorf((t->x - R_) / RP_C) - rp.ox, a1 = (int)floorf((t->x + R_) / RP_C) - rp.ox, b0 = (int)floorf((t->z - R_) / RP_C) - rp.oz, b1 = (int)floorf((t->z + R_) / RP_C) - rp.oz; for (int b = b0; b <= b1; b++) for (int a = a0; a <= a1; a++) if (a > 0 && b > 0 && a < RP_N - 1 && b < RP_N - 1) { const float ex = ((float)(a + rp.ox) + 0.5f) * RP_C - t->x, ez = ((float)(b + rp.oz) + 0.5f) * RP_C - t->z; if (ex * ex + ez * ez < R_ * R_) { rk_.m[b * RP_N + a] = 1; rk_.n++; } } continue; }
        const float R_ = c->reach * t->scale + 9.0f; if (!c->n || dx * dx + dz * dz > R_ * R_ || t->y > L + 4.0f) continue; const float cy = cosf(t->yaw), sy = sinf(t->yaw), S = t->scale;
        for (int k = 0; k < c->n; k++) {                        // where its triangles cut the water's level
            const float *q = &c->tri[k * 9]; float y[3], p[2][2]; int m = 0; for (int e = 0; e < 3; e++) y[e] = t->y + S * q[e * 3 + 1] + q[e * 3] * t->tilt * S - L; if ((y[0] > 0.0f) == (y[1] > 0.0f) && (y[1] > 0.0f) == (y[2] > 0.0f)) continue;
            for (int e = 0; e < 3 && m < 2; e++) { const int g = (e + 1) % 3; if ((y[e] > 0.0f) == (y[g] > 0.0f)) continue; const float u = y[e] / (y[e] - y[g]), x = q[e * 3] + u * (q[g * 3] - q[e * 3]), z = q[e * 3 + 2] + u * (q[g * 3 + 2] - q[e * 3 + 2]); p[m][0] = t->x + S * (x * cy - z * sy); p[m][1] = t->z + S * (x * sy + z * cy); m++; }
            if (m < 2) continue; const int n = 1 + (int)(hypotf(p[1][0] - p[0][0], p[1][1] - p[0][1]) / (0.7f * RP_C)); for (int s = 0; s <= n; s++) { const float u = (float)s / (float)n; const int a = (int)floorf((p[0][0] + u * (p[1][0] - p[0][0])) / RP_C) - rp.ox, b = (int)floorf((p[0][1] + u * (p[1][1] - p[0][1])) / RP_C) - rp.oz; if (a > 0 && b > 0 && a < RP_N - 1 && b < RP_N - 1 && !rk_.m[b * RP_N + a]) { rk_.m[b * RP_N + a] = 1; rk_.n++; } }
        }
    }
}
static void rp_push(float x, float z, float rad, float k) {      // k: how hard, m/s down
    const float cx = x / RP_C - (float)rp.ox, cz = z / RP_C - (float)rp.oz, R_ = rad / RP_C, q = 1.0f / (R_ * R_); const int m = (int)(2.2f * R_) + 1, i0 = (int)floorf(cx), k0 = (int)floorf(cz);
    for (int b = k0 - m; b <= k0 + m; b++) for (int a = i0 - m; a <= i0 + m; a++) { if (a < 2 || b < 2 || a >= RP_N - 2 || b >= RP_N - 2) continue; const float dx = (float)a - cx, dz = (float)b - cz, e = (dx * dx + dz * dz) * q; rp.v[b * RP_N + a] -= k * (1.0f - 0.9f * e) * expf(-e); rp.live = 1.0f; }      // (what goes down in the middle comes up around it)
}
static float rp_height(float x, float z, float y) {            // how high that water stands at a place, over its level (m)
    if (!rp.on || rp.live <= 0.0f || fabsf(y - rp.level) > 0.5f) return 0.0f; const int a = (int)floorf(x / RP_C) - rp.ox, b = (int)floorf(z / RP_C) - rp.oz; return a < 1 || b < 1 || a >= RP_N - 1 || b >= RP_N - 1 ? 0.0f : fmaxf(fminf(rp.h[b * RP_N + a], 0.06f), -0.04f);
}
static void sm_families(const R *r, const float cam[3], float o[12][4]); static bool sm_swims(const float f[4], int i, float t, float *x, float *z, bool *swan);
static void rp_step(R *r, SDL_GPUCommandBuffer *cmd, const r_view *v, float o[4]) {
    memset(o, 0, 4 * sizeof *o); if (rp.bad || r->hm_stream) return; const float t = r__secs(r), dt = fminf(fmaxf(r->frame_dt, 0.0f), 0.05f), cx = v->cam_pos[0], cz = v->cam_pos[2]; float L = r->water.level, fx = 0.0f, fz = 0.0f; bool thick = false;
    { GeoRiverPt q; const float e = geo_river_dist(cx, cz, &q); if (e < (q.pond ? 12.0f : 4.0f) && q.y > L + 0.30f && q.y < v->cam_pos[1] + 2.0f && !q.lava && q.pond != GEO_POND_LAVA) { L = q.y; thick = q.pond == GEO_POND_MUD; if (!q.pond) { const float f = 0.55f + 2.4f * r__sstep(0.03f, 0.40f, q.slope); fx = q.dx * f; fz = q.dz * f; } } }      // (a brook or a pond has its own level, and a brook carries the rings along)
    const float up = v->cam_pos[1] - L; if (fabsf(L - rp.level) > 1.5f) { rp.on = false; rp.live = 0.0f; } rp.level = L; rp.thick = thick; if (up > 9.0f || up < -6.0f || r->weather.ice > 0.1f) { rp.on = false; return; }
    if (!rp.tex) {
        SDL_GPUTextureCreateInfo ti; SDL_zero(ti); ti.type = SDL_GPU_TEXTURETYPE_2D; ti.format = SDL_GPU_TEXTUREFORMAT_R16G16_SNORM; ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER; ti.width = ti.height = RP_N; ti.layer_count_or_depth = 1; ti.num_levels = 1; ti.sample_count = SDL_GPU_SAMPLECOUNT_1; rp.tex = SDL_CreateGPUTexture(r->dev, &ti);
        SDL_GPUTransferBufferCreateInfo bi; SDL_zero(bi); bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD; bi.size = RP_N * RP_N * 4; rp.tb = SDL_CreateGPUTransferBuffer(r->dev, &bi); if (!rp.tex || !rp.tb) { rp_free(r); rp.bad = true; return; }
    }
    const int nx = (int)floorf(cx / RP_C) - RP_N / 2, nz = (int)floorf(cz / RP_C) - RP_N / 2, mx = nx - rp.ox, mz = nz - rp.oz; const bool first = !rp.on || abs(mx) > RP_N / 2 || abs(mz) > RP_N / 2;
    if (first) { memset(rp.h, 0, sizeof rp.h); memset(rp.v, 0, sizeof rp.v); rp.live = 0.0f; rp.x = cx; rp.z = cz; }
    else if (mx || mz) for (int f = 0; f < 2; f++) { float *a = f ? rp.v : rp.h; for (int kk = 0; kk < RP_N; kk++) { const int k = mz >= 0 ? kk : RP_N - 1 - kk, s = k + mz; for (int ii = 0; ii < RP_N; ii++) { const int i = mx >= 0 ? ii : RP_N - 1 - ii, q = i + mx; a[k * RP_N + i] = s < 0 || q < 0 || s >= RP_N || q >= RP_N ? 0.0f : a[s * RP_N + q]; } } }
    rp.ox = nx; rp.oz = nz; rp.on = true;
    if (dt > 0.0f) {
        const float sp = hypotf(cx - rp.x - fx * dt, cz - rp.z - fz * dt) / dt; const float mvx = cx - rp.x - fx * dt, mvz = cz - rp.z - fz * dt; rp.x = cx; rp.z = cz; const float g = geo_terrain_height(cx, cz) - L;
        if (up < 2.1f && g < -0.05f && sp < 12.0f) { const float w = 6.2831853f * (1.1f + 0.35f * fminf(sp, 4.0f)) * t, m = fminf(sp, 3.0f) * fminf(-g * 2.0f, 1.0f) * dt, hx = sp > 0.2f ? mvx / sp / fmaxf(dt, 1e-4f) : 1.0f, hz = sp > 0.2f ? mvz / sp / fmaxf(dt, 1e-4f) : 0.0f; for (int e = -1; e <= 1; e += 2) rp_push(cx - 0.16f * (float)e * hz, cz + 0.16f * (float)e * hx, 0.25f, m * (4.2f + 6.5f * (float)e * sinf(w))); }      // (one's legs, or all of one)
        // who jumps in, or up and down in it: all his weight at once
        { const float vy = (v->cam_pos[1] - rp.y) / dt; if (vy < rp.fall && vy > -25.0f) rp.fall = vy; const bool in = up < 2.35f && g < -0.05f; if (rp.fall < -1.2f && in && vy > 0.55f * rp.fall) { const float k = fminf(-rp.fall, 7.0f); rp_push(cx, cz, 0.30f + 0.03f * k, 0.22f * k); rp.fall = 0.0f; } else if (vy > -0.3f && !in) rp.fall = 0.0f; }
        const Flora *f = r->flora; for (int i = 0; f && L < r->water.level + 0.2f && i < f->nboat; i++) { const float *b = f->boat[i], dx = b[0] - cx, dz = b[1] - cz; if (dx * dx + dz * dz < 200.0f) for (int e = -1; e <= 1; e++) rp_push(b[0] + 1.3f * (float)e * cosf(b[2]), b[1] + 1.3f * (float)e * sinf(b[2]), 0.50f, dt * 1.1f * cosf(t * 1.25f + (float)i * 2.1f + 0.5f * (float)e)); }
        float fam[12][4]; sm_families(r, v->cam_pos, fam); const int birds = (int)fminf(60.0f * r->life.pond + 0.5f, 60.0f);      // (where the birds swim: as shaders/small.vert has them)
        for (int i = 0; i < birds; i++) {
            float x, z; bool swan; if (!sm_swims(fam[i / 5], i, t, &x, &z, &swan) || fabsf(x - cx) + fabsf(z - cz) > 30.0f || fabsf(fam[i / 5][2] - L) > 3.0f || geo_terrain_height(x, z) > L - 0.35f) continue; rp_push(x, z, swan ? 0.26f : 0.19f, dt * (swan ? 2.6f : 2.0f));
        }
        rk_find(f, cx, cz, L); if (rk_.n > 0 && !rp.thick) {      // and the water is never quite still: it rises and falls against them, and each sends out its rings
            const float A = 0.16f * fminf(0.35f + r->veg.wind_strength, 1.6f) * dt; for (int b = 2; b < RP_N - 2; b++) for (int a = 2; a < RP_N - 2; a++) { const int q = b * RP_N + a; if (!rk_.m[q]) continue; const float w = A * sinf(t * 4.4f + 0.9f * (float)((a + rp.ox) * 3 + (b + rp.oz) * 5) * RP_C); rp.v[q - 1] += w; rp.v[q + 1] += w; rp.v[q - RP_N] += w; rp.v[q + RP_N] += w; } rp.live = 1.0f; }
        if (rp.live > 0.0f) {
            if (fx != 0.0f || fz != 0.0f) for (int k = 0; k < 2; k++) {      // (carried along)
                static float was[RP_N * RP_N]; float *a = k ? rp.v : rp.h; memcpy(was, a, sizeof was); const float sx = -fx * dt / RP_C, sz = -fz * dt / RP_C; const int ix = (int)floorf(sx), iz = (int)floorf(sz); const float ux = sx - (float)ix, uz = sz - (float)iz;
                for (int z = 2; z < RP_N - 2; z++) for (int x = 2; x < RP_N - 2; x++) { const int X = x + ix, Z = z + iz; if (X < 0 || Z < 0 || X >= RP_N - 1 || Z >= RP_N - 1) { a[z * RP_N + x] = 0.0f; continue; } const float *q = &was[Z * RP_N + X]; a[z * RP_N + x] = (q[0] + (q[1] - q[0]) * ux) * (1.0f - uz) + (q[RP_N] + (q[RP_N + 1] - q[RP_N]) * ux) * uz; }
            }
            rp.left += dt; int turns = 0; while (rp.left > 0.0f && turns < 4) { rp.left -= 1.0f / 60.0f; turns++;
                const float s = 1.0f / 60.0f, k = (rp.thick ? 0.30f : 1.21f) / (RP_C * RP_C) * s, keep = expf(-s * (rp.thick ? 1.6f : 0.22f)); float most = 0.0f;
                for (int b = 1; b < RP_N - 1; b++) for (int a = 1; a < RP_N - 1; a++) { const int q = b * RP_N + a; const float *h = &rp.h[q]; const float lap = 0.2f * (4.0f * (h[-1] + h[1] + h[-RP_N] + h[RP_N]) + h[-RP_N - 1] + h[-RP_N + 1] + h[RP_N - 1] + h[RP_N + 1] - 20.0f * h[0]) * 0.8333f; rp.v[q] = (rp.v[q] + k * lap) * keep; }
                if (rk_.n > 0) for (int q = 0; q < RP_N * RP_N; q++) if (rk_.m[q]) rp.v[q] = rp.h[q] = 0.0f;
                for (int b = 1; b < RP_N - 1; b++) { const int eb = b < RP_N - 1 - b ? b : RP_N - 1 - b; for (int a = 1; a < RP_N - 1; a++) { const int q = b * RP_N + a, ea = a < RP_N - 1 - a ? a : RP_N - 1 - a, e = ea < eb ? ea : eb; rp.h[q] = (rp.h[q] + rp.v[q] * s) * (e < 10 ? 0.90f + 0.01f * (float)e : 0.9992f); most = fmaxf(most, fabsf(rp.h[q])); } }      // (they run out at the rim, nothing comes back)
                if (most < 2e-4f) { rp.live = 0.0f; memset(rp.h, 0, sizeof rp.h); memset(rp.v, 0, sizeof rp.v); break; } }
            if (rp.left > 0.0f) rp.left = 0.0f;
        }
    }
    rp.y = v->cam_pos[1];
    if (rp.live <= 0.0f) return;
    int16_t *px = (int16_t *)SDL_MapGPUTransferBuffer(r->dev, rp.tb, true); if (!px) return; memset(px, 0, RP_N * RP_N * 4);
    for (int b = 1; b < RP_N - 1; b++) for (int a = 1; a < RP_N - 1; a++) { const float *h = &rp.h[b * RP_N + a]; const float gx = (h[1] - h[-1]) / (2.0f * RP_C), gz = (h[RP_N] - h[-RP_N]) / (2.0f * RP_C); px[(b * RP_N + a) * 2] = (int16_t)(32767.0f * fmaxf(fminf(gx, 1.0f), -1.0f)); px[(b * RP_N + a) * 2 + 1] = (int16_t)(32767.0f * fmaxf(fminf(gz, 1.0f), -1.0f)); }
    SDL_UnmapGPUTransferBuffer(r->dev, rp.tb); SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd); SDL_GPUTextureTransferInfo s; SDL_GPUTextureRegion d; SDL_zero(s); SDL_zero(d); s.transfer_buffer = rp.tb; s.pixels_per_row = s.rows_per_layer = RP_N; d.texture = rp.tex; d.w = d.h = RP_N; d.d = 1; SDL_UploadToGPUTexture(cp, &s, &d, true); SDL_EndGPUCopyPass(cp);
    o[0] = (float)rp.ox * RP_C; o[1] = (float)rp.oz * RP_C; o[2] = 1.0f / (RP_N * RP_C); o[3] = 1000.0f + L;
}
