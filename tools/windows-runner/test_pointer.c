// cc -std=c11 test_pointer.c -o /tmp/windows-pointer-test && /tmp/windows-pointer-test
#include "src/pointer.h"

// At 60 Hz two clicks can land in the same frame or inside the previous
// three-frame hold. Each target must get a distinct down and up, in order.
static int double_tap(int gap, int second_y)
{
    pointer_button b = {0};
    int x = 0, y = 0, edges = 0;
    for (int frame = 0; frame < gap + 12; frame++) {
        if (!frame) {
            pointer_request(&b, 1, 640, 340);
            pointer_request(&b, 0, 640, 340);
        }
        if (frame == gap) {
            pointer_request(&b, 1, 640, second_y);
            pointer_request(&b, 0, 640, second_y);
            pointer_move(&b, 15, 20);
        }
        int old_x = x, old_y = y;
        int change = pointer_frame(&b, &x, &y);
        if (!change) continue;
        if (change != (edges % 2 ? -1 : 1) || b.held != (change == 1)) return 0;
        if (x != 640 || y != (edges < 2 ? 340 : second_y)) return 0;
        if (change == 1 && (old_x != x || old_y != y)) return 0;
        edges++;
    }
    return edges == 4 && !b.held && x == 15 && y == 20;
}

int main(void)
{
    // HoloCure language picker on a Retroid Pocket 5 (issue #45).
    if (pointer_axis(960, 1920, 1280) != 640 || pointer_axis(510, 1080, 720) != 340) return 1;
    // Native size, a smaller display, and an independent non-integer scale.
    if (pointer_axis(510, 720, 720) != 510) return 2;
    if (pointer_axis(640, 1280, 1920) != 960) return 3;
    if (pointer_axis(1200, 2400, 1280) != 640) return 4;
    // Cutouts and the far edge must stay inside the client.
    if (pointer_axis(-5, 1920, 1280) != 0 || pointer_axis(1920, 1920, 1280) != 1279) return 5;
    if (pointer_axis(1079, 1080, 720) != 719) return 6;
    // Input arriving before the game creates its window.
    if (pointer_axis(510, 1080, 0) != 510 || pointer_axis(510, 0, 720) != 510) return 7;

    // Both edges of a quick tap may arrive before the game sees the new target.
    pointer_button b = {0};
    int x = 0, y = 0;
    pointer_request(&b, 1, 640, 340);
    pointer_request(&b, 0, 640, 340);
    if (pointer_frame(&b, &x, &y) || b.held) return 8;
    if (pointer_frame(&b, &x, &y) != 1 || !b.held) return 9;
    if (pointer_frame(&b, &x, &y) || pointer_frame(&b, &x, &y) || pointer_frame(&b, &x, &y) != -1 || b.held) return 10;
    // Already hovering over the target. Holding and dragging should never repeat down.
    pointer_request(&b, 1, x, y);
    if (pointer_frame(&b, &x, &y) != 1) return 11;
    for (int i = 0; i < 10; i++) if (pointer_frame(&b, &x, &y) || !b.held) return 12;
    pointer_request(&b, 0, x, y);
    if (pointer_frame(&b, &x, &y) || pointer_frame(&b, &x, &y) || pointer_frame(&b, &x, &y) != -1 || b.held) return 13;
    // Opening the menu or losing focus must discard a pending tap or release a held button.
    pointer_request(&b, 1, 50, 20);
    pointer_cancel(&b);
    if (pointer_frame(&b, &x, &y) || pointer_frame(&b, &x, &y) || b.held) return 14;
    pointer_request(&b, 1, x, y);
    if (pointer_frame(&b, &x, &y) != 1) return 15;
    pointer_cancel(&b);
    if (pointer_frame(&b, &x, &y) != -1 || b.held) return 16;
    for (int gap = 0; gap <= 8; gap++) {
        if (!double_tap(gap, 340) || !double_tap(gap, 410)) return 17;
    }

    // A held drag behind a quick tap starts at its own target.
    pointer_request(&b, 1, x, y);
    pointer_request(&b, 0, x, y);
    pointer_request(&b, 1, 70, 90);
    pointer_move(&b, 80, 100);
    if (pointer_frame(&b, &x, &y) != 1 || pointer_frame(&b, &x, &y) != -1) return 18;
    if (pointer_frame(&b, &x, &y) || x != 70 || y != 90) return 19;
    if (pointer_frame(&b, &x, &y) != 1 || x != 70 || y != 90) return 20;
    if (pointer_frame(&b, &x, &y) || !b.held || x != 80 || y != 100) return 21;
    pointer_request(&b, 0, x, y);
    pointer_request(&b, 1, 10, 10);
    pointer_cancel(&b);
    if (pointer_frame(&b, &x, &y) != -1 || pointer_frame(&b, &x, &y) || b.count) return 22;

    // A full queue drops a whole tap, never a release. Reuse the slots after wraparound.
    for (int cycle = 0; cycle < 2; cycle++) {
        for (int i = 0; i <= POINTER_CAPACITY; i++) {
            pointer_request(&b, 1, i, 10);
            pointer_request(&b, 0, i, 10);
        }
        int taps = 0;
        for (int i = 0; i < 4 * POINTER_CAPACITY; i++) {
            if (pointer_frame(&b, &x, &y) == 1 && x != taps++) return 23;
        }
        if (taps != POINTER_CAPACITY || b.held || b.count) return 24;
    }
    return 0;
}
