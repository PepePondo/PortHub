// cc -std=c11 test_legacy_pad.c -o test-pad && ./test-pad
#include "../il2cpp/src/legacy_pad.h"

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)

int main(void)
{
    // Axes are managed strings, not NUL-terminated C strings.
    uint16_t name[] = {'J','o','y','1','A','x','i','s','1','0'};
    CHECK(legacy_axis(name, 9) == 1);
    CHECK(legacy_axis(name, 10) == 10);
    CHECK(!legacy_axis(name, 8));
    name[9] = '1';
    CHECK(!legacy_axis(name, 10));
    name[3] = '2';
    CHECK(!legacy_axis(name, 9));
    static const int bits[] = {14, 12, 13, 15, 8, 9, 10, 11, 5, 4, 6, 7};
    for (int i = 0; i < 12; ++i) {
        for (int j = 0; j < 20; ++j) {
            CHECK(legacy_button(1 << bits[i], 350 + j) == (i == j));
            CHECK(legacy_button(1 << bits[i], 330 + j) == (i == j));
            CHECK(!legacy_button(1 << bits[i], 370 + j));
        }
    }
    LegacyPad p = legacy_pad_state(1 | 8, 255, 0, 32767, 32767, -32767, -32767);
    CHECK(p.axes[1] == 1 && p.axes[2] == -1 && p.axes[3] == -1 && p.axes[6] == 1);
    CHECK(p.axes[4] == 1 && p.axes[5] == -1 && p.axes[9] == 1);
    CHECK(p.axes[7] == 1 && p.axes[8] == 1);
    CHECK(legacy_button(p.buttons, 356) && !legacy_button(p.buttons, 357));
    p = legacy_pad_state(2 | 4, 0, 255, 0, 0, 0, 0);
    CHECK(p.axes[4] == -1 && p.axes[5] == 1 && p.axes[10] == 1);
    CHECK(p.axes[7] == -1 && p.axes[8] == -1);
    CHECK(!legacy_button(p.buttons, 356) && legacy_button(p.buttons, 357));
    p = legacy_pad_state(15, 255, 255, 0, 0, 0, 0);
    CHECK(!p.axes[7] && !p.axes[8] && p.axes[4] == 1 && p.axes[5] == 1);
    CHECK(legacy_button(p.buttons, 356) && legacy_button(p.buttons, 357));
    p = legacy_pad_state(0, 0, 0, 0, 0, 0, 0);
    CHECK(!p.buttons);
    for (int i = 0; i <= 10; ++i) CHECK(p.axes[i] == (i == 4 || i == 5 ? -1 : 0));
    return 0;
}
