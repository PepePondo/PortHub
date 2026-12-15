package dev.porthub.unityrunner;

import android.Manifest;
import android.app.ActivityManager;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.database.Cursor;
import android.net.Uri;
import android.os.Binder;
import android.os.Build;
import android.os.Bundle;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.List;

/**
 * Tells PortHub how this game is doing (see PortBridge in the app for the protocol). It runs in a process of its own, so
 * asking never loads the game. It only answers the app named in porthub.properties ("host", "hostCert": the PortHub that
 * built this app) and never opens a file for the caller. All it keeps from
 * them are the numbers in SETTINGS.
 */
public final class BridgeProvider extends ContentProvider {
    private static final int PROTOCOL = 1;
    /** Numbers PortHub may set: the height the game renders at and its frame rate limit. 0, or out of range: the game decides. */
    static final String[] SETTINGS = { "height", "fps" };
    private static final int[] LOWEST = { 360, 20 }, HIGHEST = { 4320, 240 };

    @Override public boolean onCreate() { return true; }

    @Override public Bundle call(String method, String arg, Bundle extras) {
        checkCaller();
        Bundle out = new Bundle();
        if ("capabilities".equals(method)) {
            out.putInt("protocol", PROTOCOL);
            out.putStringArray("methods", new String[] { "status", "running", "configure" });
            // The ones this game was patched for.
            String known = property("settings");
            out.putStringArray("settings", known == null || known.isEmpty() ? new String[0] : known.split(","));
        } else if ("status".equals(method)) {
            Context c = getContext();
            out.putBoolean("running", running(c));
            out.putBoolean("storage", c.checkPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE,
                android.os.Process.myPid(), android.os.Process.myUid()) == PackageManager.PERMISSION_GRANTED);
            out.putBoolean("ran", new File(c.getFilesDir(), "porthub_ran").exists());
        } else if ("configure".equals(method)) {
            // All of them are replaced at once. They count from the game's next start.
            for (int i = 0; i < SETTINGS.length; i++) {
                int v = extras == null ? 0 : extras.getInt(SETTINGS[i], 0);
                write(getContext(), "porthub_" + SETTINGS[i], Integer.toString(v >= LOWEST[i] && v <= HIGHEST[i] ? v : 0));
                out.putInt(SETTINGS[i], setting(getContext(), SETTINGS[i]));
            }
        } else throw new IllegalArgumentException("Unknown method");
        return out;
    }

    /** Android checks that the package name belongs to the caller; the certificate rules out another app with that name. */
    private void checkCaller() {
        String host = property("host"), cert = property("hostCert");
        if (host == null || cert == null || !host.equals(getCallingPackage())) throw new SecurityException("Not this game's PortHub");
        long token = Binder.clearCallingIdentity();
        try {
            PackageManager pm = getContext().getPackageManager();
            Signature[] signers;
            if (Build.VERSION.SDK_INT >= 28) {
                PackageInfo info = pm.getPackageInfo(host, PackageManager.GET_SIGNING_CERTIFICATES);
                signers = info.signingInfo.getApkContentsSigners();
            } else signers = pm.getPackageInfo(host, PackageManager.GET_SIGNATURES).signatures;
            for (Signature s : signers) {
                StringBuilder hex = new StringBuilder();
                for (byte b : MessageDigest.getInstance("SHA-256").digest(s.toByteArray())) hex.append(String.format("%02x", b));
                if (cert.contentEquals(hex)) return;
            }
        } catch (Exception ignored) {
        } finally {
            Binder.restoreCallingIdentity(token);
        }
        throw new SecurityException("Not this game's PortHub");
    }

    /** Android lists an app's own processes to it. The game's has the app's plain name; this one ends in ":bridge". */
    private static boolean running(Context c) {
        List<ActivityManager.RunningAppProcessInfo> all =
            ((ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE)).getRunningAppProcesses();
        if (all != null) for (ActivityManager.RunningAppProcessInfo p : all) if (c.getPackageName().equals(p.processName)) return true;
        return false;
    }

    /** The game has been open for a while without crashing. */
    static void ran(Context c) { write(c, "porthub_ran", "1"); }

    /** A setting as last kept, or 0. */
    static int setting(Context c, String name) {
        try (BufferedReader r = new BufferedReader(new java.io.FileReader(new File(c.getFilesDir(), "porthub_" + name)))) {
            return Integer.parseInt(r.readLine().trim());
        } catch (Exception e) { return 0; }
    }

    private static void write(Context c, String name, String text) {
        try (FileOutputStream out = new FileOutputStream(new File(c.getFilesDir(), name))) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        } catch (java.io.IOException ignored) { }
    }

    private String property(String key) {
        try (BufferedReader r = new BufferedReader(new InputStreamReader(getContext().getAssets().open("porthub.properties"), StandardCharsets.UTF_8))) {
            for (String line; (line = r.readLine()) != null; )
                if (line.startsWith(key + "=")) return line.substring(key.length() + 1).trim();
        } catch (java.io.IOException ignored) { }
        return null;
    }

    @Override public Cursor query(Uri u, String[] p, String s, String[] a, String o) { throw new UnsupportedOperationException(); }
    @Override public String getType(Uri u) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri u, String s, String[] a) { throw new UnsupportedOperationException(); }
}
