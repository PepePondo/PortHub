package com.ffxthor.game;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.HexFormat;
import java.util.concurrent.atomic.AtomicInteger;

public class ImportTest {
    private static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    public static void main(String[] args) throws Exception {
        try (var list = Files.newInputStream(Path.of(args[0]))) {
            check(new GameFiles(list).steamBytes() == 378807472L);
        }
        byte[] fixture = {1, 2, 3};
        String sha = HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(fixture));
        StringBuilder table = new StringBuilder("built\tr\nrelease\ts\tSteam\t1\tr\nexe\ts\tFFX.exe\t3\t" + sha + "\t0\n");
        for (String name : new String[]{"msvcr110.dll","msvcp110.dll","fmodex.dll","fmod_event.dll",
                "iggy_w32.dll","magicFiles/FFX/example","magicFiles/FFX-2/example","data/FFX_Data.vbf"})
            table.append("file\tr\t").append(name).append("\t3\t").append(sha).append("\t0\t\n");
        GameFiles input = new GameFiles(new ByteArrayInputStream(table.toString().getBytes()));
        Path dir = Files.createTempDirectory("test-import");
        AtomicInteger reads = new AtomicInteger();
        GameFiles.Source source = name -> {
            check(!name.contains("FFX-2") && !name.endsWith(".vbf"));
            reads.incrementAndGet();
            return new ByteArrayInputStream(fixture);
        };
        Path exe = dir.resolve("FFX.exe");
        Files.writeString(exe, "old");
        try {
            input.importSteam(dir.toFile(), n -> new ByteArrayInputStream(new byte[]{3,2,1}), () -> false, n -> {});
            throw new AssertionError("Bad digest accepted");
        } catch (IOException expected) {
            check(Files.readString(exe).equals("old"));
        }
        try {
            input.importSteam(dir.toFile(), source, () -> reads.get() > 0, n -> {});
            throw new AssertionError("Cancellation ignored");
        } catch (IOException expected) {
            check(Files.readString(exe).equals("old"));
        }
        reads.set(0);
        AtomicInteger progress = new AtomicInteger();
        input.importSteam(dir.toFile(), source, () -> false, progress::set);
        check(reads.get() == 7 && progress.get() == 1000);
        input.importSteam(dir.toFile(), source, () -> false, progress::set);
        check(reads.get() == 7);
        try (var paths = Files.walk(dir)) {
            var all = paths.sorted(java.util.Comparator.reverseOrder()).toList();
            check(all.stream().noneMatch(p -> p.toString().endsWith(".part")));
            for (Path file : all) Files.delete(file);
        }
        System.out.println("Size, subset, integrity, cancellation, retry, reuse and cleanup passed");
    }
}
