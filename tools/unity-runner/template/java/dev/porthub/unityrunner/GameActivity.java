package dev.porthub.unityrunner;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Window;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;

import com.unity3d.player.UnityPlayer;

/**
 * PortHub's activity for a game run on Unity's Android player. It hosts Unity's UnityPlayer view and passes it the
 * activity's lifecycle and input. The game's asset bundles and saves live in shared storage (Internal storage/PortHub/...),
 * so the player is only started once storage access is granted. Keeping saves there means they outlive this app: it
 * can be rebuilt, re-signed or reinstalled without losing them, and PortHub can put Steam Cloud saves there.
 * Works with Unity 2017's player and with 2019+ players, which dropped start()/stop() and take input through the
 * view's own key and motion handlers.
 */
public class GameActivity extends Activity {
    private static final int REQUEST_STORAGE = 1;
    private static final String[] STORAGE = { Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE };
    private UnityPlayer player;
    private boolean resumed;
    /** Unity 2019+ player: no start()/stop(), destroy() instead of quit(). */
    private boolean modern;

    @Override protected void onCreate(Bundle state) {
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        super.onCreate(state);
        if (granted()) startPlayer();
        else requestPermissions(STORAGE, REQUEST_STORAGE);
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code != REQUEST_STORAGE) return;
        if (granted()) {
            // Start over in a new process rather than starting the player in this one. Android changes how this
            // process sees shared storage after the grant, and Unity then finds bundles it had open "modified" and
            // stops reading them (Risk of Rain 2's first launch: hundreds of "Archive file was modified" errors,
            // missing models). A restart only happens on the first launch.
            startActivity(new Intent(getIntent()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
            android.os.Process.killProcess(android.os.Process.myPid());
        } else {
            TextView t = new TextView(this);
            t.setPadding(48, 48, 48, 48);
            t.setTextSize(18);
            t.setText(getString(R.string.storage_needed));
            setContentView(t);
        }
    }

    private boolean granted() {
        for (String p : STORAGE) if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) return false;
        return true;
    }

    private void startPlayer() {
        if (player != null) return;
        prepareSaves(property("saves"));
        // Unity's player reads its command-line options (e.g. -force-gles30) from the "unity" extra.
        String args = property("args");
        if (args != null && !args.isEmpty() && getIntent().getStringExtra("unity") == null) getIntent().putExtra("unity", args);
        // "env=NAME=value;NAME=value": set before the player loads Mono, which reads e.g. its GC settings at start.
        String env = property("env");
        if (env != null) for (String kv : env.split(";")) {
            int eq = kv.indexOf('=');
            if (eq > 0) try { android.system.Os.setenv(kv.substring(0, eq).trim(), kv.substring(eq + 1).trim(), true); } catch (Exception ignored) { }
        }
        try { UnityPlayer.class.getMethod("start"); } catch (NoSuchMethodException e) { modern = true; }
        player = new UnityPlayer(this);
        setContentView(player);
        player.requestFocus();
    }

    /** A value PortHub wrote into assets/porthub.properties ("saves=<path>", "args=<Unity options>"), or null. */
    private String property(String key) {
        try (InputStream in = getAssets().open("porthub.properties");
             BufferedReader r = new BufferedReader(new InputStreamReader(in, "UTF-8"))) {
            for (String line; (line = r.readLine()) != null; )
                if (line.startsWith(key + "=")) return line.substring(key.length() + 1).trim();
        } catch (Exception ignored) { }
        return null;
    }

    /**
     * Makes sure the saves folder exists, and moves saves made before saves went to shared storage (in this app's own
     * folder) there, unless it already has some.
     */
    private void prepareSaves(String saves) {
        if (saves == null || saves.isEmpty()) return;
        File dest = new File(saves);
        String[] existing = dest.list();
        boolean empty = existing == null || existing.length == 0;
        dest.mkdirs();
        File old = getExternalFilesDir(null);
        if (!empty || old == null) return;
        File[] files = old.listFiles();
        if (files == null) return;
        for (File f : files) copy(f, new File(dest, f.getName()));
    }

    private static void copy(File from, File to) {
        if (from.isDirectory()) {
            to.mkdirs();
            File[] kids = from.listFiles();
            if (kids != null) for (File k : kids) copy(k, new File(to, k.getName()));
            return;
        }
        try (InputStream in = new FileInputStream(from); OutputStream out = new FileOutputStream(to)) {
            byte[] buf = new byte[65536];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        } catch (Exception ignored) { }
    }

    @Override protected void onDestroy() {
        if (player != null) { if (modern) player.destroy(); else player.quit(); }
        super.onDestroy();
    }
    @Override protected void onPause() { super.onPause(); resumed = false; if (player != null) player.pause(); }
    @Override protected void onResume() { super.onResume(); resumed = true; if (player != null) player.resume(); }
    @Override protected void onStart() { super.onStart(); if (player != null && !modern) player.start(); }
    @Override protected void onStop() { super.onStop(); if (player != null && !modern) player.stop(); }
    @Override public void onLowMemory() { super.onLowMemory(); if (player != null) player.lowMemory(); }

    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (level == TRIM_MEMORY_RUNNING_CRITICAL && player != null) player.lowMemory();
    }

    @Override public void onConfigurationChanged(Configuration c) {
        super.onConfigurationChanged(c);
        if (player != null) player.configurationChanged(c);
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (player != null) player.windowFocusChanged(focus);
    }

    private boolean inject(InputEvent e) { return player != null && player.injectEvent(e); }

    /** "padFallback=off": drop the keys Android makes from gamepad buttons the player didn't take (Start → Enter). */
    private Boolean noPadFallback;

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if ((e.getFlags() & KeyEvent.FLAG_FALLBACK) != 0 && (e.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD) {
            if (noPadFallback == null) noPadFallback = "off".equals(property("padFallback"));
            if (noPadFallback) return true;
        }
        if (e.getAction() == KeyEvent.ACTION_MULTIPLE) return inject(e);
        return super.dispatchKeyEvent(e);
    }
    @Override public boolean onKeyUp(int code, KeyEvent e) { return modern ? player != null && player.onKeyUp(code, e) : inject(e); }
    @Override public boolean onKeyDown(int code, KeyEvent e) { return modern ? player != null && player.onKeyDown(code, e) : inject(e); }
    @Override public boolean onTouchEvent(MotionEvent e) { return modern ? player != null && player.onTouchEvent(e) : inject(e); }
    @Override public boolean onGenericMotionEvent(MotionEvent e) { return modern ? player != null && player.onGenericMotionEvent(e) : inject(e); }
}
