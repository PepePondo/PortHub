package com.ffxthor.game;

import java.io.File;
import java.io.FileInputStream;

/** Host checks. Supply releases.txt and an installed Steam folder for the optional file check. */
public final class LaunchCheckTest {
    public static void main(String[] args) throws Exception {
        int tested = 0;
        String[] names = {null, "", "dev.porthub", "dev.porthub.rp5qa", "other"};
        for (String host : new String[]{"dev.porthub", "dev.porthub.rp5qa"})
            for (int app : new int[]{0, 359870, 359871})
                for (boolean denied : new boolean[]{true, false})
                    for (String caller : names)
                        for (String creator : names)
                            for (boolean signed : new boolean[]{false, true}) {
                                boolean expected = signed && !denied && app == 359870 &&
                                        host.equals(creator) && host.equals(caller);
                                if (LaunchCheck.allowed(app, denied, host, caller, creator, signed) != expected)
                                    throw new AssertionError("Unexpected decision for " + caller);
                                tested++;
                            }
        String hex = "007F80FF".repeat(8);
        byte[] bytes = LaunchCheck.digest(hex);
        if (bytes.length != 32 || bytes[0] != 0 || bytes[1] != 127 || bytes[2] != -128 || bytes[31] != -1)
            throw new AssertionError("Wrong certificate bytes");
        System.out.println(tested + " launch policy cases passed");
        if (args.length == 0) return;
        if (args.length != 2) throw new IllegalArgumentException("Expected releases.txt and game folder");
        try (FileInputStream list = new FileInputStream(args[0])) {
            GameFiles.Result check = new GameFiles(list).check(new File(args[1]), "FFX.exe", "data/FFX_Data.vbf", "magicFiles/FFX");
            if (!check.ok || !check.note.isEmpty() || !"Steam".equals(check.store))
                throw new AssertionError("Steam files did not pass. " + check.note);
            System.out.println("Steam FFX files match the supported release checks");
        }
    }
}
