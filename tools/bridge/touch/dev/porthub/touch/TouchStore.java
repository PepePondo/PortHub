package dev.porthub.touch;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/** Where a game's app keeps its touch settings. The game and the bridge are separate processes, so a file is replaced whole. */
public final class TouchStore {
    private TouchStore() { }
    private static File file(Context c) { return new File(c.getFilesDir(), "porthub_touch.json"); }

    /** Null: nothing has been changed yet. */
    public static TouchSettings load(Context c) {
        File f = file(c);
        if (!f.isFile() || f.length() > TouchSettings.MOST_CHARS * 4L) return null;
        try (InputStream in = new FileInputStream(f)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            return TouchSettings.fromJson(new String(out.toByteArray(), StandardCharsets.UTF_8));
        } catch (IOException | IllegalArgumentException e) { return null; }
    }

    public static boolean save(Context c, TouchSettings s) {
        File part = new File(c.getFilesDir(), "porthub_touch." + android.os.Process.myPid() + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            out.write(s.toJson().getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) { part.delete(); return false; }
        return part.renameTo(file(c));
    }
}
