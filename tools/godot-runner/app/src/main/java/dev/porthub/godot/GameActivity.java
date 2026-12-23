package dev.porthub.godot;

import android.graphics.Matrix;
import android.graphics.Point;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import java.io.File;
import java.util.ArrayList;
import java.util.List;
import org.godotengine.godot.FullScreenGodotApp;

/**
 * Starts Godot's own player with the game's pack: the first .pck, or .exe with a pack inside, in one of this app's folders on shared
 * storage. Godot also reads the override.cfg next to it, which is where the stand-in for Steam is switched on.
 */
public class GameActivity extends FullScreenGodotApp {
    /** How much smaller than the screen the game is drawn. */
    private float scale = 1;

    @Override
    public void onCreate(Bundle state) {
        super.onCreate(state);
        int height = getIntent().getIntExtra("height", 0);
        Point screen = new Point();
        getWindowManager().getDefaultDisplay().getRealSize(screen);
        int shorter = Math.min(screen.x, screen.y);
        SurfaceView view = surface(getWindow().getDecorView());
        if (height <= 0 || height >= shorter || view == null) return;
        scale = (float) height / shorter;
        // Android stretches it to the screen. Godot's own 3D scaling fails on its mobile renderer in 4.1.
        view.getHolder().setFixedSize(Math.round(Math.max(screen.x, screen.y) * scale), height);
    }

    /** How long a touch only points before it presses: a few frames, also at 30 fps. */
    private static final int POINT_MS = 80;

    private final Handler handler = new Handler(Looper.getMainLooper());
    /** Touches that wait for the first one to press, or null. */
    private List<MotionEvent> waiting;

    /**
     * Desktop games look at what's under the pointer in one frame and act on a click in the next, so a finger has to point before it presses.
     * Without this, the first tap only moves the pointer there. Touches are also brought to the size Godot draws in.
     */
    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        MotionEvent mine = scaled(event);
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN && waiting == null) {
            waiting = new ArrayList<>();
            MotionEvent pointing = MotionEvent.obtain(event.getDownTime(), event.getEventTime(), MotionEvent.ACTION_HOVER_MOVE, mine.getX(), mine.getY(), 0);
            pointing.setSource(InputDevice.SOURCE_MOUSE);
            super.dispatchGenericMotionEvent(pointing);
            pointing.recycle();
            handler.postDelayed(this::press, POINT_MS);
        }
        if (waiting == null) return super.dispatchTouchEvent(mine);
        waiting.add(MotionEvent.obtain(mine));
        return true;
    }

    private void press() {
        List<MotionEvent> events = waiting;
        waiting = null;
        for (int i = 0; i < events.size(); i++) {
            MotionEvent event = events.get(i);
            // A short tap keeps its press for a moment, so that a game that asks "is it down?" sees it.
            boolean up = event.getActionMasked() == MotionEvent.ACTION_UP;
            handler.postDelayed(() -> { super.dispatchTouchEvent(event); event.recycle(); }, up ? POINT_MS / 2 : 0);
        }
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return super.dispatchGenericMotionEvent(event.isFromSource(InputDevice.SOURCE_CLASS_POINTER) ? scaled(event) : event);
    }

    private MotionEvent scaled(MotionEvent event) {
        if (scale == 1) return event;
        MotionEvent copy = MotionEvent.obtain(event);
        Matrix matrix = new Matrix();
        matrix.setScale(scale, scale);
        copy.transform(matrix);
        return copy;
    }

    private static SurfaceView surface(View view) {
        if (view instanceof SurfaceView) return (SurfaceView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                SurfaceView found = surface(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    @Override
    public List<String> getCommandLine() {
        List<String> line = new ArrayList<>();
        File pack = pack();
        if (pack != null) {
            line.add("--main-pack");
            line.add(pack.getPath());
        }
        line.add("--use_immersive");
        String more = getIntent().getStringExtra("args");
        if (more != null) line.addAll(List.of(more.split(" ")));
        return line;
    }

    private File pack() {
        for (File folder : getExternalFilesDirs("game")) {
            File[] files = folder == null ? null : folder.listFiles((d, n) -> n.endsWith(".pck") || n.endsWith(".exe"));
            if (files != null && files.length > 0) return files[0];
        }
        return null;
    }
}
