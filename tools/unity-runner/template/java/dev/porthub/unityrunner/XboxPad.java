package dev.porthub.unityrunner;

import android.app.Activity;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/** One player. VirtualPad dispatches the same events as a handheld's built-in controller. */
final class XboxPad {
    private final boolean legacy;
    private static native void updateLegacy(int buttons, int left, int right, int lx, int ly, int rx, int ry);
    private static native void update(int buttons, int left, int right, int lx, int ly, int rx, int ry);
    private int buttons, hat, lx, ly, rx, ry, left, right;
    private boolean l2, r2;
    private final Activity activity;
    private int navigation;

    XboxPad(Activity activity, boolean legacy) {
        this.activity = activity;
        this.legacy = legacy;
        System.loadLibrary(legacy ? "il2cpp" : "XInputInterface");
    }

    void clear() {
        buttons = hat = lx = ly = rx = ry = left = right = 0;
        l2 = r2 = false;
        send();
    }

    private void send() {
        if (legacy) {
            // Legacy Unity reads both sticks and the hat directly. Sending arrows too
            // would switch the active input device back to the keyboard.
            updateLegacy(buttons | hat, l2 ? 255 : left, r2 ? 255 : right, lx, ly, rx, ry);
            return;
        }
        update(buttons | hat, l2 ? 255 : left, r2 ? 255 : right, lx, ly, rx, ry);
        // Monster Train reads actions through XInput but navigates through Unity's
        // Horizontal and Vertical axes. Supply their arrow bindings on transitions.
        int dirs = (buttons | hat) & 15;
        if (dirs == 0) {
            if (Math.abs(lx) > Math.abs(ly)) dirs = lx < -16384 ? 4 : lx > 16384 ? 8 : 0;
            else dirs = ly < -16384 ? 2 : ly > 16384 ? 1 : 0;
        }
        if (dirs == navigation) return;
        int old = navigation;
        navigation = dirs;
        arrows(old & ~dirs, KeyEvent.ACTION_UP);
        arrows(dirs & ~old, KeyEvent.ACTION_DOWN);
    }

    private static final int[] ARROWS = { KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN,
        KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT };

    private void arrows(int bits, int action) {
        long time = SystemClock.uptimeMillis();
        for (int i = 0; i < ARROWS.length; i++) {
            if ((bits & (1 << i)) == 0) continue;
            activity.dispatchKeyEvent(new KeyEvent(time, time, action, ARROWS[i], 0, 0,
                -1, 0, 0, InputDevice.SOURCE_KEYBOARD));
        }
    }

    boolean key(KeyEvent event) {
        if (!event.isFromSource(InputDevice.SOURCE_GAMEPAD) && !event.isFromSource(InputDevice.SOURCE_DPAD)) return false;
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (!down && event.getAction() != KeyEvent.ACTION_UP) return false;
        int mask;
        switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_DPAD_UP: mask = 1; break;
            case KeyEvent.KEYCODE_DPAD_DOWN: mask = 2; break;
            case KeyEvent.KEYCODE_DPAD_LEFT: mask = 4; break;
            case KeyEvent.KEYCODE_DPAD_RIGHT: mask = 8; break;
            case KeyEvent.KEYCODE_BUTTON_START: mask = 16; break;
            case KeyEvent.KEYCODE_BUTTON_SELECT: mask = 32; break;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: mask = 64; break;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: mask = 128; break;
            case KeyEvent.KEYCODE_BUTTON_L1: mask = 256; break;
            case KeyEvent.KEYCODE_BUTTON_R1: mask = 512; break;
            case KeyEvent.KEYCODE_BUTTON_A: mask = 4096; break;
            case KeyEvent.KEYCODE_BUTTON_B: mask = 8192; break;
            case KeyEvent.KEYCODE_BUTTON_X: mask = 16384; break;
            case KeyEvent.KEYCODE_BUTTON_Y: mask = 32768; break;
            case KeyEvent.KEYCODE_BUTTON_L2: l2 = down; mask = 0; break;
            case KeyEvent.KEYCODE_BUTTON_R2: r2 = down; mask = 0; break;
            default: return false;
        }
        buttons = down ? buttons | mask : buttons & ~mask;
        send();
        return true;
    }

    private static int stick(float v) { return Math.round(32767 * Math.max(-1f, Math.min(1f, v))); }
    private static int trigger(float v) { return Math.round(255 * Math.max(0f, Math.min(1f, v))); }

    boolean motion(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) || e.getAction() != MotionEvent.ACTION_MOVE) return false;
        float x = e.getAxisValue(MotionEvent.AXIS_HAT_X), y = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        hat = (x < -0.5f ? 4 : x > 0.5f ? 8 : 0) | (y < -0.5f ? 1 : y > 0.5f ? 2 : 0);
        lx = stick(e.getAxisValue(MotionEvent.AXIS_X));
        ly = stick(-e.getAxisValue(MotionEvent.AXIS_Y));
        rx = stick(e.getAxisValue(MotionEvent.AXIS_Z));
        ry = stick(-e.getAxisValue(MotionEvent.AXIS_RZ));
        left = trigger(Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)));
        right = trigger(Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)));
        send();
        return true;
    }
}
