#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// BC1A: with see-through pixels. The S ones hold signed values. BC6H holds brightness past white, as half floats.
enum { BC1 = 1, BC1A, BC2, BC3, BC4, BC4S, BC5, BC5S, BC7, BC6H, BC6HS };
enum { TO_PIXELS, TO_ETC2 };

typedef struct {
    int kind, to;
    uint32_t width, height;     // in pixels
    uint32_t row_blocks;        // blocks from one row of the source to the next
    const void *src;
    void *dst;                  // textures_size() bytes, rows without gaps
} TextureJob;

/** Bytes of one 4x4 block. */
static inline int textures_block(int kind) { return kind <= BC1A || kind == BC4 || kind == BC4S ? 8 : 16; }
/** Bytes of one unpacked pixel. */
static inline int textures_pixel(int kind) { return kind == BC4 || kind == BC4S ? 1 : kind == BC5 || kind == BC5S ? 2 : kind >= BC6H ? 8 : 4; }
/** Bytes [textures_convert] writes. BC4, BC5 and BC6H only go to pixels. */
size_t textures_size(int kind, int to, uint32_t width, uint32_t height);
void textures_convert(const TextureJob *job);

#ifdef __cplusplus
}
#endif
