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

class BloodMoneyFiles : FileProvider()

internal object BloodMoneySetup {
    const val APP = 6860
    const val ID = "hitman-blood-money-open"
    const val PACKAGE = "dev.porthub.bloodmoney"
    private const val RUNTIME = "1f83ef5014ccac605d2d24bfb12d1a86e28c94875dc8bc4c44a513b5e95f2a6c"

    private fun archive(ctx: Context) = File(ctx.filesDir, "bloodmoney/game.zip")

    private fun source(ctx: Context, zip: String?) = if (zip != null) {
        require(zip.none { it.isISOControl() })
        zip.toUri().also { require(it.scheme == "content" && !it.authority.isNullOrBlank()) }
    } else FileProvider.getUriForFile(ctx, ctx.packageName + ".bloodmoney", archive(ctx))

    fun grant(ctx: Context, launch: Intent, zip: String?) {
        launch.clipData = ClipData.newRawUri("Blood Money", source(ctx, zip))
        launch.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
    }

    internal fun checkArchive(root: String, missing: List<String>) {
        require(missing.isEmpty()) { "Select the complete Windows game archive." }
        require(root.isEmpty() || (root != "." && root != ".." && '/' !in root && '\\' !in root)) {
            "Put the game at the root of the ZIP or in one top-level folder."
        }
    }

    internal fun validateRuntime(apk: File) {
        check(PortBridge.sha256(apk) == RUNTIME) { "Unexpected Open Blood Money release. Expected v0.1.25." }
    }

    suspend fun build(ctx: Context, recipe: Recipe, plan: DataPlacer.Plan?, zip: String?,
                      builder: EmbedBuilder, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        require(recipe.id == ID && recipe.apk.packageName == PACKAGE && recipe.steamAppIds == listOf(APP))
        validateRuntime(builder.baseApk(recipe))
        if (zip == null) {
            requireNotNull(plan)
            val target = archive(ctx)
            target.parentFile!!.mkdirs()
            check(target.parentFile!!.usableSpace > plan.totalBytes + (200L shl 20)) { "Free space for the Blood Money ZIP first." }
            DataPlacer.writeZip(plan, target) { n ->
                ensureActive()
                progress(n.toFloat() / plan.totalBytes.coerceAtLeast(1), "Preparing Blood Money…")
            }
        }
        val work = File(ctx.cacheDir, "bloodmoney-build").apply { mkdirs() }
        val link = File(work, "source.txt")
        val replacements = mutableMapOf<String, File>()
        try {
            link.writeText(source(ctx, zip).toString())
            val entries = mapOf("AndroidManifest.xml" to "AndroidManifest.xml", "classes.dex" to "classes2.dex")
            ZipInputStream(ctx.assets.open("bloodmoney/template.apk")).use { apk ->
                while (true) {
                    val entry = apk.nextEntry ?: break
                    val dest = entries[entry.name] ?: continue
                    val file = File(work, dest)
                    replacements[dest] = file
                    file.outputStream().use { apk.copyTo(it) }
                }
            }
            check(replacements.size == entries.size) { "Incomplete Blood Money template." }
            builder.build(recipe, listOf(link to "source.txt"), extraFiles = replacements, progress = progress)
        } finally {
            link.delete()
            replacements.values.forEach { it.delete() }
        }
    }
}
