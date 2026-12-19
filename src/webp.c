// webp.c: writes a picture as .webp, for the readme's pictures (a tenth of the png's size): one key frame of VP8 (RFC 6386), with loss. No library: predictions of 16 x 16 and 4 x 4 pixels, each tried out in full, the best kept.
//   bool wb_save(const char *path, const uint8_t *rgb, int w, int h, int quality)      quality 0 .. 100, as cwebp counts it
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../3rd/webp/webp_tables.h"
typedef struct WbBits { uint8_t *p; size_t n, cap; int32_t range, value; int run, bits; } WbBits;
static void wb_flush(WbBits *b) {
    const int s = 8 + b->bits; const int32_t v = b->value >> s; b->value -= v << s; b->bits -= 8;
    if ((v & 0xff) == 0xff) { b->run++; return; }              // (kept back: a carry may still come)
    if (b->n + (size_t)b->run + 1 > b->cap) { b->cap = 2 * b->cap + (size_t)b->run + 4096; b->p = (uint8_t *)realloc(b->p, b->cap); }
    if ((v & 0x100) && b->n) b->p[b->n - 1]++;
    for (; b->run > 0; b->run--) b->p[b->n++] = (v & 0x100) ? 0x00 : 0xff;
    b->p[b->n++] = (uint8_t)v;
}
static int wb_bit(WbBits *b, int bit, int prob) {
    const int split = (b->range * prob) >> 8; if (bit) { b->value += split + 1; b->range -= split + 1; } else b->range = split;
    while (b->range < 127) { b->range = b->range * 2 + 1; b->value <<= 1; if (++b->bits > 0) wb_flush(b); }
    return bit;
}
static void wb_num(WbBits *b, uint32_t v, int n) { while (n--) wb_bit(b, (int)(v >> n) & 1, 128); }
static void wb_end(WbBits *b) { wb_num(b, 0, 9 - b->bits); b->bits = 0; wb_flush(b); }

typedef struct Wb {
    int mw, mh, sy, sc, q1[2], q2[2], qc[2]; float lam;         // the picture in blocks of 16; the planes' widths; the steps (first number, the others) of the luma, of its means, of the colours
    uint8_t *src[3], *rec[3], *mode, *bm, *uv; int16_t *lev;    // rec: what a reader will have, with a border above and to the left; lev: 25 x 16 numbers for each block
    uint8_t prob[4][8][3][11]; uint32_t seen[4][8][3][11][2];
} Wb;
enum { WB_DC_, WB_TM, WB_V, WB_H, WB_RD, WB_VR, WB_LD, WB_VL, WB_HD, WB_HU };
static const uint8_t WB_ZIG[16] = { 0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15 }, WB_BAND[17] = { 0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7, 0 };
static uint8_t wb_u8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static void wb_fwd(const uint8_t *s, int ss, const uint8_t *p, int ps, int16_t *o) {
    int t[16]; for (int i = 0; i < 4; i++, s += ss, p += ps) { const int d0 = s[0] - p[0], d1 = s[1] - p[1], d2 = s[2] - p[2], d3 = s[3] - p[3], a0 = d0 + d3, a1 = d1 + d2, a2 = d1 - d2, a3 = d0 - d3; t[i * 4] = (a0 + a1) * 8; t[1 + i * 4] = (a2 * 2217 + a3 * 5352 + 1812) >> 9; t[2 + i * 4] = (a0 - a1) * 8; t[3 + i * 4] = (a3 * 2217 - a2 * 5352 + 937) >> 9; }
    for (int i = 0; i < 4; i++) { const int a0 = t[i] + t[12 + i], a1 = t[4 + i] + t[8 + i], a2 = t[4 + i] - t[8 + i], a3 = t[i] - t[12 + i]; o[i] = (int16_t)((a0 + a1 + 7) >> 4); o[4 + i] = (int16_t)(((a2 * 2217 + a3 * 5352 + 12000) >> 16) + (a3 != 0)); o[8 + i] = (int16_t)((a0 - a1 + 7) >> 4); o[12 + i] = (int16_t)((a3 * 2217 - a2 * 5352 + 51000) >> 16); }
}
#define M1(a) ((((a) * 20091) >> 16) + (a))
#define M2(a) (((a) * 35468) >> 16)
static void wb_inv(const int16_t *in, const uint8_t *p, int ps, uint8_t *o, int os) {
    int t[16]; for (int i = 0; i < 4; i++) { const int a = in[i] + in[8 + i], b = in[i] - in[8 + i], c = M2(in[4 + i]) - M1(in[12 + i]), d = M1(in[4 + i]) + M2(in[12 + i]); t[i * 4] = a + d; t[i * 4 + 1] = b + c; t[i * 4 + 2] = b - c; t[i * 4 + 3] = a - d; }
    for (int i = 0; i < 4; i++) { const int e = t[i] + 4, a = e + t[8 + i], b = e - t[8 + i], c = M2(t[4 + i]) - M1(t[12 + i]), d = M1(t[4 + i]) + M2(t[12 + i]); const int v[4] = { a + d, b + c, b - c, a - d }; for (int x = 0; x < 4; x++) o[i * os + x] = wb_u8(p[i * ps + x] + (v[x] >> 3)); }
}
static void wb_wht(const int16_t *in, int16_t *o) {
    int t[16]; for (int i = 0; i < 4; i++) { const int16_t *q = in + i * 4; const int a0 = q[0] + q[2], a1 = q[1] + q[3], a2 = q[1] - q[3], a3 = q[0] - q[2]; t[i * 4] = a0 + a1; t[1 + i * 4] = a3 + a2; t[2 + i * 4] = a3 - a2; t[3 + i * 4] = a0 - a1; }
    for (int i = 0; i < 4; i++) { const int a0 = t[i] + t[8 + i], a1 = t[4 + i] + t[12 + i], a2 = t[4 + i] - t[12 + i], a3 = t[i] - t[8 + i]; o[i] = (int16_t)((a0 + a1) >> 1); o[4 + i] = (int16_t)((a3 + a2) >> 1); o[8 + i] = (int16_t)((a3 - a2) >> 1); o[12 + i] = (int16_t)((a0 - a1) >> 1); }
}
static void wb_unwht(const int16_t *in, int16_t *o) {
    int t[16]; for (int i = 0; i < 4; i++) { const int a0 = in[i] + in[12 + i], a1 = in[4 + i] + in[8 + i], a2 = in[4 + i] - in[8 + i], a3 = in[i] - in[12 + i]; t[i] = a0 + a1; t[8 + i] = a0 - a1; t[4 + i] = a3 + a2; t[12 + i] = a3 - a2; }
    for (int i = 0; i < 4; i++) { const int dc = t[i * 4] + 3, a0 = dc + t[3 + i * 4], a1 = t[1 + i * 4] + t[2 + i * 4], a2 = t[1 + i * 4] - t[2 + i * 4], a3 = dc - t[3 + i * 4]; o[i * 4] = (int16_t)((a0 + a1) >> 3); o[1 + i * 4] = (int16_t)((a3 + a2) >> 3); o[2 + i * 4] = (int16_t)((a0 - a1) >> 3); o[3 + i * 4] = (int16_t)((a3 - a2) >> 3); }
}
// c: rounded to steps of q (in the order of the zigzag: lev), and c itself as a reader will have it. Back: about how many bits that takes
static float wb_quant(int16_t *c, int16_t *lev, const int q[2], int first) {
    float bits = 1.0f; int last = -1; for (int n = 0; n < first; n++) lev[n] = 0;
    for (int n = first; n < 16; n++) { const int z = WB_ZIG[n], s = q[n > 0], a = abs(c[z]); int v = (a * 100 + s * (n ? 40 : 50)) / (s * 100); if (v > 2047) v = 2047; lev[n] = (int16_t)(c[z] < 0 ? -v : v); c[z] = (int16_t)(lev[n] * s); if (v) { last = n; bits += v == 1 ? 2.6f : 3.6f + 1.6f * log2f((float)v); } }
    return last < 0 ? 0.3f : bits + 0.55f * (float)(last - first);
}
static float wb_sse(const uint8_t *a, int as, const uint8_t *b, int bs, int n) { int s = 0; for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const int d = a[y * as + x] - b[y * bs + x]; s += d * d; } return (float)s; }
// a block of n x n told from what is above it and to its left
static void wb_guess(const uint8_t *r, int st, int n, int mode, bool top, bool left, uint8_t *o, int os) {
    const uint8_t *t = r - st; int dc = 128; if (mode == WB_DC_ && (top || left)) { int s = 0; for (int i = 0; i < n; i++) s += (top ? t[i] : r[i * st - 1]) + (left ? r[i * st - 1] : t[i]); dc = (s + n) / (2 * n); }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) o[y * os + x] = mode == WB_DC_ ? (uint8_t)dc : mode == WB_V ? t[x] : mode == WB_H ? r[y * st - 1] : wb_u8(t[x] + r[y * st - 1] - t[-1]);
}
static void wb_guess4(const uint8_t *r, int st, const uint8_t *right, int mode, uint8_t o[16]) {
    const uint8_t *t = r - st; const int X = t[-1], I = r[-1], J = r[st - 1], K = r[2 * st - 1], L = r[3 * st - 1], A = t[0], B = t[1], C = t[2], D = t[3], E = right[0], F = right[1], G = right[2], H = right[3];
    #define P(x, y) o[(y) * 4 + (x)]
    #define A3(a, b, c) (uint8_t)(((a) + 2 * (b) + (c) + 2) >> 2)
    #define A2(a, b) (uint8_t)(((a) + (b) + 1) >> 1)
    switch (mode) {
    case WB_DC_: memset(o, (A + B + C + D + I + J + K + L + 4) >> 3, 16); break;
    case WB_TM: for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) P(x, y) = wb_u8(t[x] + r[y * st - 1] - X); break;
    case WB_V: for (int y = 0; y < 4; y++) { P(0, y) = A3(X, A, B); P(1, y) = A3(A, B, C); P(2, y) = A3(B, C, D); P(3, y) = A3(C, D, E); } break;
    case WB_H: memset(o, A3(X, I, J), 4); memset(o + 4, A3(I, J, K), 4); memset(o + 8, A3(J, K, L), 4); memset(o + 12, A3(K, L, L), 4); break;
    case WB_RD: P(0, 3) = A3(J, K, L); P(0, 2) = P(1, 3) = A3(I, J, K); P(0, 1) = P(1, 2) = P(2, 3) = A3(X, I, J); P(0, 0) = P(1, 1) = P(2, 2) = P(3, 3) = A3(A, X, I); P(1, 0) = P(2, 1) = P(3, 2) = A3(B, A, X); P(2, 0) = P(3, 1) = A3(C, B, A); P(3, 0) = A3(D, C, B); break;
    case WB_LD: P(0, 0) = A3(A, B, C); P(1, 0) = P(0, 1) = A3(B, C, D); P(2, 0) = P(1, 1) = P(0, 2) = A3(C, D, E); P(3, 0) = P(2, 1) = P(1, 2) = P(0, 3) = A3(D, E, F); P(3, 1) = P(2, 2) = P(1, 3) = A3(E, F, G); P(3, 2) = P(2, 3) = A3(F, G, H); P(3, 3) = A3(G, H, H); break;
    case WB_VR: P(0, 0) = P(1, 2) = A2(X, A); P(1, 0) = P(2, 2) = A2(A, B); P(2, 0) = P(3, 2) = A2(B, C); P(3, 0) = A2(C, D); P(0, 3) = A3(K, J, I); P(0, 2) = A3(J, I, X); P(0, 1) = P(1, 3) = A3(I, X, A); P(1, 1) = P(2, 3) = A3(X, A, B); P(2, 1) = P(3, 3) = A3(A, B, C); P(3, 1) = A3(B, C, D); break;
    case WB_VL: P(0, 0) = A2(A, B); P(1, 0) = P(0, 2) = A2(B, C); P(2, 0) = P(1, 2) = A2(C, D); P(3, 0) = P(2, 2) = A2(D, E); P(0, 1) = A3(A, B, C); P(1, 1) = P(0, 3) = A3(B, C, D); P(2, 1) = P(1, 3) = A3(C, D, E); P(3, 1) = P(2, 3) = A3(D, E, F); P(3, 2) = A3(E, F, G); P(3, 3) = A3(F, G, H); break;
    case WB_HU: P(0, 0) = A2(I, J); P(2, 0) = P(0, 1) = A2(J, K); P(2, 1) = P(0, 2) = A2(K, L); P(1, 0) = A3(I, J, K); P(3, 0) = P(1, 1) = A3(J, K, L); P(3, 1) = P(1, 2) = A3(K, L, L); P(3, 2) = P(2, 2) = P(0, 3) = P(1, 3) = P(2, 3) = P(3, 3) = (uint8_t)L; break;
    default: P(0, 0) = P(2, 1) = A2(I, X); P(0, 1) = P(2, 2) = A2(J, I); P(0, 2) = P(2, 3) = A2(K, J); P(0, 3) = A2(L, K); P(3, 0) = A3(A, B, C); P(2, 0) = A3(X, A, B); P(1, 0) = P(3, 1) = A3(I, X, A); P(1, 1) = P(3, 2) = A3(J, I, X); P(1, 2) = P(3, 3) = A3(K, J, I); P(1, 3) = A3(L, K, J);
    }
    #undef P
}
// one block of 16 x 16: every way to tell it from its neighbours is tried; the one that is nearest for its bits stays
static void wb_block(Wb *w, int mx, int my) {
    const int sy = w->sy, sc = w->sc, at = my * w->mw + mx; uint8_t *src = w->src[0] + (my * sy + mx) * 16, *rec = w->rec[0] + (my * sy + mx) * 16; int16_t *lev = w->lev + at * 400; uint8_t best16[256], g[256], o[256]; int16_t l16[272]; float s16 = 1e30f; int m16 = 0;
    for (int m = 0; m < 4; m++) {
        int16_t c[16][16], dc[16], l[272]; wb_guess(rec, sy, 16, m, my > 0, mx > 0, g, 16); float bits = m ? 3.5f : 2.0f;
        for (int b = 0; b < 16; b++) { const int x = (b & 3) * 4, y = (b >> 2) * 4; wb_fwd(src + y * sy + x, sy, g + y * 16 + x, 16, c[b]); dc[b] = c[b][0]; c[b][0] = 0; bits += wb_quant(c[b], l + 16 + b * 16, w->q1, 1); }
        int16_t h[16], u[16]; wb_wht(dc, h); bits += wb_quant(h, l, w->q2, 0); wb_unwht(h, u); for (int b = 0; b < 16; b++) { const int x = (b & 3) * 4, y = (b >> 2) * 4; c[b][0] = u[b]; wb_inv(c[b], g + y * 16 + x, 16, o + y * 16 + x, 16); }
        const float s = wb_sse(src, sy, o, 16, 16) + w->lam * bits; if (s < s16) { s16 = s; m16 = m; memcpy(best16, o, 256); memcpy(l16, l, sizeof l); }
    }
    uint8_t right[4]; for (int i = 0; i < 4; i++) right[i] = my == 0 ? 127 : mx + 1 < w->mw ? rec[-sy + 16 + i] : rec[-sy + 15];      // (above and to the right: for all four rows the same)
    uint8_t *bm = w->bm + at * 16; float s4 = w->lam * 6.0f; int16_t l4[256];
    for (int b = 0; b < 16 && s4 < s16; b++) {
        const int bx = b & 3, by = b >> 2; uint8_t *r = rec + by * 4 * sy + bx * 4, p[16], q[16], keep[16]; const uint8_t *S = src + by * 4 * sy + bx * 4, *rt = bx == 3 ? right : r - sy + 4;
        const int up = by ? bm[b - 4] : my ? bm[b + 12 - 16 * w->mw] : 0, le = bx ? bm[b - 1] : mx ? bm[b + 3 - 16] : 0; const uint8_t *pr = WB_BMODE[up][le]; float sb = 1e30f; int mb = 0;
        for (int m = 0; m < 10; m++) {
            int16_t c[16], l[16]; wb_guess4(r, sy, rt, m, p); wb_fwd(S, sy, p, 4, c); float bits = wb_quant(c, l, w->q1, 0);
            { static const uint8_t PATH[10] = { 1, 2, 3, 5, 6, 6, 5, 6, 7, 7 }; bits += m == 0 ? -log2f((float)(pr[0] + 1) / 257.0f) : m == 1 ? 1.0f - log2f(1.0f - (float)pr[0] / 257.0f) : 0.8f * (float)PATH[m] - 0.5f * log2f(1.0f - (float)pr[0] / 257.0f); }
            wb_inv(c, p, 4, q, 4); const float s = wb_sse(S, sy, q, 4, 4) + w->lam * bits; if (s < sb) { sb = s; mb = m; memcpy(keep, q, 16); memcpy(l4 + b * 16, l, 32); }
        }
        bm[b] = (uint8_t)mb; s4 += sb; for (int y = 0; y < 4; y++) memcpy(r + y * sy, keep + y * 4, 4);
    }
    if (s4 < s16) { w->mode[at] = 4; memset(lev, 0, 32); memcpy(lev + 16, l4, sizeof l4); }
    else { w->mode[at] = (uint8_t)m16; memset(bm, m16, 16); memcpy(lev, l16, sizeof l16); for (int y = 0; y < 16; y++) memcpy(rec + y * sy, best16 + y * 16, 16); }
    float sb = 1e30f; uint8_t bo[2][64]; for (int m = 0; m < 4; m++) {      // the colours
        float s = 0.0f, bits = m ? 3.0f : 1.0f; uint8_t oc[2][64]; int16_t l[128]; for (int e = 0; e < 2; e++) { const uint8_t *S = w->src[1 + e] + (my * sc + mx) * 8, *r = w->rec[1 + e] + (my * sc + mx) * 8; wb_guess(r, sc, 8, m, my > 0, mx > 0, g, 8); for (int b = 0; b < 4; b++) { const int x = (b & 1) * 4, y = (b >> 1) * 4; int16_t c[16]; wb_fwd(S + y * sc + x, sc, g + y * 8 + x, 8, c); bits += wb_quant(c, l + (e * 4 + b) * 16, w->qc, 0); wb_inv(c, g + y * 8 + x, 8, oc[e] + y * 8 + x, 8); } s += wb_sse(S, sc, oc[e], 8, 8); }
        s += w->lam * bits; if (s < sb) { sb = s; w->uv[at] = (uint8_t)m; memcpy(bo, oc, 128); memcpy(lev + 272, l, 256); } }
    for (int e = 0; e < 2; e++) for (int y = 0; y < 8; y++) memcpy(w->rec[1 + e] + (my * sc + mx) * 8 + y * sc, bo[e] + y * 8, 8);
}
// 16 numbers, from first on; type: 0 luma without its first, 1 the means, 2 colours, 3 luma. b NULL: only counted
static int wb_put(Wb *w, WbBits *b, const int16_t *lev, int type, int first, int ctx) {
    int n = first, last = -1, c = ctx; for (int i = first; i < 16; i++) if (lev[i]) last = i;
    #define T(bit, i) (b ? wb_bit(b, (bit) != 0, w->prob[type][k][c][i]) : (w->seen[type][k][c][i][(bit) != 0]++, (bit) != 0))
    #define F(bit, p) if (b) wb_bit(b, (bit) != 0, p)
    int k = WB_BAND[n]; if (!T(last >= 0, 0)) return 0;
    while (n < 16) {
        const int s = lev[n] < 0; int v = abs(lev[n]); n++; int nc = 2;
        if (!T(v, 1)) { k = WB_BAND[n]; c = 0; continue; }
        if (!T(v > 1, 2)) nc = 1;
        else if (!T(v > 4, 3)) { if (T(v != 2, 4)) T(v == 4, 5); }
        else if (!T(v > 10, 6)) { if (!T(v > 6, 7)) { F(v == 6, 159); } else { F(v >= 9, 165); F(!(v & 1), 145); } }
        else {
            static const uint8_t C3[] = { 173, 148, 140 }, C4[] = { 176, 155, 140, 135 }, C5[] = { 180, 157, 141, 134, 130 }, C6[] = { 254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129 }; const uint8_t *t; int m;
            if (v < 19) { T(0, 8); T(0, 9); v -= 11; m = 3; t = C3; } else if (v < 35) { T(0, 8); T(1, 9); v -= 19; m = 4; t = C4; } else if (v < 67) { T(1, 8); T(0, 10); v -= 35; m = 5; t = C5; } else { T(1, 8); T(1, 10); v -= 67; m = 11; t = C6; }
            while (m--) { F((v >> m) & 1, *t); t++; } }
        F(s, 128); k = WB_BAND[n]; c = nc; if (n == 16 || !T(n <= last, 0)) return 1;
    }
    return 1;
}
static void wb_numbers(Wb *w, WbBits *b, const uint8_t *skip) {
    uint8_t *top = (uint8_t *)calloc((size_t)w->mw, 9); for (int my = 0; my < w->mh; my++) { uint8_t le[9] = { 0 }; for (int mx = 0; mx < w->mw; mx++) {
        const int at = my * w->mw + mx; const int16_t *l = w->lev + at * 400; uint8_t *up = top + mx * 9; const bool four = w->mode[at] == 4;
        if (skip[at]) { memset(up, 0, 8); memset(le, 0, 8); if (!four) up[8] = le[8] = 0; continue; }
        if (!four) up[8] = le[8] = (uint8_t)wb_put(w, b, l, 1, 0, up[8] + le[8]);
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) up[x] = le[y] = (uint8_t)wb_put(w, b, l + 16 + (y * 4 + x) * 16, four ? 3 : 0, !four, up[x] + le[y]);
        for (int e = 0; e < 2; e++) for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) up[4 + e * 2 + x] = le[4 + e * 2 + y] = (uint8_t)wb_put(w, b, l + 272 + (e * 4 + y * 2 + x) * 16, 2, 0, up[4 + e * 2 + x] + le[4 + e * 2 + y]);
    } } free(top);
}
static float wb_cost(const uint32_t n[2], int p) { return -((float)n[0] * log2f((float)p / 256.0f) + (float)n[1] * log2f(1.0f - (float)p / 256.0f)); }
static bool wb_save(const char *path, const uint8_t *rgb, int W, int H, int quality) {
    if (W < 1 || H < 1 || W > 16383 || H > 16383) return false;
    Wb w; memset(&w, 0, sizeof w); w.mw = (W + 15) / 16; w.mh = (H + 15) / 16; w.sy = w.mw * 16 + 8; w.sc = w.mw * 8 + 8; w.sy = (w.sy + 15) & ~15; w.sc = (w.sc + 7) & ~7; const size_t n = (size_t)w.mw * (size_t)w.mh;
    // (a row of blocks begins 16 (8) rows after the one before: the places are counted in whole blocks)
    uint8_t *mem[6]; for (int i = 0; i < 6; i++) { const int k = i % 3, st = k ? w.sc : w.sy, h = (k ? w.mh * 8 : w.mh * 16) + 1; mem[i] = (uint8_t *)calloc((size_t)st, (size_t)h + 1); uint8_t *p = mem[i] + st + 8; if (i < 3) w.src[k] = p; else { w.rec[k] = p; memset(p - st - 1, 127, (size_t)st - 7); for (int y = 0; y < h - 1; y++) p[y * st - 1] = 129; } }
    w.mode = (uint8_t *)calloc(n, 1); w.uv = (uint8_t *)calloc(n, 1); w.bm = (uint8_t *)calloc(n, 16); w.lev = (int16_t *)calloc(n, 800); uint8_t *skip = (uint8_t *)calloc(n, 1);
    #define AT(x, y) (rgb + ((size_t)((y) < H ? (y) : H - 1) * (size_t)W + (size_t)((x) < W ? (x) : W - 1)) * 3)
    for (int y = 0; y < w.mh * 16; y++) for (int x = 0; x < w.mw * 16; x++) { const uint8_t *c = AT(x, y); w.src[0][y * w.sy + x] = (uint8_t)((16839 * c[0] + 33059 * c[1] + 6420 * c[2] + (1 << 15) + (16 << 16)) >> 16); }
    for (int y = 0; y < w.mh * 8; y++) for (int x = 0; x < w.mw * 8; x++) { int s[3] = { 0, 0, 0 }; for (int k = 0; k < 4; k++) { const uint8_t *c = AT(2 * x + (k & 1), 2 * y + (k >> 1)); for (int e = 0; e < 3; e++) s[e] += c[e]; } w.src[1][y * w.sc + x] = wb_u8((-9719 * s[0] - 19081 * s[1] + 28800 * s[2] + (128 << 18) + (1 << 17)) >> 18); w.src[2][y * w.sc + x] = wb_u8((28800 * s[0] - 24116 * s[1] - 4684 * s[2] + (128 << 18) + (1 << 17)) >> 18); }
    #undef AT
    const float c = (float)(quality < 0 ? 0 : quality > 100 ? 100 : quality) / 100.0f; int q = (int)(127.0f * (1.0f - cbrtf(c < 0.75f ? c * (2.0f / 3.0f) : 2.0f * c - 1.0f)) + 0.5f);
    w.q1[0] = WB_DC[q]; w.q1[1] = WB_AC[q]; w.q2[0] = 2 * WB_DC[q]; w.q2[1] = WB_AC[q] * 155 / 100 < 8 ? 8 : (WB_AC[q] * 101581) >> 16; w.qc[0] = WB_DC[q > 117 ? 117 : q]; w.qc[1] = WB_AC[q]; w.lam = 0.11f * (float)(w.q1[1] * w.q1[1]);
    for (int y = 0; y < w.mh; y++) for (int x = 0; x < w.mw; x++) wb_block(&w, x, y);
    size_t nskip = 0; for (size_t i = 0; i < n; i++) { skip[i] = 1; for (int k = w.mode[i] == 4 ? 16 : 0; k < 400; k++) if (w.lev[i * 400 + (size_t)k]) { skip[i] = 0; break; } nskip += skip[i]; }
    // how likely each choice is, as it came out in this picture, where telling so costs less than it saves
    wb_numbers(&w, NULL, skip); for (int a = 0; a < 4; a++) for (int b = 0; b < 8; b++) for (int d = 0; d < 3; d++) for (int e = 0; e < 11; e++) { const uint32_t *s = w.seen[a][b][d][e]; const int old = WB_COEF[a][b][d][e], u = WB_UPD[a][b][d][e], all = (int)(s[0] + s[1]); int p = all ? (int)((255.0f * (float)s[0] + 0.5f * (float)all) / (float)all) : old; p = p < 1 ? 1 : p > 255 ? 255 : p; w.prob[a][b][d][e] = (uint8_t)(wb_cost(s, old) - log2f((float)u / 256.0f) > wb_cost(s, p) + 8.0f - log2f(1.0f - (float)u / 256.0f) ? p : old); }
    WbBits h = { 0 }, t = { 0 }; h.range = t.range = 254; h.bits = t.bits = -8;
    wb_num(&h, 0, 3); wb_num(&h, 0, 1); wb_num(&h, (uint32_t)(q / 6), 6); wb_num(&h, 0, 3); wb_num(&h, 0, 1); wb_num(&h, 0, 2); wb_num(&h, (uint32_t)q, 7); wb_num(&h, 0, 5); wb_num(&h, 0, 1);      // (the colours' kind, no segments, how much the blocks' edges are smoothed, one part, the steps, none of them its own)
    for (int a = 0; a < 4; a++) for (int b = 0; b < 8; b++) for (int d = 0; d < 3; d++) for (int e = 0; e < 11; e++) if (wb_bit(&h, w.prob[a][b][d][e] != WB_COEF[a][b][d][e], WB_UPD[a][b][d][e])) wb_num(&h, w.prob[a][b][d][e], 8);
    int ps = (int)(255.0f * (float)(n - nskip) / (float)n + 0.5f); ps = ps < 1 ? 1 : ps > 255 ? 255 : ps; wb_num(&h, 1, 1); wb_num(&h, (uint32_t)ps, 8);
    for (int my = 0; my < w.mh; my++) for (int mx = 0; mx < w.mw; mx++) {
        const int at = my * w.mw + mx, m = w.mode[at]; const uint8_t *bm = w.bm + at * 16; wb_bit(&h, skip[at], ps);
        if (wb_bit(&h, m != 4, 145)) { if (wb_bit(&h, m == WB_TM || m == WB_H, 156)) wb_bit(&h, m == WB_TM, 128); else wb_bit(&h, m == WB_V, 163); }
        else for (int b = 0; b < 16; b++) { const int up = b > 3 ? bm[b - 4] : my ? bm[b + 12 - 16 * w.mw] : 0, le = b & 3 ? bm[b - 1] : mx ? bm[b + 3 - 16] : 0, v = bm[b]; const uint8_t *p = WB_BMODE[up][le];
            if (wb_bit(&h, v != WB_DC_, p[0]) && wb_bit(&h, v != WB_TM, p[1]) && wb_bit(&h, v != WB_V, p[2])) { if (!wb_bit(&h, v >= WB_LD, p[3])) { if (wb_bit(&h, v != WB_H, p[4])) wb_bit(&h, v != WB_RD, p[5]); } else if (wb_bit(&h, v != WB_LD, p[6]) && wb_bit(&h, v != WB_VL, p[7])) wb_bit(&h, v != WB_HD, p[8]); } }
        const int u = w.uv[at]; if (wb_bit(&h, u != WB_DC_, 142) && wb_bit(&h, u != WB_V, 114)) wb_bit(&h, u != WB_H, 183);
    }
    wb_numbers(&w, &t, skip); wb_end(&h); wb_end(&t);
    const uint32_t body = (uint32_t)(10 + h.n + t.n), riff = 12 + body + (body & 1), tag = (1u << 4) | ((uint32_t)h.n << 5); bool ok = h.n < (1u << 19);
    const uint8_t head[30] = { 'R', 'I', 'F', 'F', (uint8_t)riff, (uint8_t)(riff >> 8), (uint8_t)(riff >> 16), (uint8_t)(riff >> 24), 'W', 'E', 'B', 'P', 'V', 'P', '8', ' ', (uint8_t)body, (uint8_t)(body >> 8), (uint8_t)(body >> 16), (uint8_t)(body >> 24), (uint8_t)tag, (uint8_t)(tag >> 8), (uint8_t)(tag >> 16), 0x9d, 0x01, 0x2a, (uint8_t)W, (uint8_t)(W >> 8), (uint8_t)H, (uint8_t)(H >> 8) };
    FILE *f = ok ? fopen(path, "wb") : NULL; ok = f && fwrite(head, 1, 30, f) == 30 && fwrite(h.p, 1, h.n, f) == h.n && fwrite(t.p, 1, t.n, f) == t.n; if (f) { if (body & 1) fputc(0, f); ok = fclose(f) == 0 && ok; }
    for (int i = 0; i < 6; i++) free(mem[i]);
    free(w.mode); free(w.uv); free(w.bm); free(w.lev); free(skip); free(h.p); free(t.p); return ok;
}
