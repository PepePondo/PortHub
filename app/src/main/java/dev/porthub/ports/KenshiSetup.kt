package dev.porthub.ports

import android.content.Context
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/** Optional, locally built runner. Stock KenshiDroid cannot open a PortHub instance. */
internal object KenshiSetup {
    const val ID = "kenshidroid"
    const val PACKAGE = "com.kenshidroid.porthub"

    fun bundled(recipe: Recipe, sdk: Int): Recipe {
        require(recipe.id == ID && recipe.data.target == "Android/media/$PACKAGE/Kenshi")
        return recipe.copy(
            apk = ApkSource(packageName = PACKAGE),
            start = StartSpec("com.kenshidroid.LauncherActivity", mapOf("instance" to "PortHub")),
            unavailable = if (sdk < 30) "KenshiDroid needs Android 11 or later." else null,
        )
    }

    private fun sameSigner(context: Context, signers: Set<String>): Boolean =
        signers.isNotEmpty() && signers == PortBridge.signers(context, context.packageName).toSet()

    fun trusted(context: Context): Boolean = sameSigner(context, PortBridge.signers(context, PACKAGE).toSet())

    suspend fun extract(context: Context, installer: ApkInstaller): File = withContext(Dispatchers.IO) {
        val file = File.createTempFile("kenshi-", ".apk", context.cacheDir)
        try {
            context.assets.open("kenshi/runner.apk").use { input ->
                file.outputStream().use { output -> input.copyTo(output) }
            }
            val apk = installer.identityOf(file)
            check(apk?.packageName == PACKAGE && sameSigner(context, apk.signers)) {
                "The bundled KenshiDroid runner doesn't match this PortHub build."
            }
            file
        } catch (e: Throwable) {
            file.delete()
            throw e
        }
    }
}
