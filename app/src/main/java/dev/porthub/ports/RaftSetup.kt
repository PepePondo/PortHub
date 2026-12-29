package dev.porthub.ports

import android.content.ClipData
import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import androidx.core.net.toUri
import java.io.File
import java.util.zip.ZipInputStream
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext

class RaftFiles : FileProvider()

internal object RaftSetup {
    const val APP = 648800
    const val ID = "raft-recomp"
    const val PACKAGE = "dev.porthub.raft"
    private const val RUNTIME = "ed470301c9c3e6ff66d4c92f875eb21a219c2a3a455930646360adcebd388401"

    const val ASSEMBLY = "Raft_Data/Managed/Assembly-CSharp.dll"
    private const val HASH = "0a6f0527856a9ce538d8d4217358b467c58fdcfad95e0ebebf9588c48f24f72e"

    fun forBuild(recipe: Recipe, qa: Boolean) =
        if (qa && recipe.id == ID) recipe.copy(unavailable = null) else recipe

    fun checkVersion(input: java.io.InputStream) {
        // Bound the read even when a ZIP lies about its size.
        val bytes = ByteArray(3_211_776)
        val stream = java.io.DataInputStream(input)
        try {
            stream.readFully(bytes)
        } catch (_: java.io.EOFException) {
            throw IllegalArgumentException("Incomplete or incompatible Raft assembly. Use Steam build 22312909.")
        }
        require(stream.read() == -1 && PortBridge.sha256(bytes) == HASH) {
            "Raft Recomp v0.1.0 needs the Windows Steam build 22312909."
        }
    }

    private fun archive(ctx: Context) = File(ctx.filesDir, "raft/game.zip")

    private fun source(ctx: Context, zip: String?) = if (zip != null) {
        require(zip.none { it.isISOControl() })
        zip.toUri().also { require(it.scheme == "content" && !it.authority.isNullOrBlank()) }
    } else FileProvider.getUriForFile(ctx, ctx.packageName + ".raft", archive(ctx))

    fun grant(ctx: Context, launch: Intent, zip: String?) {
        launch.clipData = ClipData.newRawUri("Raft", source(ctx, zip))
        launch.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }

    internal fun checkArchive(missing: List<String>) {
        require(missing.isEmpty()) { "Select the complete Windows Steam installation. Missing " + missing.joinToString() }
    }

    internal fun validateRuntime(apk: File) {
        check(PortBridge.sha256(apk) == RUNTIME) { "Unexpected Raft release. Expected v0.1.0." }
    }

    suspend fun build(ctx: Context, recipe: Recipe, plan: DataPlacer.Plan?, bytes: Long, root: String, zip: String?,
                      builder: EmbedBuilder, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        require(recipe.id == ID && recipe.apk.packageName == PACKAGE && recipe.steamAppIds == listOf(APP))
        validateRuntime(builder.baseApk(recipe))
        if (zip == null) {
            requireNotNull(plan)
            val target = archive(ctx)
            target.parentFile!!.mkdirs()
            check(target.parentFile!!.usableSpace > plan.totalBytes + (200L shl 20)) { "Free space for the Raft ZIP first." }
            DataPlacer.writeZip(plan, target) { n ->
                ensureActive()
                progress(n.toFloat() / plan.totalBytes.coerceAtLeast(1), "Preparing Raft…")
            }
        }
        val work = File(ctx.cacheDir, "raft-build").apply { mkdirs() }
        val link = File(work, "source.txt")
        val replacements = mutableMapOf<String, File>()
        try {
            require(root.none { it.isISOControl() })
            link.writeText(source(ctx, zip).toString() + "\n" + bytes + "\n" + java.util.UUID.randomUUID() + "\n" + root)
            // Unity looks up its surface description with the installed application ID.
            val entries = mapOf(
                "AndroidManifest.xml" to "AndroidManifest.xml",
                "resources.arsc" to "resources.arsc",
                "classes.dex" to "classes2.dex",
            )
            ZipInputStream(ctx.assets.open("raft/template.apk")).use { apk ->
                while (true) {
                    val entry = apk.nextEntry ?: break
                    val dest = entries[entry.name] ?: continue
                    val file = File(work, dest)
                    replacements[dest] = file
                    file.outputStream().use { apk.copyTo(it) }
                }
            }
            check(replacements.size == entries.size) { "Incomplete Raft template." }
            builder.build(recipe, listOf(link to "source.txt"), extraFiles = replacements, progress = progress)
        } finally {
            link.delete()
            replacements.values.forEach { it.delete() }
        }
    }
}
