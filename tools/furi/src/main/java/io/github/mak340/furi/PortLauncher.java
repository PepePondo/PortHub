package io.github.mak340.furi;

import android.app.PendingIntent;
import android.content.ClipData;
import android.net.Uri;
import android.util.Log;
import android.view.View.OnClickListener;
import android.view.WindowManager;
import java.io.*;
import java.security.MessageDigest;
import java.util.*;
import java.util.zip.*;

/** Adapter for the pinned 0.1.2 launcher. Keep all game files inside this app's own directory. */
public final class PortLauncher extends FuriLauncher {
    private static final String TAG = "FuriSetup";
    private static final Object LOCK = new Object();

    @Override void quietCheck() {} // Updates are supplied by PortHub.

    @Override void find() {
        busy = true;
        wait_("Preparing Furi…", "Checking your Steam files.");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        bg.execute(() -> {
            try {
                File game = new File(getFilesDir(), "steam-8943087");
                synchronized (LOCK) {
                    if (!new File(game, ".complete").isFile()) install(game);
                }
                PendingIntent receipt = getIntent().getParcelableExtra("importComplete");
                if (receipt != null) {
                    try { receipt.send(); } catch (PendingIntent.CanceledException ignored) {}
                }
                post(() -> found(game));
            } catch (Exception error) {
                Log.e(TAG, "Import failed", error);
                post(() -> show("Couldn’t prepare Furi", error.getMessage(), null,
                    null, null, null, null, null, null, false));
            }
        });
    }

    @Override void show(String t, String b, String d, String m, OnClickListener action,
            String s, OnClickListener other, String th, OnClickListener last, boolean wait) {
        if ("Furi is ready".equals(t)) {
            play();
        } else if (wait) {
            super.show(t,b,d,m,action,s,other,th,last,true);
        } else {
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            super.show(t,b,d,"Close",v -> finish(),null,null,null,null,false);
        }
    }

    private void install(File game) throws Exception {
        ClipData clip = getIntent().getClipData();
        Uri source = clip == null || clip.getItemCount() != 1 ? null : clip.getItemAt(0).getUri();
        if (source == null || !"content".equals(source.getScheme()))
            throw new IOException("Open Furi from PortHub to finish setup.");
        Map<String,String> files = new LinkedHashMap<>();
        try (BufferedReader index = new BufferedReader(new InputStreamReader(getAssets().open("porthub/index.txt"), "UTF-8"))) {
            for (String line; (line = index.readLine()) != null;)
                files.put(line.substring(65), line.substring(0,64));
        }
        if (files.size() != 590) throw new IOException("Invalid Furi file list.");
        if (!game.isDirectory() && !game.mkdirs()) throw new IOException("Cannot access game storage.");
        byte[] buffer = new byte[262144];
        if (getIntent().getBooleanExtra("sourceZip", false)) {
            try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(open(source), buffer.length))) {
                for (ZipEntry item; !files.isEmpty() && (item = zip.getNextEntry()) != null;) {
                    String name = item.getName().replace('\\','/');
                    int start = name.indexOf("Furi_Data/");
                    if (start < 0 || (start > 0 && name.charAt(start-1) != '/')) continue;
                    name = name.substring(start);
                    String hash = files.remove(name);
                    if (hash != null) copyOne(game, name, hash, zip, buffer, files.size());
                }
            }
            if (!files.isEmpty()) throw new IOException("Missing " + files.keySet().iterator().next());
        } else {
            int left = files.size();
            for (Map.Entry<String,String> item : files.entrySet()) {
                Uri.Builder uri = source.buildUpon();
                for (String part : item.getKey().split("/")) uri.appendPath(part);
                try (InputStream input = open(uri.build())) {
                    copyOne(game, item.getKey(), item.getValue(), input, buffer, --left);
                }
            }
        }
        if (!new File(game, ".complete").createNewFile()) throw new IOException("Cannot finish import.");
        Log.i(TAG,"Verified Windows build 8943087");
    }

    private InputStream open(Uri uri) throws IOException {
        InputStream input = getContentResolver().openInputStream(uri);
        if (input == null) throw new IOException("Game files unavailable.");
        return input;
    }

    private void copyOne(File game, String name, String hash, InputStream input, byte[] buf, int left) throws Exception {
        File dest = new File(game, name);
        if (!dest.getCanonicalPath().startsWith(game.getCanonicalPath() + File.separator))
            throw new IOException("Invalid game path.");
        if (!dest.getParentFile().isDirectory() && !dest.getParentFile().mkdirs())
            throw new IOException("Cannot create game folder.");
        File temp = new File(game, ".incoming");
        MessageDigest sha = MessageDigest.getInstance("SHA-256");
        try {
            try (OutputStream out = new FileOutputStream(temp)) {
                long size = 0;
                for (int n; (n = input.read(buf)) != -1;) {
                    if ((size += n) > 90_000_000) throw new IOException("Unexpected file size for " + name);
                    sha.update(buf,0,n);
                    out.write(buf,0,n);
                }
            }
            if (!hash.equals(String.format(Locale.ROOT, "%064x", new java.math.BigInteger(1, sha.digest()))))
                throw new IOException("Unexpected file for Steam build 8943087: " + name);
            if (!temp.renameTo(dest)) throw new IOException("Cannot store " + name);
        } finally {
            temp.delete();
        }
        if (left % 10 == 0) post(() -> wait_("Preparing Furi…", (590-left) + " of 590 files verified"));
    }
}
