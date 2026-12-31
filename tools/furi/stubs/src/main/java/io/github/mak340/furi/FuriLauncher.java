package io.github.mak340.furi;

import android.app.Activity;
import android.view.View.OnClickListener;
import java.io.File;
import java.util.concurrent.ExecutorService;

// Compile-only API from MAK340's MIT-licensed launcher, v0.1.2. Never included in the APK.
public abstract class FuriLauncher extends Activity {
    ExecutorService bg;
    boolean busy;
    abstract void quietCheck();
    abstract void find();
    void wait_(String title, String body) {}
    void post(Runnable r) {}
    void found(File game) {}
    void play() {}
    void show(String title, String body, String detail, String main, OnClickListener action,
              String second, OnClickListener other, String third, OnClickListener last, boolean wait) {}
}
