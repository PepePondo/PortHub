package com.ffxthor.game;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.app.PendingIntent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.TextView;
import java.io.File;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;

/** Only PortHub can start this screen. No account, tokens or offline permission are stored. */
public class StartActivity extends Activity {
    /** FFX: which of the bottom screen's pages outside battle show, in BattlePanel's order; the party always does. */
    static final String[] PAGES_X = { "page_party", "page_arena", "page_celestial", "page_primers", "page_map" };
    static final String STAY_X = "stay_x", FOLLOW_X2 = "follow_x2", CALM = "calm_bottom";
    static boolean calm(android.content.Context c) { return c.getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean(CALM, false); }
    static final String PREFS = "options", SKIP_TUTORIALS = "skip_tutorials", TURBO_SPEED = "turbo_speed",
            HIGH_RES = "high_res", HIGH_TEXTURES = "high_textures", HIGH_QUALITY = "high_quality",   /* smooth edges */
            SHADOWS = "full_shadows", SHADING = "ambient_shading",
            SHARED_AP = "shared_ap",             /* FFX: everyone in the party earns AP (a cheat) */
            MODS = "mods",                       /* both: files from data/mods (ffx_mods.c) */
            FPS60 = "fps60",                     /* FFX, test version only: draws each step twice (ffx_extra.c) */
            TOUCH_CHANGE = "touch_change",       /* FFX-2: change dresspheres from the garment grid page */
            FOLLOW_AIM = "follow_aim",           /* FFX: the bottom screen shows the enemy being targeted */
            HIDE_MAP = "hide_map",               /* FFX: no mini-map on the top screen */
            CHESTS = "map_chests",               /* FFX: treasure chests on the Map page */
            FIRST_PAGE = "first_page",           /* FFX: the bottom screen's page outside battle at the start, by PAGES_X */
            HIDE_HUD = "hide_hud",               /* FFX: no party and turn order on the top screen in battles */
            ENCOUNTERS = "encounters",           /* FFX: 0 normal, 1 no random battles, 2 ten times as many */
            BATTLE_LAYOUT = "battle_layout",     /* FFX's battle page: 0 Full, 1 Spotlight */
            REVEAL_ENEMIES = "reveal_enemies",   /* the battle panel: all enemy info, not only what Scan or Sensor shows */
            HIDE_FPS = "hide_fps",
            TURBO_NO_BATTLE = "turbo_no_battle";   /* Turbo stands aside in battles (it runs in them by default) */   /* the FPS readout over the game: hidden from the start */


    private TextView status;
    private boolean resumed, ready, launched;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        // Android may restore the grant owner after the game process quits. Return
        // to PortHub without accepting a restored entitlement or restarting the game.
        if (state != null) { finish(); return; }
        status = new TextView(this);
        status.setGravity(Gravity.CENTER);
        status.setTextSize(20);
        setContentView(status);
        // Manifest signature permission authenticates the sender. A PendingIntent
        // identifies its creator only, so never accept that alone.
        Intent in = getIntent();
        Object proof = in.getParcelableExtra("porthub_steam_app_yes");
        PendingIntent answer = proof instanceof PendingIntent ? (PendingIntent) proof : null;
        boolean denied = in.getBooleanExtra("porthub_steam_app_no", false);
        if (!LaunchCheck.allowed(in.getIntExtra("porthub_steam_app", 0),
                denied, BuildConfig.LAUNCHER, getCallingPackage(),
                answer == null ? null : answer.getCreatorPackage(),
                answer != null && getPackageManager().hasSigningCertificate(answer.getCreatorUid(),
                    LaunchCheck.digest(BuildConfig.LAUNCHER_CERT),
                    android.content.pm.PackageManager.CERT_INPUT_SHA256))) {
            status.setText(denied ? "Steam did not confirm ownership. Check your account in PortHub."
                    : "Open PortHub online and press Play to confirm ownership with Steam.");
            return;
        }
        if (BuildService.running) {
            status.setText("A build is already running. Return to PortHub when it finishes.");
            return;
        }
        android.content.ClipData clip = in.getClipData();
        Uri source = clip != null && clip.getItemCount() == 1 ? clip.getItemAt(0).getUri() : null;
        String root = "content://" + answer.getCreatorPackage() + ".game/359870/";
        if (source == null || !root.equals(source.toString()) || in.getBooleanExtra("sourceZip", false)) {
            status.setText("Use the Steam download in PortHub to start FINAL FANTASY X.");
            return;
        }
        status.setText("Checking FINAL FANTASY X...");
        startWork(BuildService.STEAM, source.toString(), this::checkFiles);
    }

    private void checkFiles() {
        Games.Game game = Games.FFX;
        new Thread(() -> {
            try (InputStream list = getAssets().open("releases.txt")) {
                GameFiles.Result result = new GameFiles(list).check(Games.folder(this), game.exe, game.data, game.magic);
                if (result.ok && result.note.isEmpty() && "Steam".equals(result.store)) {
                    try {
                        PortSaves.prepare(this, getIntent().getClipData().getItemAt(0).getUri());
                    } catch (Exception e) {
                        android.util.Log.w("PortSaves", "Could not check saves", e);
                        runOnUiThread(() -> status.setText("Could not check saves. Check file access and free space in PortHub, then try again."));
                        return;
                    }
                }
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    if (!result.ok || !result.note.isEmpty()) {
                        status.setText("Check the Steam files in PortHub. FINAL FANTASY X " + result.note);
                    } else if (!"Steam".equals(result.store)) {
                        status.setText("This build requires your original Steam copy of FINAL FANTASY X.");
                    } else if (game.built(this)) {
                        playWhenVisible();
                    } else {
                        startWork(BuildService.GAME, game.exe, this::playWhenVisible);
                    }
                });
            } catch (Exception e) {
                runOnUiThread(() -> status.setText("Could not read the game files. Check your storage in PortHub."));
            }
        }, "check-ffx").start();
    }

    private void startWork(String key, String value, Runnable next) {
        try {
            BuildService.start(this, key, value);
        } catch (RuntimeException e) {
            BuildService.running = false;
            status.setText("Android could not start setup. Return to PortHub and try again.");
            return;
        }
        status.post(new Runnable() {
            @Override public void run() {
                if (isDestroyed() || isFinishing()) return;
                if (BuildService.running) {
                    status.setText(BuildService.text + "\nOverall progress " + BuildService.thousandths / 10 + "%");
                    status.postDelayed(this, 500);
                } else if (!BuildService.problem.isEmpty()) {
                    status.setText(BuildService.problem);
                } else next.run();
            }
        });
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (launched) finish();
        else if (ready) playWhenVisible();
    }

    @Override protected void onPause() {
        resumed = false;
        super.onPause();
    }

    private void playWhenVisible() {
        ready = true;
        if (!resumed || launched || isFinishing()) return;
        if (!Games.FFX.built(this) || !BigFile.there(new File(Games.folder(this), Games.FFX.data))) {
            status.setText("The game or SD card is unavailable. Check your storage in PortHub.");
            return;
        }
        Games.openSaves(this);
        try { applyGraphics(); }
        catch (java.io.IOException e) {
            status.setText("Could not update graphics settings. Check free storage and start again from PortHub.");
            return;
        }
        launched = true;
        startActivity(new Intent(this, GameActivity.class).putExtra(GameActivity.EXTRA_EXE, Games.FFX.exe));
        // The prefix grant belongs to this activity. Keep it alive while the game reads the SD archive.
    }

    private void applyGraphics() throws java.io.IOException {
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        /* The games take the lines below only with VQ_CUSTOM. Any other Quality puts its own values in their place:
         * VQ_HIGH brings HDAO, 8x MSAA and SMAA 4, about four times the graphics work (docs/ffx-rust-review.md). */
        java.util.Map<String, String> want = new java.util.LinkedHashMap<>();
        boolean sharp = prefs.getBoolean(HIGH_TEXTURES, false);
        want.put("Resolution", prefs.getBoolean(HIGH_RES, false) ? "1920*1080" : "1280*720");
        want.put("Quality", "VQ_CUSTOM");
        want.put("Anisotropic", sharp ? "16" : "1");
        want.put("Shadow", prefs.getBoolean(SHADOWS, false) ? "1" : "0");
        want.put("TextureQuality", sharp ? "TQ_HIGH" : "TQ_LOW");
        want.put("MSAA", "0");
        want.put("ColorCorrection", "On");
        want.put("PostAA", prefs.getBoolean(HIGH_QUALITY, false) ? "PAA_FXAA" : "PAA_OFF");
        want.put("UnSharpMask", "Off");
        want.put("HDAO", prefs.getBoolean(SHADING, false) ? "Low" : "Off");
        File ini = new File(Games.folder(this), "User/Documents/Square Enix/FINAL FANTASY X&X-2 HD Remaster/GameSetting.ini");
        java.util.Map<String, String> changes = new java.util.LinkedHashMap<>();
        Intent in = getIntent();
        if (in.hasExtra("porthub_shadows"))
            changes.put("Shadow", in.getBooleanExtra("porthub_shadows", false) ? "1" : "0");
        if (in.hasExtra("porthub_fxaa"))
            changes.put("PostAA", in.getBooleanExtra("porthub_fxaa", false) ? "PAA_FXAA" : "PAA_OFF");
        if (!changes.isEmpty()) changes.put("Quality", "VQ_CUSTOM");
        StringBuilder initial = new StringBuilder("Language=").append(language()).append("\r\n");
        want.forEach((key, value) -> initial.append(key).append('=').append(value).append("\r\n"));
        GraphicsIni.write(ini, initial.toString(), changes);
    }

    /** The device's language as GameSetting.ini names it, or English. */
    private static String language() {
        switch (java.util.Locale.getDefault().getLanguage()) {
            case "ja": return "jp";
            case "fr": return "fr";
            case "de": return "de";
            case "it": return "it";
            case "es": return "es";
            case "ko": return "kr";
            case "zh": return "ch";
            default: return "en";
        }
    }

}
