// PC textures (BC1 to BC7) for graphics drivers that can't read them: to plain pixels, or to ETC2, which
// every OpenGL ES 3 chip reads. The BC7 tables and decoder are those of ../unity-runner/patcher/Textures.cs.
#include "textures.h"
#include <pthread.h>
#include <string.h>
#include <unistd.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
static inline int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static inline int within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---- BC to pixels: r, g, b, a of 16 pixels, row by row

static void bc_color(const u8 *b, u8 px[64], int mode)   // 0: BC2 and BC3, 1: BC1, 2: BC1 with see-through pixels
{
    int c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8;
    u8 p[16];
    for (int i = 0; i < 2; ++i) {
        int c = i ? c1 : c0, r = c >> 11, g = c >> 5 & 63, l = c & 31;
        p[i * 4] = r << 3 | r >> 2; p[i * 4 + 1] = g << 2 | g >> 4; p[i * 4 + 2] = l << 3 | l >> 2; p[i * 4 + 3] = 255;
    }
    int four = !mode || c0 > c1;
    for (int k = 0; k < 3; ++k) {
        p[8 + k] = four ? (2 * p[k] + p[4 + k]) / 3 : (p[k] + p[4 + k]) / 2;
        p[12 + k] = four ? (p[k] + 2 * p[4 + k]) / 3 : 0;
    }
    p[11] = 255;
    p[15] = four || mode == 1 ? 255 : 0;
    u32 bits = b[4] | b[5] << 8 | b[6] << 16 | (u32)b[7] << 24;
    for (int i = 0; i < 16; ++i, bits >>= 2) memcpy(px + i * 4, p + (bits & 3) * 4, 4);
}

// One channel of BC3, BC4 and BC5. [step]: from one pixel's value to the next.
static void bc_channel(const u8 *b, u8 *out, int step, int is_signed)
{
    int a[8], lo = is_signed ? -127 : 0, hi = is_signed ? 127 : 255;
    a[0] = is_signed ? within((int8_t)b[0], -127, 127) : b[0];
    a[1] = is_signed ? within((int8_t)b[1], -127, 127) : b[1];
    if (a[0] > a[1]) for (int i = 1; i < 7; ++i) a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
    else {
        for (int i = 1; i < 5; ++i) a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
        a[6] = lo; a[7] = hi;
    }
    u64 bits;
    memcpy(&bits, b, 8);
    bits >>= 16;
    for (int i = 0; i < 16; ++i, bits >>= 3) out[i * step] = (u8)a[bits & 7];
}

// Per mode: subsets, partition bits, rotation bits, index selection bits, colour bits, alpha bits,
// p bits (1: one per endpoint, 2: one per subset), index bits, second index bits.
static const u8 modes[8][9] = {
    {3, 4, 0, 0, 4, 0, 1, 3, 0}, {2, 6, 0, 0, 6, 0, 2, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 2, 0},
};
static const u8 w2[] = {0, 21, 43, 64}, w3[] = {0, 9, 18, 27, 37, 46, 55, 64},
    w4[] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
// The subset of each pixel, 16 a partition.
static const char two[] =
    "0011001100110011" "0001000100010001" "0111011101110111" "0001001100110111"
    "0000000100010011" "0011011101111111" "0001001101111111" "0000000100110111"
    "0000000000010011" "0011011111111111" "0000000101111111" "0000000000010111"
    "0001011111111111" "0000000011111111" "0000111111111111" "0000000000001111"
    "0000100011101111" "0111000100000000" "0000000010001110" "0111001100010000"
    "0011000100000000" "0000100011001110" "0000000010001100" "0111001100110001"
    "0011000100010000" "0000100010001100" "0110011001100110" "0011011001101100"
    "0001011111101000" "0000111111110000" "0111000110001110" "0011100110011100"
    "0101010101010101" "0000111100001111" "0101101001011010" "0011001111001100"
    "0011110000111100" "0101010110101010" "0110100101101001" "0101101010100101"
    "0111001111001110" "0001001111001000" "0011001001001100" "0011101111011100"
    "0110100110010110" "0011110011000011" "0110011010011001" "0000011001100000"
    "0100111001000000" "0010011100100000" "0000001001110010" "0000010011100100"
    "0110110010010011" "0011011011001001" "0110001110011100" "0011100111000110"
    "0110110011001001" "0110001100111001" "0111111010000001" "0001100011100111"
    "0000111100110011" "0011001111110000" "0010001011101110" "0100010001110111";
static const char three[] =
    "0011001102212222" "0001001122112221" "0000200122112211" "0222002200110111"
    "0000000011221122" "0011001100220022" "0022002211111111" "0011001122112211"
    "0000000011112222" "0000111111112222" "0000111122222222" "0012001200120012"
    "0112011201120112" "0122012201220122" "0011011211221222" "0011200122002220"
    "0001001101121122" "0111001120012200" "0000112211221122" "0022002200221111"
    "0111011102220222" "0001000122212221" "0000001101220122" "0000110022102210"
    "0122012200110000" "0012001211222222" "0110122112210110" "0000011012211221"
    "0022110211020022" "0110011020022222" "0011012201220011" "0000200022112221"
    "0000000211221222" "0222002200120011" "0011001200220222" "0120012001200120"
    "0000111122220000" "0120120120120120" "0120201212010120" "0011220011220011"
    "0011112222000011" "0101010122222222" "0000000021212121" "0022112200221122"
    "0022001100220011" "0220122102201221" "0101222222220101" "0000212121212121"
    "0101010101012222" "0222011102220111" "0002111200021112" "0000211221122112"
    "0222011101110222" "0002111211120002" "0110011001102222" "0000000021122112"
    "0110011022222222" "0022001100110022" "0022112211220022" "0000000000002112"
    "0002000100020001" "0222122202221222" "0101222222222222" "0111201122012220";
// The pixel of each further subset whose index is a bit short (the first subset's is pixel 0).
static const u8 anchor2[] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
static const u8 anchor3a[] = {3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15, 8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3};
static const u8 anchor3b[] = {15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8};

typedef struct { unsigned __int128 v; } Bits;
static inline int take(Bits *b, int n) { int r = (int)(u32)b->v & ((1 << n) - 1); b->v >>= n; return r; }
static const u8 *weights(int bits) { return bits == 2 ? w2 : bits == 3 ? w3 : w4; }

static void bc7(const u8 *b, u8 px[64])
{
    Bits v;
    memcpy(&v.v, b, 16);
    int mode = 0;
    while (mode < 8 && !take(&v, 1)) ++mode;
    if (mode == 8) { memset(px, 0, 64); return; }
    const u8 *m = modes[mode];
    int subsets = m[0], ends = subsets * 2, cb = m[4], ab = m[5];
    int part = take(&v, m[1]), rot = take(&v, m[2]), sel = take(&v, m[3]);
    int e[6][4];
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < ends; ++i) e[i][k] = k < 3 ? take(&v, cb) : ab ? take(&v, ab) : 255;
    if (m[6]) {
        int p = 0;
        for (int i = 0; i < ends; ++i) {
            if (m[6] == 1 || !(i & 1)) p = take(&v, 1);
            for (int k = 0; k < (ab ? 4 : 3); ++k) e[i][k] = e[i][k] << 1 | p;
        }
        ++cb;
        if (ab) ++ab;
    }
    for (int i = 0; i < ends; ++i)
        for (int k = 0; k < (ab ? 4 : 3); ++k) { int n = k < 3 ? cb : ab, x = e[i][k] << (8 - n); e[i][k] = x | x >> n; }
    int a2 = subsets == 2 ? anchor2[part] : subsets == 3 ? anchor3a[part] : -1, a3 = subsets == 3 ? anchor3b[part] : -1;
    u8 ix[16], iy[16];
    for (int i = 0; i < 16; ++i) ix[i] = take(&v, m[7] - (!i || i == a2 || i == a3));
    if (m[8]) for (int i = 0; i < 16; ++i) iy[i] = take(&v, m[8] - !i);
    const u8 *first = weights(m[7]), *second = weights(m[8]);
    const char *split = (subsets == 2 ? two : three) + part * 16;
    for (int i = 0; i < 16; ++i) {
        const int *lo = e[subsets == 1 ? 0 : (split[i] - '0') * 2], *hi = lo + 4;
        int wa = first[ix[i]], wb = m[8] ? second[iy[i]] : wa, wc = sel ? wb : wa;
        if (!sel) wa = wb;
        for (int k = 0; k < 4; ++k) { int w = k < 3 ? wc : wa; px[i * 4 + k] = ((64 - w) * lo[k] + w * hi[k] + 32) >> 6; }
        if (rot) { u8 t = px[i * 4 + rot - 1]; px[i * 4 + rot - 1] = px[i * 4 + 3]; px[i * 4 + 3] = t; }
    }
}

// How each BC6H mode spreads its colours over the block: colour, end, first bit (hex) and bits (hex). They come in
// this order after the mode. Bits of a "-" one come highest first. From the Khronos Data Format Specification.
typedef struct { u8 mode, bits, delta[3], ends; const char *fields; } HdrMode;
static const HdrMode hdr[] = {
    {0x00, 10, {5, 5, 5}, 4, "g241 b241 b341 r00a g00a b00a r105 g341 g204 g105 b301 g304 b105 b311 b204 r205 b321 r305 b331"},
    {0x01, 7, {6, 6, 6}, 4, "g251 g341 g351 r007 b301 b311 b241 g007 b251 b321 g241 b007 b331 b351 b341 r106 g204 g106 g304 b106 b204 r206 r306"},
    {0x02, 11, {5, 4, 4}, 4, "r00a g00a b00a r105 r0a1 g204 g104 g0a1 b301 g304 b104 b0a1 b311 b204 r205 b321 r305 b331"},
    {0x06, 11, {4, 5, 4}, 4, "r00a g00a b00a r104 r0a1 g341 g204 g105 g0a1 g304 b104 b0a1 b311 b204 r204 b301 b321 r304 g241 b331"},
    {0x0a, 11, {4, 4, 5}, 4, "r00a g00a b00a r104 r0a1 b241 g204 g104 g0a1 b301 g304 b105 b0a1 b204 r204 b311 b321 r304 b341 b331"},
    {0x0e, 9, {5, 5, 5}, 4, "r009 b241 g009 g241 b009 b341 r105 g341 g204 g105 b301 g304 b105 b311 b204 r205 b321 r305 b331"},
    {0x12, 8, {6, 5, 5}, 4, "r008 g341 b241 g008 b321 g241 b008 b331 b341 r106 g204 g105 b301 g304 b105 b311 b204 r206 r306"},
    {0x16, 8, {5, 6, 5}, 4, "r008 b301 b241 g008 g251 g241 b008 g351 b341 r105 g341 g204 g106 g304 b105 b311 b204 r205 b321 r305 b331"},
    {0x1a, 8, {5, 5, 6}, 4, "r008 b311 b241 g008 b251 g241 b008 b351 b341 r105 g341 g204 g105 b301 g304 b106 b204 r205 b321 r305 b331"},
    {0x1e, 6, {0, 0, 0}, 4, "r006 g341 b301 b311 b241 g006 g251 b251 b321 g241 b006 g351 b331 b351 b341 r106 g204 g106 g304 b106 b204 r206 r306"},
    {0x03, 10, {0, 0, 0}, 2, "r00a g00a b00a r10a g10a b10a"},
    {0x07, 11, {9, 9, 9}, 2, "r00a g00a b00a r109 r0a1 g109 g0a1 b109 b0a1"},
    {0x0b, 12, {8, 8, 8}, 2, "r00a g00a b00a r108 r0a2- g108 g0a2- b108 b0a2-"},
    {0x0f, 16, {4, 4, 4}, 2, "r00a g00a b00a r104 r0a6- g104 g0a6- b104 b0a6-"},
};
static inline int hex(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
static inline int extend(int v, int bits) { return (int)((u32)v << (32 - bits)) >> (32 - bits); }
static int hdr_end(int v, int bits, int is_signed)  // to 16 bits
{
    if (!is_signed) return bits >= 15 || !v ? v : v == (1 << bits) - 1 ? 0xffff : ((v << 16) + 0x8000) >> bits;
    int a = v < 0 ? -v : v;
    if (bits < 16 && a) a = a >= (1 << (bits - 1)) - 1 ? 0x7fff : ((a << 15) + 0x4000) >> (bits - 1);
    return v < 0 ? -a : a;
}
static void bc6h(const u8 *b, u8 *out, int is_signed)   // r, g, b, a as half floats
{
    Bits v;
    memcpy(&v.v, b, 16);
    int mode = take(&v, 2);
    if (mode > 1) mode |= take(&v, 3) << 2;
    const HdrMode *m = hdr, *end = hdr + sizeof hdr / sizeof *hdr;
    while (m < end && m->mode != mode) ++m;
    uint16_t px[4] = {0, 0, 0, 0x3c00};
    if (m == end) { for (int i = 0; i < 16; ++i) memcpy(out + i * 8, px, 8); return; }   // reserved: black
    int e[4][3] = {{0}};
    for (const char *f = m->fields; *f; f += *f == ' ') {
        int k = f[0] == 'r' ? 0 : f[0] == 'g' ? 1 : 2, at = hex(f[2]), n = hex(f[3]), *to = &e[f[1] - '0'][k];
        f += 4;
        if (*f == '-') { ++f; while (n--) *to |= take(&v, 1) << (at + n); }
        else *to |= take(&v, n) << at;
    }
    for (int k = 0; k < 3; ++k) {
        if (is_signed) e[0][k] = extend(e[0][k], m->bits);
        for (int i = 1; i < m->ends; ++i) {
            if (m->delta[k]) e[i][k] = (e[0][k] + extend(e[i][k], m->delta[k])) & ((1 << m->bits) - 1);
            if (is_signed) e[i][k] = extend(e[i][k], m->bits);
        }
        for (int i = 0; i < m->ends; ++i) e[i][k] = hdr_end(e[i][k], m->bits, is_signed);
    }
    int part = m->ends == 4 ? take(&v, 5) : 0, bits = m->ends == 4 ? 3 : 4, a2 = m->ends == 4 ? anchor2[part] : -1;
    const u8 *weight = weights(bits);
    for (int i = 0; i < 16; ++i) {
        int w = weight[take(&v, bits - (!i || i == a2))];
        const int *lo = e[m->ends == 4 ? (two[part * 16 + i] - '0') * 2 : 0], *hi = lo + 3;
        for (int k = 0; k < 3; ++k) {
            int c = (lo[k] * (64 - w) + hi[k] * w + 32) >> 6;
            px[k] = !is_signed ? c * 31 >> 6 : c < 0 ? (-c * 31 >> 5) | 0x8000 : c * 31 >> 5;
        }
        memcpy(out + i * 8, px, 8);
    }
}

static void decode(int kind, const u8 *b, u8 *px)
{
    switch (kind) {
    case BC1: bc_color(b, px, 1); break;
    case BC1A: bc_color(b, px, 2); break;
    case BC2:
        bc_color(b + 8, px, 0);
        for (int i = 0; i < 16; ++i) px[i * 4 + 3] = (b[i >> 1] >> (i & 1) * 4 & 15) * 17;
        break;
    case BC3: bc_color(b + 8, px, 0); bc_channel(b, px + 3, 4, 0); break;
    case BC7: bc7(b, px); break;
    case BC6H: case BC6HS: bc6h(b, px, kind == BC6HS); break;
    }
}

// ---- Pixels to ETC2. Made while the game loads, so it looks for a good block and not for the best one.

static const u8 steps[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
static inline int luma(const int *c) { return c[0] * 77 + c[1] * 150 + c[2] * 29; }
static inline int wide5(int v) { return v << 3 | v >> 2; }

// One half of a block: the brightness steps around [base] that come closest. Returns the squared error.
static int half_block(const u8 px[64], int flip, int h, const int base[3], int *table, u32 *index)
{
    int at[8], off[8], most = 0;
    for (int n = 0; n < 8; ++n) {
        int x = flip ? n & 3 : h * 2 + (n >> 2), y = flip ? h * 2 + (n >> 2) : n & 3, c[3];
        for (int k = 0; k < 3; ++k) c[k] = px[(y * 4 + x) * 4 + k] - base[k];
        at[n] = y * 4 + x;
        off[n] = luma(c) / 256;
        int far = off[n] < 0 ? -off[n] : off[n];
        if (far > most) most = far;
    }
    int t = 0;
    while (t < 7 && steps[t][1] < most) ++t;
    int best = 1 << 30;
    // The table that reaches the furthest pixel, and the one below it.
    for (int now = t; now >= 0 && now >= t - 1; --now) {
        int small = steps[now][0], large = steps[now][1], middle = (small + large) / 2, err = 0;
        u32 ix = 0;
        for (int n = 0; n < 8; ++n) {
            int far = off[n] < 0 ? -off[n] : off[n], big = far > middle, d = big ? large : small, bit = (at[n] & 3) * 4 + (at[n] >> 2);
            if (off[n] < 0) d = -d;
            for (int k = 0; k < 3; ++k) { int q = clamp(base[k] + d) - px[at[n] * 4 + k]; err += q * q; }
            ix |= (u32)big << bit | (u32)(off[n] < 0) << (bit + 16);
        }
        if (err < best) { best = err; *table = now; *index = ix; }
    }
    return best;
}

// A channel's 5-bit value sits 3 bits above its signed 3-bit difference (at [at]). The decoder takes the planar mode
// when blue leaves 0..31, so the spare bits are set to make it leave, or red and green stay.
static u64 overflow(u64 w, int at)
{
    int low = (int)(w >> (at + 3) & 3), d = (int)(w >> at & 3);
    return low + d >= 4 ? w | 7ull << (at + 5) : w | 1ull << (at + 2);
}
static u64 no_overflow(u64 w, int at)
{
    int v = (int)(w >> (at + 3) & 15), d = (int)(w >> at & 7);
    if (d > 3) d -= 8;
    return v + d < 0 ? w | 1ull << (at + 7) : w;
}

static u64 etc_color(const u8 px[64])
{
    int best = 1 << 30;
    u64 bits = 0;
    for (int flip = 0; flip < 2; ++flip) {
        int sum[2][3] = {{0}}, q[2][3], base[2][3], diff = 1;
        for (int i = 0; i < 16; ++i)
            for (int k = 0, h = (flip ? i >> 2 : i & 3) >> 1; k < 3; ++k) sum[h][k] += px[i * 4 + k];
        for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) q[h][k] = (sum[h][k] * 31 + 1020) / 2040;
        for (int k = 0; k < 3; ++k) { int d = q[1][k] - q[0][k]; if (d < -4 || d > 3) diff = 0; }
        for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) {
            if (!diff) q[h][k] = (sum[h][k] * 15 + 1020) / 2040;
            base[h][k] = diff ? wide5(q[h][k]) : q[h][k] * 17;
        }
        int t0 = 0, t1 = 0;
        u32 i0 = 0, i1 = 0;
        int err = half_block(px, flip, 0, base[0], &t0, &i0) + half_block(px, flip, 1, base[1], &t1, &i1);
        if (err >= best) continue;
        best = err;
        bits = (u64)(diff << 1 | flip) << 32 | (u64)t0 << 37 | (u64)t1 << 34 | i0 | i1;
        for (int k = 0; k < 3; ++k)
            bits |= diff ? (u64)q[0][k] << (59 - k * 8) | (u64)((q[1][k] - q[0][k]) & 7) << (56 - k * 8)
                         : (u64)q[0][k] << (60 - k * 8) | (u64)q[1][k] << (56 - k * 8);
    }
    if (best < 16 * 6) return bits;
    // Planar: one colour that changes evenly over the block, by least squares.
    int o[3], h[3], v[3], err = 0;
    for (int k = 0; k < 3; ++k) {
        int sum = 0, sx = 0, sy = 0, max = k == 1 ? 127 : 63;
        for (int i = 0; i < 16; ++i) { int c = px[i * 4 + k]; sum += c; sx += c * (2 * (i & 3) - 3); sy += c * (2 * (i >> 2) - 3); }
        float gx = sx / 40.f, gy = sy / 40.f, at = sum / 16.f - 1.5f * (gx + gy), scale = max / 255.f;
        o[k] = within((int)(at * scale + .5f), 0, max);
        h[k] = within((int)((at + 4 * gx) * scale + .5f), 0, max);
        v[k] = within((int)((at + 4 * gy) * scale + .5f), 0, max);
#define WIDE(x) (k == 1 ? (x) << 1 | (x) >> 6 : (x) << 2 | (x) >> 4)
        int O = WIDE(o[k]), H = WIDE(h[k]), V = WIDE(v[k]);
        for (int i = 0; i < 16; ++i) { int d = clamp(((i & 3) * (H - O) + (i >> 2) * (V - O) + 4 * O + 2) >> 2) - px[i * 4 + k]; err += d * d; }
    }
    if (err >= best) return bits;
    u64 w = 2ull << 32;
    w |= (u64)o[0] << 57 | (u64)(o[1] >> 6) << 56 | (u64)(o[1] & 63) << 49 | (u64)(o[2] >> 5) << 48 | (u64)(o[2] >> 3 & 3) << 43 | (u64)(o[2] & 7) << 39;
    w |= (u64)(h[0] >> 1) << 34 | (u64)(h[0] & 1) << 32 | (u64)h[1] << 25 | (u64)h[2] << 19 | (u64)v[0] << 13 | (u64)v[1] << 6 | (u32)v[2];
    return overflow(no_overflow(no_overflow(w, 56), 48), 40);
}

static const signed char eac[16][8] = {{-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12}, {-2, -4, -6, -13, 1, 3, 5, 12}, {-3, -6, -8, -12, 2, 5, 7, 11}, {-3, -7, -9, -11, 2, 6, 8, 10}, {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10}, {-2, -6, -8, -10, 1, 5, 7, 9}, {-2, -5, -8, -10, 1, 4, 7, 9}, {-2, -4, -8, -10, 1, 3, 7, 9}, {-2, -5, -7, -10, 1, 4, 6, 9}, {-3, -4, -7, -10, 2, 3, 6, 9}, {-1, -2, -3, -10, 0, 1, 2, 9}, {-4, -6, -8, -9, 3, 5, 7, 8}, {-3, -5, -7, -9, 2, 4, 6, 8}};
static u64 etc_alpha(const u8 px[64])
{
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; ++i) { int a = px[i * 4 + 3]; if (a < lo) lo = a; if (a > hi) hi = a; }
    if (lo == hi) return (u64)lo << 56 | 1ull << 52 | 13ull << 48 | 04444444444444444ull;   // table 13 has a zero, at 4
    int best = 1 << 30;
    u64 bits = 0;
    // An even spread, one with most values at the ends, and one with a far low end: most alpha is one of these.
    static const u8 tables[] = {0, 13, 11, 5};
    for (unsigned n = 0; n < sizeof tables && best; ++n) {
        const signed char *tab = eac[tables[n]];
        int range = tab[7] - tab[3], mul = within((hi - lo + range / 2) / range, 1, 15), err = 0;
        int base = within((lo + hi - (tab[7] + tab[3]) * mul) / 2, 0, 255), value[8];
        for (int j = 0; j < 8; ++j) value[j] = clamp(base + tab[j] * mul);
        u64 ix = 0;
        for (int i = 0; i < 16; ++i) {
            int a = px[((i & 3) * 4 + (i >> 2)) * 4 + 3], e = 1 << 30, pick = 0;   // column by column
            for (int j = 0; j < 8; ++j) { int d = value[j] - a; d *= d; if (d < e) { e = d; pick = j; } }
            err += e;
            ix = ix << 3 | (u32)pick;
        }
        if (err < best) { best = err; bits = (u64)base << 56 | (u64)mul << 52 | (u64)tables[n] << 48 | ix; }
    }
    return bits;
}
static inline void put(u8 *out, u64 v) { v = __builtin_bswap64(v); memcpy(out, &v, 8); }

// ---- One picture

size_t textures_size(int kind, int to, uint32_t w, uint32_t h)
{
    if (to == TO_ETC2) return (size_t)((w + 3) / 4) * ((h + 3) / 4) * (kind == BC1 ? 8 : 16);
    return (size_t)w * h * textures_pixel(kind);
}

static void row(const TextureJob *t, u32 y)
{
    u32 across = (t->width + 3) / 4;
    int in = textures_block(t->kind), size = textures_pixel(t->kind);
    const u8 *src = (const u8 *)t->src + (size_t)y * t->row_blocks * in;
    int has_alpha = t->kind != BC1;
    u8 *etc = (u8 *)t->dst + (size_t)y * across * (has_alpha ? 16 : 8);
    u32 rows = t->height - y * 4 < 4 ? t->height - y * 4 : 4;
    for (u32 x = 0; x < across; ++x, src += in) {
        u8 px[128];
        if (size < 4) {
            int is_signed = t->kind == BC4S || t->kind == BC5S;
            bc_channel(src, px, size, is_signed);
            if (size == 2) bc_channel(src + 8, px + 1, 2, is_signed);
        } else decode(t->kind, src, px);
        if (t->to == TO_ETC2) {
            if (has_alpha) { put(etc, etc_alpha(px)); etc += 8; }
            put(etc, etc_color(px));
            etc += 8;
            continue;
        }
        u32 columns = t->width - x * 4 < 4 ? t->width - x * 4 : 4;
        for (u32 j = 0; j < rows; ++j)
            memcpy((u8 *)t->dst + ((size_t)(y * 4 + j) * t->width + x * 4) * size, px + j * 4 * size, (size_t)columns * size);
    }
}

// Four threads that help with large pictures. Only one picture at a time gets them.
enum { HELPERS = 3 };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, turn = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER, idle = PTHREAD_COND_INITIALIZER;
static const TextureJob *job;
static u32 job_next, job_rows, job_number;
static int busy, started;

static void rows_of(const TextureJob *t)
{
    for (u32 y; (y = __atomic_fetch_add(&job_next, 4, __ATOMIC_RELAXED)) < job_rows;)
        for (u32 i = y; i < y + 4 && i < job_rows; ++i) row(t, i);
}
static void *helper(void *none)
{
    u32 seen = 0;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!job || seen == job_number) pthread_cond_wait(&work, &lock);
        seen = job_number;
        const TextureJob *t = job;
        ++busy;
        pthread_mutex_unlock(&lock);
        rows_of(t);
        pthread_mutex_lock(&lock);
        if (!--busy) pthread_cond_signal(&idle);
    }
    return none;
}

void textures_convert(const TextureJob *t)
{
    u32 rows = (t->height + 3) / 4, across = (t->width + 3) / 4;
    if ((size_t)rows * across < 1024 || pthread_mutex_trylock(&turn)) {
        for (u32 y = 0; y < rows; ++y) row(t, y);
        return;
    }
    pthread_mutex_lock(&lock);
    if (!started) {
        started = 1;
        for (int i = 0; i < HELPERS; ++i) {
            pthread_t thread;
            if (!pthread_create(&thread, NULL, helper, NULL)) pthread_detach(thread);
        }
    }
    job_next = 0;
    job_rows = rows;
    ++job_number;
    job = t;
    pthread_cond_broadcast(&work);
    pthread_mutex_unlock(&lock);
    rows_of(t);
    pthread_mutex_lock(&lock);
    job = NULL;
    while (busy) pthread_cond_wait(&idle, &lock);
    pthread_mutex_unlock(&lock);
    pthread_mutex_unlock(&turn);
}
