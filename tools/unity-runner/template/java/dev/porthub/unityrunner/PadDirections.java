package dev.porthub.unityrunner;

/** Merge Android D-pad keys, hat and stick before sending keyboard transitions to Unity. */
final class PadDirections {
    interface Output { void send(int index, boolean down); }
    private final Output output;
    private int keys, axes, stick, held;

    PadDirections(Output output) { this.output = output; }

    void key(int index, boolean down) {
        if (down) keys |= 1 << index;
        else keys &= ~(1 << index);
        update();
    }

    void motion(int hatX, int hatY, float x, float y) {
        // Bit order follows Android DPAD_UP, DOWN, LEFT, RIGHT. A lower release
        // threshold prevents small fluctuations repeating a menu selection.
        stick = axis(-y, 1) | axis(y, 2) | axis(-x, 4) | axis(x, 8);
        axes = stick | (hatY < 0 ? 1 : hatY > 0 ? 2 : 0) | (hatX < 0 ? 4 : hatX > 0 ? 8 : 0);
        update();
    }

    private int axis(float value, int bit) {
        return value >= ((stick & bit) == 0 ? 0.55f : 0.35f) ? bit : 0;
    }

    void clear() {
        keys = axes = stick = 0;
        update();
    }

    private void update() {
        int next = keys | axes;
        int changed = held ^ next;
        held = next;
        for (int i = 0; i < 4; i++) {
            int bit = 1 << i;
            if ((changed & bit) != 0) output.send(i, (next & bit) != 0);
        }
    }
}
