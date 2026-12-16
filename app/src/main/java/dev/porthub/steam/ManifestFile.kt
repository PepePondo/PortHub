package dev.porthub.steam

import `in`.dragonbra.javasteam.types.DepotManifest
import java.io.ByteArrayOutputStream
import java.io.OutputStream

/**
 * Writes a depot's file list in one go. JavaSteam 1.8.0 writes it to an unbuffered FileOutputStream a few bytes at a
 * time, which on an SD card took over three minutes for Morrowind: longer than [SteamDownloads] waits for progress, so
 * the download always "stalled". The build points DepotManifest.saveToFile here (BufferedManifest in build.gradle.kts).
 */
object ManifestFile {
    @JvmStatic
    fun write(manifest: DepotManifest, out: OutputStream) = inOneGo(out, manifest::serialize)

    internal fun inOneGo(out: OutputStream, body: (OutputStream) -> Unit) {
        val all = ByteArrayOutputStream()
        body(all)
        out.write(all.toByteArray())
    }
}
