package com.ffxthor.game;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Map;
import static com.ffxthor.game.SlotMerge.Action.*;

/** Run on a JVM with -ea, using a temporary directory and no actual player files. */
public final class SlotCheck {
    public static void main(String[] args) throws IOException {
        if (!SlotCheck.class.desiredAssertionStatus()) throw new AssertionError("Run with -ea");
        byte[] first = new byte[SlotMerge.SIZE], second = first.clone(), third = first.clone();
        second[1] = 42;
        third[2] = 1;
        assert SlotMerge.decide(null, null, null) == SAME;
        assert SlotMerge.decide(first, null, null) == PUBLISH;
        assert SlotMerge.decide(null, first, null) == RESTORE;
        assert SlotMerge.decide(first, first.clone(), null) == SAME;
        assert SlotMerge.decide(first, second, first.clone()) == RESTORE;
        assert SlotMerge.decide(second, first, first.clone()) == PUBLISH;
        assert SlotMerge.decide(second, third, first) == CONFLICT;
        assert SlotMerge.decide(first, second, null) == CONFLICT;
        File dir = Files.createTempDirectory("porthub-ffx").toFile();
        File slot = new File(dir, "ffx_001"), ini = new File(dir, "GameSetting.ini");
        try {
            SlotMerge.replace(slot, null, first);
            SlotMerge.replace(slot, first, second);
            try { SlotMerge.replace(slot, first, third); throw new AssertionError(); }
            catch (IOException expected) { assert Arrays.equals(second, SlotMerge.read(slot)); }
            try { SlotMerge.replace(slot, second, new byte[17]); throw new AssertionError(); }
            catch (IOException expected) { assert Arrays.equals(second, SlotMerge.read(slot)); }
            Files.write(slot.toPath(), new byte[123]);
            try { SlotMerge.read(slot); throw new AssertionError(); }
            catch (IOException expected) { assert slot.length() == 123; }
            String initial = "Language=EN\r\nShadow=0\r\nKey_A=Z\r\nCustom=a=b\r\nPostAA=PAA_OFF\r\n";
            GraphicsIni.write(ini, initial, Map.of());
            GraphicsIni.write(ini, "ignored", Map.of("Shadow", "1", "PostAA", "PAA_FXAA"));
            String after = initial.replace("Shadow=0", "Shadow=1").replace("PAA_OFF", "PAA_FXAA");
            assert Files.readString(ini.toPath()).equals(after);
            GraphicsIni.write(ini, "ignored", Map.of());
            assert Files.readString(ini.toPath()).equals(after);
            String custom = "Key_A=Z\nShadow=1\n\nKey_B=X";
            Files.writeString(ini.toPath(), custom);
            GraphicsIni.write(ini, "", Map.of("Shadow", "0"));
            assert Files.readString(ini.toPath()).equals(custom.replace("Shadow=1", "Shadow=0"));
            byte[] unknown = {(byte) 0xFF, 0, 12};
            Files.write(ini.toPath(), unknown);
            GraphicsIni.write(ini, "", Map.of());
            try { GraphicsIni.write(ini, "", Map.of("Shadow", "0")); throw new AssertionError(); }
            catch (IOException expected) { assert Arrays.equals(unknown, Files.readAllBytes(ini.toPath())); }
            assert dir.list().length == 2;
            System.out.println("Slot decisions, stale writes, incomplete files and key preservation passed");
        } finally {
            Files.deleteIfExists(slot.toPath());
            Files.deleteIfExists(ini.toPath());
            Files.delete(dir.toPath());
        }
    }
}
