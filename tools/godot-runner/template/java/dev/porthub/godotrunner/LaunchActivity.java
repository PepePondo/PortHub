package dev.porthub.godotrunner;

import android.app.Activity;
import android.os.Bundle;

import dev.porthub.bridge.SteamAnswer;
import dev.porthub.bridge.StorageActivity;

public class LaunchActivity extends StorageActivity {
    @Override protected Class<? extends Activity> game() { return GameActivity.class; }

    /** A game that needs Steam closes right away without it, so this says what to do instead. */
    @Override protected void onCreate(Bundle state) {
        if (SteamAnswer.needed(this) == 0 || SteamAnswer.confirmed(this) != 0) {
            super.onCreate(state);
            return;
        }
        super.onCreate(state, SteamAnswer.refused(this)
            ? "Steam didn't confirm that your account has this game. Sign in to Steam in PortHub with the account that has it, then press Play there."
            : "This game only runs when Steam confirms that you have it. Go online, sign in to Steam in PortHub, then press Play there. After that it also runs offline, for 30 days.");
    }
}
