// Checks textures.c: test_textures <kind> <blocks across> <blocks down> <file of blocks> writes <file>.px (unpacked), and
// prints how far ETC2 is from it and how long both take. Compare .px with another decoder (Pillow's "bcn").
#include "textures.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint64_t big(const uint8_t *b) { uint64_t v; memcpy(&v, b, 8); return __builtin_bswap64(v); }
static int s3(int v) { return v > 3 ? v - 8 : v; }

// The specification's decoder for the modes textures.c writes: individual, differential and planar.
static void color(uint64_t w, uint8_t *px)
{
    static const int t[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    int base[2][3], diff = w >> 33 & 1, flip = w >> 32 & 1;
    for (int k = 0; k < 3; ++k) {
        int at = 56 - k * 8;
        if (!diff) { base[0][k] = (w >> (at + 4) & 15) * 17; base[1][k] = (w >> at & 15) * 17; continue; }
        int a = w >> (at + 3) & 31, b = a + s3(w >> at & 7);
        if (b < 0 || b > 31) {
            if (k < 2) { puts("a mode that shouldn't be here"); exit(1); }
            int o[3] = {w >> 57 & 63, (w >> 56 & 1) << 6 | (w >> 49 & 63), (w >> 48 & 1) << 5 | (w >> 43 & 3) << 3 | (w >> 39 & 7)};
            int h[3] = {(w >> 34 & 31) << 1 | (w >> 32 & 1), w >> 25 & 127, w >> 19 & 63}, v[3] = {w >> 13 & 63, w >> 6 & 127, w & 63};
            for (int c = 0; c < 3; ++c) {
#define W(x) (c == 1 ? (x) << 1 | (x) >> 6 : (x) << 2 | (x) >> 4)
                int O = W(o[c]), H = W(h[c]), V = W(v[c]);
                for (int i = 0; i < 16; ++i) px[i * 4 + c] = clamp(((i & 3) * (H - O) + (i >> 2) * (V - O) + 4 * O + 2) >> 2);
            }
            return;
        }
        base[0][k] = a << 3 | a >> 2; base[1][k] = b << 3 | b >> 2;
    }
    for (int i = 0; i < 16; ++i) {
        int half = (flip ? i >> 2 : i & 3) >> 1, bit = (i & 3) * 4 + (i >> 2);
        int d = t[w >> (half ? 34 : 37) & 7][w >> bit & 1];
        if (w >> (bit + 16) & 1) d = -d;
        for (int k = 0; k < 3; ++k) px[i * 4 + k] = clamp(base[half][k] + d);
    }
}
static void alpha(uint64_t w, uint8_t *px)
{
    static const int t[16][8] = {[0] = {-3, -6, -9, -15, 2, 5, 8, 14}, [5] = {-3, -7, -9, -11, 2, 6, 8, 10},
        [11] = {-2, -5, -7, -10, 1, 4, 6, 9}, [13] = {-1, -2, -3, -10, 0, 1, 2, 9}};
    for (int i = 0; i < 16; ++i)
        px[((i & 3) * 4 + (i >> 2)) * 4 + 3] = clamp((int)(w >> 56) + t[w >> 48 & 15][w >> (45 - i * 3) & 7] * (int)(w >> 52 & 15));
}

int main(int n, char **a)
{
    if (n < 5) return 2;
    int kind = atoi(a[1]);
    uint32_t w = atoi(a[2]), h = atoi(a[3]);
    size_t in = (size_t)w * h * textures_block(kind), out = textures_size(kind, TO_PIXELS, w * 4, h * 4);
    uint8_t *src = malloc(in), *px = malloc(out);
    FILE *f = fopen(a[4], "rb");
    if (!f || fread(src, 1, in, f) != in) return 3;
    fclose(f);
    TextureJob job = {kind, TO_PIXELS, w * 4, h * 4, w, src, px};
    double start = now();
    textures_convert(&job);
    printf("kind %d: %u blocks to pixels in %.1f ms\n", kind, w * h, now() - start);
    char name[512];
    snprintf(name, sizeof name, "%s.px", a[4]);
    f = fopen(name, "wb");
    fwrite(px, 1, out, f);
    fclose(f);
    // A size that doesn't end on a block writes the same pixels, cut off.
    TextureJob cut = {kind, TO_PIXELS, w * 4 - 3, h * 4 - 1, w, src, malloc(out)};
    textures_convert(&cut);
    int size = textures_pixel(kind);
    for (uint32_t y = 0; y < cut.height; ++y)
        if (memcmp((char *)cut.dst + (size_t)y * cut.width * size, px + (size_t)y * w * 4 * size, (size_t)cut.width * size)) return puts("cut picture differs"), 4;
    if (size != 4) return 0;
    size_t bytes = textures_size(kind, TO_ETC2, w * 4, h * 4);
    uint8_t *etc = malloc(bytes);
    job.to = TO_ETC2;
    job.dst = etc;
    start = now();
    textures_convert(&job);
    double took = now() - start, err[2] = {0};
    for (uint32_t i = 0; i < w * h; ++i) {
        uint8_t got[64];
        const uint8_t *b = etc + (size_t)i * (bytes / (w * h));
        if (kind != BC1) { alpha(big(b), got); b += 8; } else for (int k = 0; k < 16; ++k) got[k * 4 + 3] = 255;
        color(big(b), got);
        for (int k = 0; k < 16; ++k) {
            const uint8_t *p = px + (((size_t)i / w * 4 + k / 4) * w * 4 + (i % w) * 4 + k % 4) * 4;
            for (int c = 0; c < 4; ++c) { int d = p[c] - got[k * 4 + c]; err[c == 3] += d * d; }
        }
    }
    double pixels = (double)w * h * 16;
    printf("to ETC2 in %.1f ms, colour %.1f dB, alpha %.1f dB\n", took, 10 * log10(65025 / (err[0] / pixels / 3 + 1e-9)), 10 * log10(65025 / (err[1] / pixels + 1e-9)));
    return 0;
}
