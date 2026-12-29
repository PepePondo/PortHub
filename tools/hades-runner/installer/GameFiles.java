package dev.porthub.hadesprobe;

import java.io.*;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.util.Arrays;

// Only the signed APK inventory supplies paths and expected SHA-256 values.
// The Steam download is read-only. Never replace the player's Users directory.
public final class GameFiles {
    public interface Source { InputStream open(String name) throws IOException; }
    public interface Progress { void update(int item, int count, long bytes, long total); }

    public static void importAll(File dir, InputStream inventory, Source source, Progress progress) throws Exception {
        try (DataInputStream in = new DataInputStream(new BufferedInputStream(inventory))) {
            int count = in.readInt();
            if (count < 1 || count > 100000) throw new IOException("Invalid file count");
            long total = in.readLong(), bytes = 0;
            if (total < 0) throw new IOException("Invalid download size");
            byte[] sha = new byte[32];
            byte[] buffer = new byte[1 << 20];
            for (int i = 0; i < count; i++) {
                String name = in.readUTF(), dest = in.readUTF();
                long length = in.readLong();
                in.readFully(sha);
                if (length < 0 || length > total - bytes || !(name.equals(dest) && dest.startsWith("Content/") ||
                    name.equals("x64Vk/" + dest) && (dest.equals("Hades.exe") ||
                    dest.equals("EngineWin64sv.dll") || dest.equals("bink2w64.dll"))))
                    throw new IOException("Unexpected game file");
                for (String part : dest.split("/", -1))
                    if (part.isEmpty() || part.equals(".") || part.equals("..") || part.contains("\\"))
                        throw new IOException("Invalid path");
                File target = new File(dir, dest);
                if (!target.getCanonicalFile().equals(target.getAbsoluteFile()))
                    throw new IOException("Unexpected file link");
                if (!target.isFile() || target.length() != length ||
                    !Arrays.equals(sha, digest(new FileInputStream(target), null, length, buffer))) {
                    byte[] original = original(dir, dest, target, length, sha);
                    Files.createDirectories(target.getParentFile().toPath());
                    File temp = File.createTempFile("stage", ".tmp", target.getParentFile());
                    try {
                        byte[] actual = digest(original != null ? new ByteArrayInputStream(original) : source.open(name), temp, length, buffer);
                        if (!Arrays.equals(sha, actual)) throw new IOException("Download changed. Run Set up again.");
                        Files.move(temp.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE,
                                StandardCopyOption.REPLACE_EXISTING);
                    } finally {
                        temp.delete();
                    }
                }
                bytes += length;
                progress.update(i + 1, count, bytes, total);
            }
            if (bytes != total) throw new IOException("Incorrect download size");
            if (in.read() != -1) throw new IOException("Unexpected data after inventory");
        }
    }

    /**
     * The file as it came from Steam, when the runner only changed it for the FPS setting or a wide screen. Those are a few small
     * files, and the download they came from may be gone. Null: it isn't one of them, or it can't be told.
     */
    static byte[] original(File dir, String dest, File target, long length, byte[] sha) throws Exception {
        if (length > 32 << 20) return null;
        File kept = new File(dir, ".porthub-widescreen/orig/" + dest);
        for (File file : new File[] {target, kept}) {
            if (!file.isFile() || file.length() > 64 << 20) continue;
            byte[] now = Files.readAllBytes(file.toPath());
            if (matches(now, length, sha)) return now;
            byte[] before = withoutFps(dest, now);
            if (before != null && matches(before, length, sha)) return before;
        }
        return null;
    }

    private static boolean matches(byte[] data, long length, byte[] sha) throws Exception {
        return data.length == length && Arrays.equals(sha, MessageDigest.getInstance("SHA-256").digest(data));
    }

    /** Takes back what probe.c adds to the game's files for the FPS setting. */
    static byte[] withoutFps(String dest, byte[] now) {
        java.nio.charset.Charset bytes = java.nio.charset.StandardCharsets.ISO_8859_1;
        String text = new String(now, bytes), before;
        if (dest.equals("Content/Game/GUI/ResolutionScreen.sjson")) {
            before = text.replaceFirst("    FPSButton =\\r?\\n    \\{\\r?\\n(?:      [^\\r\\n]*\\r?\\n){6}    \\}\\r?\\n\\r?\\n", "");
            int button = before.indexOf("ResolutionButton"), y = button < 0 ? -1 : before.indexOf("Y = 522", button);
            if (y >= 0 && y - button < 600) before = before.substring(0, y) + "Y = 460" + before.substring(y + 7);
        } else if (dest.startsWith("Content/Game/Text/")) {
            before = text.replaceFirst("    \\{\\r?\\n      Id = \"ResolutionScreen_FPS\"\\r?\\n(?:      [^\\r\\n]*\\r?\\n){2}    \\}\\r?\\n", "");
        } else return null;
        return before.equals(text) ? null : before.getBytes(bytes);
    }

    private static byte[] digest(InputStream input, File temp, long length, byte[] buf) throws Exception {
        try (InputStream in = input; OutputStream out = temp == null ? null : new FileOutputStream(temp)) {
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            int n;
            while ((n = in.read(buf)) != -1) {
                length -= n;
                if (length < 0) throw new IOException("File larger than expected");
                sha.update(buf, 0, n);
                if (out != null) out.write(buf, 0, n);
            }
            if (length != 0) throw new EOFException("Incomplete file");
            return sha.digest();
        }
    }
}
