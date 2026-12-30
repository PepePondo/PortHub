#pragma once
#include <stdint.h>

typedef struct { int buttons; float axes[11]; } LegacyPad;

// XboxPad supplies XInput coordinates (up positive, independent triggers).
// Windows joystick axes 2 and 5 point down. The hat's vertical axis points up.
static inline LegacyPad legacy_pad_state(int buttons, int left, int right, int lx, int ly, int rx, int ry)
{
    return (LegacyPad){buttons, {
        0, lx / 32767.f, -ly / 32767.f, (left - right) / 255.f, rx / 32767.f, -ry / 32767.f,
        !!(buttons & 8) - !!(buttons & 4), !!(buttons & 1) - !!(buttons & 2),
        0, left / 255.f, right / 255.f
    }};
}

static inline int legacy_button(int buttons, int key)
{
    // A, B, X, Y, LB, RB, Back, Start, left and right stick clicks.
    static const int masks[] = {4096, 8192, 16384, 32768, 256, 512, 32, 16, 64, 128};
    int index = key - (key >= 350 ? 350 : 330); // Joystick1Button0 or JoystickButton0
    return index >= 0 && index < 10 && (buttons & masks[index]);
}

static inline int legacy_axis(const uint16_t* name, int length)
{
    if (length != 9 && length != 10) return 0;
    const char* prefix = "Joy1Axis";
    for (int i = 0; i < 8; i++) if (name[i] != prefix[i]) return 0;
    if (length == 10) return name[8] == '1' && name[9] == '0' ? 10 : 0;
    return name[8] >= '1' && name[8] <= '9' ? name[8] - '0' : 0;
}
