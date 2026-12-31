package ch.plum.dishonoredrecomp;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.ClipData;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Copies the game into the app's storage on the first start, then opens it. Only the source PortHub built in is read. */
public final class ImportActivity extends Activity {
    private static final ExecutorService WORK = Executors.newSingleThreadExecutor();
    private TextView message;
    private ProgressBar bar;
    private volatile boolean stopped;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setBackgroundColor(Color.rgb(16, 20, 24));
        message = new TextView(this);
        message.setTextSize(19);
        message.setTextColor(Color.WHITE);
        message.setGravity(Gravity.CENTER);
        message.setText("Preparing Dishonored…");
        layout.addView(message, -1, -2);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setIndeterminate(true);
        layout.addView(bar, getResources().getDisplayMetrics().widthPixels * 2 / 3, -2);
        setContentView(layout);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        ClipData clip = getIntent().getClipData();
        Uri grant = clip != null && clip.getItemCount() == 1 ? clip.getItemAt(0).getUri() : null;
        WORK.execute(() -> {
            try {
                String folder = prepare(grant);
                PendingIntent receipt = getIntent().getParcelableExtra("importComplete");
                if (receipt != null) {
                    try { receipt.send(); } catch (PendingIntent.CanceledException ignored) {}
                }
                runOnUiThread(() -> {
                    if (stopped || isFinishing()) return;
                    // The driver the player chose in PortHub, built in under the name this engine looks for.
                    boolean turnip = new File(getApplicationInfo().nativeLibraryDir, "libvulkan_turnip.so").isFile();
                    startActivity(new Intent(this, PlayActivity.class)
                            // v0.1.13's single-core fallback for a rendering thread crash on Thor.
                            .putExtra("env", "TM_PARALLEL_JIT=0" + (turnip ? ";AC_VK_DRIVER=turnip" : ""))
                            .putExtra("game_dir", folder).putExtra("autostart", true));
                    finish();
                });
            } catch (Exception e) {
                android.util.Log.e("DishonoredImport", "Import failed", e);
                runOnUiThread(() -> {
                    if (stopped) return;
                    getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                    bar.setVisibility(android.view.View.GONE);
                    message.setText("Dishonored could not start\n" + e.getMessage()
                            + "\nReturn to PortHub and press Play to retry.");
                });
            }
        });
    }

    private String prepare(Uri grant) throws IOException {
        Uri source;
        String folder;
        long bytes;
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                getAssets().open("porthub/source.txt"), StandardCharsets.UTF_8))) {
            source = Uri.parse(reader.readLine());
            bytes = Long.parseLong(reader.readLine());
            folder = "PortHub_" + UUID.fromString(reader.readLine());
            prefix = reader.readLine();
            if (prefix == null) prefix = "";
            if (!prefix.isEmpty()) prefix += "/";
        }
        File root = new File(getFilesDir(), folder);
        File ready = new File(root, ".import-ok");
        if (ready.isFile()) {
            if (!GameImporter.installed(root)) throw new IOException("Reconnect the storage containing the game.");
            return folder;
        }
        // Another build's copy: this app can't use it any more.
        dropOthers(getFilesDir(), folder);
        for (File volume : getExternalFilesDirs(null)) if (volume != null) dropOthers(volume, folder);
        File dest = null;
        long free = -1;
        for (File volume : getExternalFilesDirs(null)) {
            if (volume == null) continue;
            File candidate = new File(volume, folder);
            // An import that was cut off goes on where it was.
            long available = volume.getUsableSpace() + (candidate.isDirectory() ? 1L << 50 : 0);
            if (available > free) { dest = candidate; free = available; }
        }
        if (!"content".equals(source.getScheme()) || !source.equals(grant))
            throw new IOException("Open Dishonored from PortHub to finish setup.");
        if (dest == null || bytes <= 0) throw new IOException("The game's storage isn't available.");
        free = dest.getParentFile().getUsableSpace() + size(dest);
        if (bytes > free - (250L << 20))
            throw new IOException(String.format(java.util.Locale.ROOT, "The game needs %.1f GB, and %.1f GB is free on internal storage or an SD card.", (bytes + (250L << 20)) / 1e9, free / 1e9));
        budget = getFilesDir().getUsableSpace() > (768L << 20) ? 256L << 20 : 0;
        expected = bytes;
        if (!copyFolder(source, root, dest)) extract(source, root, dest);
        if (copied != expected) throw new IOException("Files changed or missing. Set up again.");
        if (!GameImporter.installed(root) || !ready.createNewFile())
            throw new IOException("The original Windows installation is incomplete.");
        return folder;
    }

    private long expected, copied, budget, shown;
    private final byte[] buf = new byte[256 * 1024];

    private static void dropOthers(File parent, String keep) {
        File[] all = parent.listFiles();
        if (all != null) for (File f : all) if (f.getName().startsWith("PortHub_") && !f.getName().equals(keep)) drop(f);
    }

    // Only deletes the links in a folder, not what they lead to.
    private static void drop(File f) {
        if (!java.nio.file.Files.isSymbolicLink(f.toPath())) {
            File[] inside = f.listFiles();
            if (inside != null) for (File i : inside) drop(i);
        }
        f.delete();
    }

    private static long size(File f) {
        File[] inside = f.listFiles();
        if (inside == null) return f.length();
        long n = 0;
        for (File i : inside) n += size(i);
        return n;
    }

    /** Copies PortHub's download, file by file. False: the source is the player's ZIP. */
    private boolean copyFolder(Uri source, File root, File dest) throws IOException {
        boolean any = false;
        try (BufferedReader list = new BufferedReader(new InputStreamReader(getAssets().open("porthub/files.txt"), StandardCharsets.UTF_8))) {
            for (String line; (line = list.readLine()) != null;) {
                String[] f = line.split("\t", 3);
                if (f.length != 3) throw new IOException("Invalid file list. Set up again.");
                any = true;
                Uri.Builder at = source.buildUpon();
                for (String part : f[1].split("/")) at.appendPath(part);
                try (java.io.InputStream in = getContentResolver().openInputStream(at.build())) {
                    if (in == null) throw new IOException("PortHub's download is unavailable.");
                    store(relative(f[2]), Long.parseLong(f[0]), in, root, dest);
                }
            }
        }
        return any;
    }

    private void extract(Uri source, File root, File dest) throws IOException {
        try (java.io.InputStream raw = getContentResolver().openInputStream(source)) {
            if (raw == null) throw new IOException("The selected archive is unavailable.");
            try (java.util.zip.ZipInputStream zip = new java.util.zip.ZipInputStream(
                    new java.io.BufferedInputStream(raw, 1 << 20))) {
                java.util.zip.ZipEntry entry;
                while ((entry = zip.getNextEntry()) != null) {
                    if (stopped) throw new IOException("Import stopped.");
                    if (entry.isDirectory()) continue;
                    String path = relative(entry.getName());
                    if (path != null && GameImporter.wanted(path)) store(path, entry.getSize(), zip, root, dest);
                }
            }
        }
    }

    // Keep UE3 directory scans off emulated storage. Small files live in private storage.
    // The larger assets live in the app's external directory, linked from the same tree.
    private void store(String path, long size, java.io.InputStream in, File root, File dest) throws IOException {
        File file = new File(root, path);
        File payload = new File(dest, path);
        boolean local = size >= 0 && size <= Math.min(buf.length, budget);
        // This one is here from an import that was cut off. The link is only made once the file is whole.
        if (!local && size >= 0 && java.nio.file.Files.isSymbolicLink(file.toPath()) && payload.length() == size) {
            copied += size;
            return;
        }
        // Never follow an old link to write data.
        if (java.nio.file.Files.isSymbolicLink(file.toPath()) || file.isFile()) {
            if (!file.delete()) throw new IOException("Cannot restart import.");
        }
        ensureDir(file.getParentFile());
        File target = local ? file : payload;
        ensureDir(target.getParentFile());
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(target)) {
            int n;
            while ((n = in.read(buf)) != -1) {
                if (stopped) throw new IOException("Import stopped.");
                if (n > expected - copied) throw new IOException("The game's files changed. Set up again.");
                out.write(buf, 0, n);
                copied += n;
                long now = android.os.SystemClock.elapsedRealtime();
                if (now - shown >= 200) {
                    shown = now;
                    showProgress(path, (int) Math.min(999, copied * 1000.0 / expected));
                }
            }
        }
        if (local) budget -= size;
        else try {
            android.system.Os.symlink(payload.getAbsolutePath(), file.getAbsolutePath());
        } catch (android.system.ErrnoException e) {
            throw new IOException("Cannot link the imported game files.", e);
        }
    }

    private static void ensureDir(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot create game directory.");
    }

    // Match the same single wrapper folder accepted by PortHub, without accepting a
    // second game or any path escaping the selected installation.
    private String relative(String name) throws IOException {
        String path = name.replace('\\', '/');
        if (path.startsWith("/") || path.contains("//")) throw new IOException("Invalid archive path.");
        for (String part : path.split("/"))
            if (".".equals(part) || "..".equals(part)) throw new IOException("Invalid archive path.");
        if (prefix.isEmpty()) return path;
        return path.startsWith(prefix) ? path.substring(prefix.length()) : null;
    }

    private String prefix;

    private void showProgress(String file, int value) {
        runOnUiThread(() -> {
            if (stopped) return;
            bar.setIndeterminate(false);
            bar.setProgress(value);
            message.setText("Importing Dishonored  " + (value / 10) + "%\n" + file);
        });
    }

    @Override protected void onDestroy() {
        stopped = true;
        super.onDestroy();
    }
}
