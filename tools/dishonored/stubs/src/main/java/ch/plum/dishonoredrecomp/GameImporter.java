package ch.plum.dishonoredrecomp;

// Compile-only signatures. The v0.1.13 release supplies the implementation.
final class GameImporter {
    static native boolean installed(java.io.File dir);
    static native boolean wanted(String path);
}
