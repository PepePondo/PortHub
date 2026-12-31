// cc -std=c11 test_pointer.c -o /tmp/windows-pointer-test && /tmp/windows-pointer-test
#include "src/pointer.h"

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
    pointer_request(&b, 1, 1);
    pointer_request(&b, 0, 0);
    if (pointer_frame(&b) || b.held) return 8;
    if (pointer_frame(&b) != 1 || !b.held) return 9;
    if (pointer_frame(&b) || pointer_frame(&b) || pointer_frame(&b) != -1 || b.held) return 10;
    // Already hovering over the target. Holding and dragging should never repeat down.
    pointer_request(&b, 1, 0);
    if (pointer_frame(&b) != 1) return 11;
    for (int i = 0; i < 10; i++) if (pointer_frame(&b) || !b.held) return 12;
    pointer_request(&b, 0, 0);
    if (pointer_frame(&b) || pointer_frame(&b) || pointer_frame(&b) != -1 || b.held) return 13;
    // Opening the menu or losing focus must discard a pending tap or release a held button.
    pointer_request(&b, 1, 1);
    pointer_cancel(&b);
    if (pointer_frame(&b) || pointer_frame(&b) || b.held) return 14;
    pointer_request(&b, 1, 0);
    if (pointer_frame(&b) != 1) return 15;
    pointer_cancel(&b);
    if (pointer_frame(&b) != -1 || b.held) return 16;
    return 0;
}
