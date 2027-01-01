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

// Queue complete presses, so a second down cannot erase a pending up.
// Keep the initial target separate from the latest drag or release position.
#define POINTER_CAPACITY 8
typedef struct { int start_x, start_y, x, y, released; } pointer_press;
typedef struct {
    pointer_press presses[POINTER_CAPACITY];
    int head, count, aimed, held, release;
    int hover, hover_x, hover_y;
} pointer_button;

static inline pointer_press *pointer_active(pointer_button *b)
{
    if (!b->count) return 0;
    pointer_press *p = &b->presses[(b->head + b->count - 1) % POINTER_CAPACITY];
    return p->released ? 0 : p;
}

static inline void pointer_move(pointer_button *b, int x, int y)
{
    pointer_press *p = pointer_active(b);
    if (p) { p->x = x; p->y = y; }
    else { b->hover = 1; b->hover_x = x; b->hover_y = y; }
}

static inline void pointer_request(pointer_button *b, int down, int x, int y)
{
    pointer_press *p = pointer_active(b);
    if (down) {
        // Bound the backlog during a stall. An up always fits its own slot.
        if (p || b->count == POINTER_CAPACITY) return;
        p = &b->presses[(b->head + b->count++) % POINTER_CAPACITY];
        *p = (pointer_press){ x, y, x, y, 0 };
        b->hover = 0;
    } else if (p) {
        p->x = x;
        p->y = y;
        p->released = 1;
    }
}

static inline void pointer_cancel(pointer_button *b)
{
    b->count = b->aimed = b->hover = b->release = 0;
}

// Returns 1 for down, -1 for up and 0 for no change.
static inline int pointer_frame(pointer_button *b, int *x, int *y)
{
    if (b->held && !b->release) { // Cancelled, even if a new press has arrived.
        b->held = 0;
        return -1;
    }
    if (!b->count) {
        if (b->hover) { *x = b->hover_x; *y = b->hover_y; b->hover = 0; }
        return 0;
    }
    pointer_press *p = &b->presses[b->head];
    if (!b->held) {
        // GameMaker needs a frame to highlight a new target before the click.
        int moved = *x != p->start_x || *y != p->start_y;
        *x = p->start_x;
        *y = p->start_y;
        if (moved && !b->aimed) { b->aimed = 1; return 0; }
        b->aimed = 0;
        b->held = 1;
        b->release = 3;
        return 1;
    }
    *x = p->x;
    *y = p->y;
    if (!p->released) return 0;
    // Stretch isolated taps as before. When another press is waiting, expose
    // the up immediately, still giving polled input one frame of each state.
    if (b->count == 1 && --b->release) return 0;
    b->held = 0;
    b->head = (b->head + 1) % POINTER_CAPACITY;
    b->count--;
    return -1;
}

#endif
