package dev.porthub.ports

import android.content.Context
import dev.porthub.work.workFiles
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

internal fun DesktopSpec.hasLaunchFiles(root: File) =
    File(root, exe).isFile && libraries.all { File(root, it).isFile }

/**
 * Builds the app of a game that runs from its Mac or Windows files ([Recipe.macos], [Recipe.windows]) on the device: the runner's
 * template APK (tools/macos-runner/template, tools/windows-runner/template) with the runner's library, the game's package name,
 * title and icon, and a porthub.properties saying where the game's files are. Nothing of the game goes into the app: it runs the files in shared storage.
 * Signed with the same key as Unity games' apps ([UnityBuilder.sign]).
 */
class DesktopBuilder(
    private val context: Context,
    private val unity: UnityBuilder,
    private val placer: DataPlacer,
    private val icons: GameIcon,
    /** Which PortHub the game's app answers ([PortBridge.hostProperties]). */
    private val hostProperties: () -> String = { "" },
) {
    private val libDir get() = File(context.applicationInfo.nativeLibraryDir)

    fun rootDir(spec: DesktopSpec) = File(placer.sharedRoot(), spec.root)
    fun homeDir(spec: DesktopSpec) = File(placer.sharedRoot(), spec.home)
    /** Written once every file is in place; the executable alone shows up early in a move. */
    private fun placedMarker(spec: DesktopSpec) = File(rootDir(spec), ".porthub-placed")
    fun isPlaced(spec: DesktopSpec) = placedMarker(spec).isFile && hasGame(spec)
    fun hasGame(spec: DesktopSpec) = spec.hasLaunchFiles(rootDir(spec))
    fun setPlaced(spec: DesktopSpec, placed: Boolean) {
        if (placed) placedMarker(spec).apply { parentFile?.mkdirs() }.writeText("") else placedMarker(spec).delete()
    }

    suspend fun build(recipe: Recipe, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        val spec = requireNotNull(recipe.desktop)
        val kind = if (recipe.windows != null) WINDOWS else MACOS
        val libs = kind.libs.map { File(libDir, it) }
        check(libs.all { it.exists() }) { "This PortHub build doesn't include the ${kind.name} runner (arm64 devices only)" }
        val root = rootDir(spec)
        check(isPlaced(spec)) { "The game files aren't all in ${root.path} yet. Set up again to finish moving them." }
        val home = homeDir(spec).apply { mkdirs() }
        progress(null, "Getting the game's icon")
        val icon = recipe.steamAppIds.firstOrNull()?.let { icons.forSteamApp(it) }
        progress(null, "Building the game's app")
        val work = File(context.workFiles, "desktopbuild").apply { mkdirs() }
        val unsigned = File(work, "${recipe.id}-unsigned.apk")
        val signed = File(work, "${recipe.id}.apk")
        try {
            val props = "root=${root.path}\nexe=${spec.exe}\nhome=${home.path}\nlog=${File(root.parentFile, "Logs/game.log").path}\n${kind.properties}" + PortBridge.saveProperty(recipe, placer.savesDir(recipe)) + hostProperties()
            RunnerApk(kind.template, kind.templatePackage, kind.templateTitle).build(
                context, unity, unsigned, spec.packageName, recipe.game ?: recipe.name, icon,
                props + recipe.windows?.windowsProperties().orEmpty(), libs,
                assets = kind.assets.mapValues { (_, from) -> context.assets.open(from).use { it.readBytes() } },
            )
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

    /** One of the runners. [properties]: what its games can do ([PortBridge]). [assets]: files of PortHub's that go into the game's app: name there to name here. */
    private class Kind(
        val name: String, val libs: List<String>, val template: String,
        /** The template APK's placeholder package name and title. */
        val templatePackage: String, val templateTitle: String,
        val properties: String, val assets: Map<String, String> = emptyMap(),
    )

    private companion object {
        val MACOS = Kind(
            "macOS",
            // The last two are what AdrenoTools needs beside the runner to load another graphics driver (tools/gpu-probe/build.sh).
            listOf("libporthub_macos.so", "libc++_shared.so", "libhook_impl.so", "libmain_hook.so"),
            "macos/macos-template.apk", "dev.porthub.macos.template", "PortHub macOS game title placeholder",
            "drivers=on\ntouch=on\n",
        )
        val WINDOWS = Kind(
            "Windows", listOf("libporthub_windows.so", "libhook_impl.so", "libmain_hook.so"),
            "windows/windows-template.apk", "dev.porthub.windows.template", "PortHub Windows game title placeholder",
            "drivers=on\ntouch=on\n",
            // DXVK, and the placeholder program Box64's start wants.
            mapOf("windows/dxgi.dll" to "windows/dxgi.dll", "windows/d3d11.dll" to "windows/d3d11.dll", "windows/stub-x64" to "unity/il2cpp/stub-x64"),
        )
    }
}
