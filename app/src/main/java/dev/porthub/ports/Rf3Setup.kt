package dev.porthub.ports

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.ClipData
import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import dev.porthub.store.GameFiles
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

class Rf3Files : FileProvider()

/** Local QA for the Windows build. The signed APK contains hashes, not the 3 GB Steam files. */
internal object Rf3Setup {
    const val APP = 2243710
    const val ID = "rune-factory-3-special-aziib"
    const val PACKAGE = "dev.porthub.rf3s"
    private const val EXE = "Rune Factory 3 Special.exe"
    private const val DATA = "Rune Factory 3 Special_Data"
    private const val INDEX = "9d0db94fc7cab92c351c6afd077e54cd8220120acaf2161ad5c796c0beadcbfa"

    fun bundled(r: Recipe): Recipe {
        require(r.id == ID && r.steamAppIds == listOf(APP))
        val wanted = listOf(EXE, "UnityPlayer.dll", "GameAssembly.dll", "baselib.dll", "$DATA/**")
        return r.copy(
            unavailable = null, apk = ApkSource(packageName = PACKAGE),
            steam = r.steam.copy(files = wanted),
            data = DataSpec(mode = "private", include = wanted, requiredFiles = listOf(
                EXE, "UnityPlayer.dll", "GameAssembly.dll", "baselib.dll", "$DATA/globalgamemanagers",
                "$DATA/il2cpp_data/Metadata/global-metadata.dat", "$DATA/StreamingAssets/aa/StandaloneWindows64"
            )),
            embed = EmbedSpec(assetsDir = "porthub"),
            notes = "Windows Steam build 20332490. First launch checks and imports the files automatically. Export saves before uninstalling.",
        )
    }

    internal fun checkPaths(expected: List<String>, actual: List<String>) {
        require(expected.isNotEmpty() && expected.size == actual.size && expected.toSet().size == actual.size &&
            expected.toSet() == actual.toSet() && expected.all { path ->
                '\\' !in path && path.split('/').none { it.isEmpty() || it == "." || it == ".." }
            }) { "Select the complete Rune Factory 3 Special Windows Steam build 20332490." }
    }

    suspend fun build(ctx: Context, recipe: Recipe, files: List<Pair<File, String>>,
                      builder: EmbedBuilder, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        val index = File(ctx.cacheDir, "rf3-index.txt")
        try {
            ctx.assets.open("rf3/index.txt").use { input -> index.outputStream().use { input.copyTo(it) } }
            check(PortBridge.sha256(index) == INDEX) { "Invalid game index" }
            checkPaths(index.readLines().map { it.substring(65) }, files.map { it.second })
            ctx.assets.open("rf3/runner.apk").use { input ->
                builder.baseApk(recipe).outputStream().use { input.copyTo(it) }
            }
            builder.build(recipe, listOf(index to "index.txt"), progress = progress)
        } finally {
            index.delete()
        }
    }

    fun grant(ctx: Context, launch: Intent, root: File, zip: String?) {
        if (zip != null && !File(root, EXE).isFile) {
            val uri = android.net.Uri.parse(zip)
            require(uri.scheme == "content")
            launch.clipData = ClipData.newRawUri("Rune Factory 3 Special", uri)
            launch.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            launch.putExtra("sourceZip", true)
            return
        }
        val exe = File(root, EXE)
        if (!exe.isFile) return
        val file = FileProvider.getUriForFile(ctx, ctx.packageName + ".rf3files", exe)
        require(file.pathSegments == listOf("game", EXE))
        val folder = file.buildUpon().path("/game/").build()
        launch.clipData = ClipData.newRawUri("Rune Factory 3 Special", folder)
        launch.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PREFIX_URI_PERMISSION)
        launch.putExtra("importComplete", PendingIntent.getBroadcast(ctx, APP, Intent(ctx, Rf3Imported::class.java),
            PendingIntent.FLAG_ONE_SHOT or PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_CANCEL_CURRENT))
    }
}

/** Private receipt. Only the signed runner receives this one-shot intent. */
class Rf3Imported : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val result = goAsync()
        Thread {
            try {
                val game = LibraryGame(Store.STEAM, Rf3Setup.APP.toString(), "Rune Factory 3 Special")
                val files = GameFiles(context)
                val local = files.record(game)?.request?.local == true
                files.markPlaced(game)
                if (local || files.deleteAfterSetup) files.delete(game)
                android.util.Log.i("RF3Setup", "Private import confirmed. Local source = $local")
            } finally {
                result.finish()
            }
        }.start()
    }
}
