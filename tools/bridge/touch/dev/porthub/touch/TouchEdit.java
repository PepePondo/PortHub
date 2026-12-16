package dev.porthub.touch;

import java.util.ArrayDeque;
import java.util.Deque;

/** Changes to a layout, with undo and redo. */
public final class TouchEdit {
    private static final int MOST_STEPS = 50;
    /** With snapping on, controls move in steps of this part of the screen. */
    private static final float GRID = 0.02f;
    private TouchProfile profile;
    private final Deque<TouchProfile> undo = new ArrayDeque<>(), redo = new ArrayDeque<>();
    /** Place in the list of controls, or -1. */
    public int selected = -1;
    public boolean snap = true;

    public TouchEdit(TouchProfile p) { profile = p.copy(); }

    public TouchProfile profile() { return profile; }
    public TouchControl control() { return selected >= 0 && selected < profile.controls.size() ? profile.controls.get(selected) : null; }
    public boolean canUndo() { return !undo.isEmpty(); }
    public boolean canRedo() { return !redo.isEmpty(); }

    /** Call before a change, or once before a drag. */
    public void begin() {
        undo.push(profile.copy());
        if (undo.size() > MOST_STEPS) undo.removeLast();
        redo.clear();
    }
    public void undo() { step(undo, redo); }
    public void redo() { step(redo, undo); }
    private void step(Deque<TouchProfile> from, Deque<TouchProfile> to) {
        if (from.isEmpty()) return;
        to.push(profile);
        profile = from.pop();
        if (control() == null) selected = -1;
    }

    /** Another layout's controls, such as a preset's. The name stays. */
    public void replace(TouchProfile p) {
        begin();
        String name = profile.name;
        profile = p.copy();
        profile.name = name;
        selected = -1;
    }

    public void moveTo(float x, float y) {
        TouchControl c = control();
        if (c == null) return;
        c.x = clamp(snap ? Math.round(x / GRID) * GRID : x, 0, 1);
        c.y = clamp(snap ? Math.round(y / GRID) * GRID : y, 0, 1);
    }

    public void resize(float size) {
        TouchControl c = control();
        if (c != null) c.size = clamp(size, TouchControl.SMALLEST, TouchControl.BIGGEST);
    }

    public boolean add(String kind, String bind) { return put(new TouchControl(kind, bind, 0.5f, 0.5f, 1)); }

    public boolean duplicate() {
        TouchControl c = control();
        if (c == null || TouchControl.MENU.equals(c.kind)) return false;
        TouchControl d = c.copy();
        d.x = clamp(c.x + (c.x > 0.5f ? -0.1f : 0.1f), 0, 1);
        return put(d);
    }

    private boolean put(TouchControl c) {
        if (profile.controls.size() >= TouchProfile.MOST_CONTROLS) return false;
        begin();
        profile.controls.add(c);
        selected = profile.controls.size() - 1;
        return true;
    }

    /** The PortHub button stays: it's the way to these settings while playing. */
    public boolean delete() {
        TouchControl c = control();
        if (c == null || TouchControl.MENU.equals(c.kind)) return false;
        begin();
        profile.controls.remove(selected);
        selected = -1;
        return true;
    }

    private static float clamp(float v, float low, float high) { return Math.max(low, Math.min(high, v)); }
}
