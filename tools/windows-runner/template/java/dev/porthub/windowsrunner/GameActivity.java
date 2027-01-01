package dev.porthub.windowsrunner;

import android.app.NativeActivity;
import android.os.Bundle;
import android.system.Os;
import android.view.AttachedSurfaceControl;
import android.view.Surface;
import android.view.SurfaceControl;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import dev.porthub.bridge.BridgeProvider;
import dev.porthub.bridge.Starts;
import dev.porthub.touch.TouchOverlay;

import java.io.File;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** The game: libporthub_windows.so's NativeActivity, full screen with the system bars hidden. */
public class GameActivity extends NativeActivity {
    /** Past the logos and the first loading, where a broken setup would have crashed. */
    private static final long STARTED_AFTER_MS = 20_000, RAN_AFTER_MS = 60_000;
    private final Runnable started = () -> Starts.ok(this), ran = () -> Starts.ran(this);
    private TouchOverlay touch;
    private SurfaceControl layer;
    private Surface surface;

    // input.c
    private static native void nativePad(int buttons, float lx, float ly, float rx, float ry, float l2, float r2);
    private static native void nativeTouch(float x, float y, boolean down);
    private static native void nativeSuspend(boolean on);

    /** activity.c draws on this: a layer that outlives Android's window and moves to each new one (as in the Hades runner). */
    public Surface renderSurface(int width, int height) {
        AttachedSurfaceControl root = getWindow().getDecorView().getRootSurfaceControl();
        if (root == null) return null;
        if (layer == null) {
            layer = new SurfaceControl.Builder().setName("Windows game").setBufferSize(width, height).build();
            surface = new Surface(layer);
        }
        try (SurfaceControl.Transaction tx = root.buildReparentTransaction(layer)) {
            if (tx == null) return null;
            tx.setLayer(layer, 1).setVisibility(layer, true).apply();
        }
        windowWidth = width;
        windowHeight = height;
        if (gdiLayer != null && !attachGdi(root))
            android.util.Log.e("PortHub", "Could not reattach GDI layer");
        return surface;
    }

    // UI thread only. This surface is a sibling of the Vulkan layer.
    // No View, input channel or focus change is needed for CPU frames.
    private SurfaceControl gdiLayer;
    private Surface gdiSurface;
    private int gdiWidth, gdiHeight, windowWidth, windowHeight;

    private boolean attachGdi(AttachedSurfaceControl root) {
        try (SurfaceControl.Transaction tx = root.buildReparentTransaction(gdiLayer)) {
            if (tx == null) return false;
            tx.setGeometry(gdiLayer, new android.graphics.Rect(0, 0, gdiWidth, gdiHeight),
                    new android.graphics.Rect(0, 0, windowWidth, windowHeight), 0);
            tx.setLayer(gdiLayer, 2).setVisibility(gdiLayer, true).apply();
            return true;
        }
    }

    private void dropGdi() {
        if (gdiSurface != null) gdiSurface.release();
        gdiSurface = null;
        if (gdiLayer != null) {
            try (SurfaceControl.Transaction tx = new SurfaceControl.Transaction()) {
                tx.setVisibility(gdiLayer, false).reparent(gdiLayer, null).apply();
            } finally {
                gdiLayer.release();
                gdiLayer = null;
            }
        }
    }

    // Called on first use, resize and retirement only. Native drawing
    // holds its own reference and never waits for the UI on each frame.
    public Surface guestGdiSurface(int width, int height) {
        java.util.concurrent.FutureTask<Surface> task = new java.util.concurrent.FutureTask<>(() -> {
            dropGdi();
            if (width <= 0 || height <= 0 || isFinishing() || isDestroyed()) return null;
            AttachedSurfaceControl root = getWindow().getDecorView().getRootSurfaceControl();
            if (root == null) return null;
            gdiWidth = width;
            gdiHeight = height;
            gdiLayer = new SurfaceControl.Builder().setName("Windows GDI")
                    .setBufferSize(width, height).setFormat(android.graphics.PixelFormat.RGBA_8888).build();
            try {
                gdiSurface = new Surface(gdiLayer);
                if (attachGdi(root)) return gdiSurface;
            } catch (RuntimeException e) {
                dropGdi();
                throw e;
            }
            dropGdi();
            return null;
        });
        runOnUiThread(task);
        try {
            return task.get(3, java.util.concurrent.TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } catch (java.util.concurrent.ExecutionException | java.util.concurrent.TimeoutException e) {
            android.util.Log.e("PortHub", "GDI surface transaction failed", e);
        }
        task.cancel(false);
        runOnUiThread(this::dropGdi);
        return null;
    }

    // PE32 GDI measures and rasterizes with the same Paint. The first five
    // integers describe the run. Optional ARGB pixels follow in row order.
    public int[] guestText(String text, int height, int flags, int mode) {
        boolean draw = mode == 1;
        android.graphics.Paint paint = new android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG);
        String family = (flags & 16) != 0 ? "monospace" : (flags & 32) != 0 ? "serif" : "sans-serif";
        paint.setTypeface(android.graphics.Typeface.create(family, flags & 3));
        paint.setUnderlineText((flags & 4) != 0);
        paint.setStrikeThruText((flags & 8) != 0);
        paint.setColor(0xffffffff);
        paint.setTextSize(Math.abs(height));
        if (height > 0) {
            float span = paint.descent() - paint.ascent();
            if (span > 0) paint.setTextSize(height * height / span);
        }
        android.graphics.Paint.FontMetricsInt fm = paint.getFontMetricsInt();
        int ascent = Math.max(0, -fm.ascent);
        int rows = Math.max(1, ascent + fm.descent);
        int width = (int)Math.ceil(paint.measureText(text));
        if (width < 0 || rows > 2048 || (draw && (width > 16384 || width * rows > 4194304)))
            return null;
        int[] result = new int[5 + (draw ? width * rows : mode == 2 ? text.length() : 0)];
        result[0] = width;
        result[1] = rows;
        result[2] = ascent;
        result[3] = Math.max(1, Math.round(paint.measureText("abcdefghijklmnopqrstuvwxyz") / 26));
        result[4] = Math.max(result[3], (int)Math.ceil(paint.measureText("W")));
        if (mode == 2 && !text.isEmpty()) {
            float[] advances = new float[text.length()];
            paint.getTextWidths(text, advances);
            float pos = 0;
            int previous = 0;
            for (int i = 0; i < advances.length; ++i) {
                pos += advances[i];
                int next = i + 1 == advances.length ? width : Math.round(pos);
                result[5+i] = next - previous;
                previous = next;
            }
        }
        if (draw && width > 0) {
            android.graphics.Bitmap bitmap = android.graphics.Bitmap.createBitmap(
                    width, rows, android.graphics.Bitmap.Config.ARGB_8888);
            try {
                new android.graphics.Canvas(bitmap).drawText(text, 0, ascent, paint);
                bitmap.getPixels(result, 5, width, 0, 0, width, rows);
            } finally {
                bitmap.recycle();
            }
        }
        return result;
    }

    // UI-thread-only ownership map, including dialogs from guest workers.
    private java.util.Map<android.app.AlertDialog,Integer> guestDialogs;

    public void guestOwnedPopups(int owner, boolean visible) {
        runOnUiThread(() -> {
            if (guestDialogs == null || isFinishing() || isDestroyed()) return;
            for (java.util.Map.Entry<android.app.AlertDialog,Integer> e : guestDialogs.entrySet()) {
                if (e.getValue() != owner) continue;
                if (visible) e.getKey().show();
                else e.getKey().hide();
            }
        });
    }

    // A PE32 dialog belongs to the game. Button IDs are returned to its
    // worker, which alone calls the guest window procedure.
    public int guestModal(String title, String body, String[] labels, int[] ids,
                          String[] rows, int selected, int focus, int listId, int owner) {
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) return 0;
        int[] answer = {0}, choice = {selected};
        java.util.concurrent.CountDownLatch done = new java.util.concurrent.CountDownLatch(1);
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) { done.countDown(); return; }
            try {
                android.app.AlertDialog.Builder builder = new android.app.AlertDialog.Builder(this)
                        .setTitle(title.isEmpty() ? "Game dialog" : "Game dialog · " + title)
                        .setOnDismissListener(d -> {
                            if (guestDialogs != null) guestDialogs.remove(d);
                            done.countDown();
                        })
                        .setOnCancelListener(d -> answer[0] = 2);
                android.widget.ListView list = null;
                if (listId >= 0) {
                    android.widget.LinearLayout content = new android.widget.LinearLayout(this);
                    content.setOrientation(android.widget.LinearLayout.VERTICAL);
                    if (!body.isEmpty()) {
                        android.widget.TextView label = new android.widget.TextView(this);
                        label.setText(body);
                        int pad = Math.round(16 * getResources().getDisplayMetrics().density);
                        label.setPadding(pad, pad / 2, pad, pad / 2);
                        content.addView(label);
                    }
                    list = new android.widget.ListView(this);
                    list.setChoiceMode(android.widget.ListView.CHOICE_MODE_SINGLE);
                    list.setAdapter(new android.widget.ArrayAdapter<>(this,
                            android.R.layout.simple_list_item_single_choice, rows));
                    list.setOnItemClickListener((parent, item, position, id) -> choice[0] = position);
                    if (selected >= 0 && selected < rows.length) {
                        list.setItemChecked(selected, true);
                        list.setSelection(selected);
                    }
                    content.addView(list);
                    builder.setView(content);
                } else builder.setMessage(body);
                for (int i = 0; i < labels.length; i++) {
                    int id = ids[i] & 65535;
                    android.content.DialogInterface.OnClickListener click = (d, which) -> answer[0] = id;
                    if (i == 0) builder.setPositiveButton(labels[i], click);
                    if (i == 1) builder.setNegativeButton(labels[i], click);
                    if (i == 2) builder.setNeutralButton(labels[i], click);
                }
                android.app.AlertDialog dialog = builder.show();
                if (guestDialogs == null) guestDialogs = new java.util.HashMap<>();
                guestDialogs.put(dialog, owner);
                for (int i = 0; i < labels.length; i++) {
                    android.widget.Button button = dialog.getButton(-1-i);
                    button.setEnabled((ids[i] & 65536) == 0);
                    if ((ids[i] & 65535) == focus) button.requestFocus();
                }
                if (list != null && focus == listId) list.requestFocus();
            } catch (RuntimeException e) {
                android.util.Log.e("PortHub", "Could not show game dialog", e);
                done.countDown();
            }
        });
        try {
            done.await();
            return answer[0] | ((choice[0]+1) << 16);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return 0;
        }
    }

    // Called synchronously by a PE32 guest worker. Only Android's UI thread
    // owns the dialog. Never infer a button press when no window is available.
    public int guestMessage(String title, String text, int flags) {
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) return 0;
        int[] ids;
        switch (flags & 15) {
            case 0: ids = new int[]{1}; break;
            case 1: ids = new int[]{1, 2}; break;
            case 2: ids = new int[]{3, 4, 5}; break;
            case 3: ids = new int[]{6, 7, 2}; break;
            case 4: ids = new int[]{6, 7}; break;
            case 5: ids = new int[]{4, 2}; break;
            case 6: ids = new int[]{2, 10, 11}; break;
            default: return 0;
        }
        String[] labels = {"", "OK", "Cancel", "Abort", "Retry", "Ignore", "Yes", "No",
                "", "", "Try again", "Continue"};
        java.util.concurrent.CountDownLatch done = new java.util.concurrent.CountDownLatch(1);
        int[] answer = {0};
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) {
                done.countDown();
                return;
            }
            android.app.AlertDialog.Builder builder = new android.app.AlertDialog.Builder(this)
                    .setTitle(title.isEmpty() ? "Game message" : "Game message · " + title)
                    .setMessage(text).setCancelable(false)
                    .setOnDismissListener(d -> done.countDown())
                    .setPositiveButton(labels[ids[0]], (d, w) -> answer[0] = ids[0]);
            if (ids.length > 1)
                builder.setNegativeButton(labels[ids[1]], (d, w) -> answer[0] = ids[1]);
            if (ids.length > 2)
                builder.setNeutralButton(labels[ids[2]], (d, w) -> answer[0] = ids[2]);
            try {
                android.app.AlertDialog dialog = builder.show();
                int index = (flags >> 8) & 3;
                if (index < ids.length) dialog.getButton(-1 - index).requestFocus();
            } catch (WindowManager.BadTokenException e) {
                done.countDown();
            }
        });
        try {
            done.await();
            return answer[0];
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return 0;
        }
    }

    @Override protected void onCreate(Bundle state) {
        Starts start = Starts.begin(this);
        try {
            prepare();
            if (start.driverDir != null) {
                Os.setenv("PORTHUB_DRIVER_DIR", start.driverDir + "/", true);
                Os.setenv("PORTHUB_DRIVER_LIB", start.driverLibrary, true);
                Os.setenv("PORTHUB_DRIVER_HOOKS", getApplicationInfo().nativeLibraryDir, true);
                Os.setenv("PORTHUB_DRIVER_USED", Starts.usedFile(this), true);
                Os.setenv("PORTHUB_DRIVER_STATUS", Starts.statusFile(this), true);
            }
        } catch (java.io.IOException | android.system.ErrnoException e) {
            throw new IllegalStateException("Can't prepare the Windows runner", e);
        }
        System.loadLibrary("porthub_windows");
        super.onCreate(state);
        // The game looks for a controller once, at the start: the touch controls count as one.
        nativePad(0, 0, 0, 0, 0, 0, 0);
        touch = new TouchOverlay(this, BridgeProvider.property(this, "host"), new TouchOverlay.Backend() {
            @Override public void pad(int b, float[] a) { nativePad(b, a[0], a[1], a[2], a[3], a[4], a[5]); }
            @Override public void touch(float x, float y, boolean down) { nativeTouch(x, y, down); }
            @Override public boolean handlesMouse() { return true; }
            @Override public void suspend(boolean on) { nativeSuspend(on); }
            @Override public void exit() { Starts.ok(GameActivity.this); finishAndRemoveTask(); }
        });
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        hideBars();
    }

    /** What the library reads from its environment, and the files it needs outside the app. */
    private void prepare() throws java.io.IOException, android.system.ErrnoException {
        File dir = new File(getFilesDir(), "windows");
        for (String name : new String[] { "dxgi.dll", "d3d11.dll", "stub-x64" }) extract(name, new File(dir, name));
        // Only the pinned diagnostic template has the D3D9 asset.
        String[] bundled = getAssets().list("windows");
        if (bundled != null && java.util.Arrays.asList(bundled).contains("d3d9.dll")) {
            extract("d3d9.dll", new File(dir, "d3d9.dll"));
            Os.setenv("KD_DXVK9_BUNDLED", "1", true);
        } else {
            Os.unsetenv("KD_DXVK9_BUNDLED");
        }
        File stub = new File(dir, "stub-x64");
        if (!stub.setExecutable(true, true)) throw new java.io.IOException("stub-x64");
        File log = new File(BridgeProvider.property(this, "log"));
        log.getParentFile().mkdirs();
        // The run before stays readable, so opening the game again after a crash doesn't lose what it said.
        if (log.length() > 0) log.renameTo(new File(log.getParentFile(), log.getName().replaceFirst("\\.log$", "") + ".prev.log"));
        Os.setenv("KD_STUB", stub.getPath(), true);
        Os.setenv("KD_DXVK_DIR", dir.getPath(), true);
        Os.setenv("KD_LOG_FILE", log.getPath(), true);
        Os.setenv("KD_GAME_DIR", BridgeProvider.property(this, "root"), true);
        Os.setenv("KD_HOME", BridgeProvider.property(this, "home"), true);
        Os.setenv("KD_EXE", BridgeProvider.property(this, "exe"), true);
        Os.setenv("KD_GAMEPAD_PRESENT", "1", true);
        // Its log files would land among the game's.
        Os.setenv("DXVK_LOG_PATH", "none", true);
    }

    private void extract(String name, File to) throws java.io.IOException {
        to.getParentFile().mkdirs();
        try (InputStream in = getAssets().open("windows/" + name)) {
            Files.copy(in, to.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }

    @Override protected void onResume() {
        super.onResume();
        touch.resume();
        getWindow().getDecorView().postDelayed(started, STARTED_AFTER_MS);
        getWindow().getDecorView().postDelayed(ran, RAN_AFTER_MS);
    }

    @Override protected void onPause() {
        touch.pause();
        getWindow().getDecorView().removeCallbacks(started);
        getWindow().getDecorView().removeCallbacks(ran);
        Starts.ok(this);
        super.onPause();
    }

    @Override protected void onDestroy() {
        dropGdi();
        touch.destroy();
        super.onDestroy();
        // The game's own thread can't be taken down with the activity.
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) { hideBars(); touch.show(); }
    }

    private void hideBars() {
        getWindow().setDecorFitsSystemWindows(false);
        WindowInsetsController bars = getWindow().getInsetsController();
        if (bars == null) return;
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        bars.hide(WindowInsets.Type.systemBars());
    }
}
