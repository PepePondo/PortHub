package dev.porthub.ports

import android.content.Context
import dev.porthub.work.workFiles
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Builds the app of a macOS game ([Recipe.macos]) on the device: PortHub's template APK (tools/macos-runner/template)
 * with PortHub's macOS runner library, the game's package name, title and icon, and a porthub.properties saying
 * where the game's files are. Nothing of the game goes into the app: it runs the files in shared storage.
 * Signed with the same key as Unity games' apps ([UnityBuilder.sign]).
 */
class MacBuilder(
    private val context: Context,
    private val unity: UnityBuilder,
    private val placer: DataPlacer,
    private val icons: GameIcon,
    /** Which PortHub the game's app answers ([PortBridge.hostProperties]). */
    private val hostProperties: () -> String = { "" },
) {
    private val libDir get() = File(context.applicationInfo.nativeLibraryDir)

    fun rootDir(spec: MacosSpec) = File(placer.sharedRoot(), spec.root)
    fun homeDir(spec: MacosSpec) = File(placer.sharedRoot(), spec.home)
    /** Written once every file is in place; the executable alone shows up early in a move. */
    private fun placedMarker(spec: MacosSpec) = File(rootDir(spec), ".porthub-placed")
    fun isPlaced(spec: MacosSpec) = placedMarker(spec).isFile && File(rootDir(spec), spec.exe).isFile
    fun setPlaced(spec: MacosSpec, placed: Boolean) {
        if (placed) placedMarker(spec).apply { parentFile?.mkdirs() }.writeText("") else placedMarker(spec).delete()
    }

    suspend fun build(recipe: Recipe, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        val spec = requireNotNull(recipe.macos)
        val runner = File(libDir, RUNNER)
        check(runner.exists()) { "This PortHub build doesn't include the macOS runner (arm64 devices only)" }
        val root = rootDir(spec)
        check(isPlaced(spec)) { "The game files aren't all in ${root.path} yet. Set up again to finish moving them." }
        val home = homeDir(spec).apply { mkdirs() }
        progress(null, "Getting the game's icon")
        val icon = recipe.steamAppIds.firstOrNull()?.let { icons.forSteamApp(it) }
        progress(null, "Building the game's app")
        val work = File(context.workFiles, "macbuild").apply { mkdirs() }
        val unsigned = File(work, "${recipe.id}-unsigned.apk")
        val signed = File(work, "${recipe.id}.apk")
        try {
            val props = "root=${root.path}\nexe=${spec.exe}\nhome=${home.path}\nlog=${File(root.parentFile, "Logs/game.log").path}\ndrivers=on\ntouch=on\n" + PortBridge.saveProperty(recipe, placer.savesDir(recipe)) + hostProperties()
            RunnerApk(TEMPLATE, TEMPLATE_PACKAGE, TEMPLATE_TITLE).build(context, unity, unsigned, spec.packageName, recipe.game ?: recipe.name, icon, props, listOf(runner, File(libDir, "libc++_shared.so")) + DRIVER_HOOKS.map { File(libDir, it) })
            progress(null, "Signing the game's app")
            unity.sign(unsigned, signed)
            signed
        } catch (t: Throwable) {
            signed.delete()
            throw t
        } finally {
            unsigned.delete()
        }
    }

    companion object {
        const val RUNNER = "libporthub_macos.so"
        /** What AdrenoTools needs beside the runner to load another graphics driver (tools/gpu-probe/build.sh). */
        val DRIVER_HOOKS = listOf("libhook_impl.so", "libmain_hook.so")
        const val TEMPLATE = "macos/macos-template.apk"
        /** The template APK's placeholder package name and title (tools/macos-runner/template). */
        const val TEMPLATE_PACKAGE = "dev.porthub.macos.template"
        const val TEMPLATE_TITLE = "PortHub macOS game title placeholder"
    }
}
