package com.ffxthor.game;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Map;

/** Change just the keys offered in PortHub. Keep the player's language, bindings and unknown options. */
final class GraphicsIni {
    static String merge(String original, Map<String, String> values) {
        StringBuilder out = new StringBuilder();
        Map<String,String> pending = new java.util.LinkedHashMap<>(values);
        String newline = original.contains("\r\n") ? "\r\n" : "\n";
        boolean finalNewline = original.endsWith("\n");
        String body = original.replaceFirst("\\r?\\n\\z", "");
        for (String line : body.split("\\r?\\n", -1)) {
            int at = line.indexOf('=');
            String key = at < 0 ? "" : line.substring(0, at).trim();
            if (values.containsKey(key)) {
                line = key + "=" + values.get(key);
                pending.remove(key);
            }
            out.append(line).append(newline);
        }
        pending.forEach((key,value) -> out.append(key).append('=').append(value).append(newline));
        if (!finalNewline) out.setLength(out.length() - newline.length());
        return out.toString();
    }

    static void write(File ini, String initial, Map<String,String> changes) throws IOException {
        Files.createDirectories(ini.getParentFile().toPath());
        if (ini.exists() && changes.isEmpty()) return;
        String before = ini.exists() ? StandardCharsets.UTF_8.newDecoder()
                .decode(java.nio.ByteBuffer.wrap(Files.readAllBytes(ini.toPath()))).toString() : initial;
        String next = merge(before, changes);
        if (ini.exists() && next.equals(before)) return;
        File tmp = File.createTempFile("settings-", ".part", ini.getParentFile());
        try {
            Files.write(tmp.toPath(), next.getBytes(StandardCharsets.UTF_8));
            Files.move(tmp.toPath(), ini.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally { tmp.delete(); }
    }
}
