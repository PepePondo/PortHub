package dev.porthub.unityrunner;

import android.Manifest;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Bundle;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Window;
import android.widget.TextView;

import com.unity3d.player.UnityPlayer;

/**
 * PortHub's activity for a game run on Unity's Android player. It hosts Unity's UnityPlayer view and passes it the
 * activity's lifecycle and input. The game's asset bundles live in shared storage (Internal storage/PortHub/...),
 * so the player is only started once the storage read permission is granted.
 */
public class GameActivity extends Activity {
    private static final int REQUEST_STORAGE = 1;
    private UnityPlayer player;
    private boolean resumed;

    @Override protected void onCreate(Bundle state) {
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        super.onCreate(state);
        if (checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED) startPlayer();
        else requestPermissions(new String[] { Manifest.permission.READ_EXTERNAL_STORAGE }, REQUEST_STORAGE);
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code != REQUEST_STORAGE) return;
        if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED) {
            startPlayer();
            if (resumed) { player.resume(); player.windowFocusChanged(true); }
        } else {
            TextView t = new TextView(this);
            t.setPadding(48, 48, 48, 48);
            t.setTextSize(18);
            t.setText(getString(R.string.storage_needed));
            setContentView(t);
        }
    }

    private void startPlayer() {
        if (player != null) return;
        player = new UnityPlayer(this);
        setContentView(player);
        player.requestFocus();
    }

    @Override protected void onDestroy() { if (player != null) player.quit(); super.onDestroy(); }
    @Override protected void onPause() { super.onPause(); resumed = false; if (player != null) player.pause(); }
    @Override protected void onResume() { super.onResume(); resumed = true; if (player != null) player.resume(); }
    @Override protected void onStart() { super.onStart(); if (player != null) player.start(); }
    @Override protected void onStop() { super.onStop(); if (player != null) player.stop(); }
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

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getAction() == KeyEvent.ACTION_MULTIPLE) return inject(e);
        return super.dispatchKeyEvent(e);
    }
    @Override public boolean onKeyUp(int code, KeyEvent e) { return inject(e); }
    @Override public boolean onKeyDown(int code, KeyEvent e) { return inject(e); }
    @Override public boolean onTouchEvent(MotionEvent e) { return inject(e); }
    @Override public boolean onGenericMotionEvent(MotionEvent e) { return inject(e); }
}
