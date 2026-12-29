package com.raftrecomp;

import android.app.Activity;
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

/** Run the pinned engine's importer before its first autostart. Only the signed source is allowed. */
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
        message.setText("Preparing Raft…");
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
                if (!InstallerActivity.installed(this)) convert(grant);
                if (!InstallerActivity.installed(this)) throw new IOException("No completed conversion found.");
                runOnUiThread(() -> {
                    if (stopped || isFinishing()) return;
                    startActivity(new Intent().setClassName(this, "com.raftrecomp.RaftActivity"));
                    finish();
                });
            } catch (Exception e) {
                android.util.Log.e("RaftImport", "Setup failed", e);
                runOnUiThread(() -> {
                    if (stopped) return;
                    getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                    bar.setVisibility(android.view.View.GONE);
                    message.setText("Raft could not start\\n" + e.getMessage()
                            + "\\nReturn to PortHub and press Play to retry.");
                });
            }
        });
    }

    private void convert(Uri grant) throws IOException, InterruptedException {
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
        if (!"content".equals(source.getScheme()) || !source.equals(grant))
            throw new IOException("Launch from PortHub with your original archive.");
        File primary = getExternalFilesDir(null);
        if (primary == null) throw new IOException("Internal storage unavailable.");
        // The upstream converter writes its output and scratch files to primary storage.
        long reserve = 5L << 30;
        File dest = null;
        long best = -1;
        for (File volume : getExternalFilesDirs(null)) {
            if (volume == null) continue;
            File candidate = new File(volume, folder);
            removeTemp(candidate);
            long available = volume.getUsableSpace() - (volume.equals(primary) ? reserve : 0);
            if (available > best) { dest = candidate; best = available; }
        }
        if (primary.getUsableSpace() < reserve || dest == null || bytes <= 0 || bytes > best - (128L << 20))
            throw new IOException("Allow 5 GiB internally plus 7.3 GiB on internal storage or SD.");
        if (!dest.mkdir()) throw new IOException("Cannot create temporary storage.");
        try {
            extract(source, dest, bytes);
            if (stopped) throw new IOException("Import stopped.");
            showProgress("Converting Raft…", 0);
            ConvertService.failed = false;
            ConvertService.finished = false;
            ConvertService.start(this, dest.getAbsolutePath());
            long timeout = android.os.SystemClock.elapsedRealtime() + 30000;
            // Keep ownership of the staging tree until the service has stopped reading it.
            while (!ConvertService.finished && !ConvertService.failed) {
                if (!ConvertService.running && android.os.SystemClock.elapsedRealtime() > timeout)
                    throw new IOException("The converter did not start.");
                showProgress("Converting Raft  " + ConvertService.percent + "%", ConvertService.percent * 10);
                Thread.sleep(750);
            }
            if (ConvertService.failed) throw new IOException(ConvertService.status);
        } finally {
            if (!ConvertService.running || ConvertService.finished || ConvertService.failed) removeTemp(dest);
        }
    }

    private static void removeTemp(File path) throws IOException {
        if (!path.exists()) return;
        if (!java.nio.file.Files.isSymbolicLink(path.toPath()) && path.isDirectory()) {
            File[] files = path.listFiles();
            if (files == null) throw new IOException("Cannot read temporary files.");
            for (File child : files) removeTemp(child);
        }
        if (!path.delete()) throw new IOException("Cannot clear temporary files.");
    }

    private void extract(Uri source, File dest, long expected) throws IOException {
        byte[] buf = new byte[256 * 1024];
        long copied = 0, last = 0;
        // Avoid a multi-gigabyte backlog on slow removable storage.
        boolean removable = android.os.Environment.isExternalStorageRemovable(dest);
        long synced = 0;
        try (java.io.InputStream raw = getContentResolver().openInputStream(source)) {
            if (raw == null) throw new IOException("The selected archive is unavailable.");
            try (java.util.zip.ZipInputStream zip = new java.util.zip.ZipInputStream(
                    new java.io.BufferedInputStream(raw, 1 << 20))) {
                java.util.zip.ZipEntry entry;
                while ((entry = zip.getNextEntry()) != null) {
                    if (stopped) throw new IOException("Import stopped.");
                    if (entry.isDirectory()) continue;
                    String path = relative(entry.getName());
                    if (path == null || !(path.equals("Raft.exe") || path.startsWith("Raft_Data/"))) continue;
                    File target = new File(dest, path);
                    ensureDir(target.getParentFile());
                    if (!target.createNewFile()) throw new IOException("Duplicate archive entry.");
                    try (java.io.FileOutputStream out = new java.io.FileOutputStream(target)) {
                        int n;
                        while ((n = zip.read(buf)) != -1) {
                            if (stopped || n > expected - copied) throw new IOException("Import interrupted or archive changed.");
                            out.write(buf, 0, n);
                            copied += n;
                            if (removable && copied - synced >= (8L << 20)) {
                                long start = android.os.SystemClock.elapsedRealtime();
                                out.getFD().sync();
                                synced = copied;
                                long elapsed = android.os.SystemClock.elapsedRealtime() - start;
                                android.os.SystemClock.sleep(Math.min(1000, Math.max(100, elapsed / 4)));
                            }
                            long now = android.os.SystemClock.elapsedRealtime();
                            if (now - last >= 300) {
                                last = now;
                                int progress = (int) (copied * 1000.0 / expected);
                                showProgress("Preparing Raft  " + progress / 10 + "%", progress);
                            }
                        }
                        if (removable && copied > synced) {
                            out.getFD().sync();
                            synced = copied;
                        }
                    }
                }
            }
        }
        if (copied != expected) throw new IOException("Files changed or missing. Set up again.");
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
            message.setText(file);
        });
    }

    @Override protected void onDestroy() {
        stopped = true;
        super.onDestroy();
    }
}
