package dev.porthub.bridge;

import java.io.File;
import java.io.InputStream;
import java.io.RandomAccessFile;

/**
 * Writes this run's log (the game's, the engine's, and a crash report if it crashes) to last-run.log next to the
 * saves folder (Internal storage/PortHub/<game>/last-run.log), so a crash can be looked into without a computer.
 * An app's logcat only shows the app's own lines (with what is still in the buffer from the run before, so a
 * crash shows up on the next start too). The log of the run before is kept as previous-run.log, so opening the game
 * again after a crash doesn't lose it. Neither grows past MOST: when it's reached, only the end is kept.
 */
public final class RunLog {
    private static final int MOST = 4 << 20, KEPT = 1 << 20;

    private RunLog() { }

    /** [saves]: the game's saves folder. Does nothing without one, and never stops the game. */
    public static void keep(String saves) {
        if (saves == null || saves.isEmpty()) return;
        final File log = new File(new File(saves).getParentFile(), "last-run.log");
        log.renameTo(new File(log.getParentFile(), "previous-run.log"));
        Thread t = new Thread(() -> {
            try {
                Process p = new ProcessBuilder("logcat", "-v", "time", "-b", "main", "-b", "system", "-b", "crash")
                    .redirectErrorStream(true).start();
                try (InputStream in = p.getInputStream(); RandomAccessFile out = new RandomAccessFile(log, "rw")) {
                    out.setLength(0);
                    byte[] buf = new byte[8192];
                    for (int n; (n = in.read(buf)) > 0; ) {
                        out.write(buf, 0, n);
                        if (out.length() < MOST) continue;
                        byte[] end = new byte[KEPT];
                        out.seek(out.length() - end.length);
                        out.readFully(end);
                        out.seek(0);
                        out.write(end);
                        out.setLength(end.length);
                    }
                }
            } catch (Exception ignored) { }
        }, "porthub-log");
        t.setDaemon(true);
        t.start();
    }
}
