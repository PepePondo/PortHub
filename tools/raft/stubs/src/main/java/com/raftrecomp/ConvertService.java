package com.raftrecomp;

// Signatures only. The pinned upstream APK provides the implementation.
public final class ConvertService extends android.app.Service {
    @Override public native android.os.IBinder onBind(android.content.Intent intent);
    public static volatile boolean running, finished, failed;
    public static volatile int percent;
    public static volatile String status;
    public static native void start(android.content.Context context, String folder);
}
