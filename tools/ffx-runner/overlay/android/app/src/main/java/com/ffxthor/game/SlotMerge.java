package com.ffxthor.game;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Arrays;

/** A private working slot, its last successful checkpoint and the copy shared with PortHub. */
final class SlotMerge {
    static final int SIZE = 26880;
    enum Action { SAME, PUBLISH, RESTORE, CONFLICT }
    static Action decide(byte[] local, byte[] shared, byte[] checkpoint) {
        if (Arrays.equals(local, shared)) return Action.SAME;
        if (local == null) return Action.RESTORE;
        if (shared == null) return Action.PUBLISH;
        if (Arrays.equals(local, checkpoint)) return Action.RESTORE;
        if (Arrays.equals(shared, checkpoint)) return Action.PUBLISH;
        return Action.CONFLICT;
    }

    static byte[] read(File f) throws IOException {
        // Android can name a private app folder through more than one absolute path.
        // Reject links below the app root without comparing that root to its alias.
        if (Files.isSymbolicLink(f.getParentFile().toPath()) || Files.isSymbolicLink(f.toPath()))
            throw new IOException("Unexpected slot link");
        if (Files.notExists(f.toPath())) return null;
        if (!f.isFile() || f.length() != SIZE) throw new IOException("Incomplete save");
        byte[] data = Files.readAllBytes(f.toPath());
        if (data.length != SIZE) throw new IOException("Save changed");
        return data;
    }

    static void replace(File file, byte[] expected, byte[] data) throws IOException {
        if (data == null || data.length != SIZE) throw new IOException("Incomplete save");
        Files.createDirectories(file.getParentFile().toPath());
        File temp = File.createTempFile("save-", ".part", file.getParentFile());
        try {
            Files.write(temp.toPath(), data);
            if (!Arrays.equals(read(file), expected)) throw new IOException("Save changed");
            Files.move(temp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } finally { temp.delete(); }
    }
}
