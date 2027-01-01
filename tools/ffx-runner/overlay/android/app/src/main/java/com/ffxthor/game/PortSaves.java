package com.ffxthor.game;

import android.content.Context;
import android.net.Uri;
import android.os.Bundle;
import android.os.FileObserver;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;
import java.io.File;
import java.io.IOException;
import java.util.Arrays;
import java.util.Set;
import java.util.TreeSet;
import java.util.concurrent.Executors;

/** Only the launcher needs access to shared storage. Never write a working slot while playing. */
final class PortSaves {
    private static final String APP = "359870";
    private static PortSaves current;
    private final Context context;
    private final Uri source;
    private final File folder, checkpoints;
    private final java.util.concurrent.ExecutorService worker = Executors.newSingleThreadExecutor();
    private FileObserver observer;
    private boolean warned;

    private PortSaves(Context c, Uri source) {
        context = c.getApplicationContext();
        this.source = source;
        folder = new File(Games.folder(c), "User/Documents/Square Enix/FINAL FANTASY X&X-2 HD Remaster/FINAL FANTASY X");
        checkpoints = new File(c.getFilesDir(), "slot-checkpoints");
    }

    static synchronized void prepare(Context c, Uri source) throws IOException {
        if (current != null) return;
        Games.openSaves(c);
        PortSaves sync = new PortSaves(c, source);
        Bundle list = sync.call("slots", null);
        if (list.getBoolean("privateOnly")) {
            sync.warn("PortHub has no shared file access. Saves will stay in the game app.");
            return;
        }
        String[] names = list.getStringArray("names");
        if (names == null) throw new IOException("Cannot read PortHub saves");
        Set<String> all = new TreeSet<>(Arrays.asList(names));
        String[] here = sync.folder.list();
        if (here == null) throw new IOException("Cannot read local saves");
        all.addAll(Arrays.asList(here));
        for (String name : all) if (slot(name)) sync.transfer(name, true);
        current = sync;
    }

    static synchronized void watch() {
        if (current == null || current.observer != null) return;
        final PortSaves sync = current;
        sync.observer = new FileObserver(sync.folder, FileObserver.CLOSE_WRITE | FileObserver.MOVED_TO) {
            @Override public void onEvent(int event, String path) {
                if (slot(path)) sync.worker.execute(() -> sync.publish(path));
            }
        };
        sync.observer.startWatching();
    }

    static synchronized void flush() {
        if (current == null) return;
        final PortSaves sync = current;
        sync.worker.execute(() -> {
            String[] names = sync.folder.list();
            if (names != null) for (String name : names) if (slot(name)) sync.publish(name);
        });
    }

    private static boolean slot(String name) { return name != null && name.matches("ffx_[01][0-9]{2}"); }

    private Bundle call(String method, Bundle args) throws IOException {
        Bundle reply = context.getContentResolver().call(source, method, APP, args);
        if (reply == null || (reply.getBoolean("privateOnly") && !method.equals("slots")))
            throw new IOException("PortHub cannot access shared saves");
        return reply;
    }

    private void warn(String message) {
        if (warned) return;
        warned = true;
        new Handler(Looper.getMainLooper()).post(() -> Toast.makeText(context, message, Toast.LENGTH_LONG).show());
    }

    private void publish(String name) {
        try { transfer(name, false); }
        catch (Exception ex) {
            android.util.Log.w("PortSaves", "Private copy kept: " + ex.getClass().getSimpleName());
            warn("Save kept in the game app. Check PortHub storage and save conflicts before uninstalling.");
        }
    }

    private void transfer(String name, boolean starting) throws IOException {
        File local = new File(folder, name), mark = new File(checkpoints, name);
        byte[] here = SlotMerge.read(local), prior = SlotMerge.read(mark);
        if (!starting && (here == null || Arrays.equals(here, prior))) return;
        Bundle args = new Bundle();
        args.putString("name", name);
        byte[] there = call("readSlot", args).getByteArray("bytes");
        switch (SlotMerge.decide(here, there, prior)) {
            case CONFLICT:
                warn("Conflicting saves kept separately. Back up both copies before choosing a save in PortHub.");
                return;
            case PUBLISH:
                args.putByteArray("bytes", here);
                args.putByteArray("expected", there);
                call("writeSlot", args);
                break;
            case RESTORE:
                if (!starting) return;
                SlotMerge.replace(local, here, there);
                here = there;
                break;
            case SAME: break;
        }
        if (here != null && !Arrays.equals(here, prior)) SlotMerge.replace(mark, prior, here);
    }
}
