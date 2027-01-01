package com.ffxthor.game;

/** Authenticate both the activity caller and the creator of the one-app Steam answer. */
final class LaunchCheck {
    private LaunchCheck() {}

    static boolean allowed(int app, boolean denied, String launcher, String caller, String creator, boolean signed) {
        return app == 359870 && !denied && signed && launcher != null &&
                launcher.equals(caller) && launcher.equals(creator);
    }

    static byte[] digest(String hex) {
        if (!hex.matches("[0-9A-F]{64}")) throw new IllegalArgumentException("Invalid launcher certificate");
        byte[] out = new byte[32];
        for (int i = 0; i < out.length; i++)
            out[i] = (byte) Integer.parseInt(hex.substring(2 * i, 2 * i + 2), 16);
        return out;
    }
}
