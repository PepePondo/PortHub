package dev.porthub.bloodmoney;

import android.content.ClipData;
import android.content.Intent;
import android.net.Uri;
import android.util.Log;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import org.openbloodmoney.openbloodmoney.OpenBloodActivity;

/** SDL passes these arguments to Open Blood Money on every launch. */
public final class BloodMoneyActivity extends OpenBloodActivity {
    @Override protected String[] getArguments() {
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                getAssets().open("porthub/source.txt"), java.nio.charset.StandardCharsets.UTF_8))) {
            Uri source = Uri.parse(reader.readLine());
            if (!"content".equals(source.getScheme())) throw new IOException("Invalid game source");
            ClipData clip = getIntent().getClipData();
            if (clip != null && clip.getItemCount() == 1 && source.equals(clip.getItemAt(0).getUri())
                    && (getIntent().getFlags() & Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION) != 0) {
                try {
                    getContentResolver().takePersistableUriPermission(source, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                } catch (SecurityException ignored) {
                    Log.i("BloodMoney", "Using this launch's read grant");
                }
            }
            return new String[] { "--pc-install", source.toString(), "--play" };
        } catch (IOException e) {
            throw new IllegalStateException("Set up Blood Money in PortHub again", e);
        }
    }
}
