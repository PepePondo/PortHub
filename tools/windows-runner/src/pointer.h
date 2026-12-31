#ifndef WINDOWS_POINTER_H
#define WINDOWS_POINTER_H

#include <stdint.h>

typedef struct { int width, height; } pointer_size;

// The single game window fills the output, even when created at a smaller size.
static inline int pointer_axis(int pixel, int output, int client)
{
    if (output <= 0 || client <= 0) return pixel;
    if (pixel <= 0) return 0;
    if (pixel >= output) return client - 1;
    return (int)((int64_t)pixel * client / output);
}

// GameMaker acts on the previously highlighted item if the pointer jumps and
// clicks in the same frame. Wait through the current present and one full
// frame at the new position. A quick up must still leave the button visible.
typedef struct { int press, release, held; } pointer_button;

static inline void pointer_request(pointer_button *b, int down, int moved)
{
    if (down) {
        if (!b->held && !b->press) b->press = moved ? 2 : 1;
        b->release = 0;
    } else if ((b->held || b->press) && !b->release) {
        b->release = 3;
    }
}

static inline void pointer_cancel(pointer_button *b)
{
    b->press = 0;
    b->release = b->held;
}

// Returns 1 for down, -1 for up and 0 for no change.
static inline int pointer_frame(pointer_button *b)
{
    if (b->press) {
        if (--b->press) return 0;
        b->held = 1;
        return 1;
    }
    if (b->release && !--b->release) {
        b->held = 0;
        return -1;
    }
    return 0;
}

#endif
