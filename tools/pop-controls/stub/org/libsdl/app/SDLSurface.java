package org.libsdl.app;

/** Only what the port's classes use, to compile against. The real one is in the author's APK. */
public class SDLSurface extends android.view.SurfaceView implements android.view.SurfaceHolder.Callback {
    public SDLSurface(android.content.Context context) { super(context); }

    @Override public void surfaceCreated(android.view.SurfaceHolder holder) { }

    @Override public void surfaceChanged(android.view.SurfaceHolder holder, int format, int width, int height) { }

    @Override public void surfaceDestroyed(android.view.SurfaceHolder holder) { }
}
