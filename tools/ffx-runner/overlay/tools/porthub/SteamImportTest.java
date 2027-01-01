package com.ffxthor.game;

import java.io.*;
import java.nio.file.*;
import java.util.concurrent.atomic.AtomicInteger;

/** Optional host check against a read-only, player-owned Steam installation. */
public final class SteamImportTest {
    public static void main(String[] args) throws Exception {
        Path owned = Path.of(args[1]).toRealPath();
        Path archive = owned.resolve("data/FFX_Data.vbf");
        GameFiles files;
        try (InputStream list = Files.newInputStream(Path.of(args[0]))) {
            files = new GameFiles(list);
        }
        Path scratch = Files.createTempDirectory("ffx-import-").toRealPath();
        if (scratch.startsWith(owned)) throw new IOException("Use a separate temporary directory.");
        AtomicInteger reads = new AtomicInteger();
        try {
            BigFile.place = new BigFile.Place() {
                public boolean has(File f) { return f.toPath().equals(scratch.resolve("data/FFX_Data.vbf")); }
                public long length(File f) { return archive.toFile().length(); }
                public long modified(File f) { return archive.toFile().lastModified(); }
                public FileInputStream open(File f) throws IOException { return new FileInputStream(archive.toFile()); }
            };
            GameFiles.Source source = name -> {
                Path path = owned.resolve(name).toRealPath();
                if (!path.startsWith(owned) || name.endsWith(".vbf") || name.contains("FFX-2"))
                    throw new AssertionError("Unexpected source");
                reads.incrementAndGet();
                return Files.newInputStream(path);
            };
            files.importSteam(scratch.toFile(), source, () -> false, n -> {});
            int first = reads.get();
            files.importSteam(scratch.toFile(), source, () -> false, n -> {});
            if (first != 587 || first != reads.get()) throw new AssertionError("Unexpected copy count");
            GameFiles.Result result = files.check(scratch.toFile(), "FFX.exe", "data/FFX_Data.vbf", "magicFiles/FFX");
            if (!result.ok || !result.note.isEmpty() || !"Steam".equals(result.store))
                throw new AssertionError("Failed in-place check. " + result.note);
            System.out.println(first + " imports, 0 repeated copies, FFX archive checked in place");
        } finally {
            BigFile.place = null;
            try (var paths = Files.walk(scratch)) {
                for (Path path : paths.sorted(java.util.Comparator.reverseOrder()).toList()) Files.delete(path);
            }
        }
    }
}
