package dev.porthub.godotrunner;

import dev.porthub.touch.TouchControl;

/** Godot's Android fallback mapping uses SDL button order up to RB, then a hat for the D-pad. */
public abstract class GodotPad {
    private static final int BUTTONS = (1 << 11) - 1;
    private final boolean signedTriggers;
    private final float[] previous = new float[6];
    private int held;
    private boolean connected;

    protected GodotPad(boolean signedTriggers) { this.signedTriggers = signedTriggers; }
    protected abstract void connect();
    protected abstract void button(int index, boolean down);
    protected abstract void axis(int index, float value);
    protected abstract void hat(int x, int y);

    private static int direction(int bits, int positive, int negative) {
        return ((bits & positive) != 0 ? 1 : 0) - ((bits & negative) != 0 ? 1 : 0);
    }

    /** Called on Android's UI thread. An idle or hidden overlay never adds a controller. */
    public void update(int buttons, float[] axes) {
        if (!connected) {
            boolean active = buttons != 0;
            for (float value : axes) active |= value != 0;
            if (!active) return;
            connect();
            connected = true;
        }
        int changed = held ^ buttons;
        held = buttons;
        for (int keys = changed & BUTTONS; keys != 0; keys &= keys - 1) {
            int index = Integer.numberOfTrailingZeros(keys);
            button(index, (buttons & (1 << index)) != 0);
        }
        if ((changed & ~BUTTONS) != 0)
            hat(direction(buttons, TouchControl.RIGHT, TouchControl.LEFT),
                direction(buttons, TouchControl.DOWN, TouchControl.UP));
        for (int i = 0; i < previous.length; ++i) {
            if (axes[i] == previous[i]) continue;
            previous[i] = axes[i];
            axis(i, signedTriggers && i >= 4 ? 2 * axes[i] - 1 : axes[i]);
        }
    }
}
