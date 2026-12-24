package dev.porthub.ports

import android.content.Context
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Builds the app of a Godot game ([Recipe.godot]) on the device: PortHub's template APK (tools/godot-runner/template) with Godot's own
 * Android engine, the game's package name, title and icon, and a porthub.properties saying where the game's files are. Nothing of the
 * game goes into the app: Godot opens the game's own pack in shared storage. Signed with the same key as Unity games' apps.
 */
class GodotBuilder(
    private val context: Context,
    private val unity: UnityBuilder,
    private val placer: DataPlacer,
    private val icons: GameIcon,
    /** Which PortHub the game's app answers ([PortBridge.hostProperties]). */
    private val hostProperties: () -> String = { "" },
) {
    private val engines = RemoteLibs(context, "godot", "Downloading Godot's Android player")

    /** Where the game's files can be: the SD card, when the download was there, or Internal storage. */
    private fun roots(recipe: Recipe) = (placer.cards() + placer.sharedRoot()).map { File(it, requireNotNull(recipe.data.target)) }
    fun savesDir(spec: GodotSpec) = File(placer.sharedRoot(), spec.saves)

    /** Written once every file is in place; the pack alone shows up early in a move. */
    private fun marker(root: File) = File(root, ".porthub-placed")
    private fun pack(recipe: Recipe) = roots(recipe).filter { marker(it).isFile }
        .map { File(it, requireNotNull(recipe.godot).pack) }.filter { it.isFile }.maxByOrNull { marker(it.placedIn(recipe)).lastModified() }
    private fun File.placedIn(recipe: Recipe) = roots(recipe).first { startsWith(it) }

    fun isPlaced(recipe: Recipe) = pack(recipe) != null
    fun setPlaced(recipe: Recipe, placed: Boolean) {
        val roots = roots(recipe)
        if (!placed) roots.forEach { marker(it).delete() }
        // The one just moved. An older one on the other storage is left alone and not used.
        else roots.filter { File(it, requireNotNull(recipe.godot).pack).isFile }.maxByOrNull { it.lastModified() }?.let { marker(it).writeText("") }
    }

    suspend fun build(recipe: Recipe, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        val spec = requireNotNull(recipe.godot)
        val pack = checkNotNull(pack(recipe)) { "The game files aren't all in ${recipe.data.target} yet. Set up again to finish moving them." }
        val found = checkNotNull(GodotPack.read(pack)) { "${pack.name} isn't a Godot game, so PortHub can't run it" }
        check(!found.encrypted) { "This version of ${recipe.game} is encrypted, so PortHub can't run it" }
        // Godot opens packs of any patch release of its own version (4.4.x).
        check(found.version.substringBeforeLast('.') == spec.version.substringBeforeLast('.')) {
            "This version of ${recipe.game} was made with Godot ${found.version}, and PortHub runs it with ${spec.version}. A PortHub update may add it."
        }
        val libs = engines.ensure(spec.engine, progress)
        val saves = savesDir(spec).apply { mkdirs() }
        // From 4.6 on, Godot only starts with a pack inside the app. There the app gets the few files Godot starts with, and mount.gd opens the pack.
        val (major, minor) = spec.version.split('.').map { it.toInt() }
        val mount = major > 4 || major == 4 && minor >= 6
        val inside = if (!mount) emptyMap() else {
            val override = MOUNT_OVERRIDE + (if (GodotPack.files(pack, setOf(DISCORD)).isEmpty()) "" else DISCORD_OVERRIDE) + loadFirst(spec)
            GodotPack.files(pack, STARTS_WITH) + ("override.cfg" to override.toByteArray())
        }
        if (mount) check("project.binary" in inside) { "${pack.name} has no project settings, so PortHub can't run it" }
        else File(pack.parentFile, "override.cfg").writeText(OVERRIDE + loadFirst(spec))
        progress(null, "Getting the game's icon")
        val icon = recipe.steamAppIds.firstOrNull()?.let { icons.forSteamApp(it) }
        progress(null, "Building the game's app")
        val work = File(context.cacheDir, "godotbuild").apply { mkdirs() }
        val unsigned = File(work, "${recipe.id}-unsigned.apk")
        val signed = File(work, "${recipe.id}.apk")
        try {
            val props = "pack=${pack.path}\nsaves=${saves.path}\nsettings=height,fps\n" + (if (mount) "mount=on\n" else "") + recipe.steamCheck?.let { "steamApp=$it\n" }.orEmpty() + PortBridge.saveProperty(recipe, placer.savesDir(recipe)) + hostProperties()
            RunnerApk("godot/godot-${spec.version}.apk", TEMPLATE_PACKAGE, TEMPLATE_TITLE)
                .build(context, unity, unsigned, spec.packageName, recipe.game ?: recipe.name, icon, props, libs, inside)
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
        /** What Godot itself keeps next to the saves. */
        val CACHES = listOf("shader_cache", "vulkan", "logs")

        /** The template APK's placeholder package name and title (tools/godot-runner/template). */
        const val TEMPLATE_PACKAGE = "dev.porthub.godot.template"
        const val TEMPLATE_TITLE = "PortHub Godot game title placeholder"

        /**
         * Godot reads this file next to the pack over the game's own settings. The features have it take the textures made for a PC, which
         * it unpacks for graphics chips that can't use them. The two scripts are in the template's assets.
         */
        const val OVERRIDE = "_custom_features=\"s3tc,bptc\"\n\n[autoload]\n\n" +
            "Steam=\"*res://porthub/steam.gd\"\nPortHubMobile=\"*res://porthub/mobile.gd\"\n"

        /** The same inside the app, for a pack that mount.gd opens. Of the ones put in front of the game's autoloads, the last is the first. */
        const val MOUNT_OVERRIDE = "_custom_features=\"s3tc,bptc\"\n\n[autoload]\n\nPortHubMobile=\"*res://porthub/mobile.gd\"\n\n" +
            "[autoload_prepend]\n\nSteam=\"*res://porthub/steam.gd\"\nPortHubMount=\"*res://porthub/mount.gd\"\n"

        /**
         * The add-on that shows a game on Discord. Scripts that name it don't load at all without it, so these games get a stand-in that shows
         * nothing. It goes last, into the [autoload_prepend] part. Only for packs that mount.gd opens so far.
         */
        const val DISCORD = "addons/discord-rpc-gd/bin/discord-rpc-gd.gdextension"
        const val DISCORD_OVERRIDE = "DiscordRPC=\"*res://porthub/discord.gd\"\n"

        /** Goes last: it starts a part of its own. Read by mobile.gd. */
        fun loadFirst(spec: GodotSpec) = if (spec.loadFirst.isEmpty()) "" else "\n[porthub]\n\nload_first=\"${spec.loadFirst}\"\n"

        /** What Godot reads before the first script runs: the game's settings, its classes, and the names behind its uid:// paths. */
        val STARTS_WITH = setOf("project.binary", ".godot/global_script_class_cache.cfg", ".godot/uid_cache.bin")
    }
}
