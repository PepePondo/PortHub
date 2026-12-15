package dev.porthub.unityrunner;

import android.Manifest;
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
import java.nio.file.Files;
import java.security.MessageDigest;

/**
 * Tells PortHub how this game is doing (see PortBridge in the app for the protocol). It runs in a process of its own, so
 * asking never loads the game. It only answers the app named in porthub.properties ("host", "hostCert": the PortHub that
 * built this app) and has nothing that changes or opens a file for the caller.
 */
public final class BridgeProvider extends ContentProvider {
    private static final int PROTOCOL = 1;

    @Override public boolean onCreate() { return true; }

    @Override public Bundle call(String method, String arg, Bundle extras) {
        checkCaller();
        Bundle out = new Bundle();
        if ("capabilities".equals(method)) {
            out.putInt("protocol", PROTOCOL);
            out.putStringArray("methods", new String[] { "status" });
        } else if ("status".equals(method)) {
            Context c = getContext();
            out.putBoolean("running", running(c));
            out.putBoolean("storage", c.checkPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE,
                android.os.Process.myPid(), android.os.Process.myUid()) == PackageManager.PERMISSION_GRANTED);
            out.putBoolean("ran", new File(c.getFilesDir(), "porthub_ran").exists());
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

    /** The game's process wrote its id when it started; it's still the game if that process has this app's name. */
    private static boolean running(Context c) {
        try {
            String pid = new String(Files.readAllBytes(new File(c.getFilesDir(), "porthub_pid").toPath()), StandardCharsets.UTF_8).trim();
            String name = new String(Files.readAllBytes(new File("/proc/" + Integer.parseInt(pid) + "/cmdline").toPath()), StandardCharsets.UTF_8);
            int end = name.indexOf('\0');
            return (end < 0 ? name : name.substring(0, end)).equals(c.getPackageName());
        } catch (Exception e) { return false; }
    }

    /** The game started in this process. */
    static void started(Context c) { write(c, "porthub_pid", Integer.toString(android.os.Process.myPid())); }
    /** The game has been open for a while without crashing. */
    static void ran(Context c) { write(c, "porthub_ran", "1"); }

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
