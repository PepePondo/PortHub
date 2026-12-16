package org.libsdl.app;

/** Only what the port's classes use, to compile against. The real one is in the author's APK. */
public class SDLActivity extends android.app.Activity {
    protected static android.view.ViewGroup mLayout;

    protected String[] getLibraries() { return null; }

    protected SDLSurface createSDLSurface(android.content.Context context) { return null; }

    public static boolean showTextInput(int x, int y, int w, int h) { return false; }
}
