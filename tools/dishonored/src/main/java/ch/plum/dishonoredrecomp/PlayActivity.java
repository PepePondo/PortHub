package ch.plum.dishonoredrecomp;

import java.io.File;

/** Private activity. Only ImportActivity supplies the validated game directory. */
public final class PlayActivity extends MainActivity {
    @Override File gameDir() {
        return new File(getFilesDir(), getIntent().getStringExtra("game_dir"));
    }
}
