package dev.porthub.ports

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import com.android.apksig.ApkSigner
import com.android.tools.r8.D8
import com.android.tools.r8.D8Command
import com.android.tools.r8.OutputMode
import dev.porthub.backup.ProcessRunner
import dev.porthub.work.workFiles
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import java.io.BufferedOutputStream
import java.io.File
import java.io.FilterOutputStream
import java.io.OutputStream
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.PrivateKey
import java.security.cert.X509Certificate
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream
import javax.security.auth.x500.X500Principal
import kotlin.coroutines.coroutineContext

/**
 * Builds the APK of a Unity game ([Recipe.unity]) on the device, the way tools/unity-runner/README.md does it on a PC:
 *  1. lays out the game's data for Unity's Android player and patches it (libunityprep.so: the unity-runner patcher
 *     built for Android). Windows builds of Unity 2022 also get the Linux Mono class libraries ([UnityClassLibs]) and
 *     OpenGL ES 3 versions of their Direct3D 11 shaders (libshaderxlat.so: Unity's HLSLcc built for Android);
 *  2. copies the game's asset bundles to Internal storage/PortHub/<game>/StreamingAssets, where the game reads them
 *     (its saves go next to them, in Saves);
 *  3. puts PortHub's template APK (its own activity, manifest and resources) together with Unity's player and the
 *     game's data, gives it the game's package name and title, and signs it with a key kept on this device.
 */
class UnityBuilder(
    private val context: Context,
    private val playerFiles: UnityPlayerFiles,
    private val classLibs: UnityClassLibs,
    private val placer: DataPlacer,
    private val icons: GameIcon,
    /** The signed-in Steam account's SteamID64, or null (for [Il2cppSpec.steamId]). */
    private val steamId: () -> Long? = { null },
    /** Which PortHub the game's app answers ([PortBridge.hostProperties]). */
    private val hostProperties: () -> String = { "" },
    /** Whether the device reads desktop textures (DXT). Null: not known. */
    private val desktopTextures: () -> Boolean? = { null },
) {
    private val tool get() = File(context.applicationInfo.nativeLibraryDir, "libunityprep.so")
    private val shaderTool get() = File(context.applicationInfo.nativeLibraryDir, "libshaderxlat.so")
    /** PortHub's IL2CPP loader (tools/unity-runner/il2cpp), the game APK's libil2cpp.so for [UnitySpec.il2cpp] games. */
    private val il2cppLoader get() = File(context.applicationInfo.nativeLibraryDir, "libporthub_il2cpp.so")
    /** The runtime for [UnityPlayerSpec.mono64] (tools/unity-runner/mono64): the name each library has in the game's app, and in PortHub. */
    private val mono64Libs get() = mapOf(
        "libil2cpp.so" to "libporthub_mono64.so", "libmonoboehm-2.0.so" to "libporthub_monoboehm.so", "libmono-native.so" to "libporthub_mononative.so",
        "libMonoPosixHelper.so" to "libporthub_monoposix.so",
    ).mapValues { File(context.applicationInfo.nativeLibraryDir, it.value) }
    private val fmod = RemoteLibs(context, "fmod", FMOD)

    /** Where the game reads its bundles: Internal storage/PortHub/<folder>/StreamingAssets. */
    fun streamingDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/StreamingAssets")

    /**
     * Where the game keeps its saves (Application.persistentDataPath): Internal storage/PortHub/<folder>/Saves. Being
     * outside the game app's own folder, saves survive the app being rebuilt, re-signed or uninstalled.
     */
    fun savesDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/Saves")

    /** What's kept between builds of [spec]'s game, and can be downloaded again: Unity's player and class libraries. */
    fun kept(spec: UnitySpec): List<File> = playerFiles.kept(spec.player) +
        spec.classLibs?.let { classLibs.dir(it) }?.let { listOf(it, unityPartial(it)) }.orEmpty()

    /** Where [UnitySpec.dataZips] games keep their data: Internal storage/PortHub/<folder>/Data/data<n>.zip. */
    fun dataDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/Data")

    /** Where [UnitySpec.il2cpp] games keep their code for the IL2CPP loader: Internal storage/PortHub/<folder>/Game. */
    fun il2cppGameDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/Game")

    /**
     * [unchanged]: whether a file of the download is the same in the build this game's app was last made from; the copy
     * of one that isn't is replaced even when its size and date look right. [fromSteam]: it isn't GOG's or Epic's copy, which don't need Steam.
     */
    suspend fun build(
        recipe: Recipe, download: File, folder: String, unchanged: (File) -> Boolean = { true }, fromSteam: Boolean = true,
        progress: (Float?, String) -> Unit,
    ): File =
        if (recipe.unity?.il2cpp != null) buildIl2cpp(recipe, download, folder, unchanged, fromSteam, progress) else withContext(Dispatchers.IO) {
            val spec = requireNotNull(recipe.unity)
            check(tool.exists()) { "This PortHub build doesn't include the Unity tools (arm64 devices only)" }
            if (spec.gles3.isNotEmpty() || spec.gles3Bundles) check(shaderTool.exists()) { "This PortHub build doesn't include the shader translator" }
            if (spec.player.mono64) check(mono64Libs.values.all { it.exists() }) { "This PortHub build doesn't include the 64-bit Mono" }
            val player = playerFiles.ensure(spec.player, progress)
            val libs = spec.classLibs?.let { classLibs.ensure(it, progress) }
            val game = findDataDir(download, spec.dataDir) ?: error("${spec.dataDir} not found in the download")
            val work = File(context.workFiles, "unitybuild/${recipe.id}").apply { deleteRecursively(); mkdirs() }
            // A build that's cancelled or fails (often for want of space) leaves gigabytes in the work folder.
            try {
            val assets = File(work, "assets")
            val streaming = streamingDir(folder)
            val saves = savesDir(folder)

            if (spec.dataZips) makeRoom(game.walkTopDown().filter { it.isFile }.sumOf { it.length() }, work, dataDir(folder))
            progress(null, "Preparing the game for Android")
            run(
                "prepare", game.path, player.path, assets.path, *listOfNotNull(libs?.path).toTypedArray(),
                env = if (spec.streamsInShared) mapOf("PREP_STREAMS" to "1") else emptyMap(),
            )
            // Unity 5's player won't start without its settings.xml and splash.png in the APK's assets/bin/Data.
            File(player, "Apk/assets/bin/Data").listFiles()?.filter { it.isFile }?.forEach { f ->
                File(assets, "bin/Data/${f.name}").takeUnless { it.exists() }?.let { f.copyTo(it) }
            }
            if (spec.bootConfigRemove.isNotEmpty()) File(assets, "bin/Data/boot.config").takeIf { it.isFile }?.let { f ->
                f.writeText(f.readLines().filterNot { l -> l.substringBefore('=') in spec.bootConfigRemove }.joinToString("\n", postfix = "\n"))
            }
            progress(null, "Patching the game")
            // The player's settings that this game was patched to follow (BridgeProvider.SETTINGS).
            val settings = sortedSetOf<String>()
            val env = buildMap {
                if (spec.plainImageEffects.isNotEmpty()) put("PATCH_PLAIN_IMAGES", spec.plainImageEffects.joinToString(","))
                put("PATCH_STREAMING", streaming.path)
                put("PATCH_PERSISTENT", saves.path)
                if (spec.relativeSaves) put("PATCH_RELATIVE_SAVES", saves.path)
                if (spec.saveOnPause.isNotEmpty()) put("PATCH_PAUSE_SAVES", spec.saveOnPause.joinToString(","))
                if (spec.akplayer) put("PATCH_AKPLAYER", assetFile("PortHub.AkPlayer.dll").path)
                if (spec.androidInput) put("PATCH_ANDROID_INPUT", assetFile("PortHub.AndroidInput.dll").path)
                if (spec.replace.isNotEmpty()) put("PATCH_REPLACE", spec.replace.joinToString(",") { assetFile(it).path })
                if (spec.dataPathInShared) put("PATCH_DATAPATH", streaming.parentFile!!.path)
                spec.frameRate?.let { put("PATCH_FPS", it.toString()) }
                if (spec.noPadKeyboardKeys) put("PATCH_PADKEYS", "1")
                if (spec.gameArgs.isNotEmpty()) put("PATCH_ARGS", spec.gameArgs)
            }
            run("patch", File(game, "Managed").path, File(assets, "bin/Data/Managed").path, spec.stubLibs.joinToString(","), env = env) { line ->
                if (line.startsWith("  setting: ")) settings += line.substringAfter(": ").trim()
            }
            if (spec.mods.isNotEmpty()) installMods(spec.mods, File(saves, "Mods"))
            if (spec.settings.isNotEmpty()) run("settings", File(assets, "bin/Data/globalgamemanagers").path, *spec.settings.toTypedArray())
            if (spec.gles3.isNotEmpty()) {
                val data = File(assets, "bin/Data")
                val video = if (spec.androidVideo) File(data, "globalgamemanagers") else null
                convertShaders(gles3Files(data, spec.gles3), File(work, "shaders"), "Converting the game's shaders", progress, video)
            }
            val engine = spec.player.libs.associate { File(it).name to File(player, it) }.toMutableMap()
            if (spec.sqlite) engine["libsqlite3.so"] = assetFile("plugins/${spec.player.abi}/libsqlite3.so")
            if (spec.xinput) engine["libXInputInterface.so"] = assetFile("plugins/${spec.player.abi}/libXInputInterface.so")
            if (spec.player.patchLibunity) {
                val libunity = File(work, "libunity.so")
                run("libunity", engine.getValue("libunity.so").path, libunity.path)
                engine["libunity.so"] = libunity
            }
            if (spec.player.mono64) {
                engine += mono64Libs
                // The player unpacks the Managed folder when this changes; without it, on every start.
                File(assets, "bin/Data/unity_app_guid").writeText(java.util.UUID.randomUUID().toString())
            }

            val fresh = if (spec.streaming) copyStreaming(game, streaming, spec, unchanged, progress) else emptyList()
            if (spec.gles3Bundles) {
                val bundles = fresh.filter(::isBundle)
                if (bundles.isNotEmpty()) convertShaders(bundles, File(work, "shaders"), "Converting the game's bundles", progress)
                settleTimes(bundles)
                markConverted(streaming, game, bundles)
            }

            if (spec.streamsInShared) storeStreams(game, File(assets, "bin/Data"), dataDir(folder), unchanged, progress)

            val zips = if (spec.dataZips) writeDataZips(File(assets, "bin/Data"), dataDir(folder), progress) else emptyList()

            progress(null, "Converting Unity's player code")
            val dex = unityDex(player, spec.player.classes)

            progress(null, "Getting the game's icon")
            val icon = recipe.steamAppIds.firstOrNull()?.let { icons.forSteamApp(it) }

            progress(null, "Building the game's app")
            val unsigned = File(work, "unsigned.apk")
            val data = if (zips.isEmpty()) "" else "data=" + zips.joinToString("|") { it.path } + "\n"
            val pad = when {
                spec.xinput -> "xinput=on\npadFallback=off\n"
                spec.noPadFallbackKeys -> "padFallback=off\n"
                else -> ""
            }
            val envLine = if (spec.env.isNotEmpty()) "env=${spec.env.joinToString(";")}\n" else ""
            val steam = steamProperty(recipe, fromSteam)
            assemble(unsigned, recipe, spec, assets, dex, icon, "saves=${saves.path}\nargs=${spec.unityArgs}\nsettings=${settings.joinToString(",")}\n$steam$data$pad$envLine${prefsLine(spec)}${firstSettingsLine(spec)}", engine)
            progress(null, "Signing the game's app")
            val signed = File(context.workFiles, "unitybuild/${recipe.id}.apk")
            sign(unsigned, signed)
            work.deleteRecursively()
            signed
            } catch (t: Throwable) {
                work.deleteRecursively()
                File(context.workFiles, "unitybuild/${recipe.id}.apk").delete()
                throw t
            }
        }

    /**
     * The build for [UnitySpec.il2cpp] games (Windows IL2CPP builds), run through PortHub's IL2CPP loader:
     *  1. lays out the game's data for Unity's arm64 IL2CPP player (patcher prepare-il2cpp), applies [UnitySpec.settings]
     *     and adds OpenGL ES 3 programs to its Direct3D 11 shaders ([UnitySpec.gles3]);
     *  2. copies the game's code (GameAssembly.dll, il2cpp_data) and the loader's stub-x64 to
     *     Internal storage/PortHub/<game>/Game, and its StreamingAssets (FMOD banks) to StreamingAssets;
     *  3. moves the data into uncompressed zips in Data, which the loader mounts (only boot.config and the metadata stay
     *     in the APK), and writes the loader's il2cpp.properties;
     *  4. builds the APK: PortHub's template, the IL2CPP player's classes and engine, the loader as libil2cpp.so and,
     *     for FMOD games, FMOD's libraries; signed like the other game apps.
     */
    private suspend fun buildIl2cpp(recipe: Recipe, download: File, folder: String, unchanged: (File) -> Boolean, fromSteam: Boolean, progress: (Float?, String) -> Unit): File =
        withContext(Dispatchers.IO) {
            val spec = requireNotNull(recipe.unity)
            val il = requireNotNull(spec.il2cpp)
            check(tool.exists()) { "This PortHub build doesn't include the Unity tools (arm64 devices only)" }
            check(il2cppLoader.exists()) { "This PortHub build doesn't include the IL2CPP loader" }
            if (spec.gles3.isNotEmpty()) check(shaderTool.exists()) { "This PortHub build doesn't include the shader translator" }
            val player = playerFiles.ensure(spec.player, progress)
            val fmodLibs = il.fmod?.let { fmod.ensure(it, progress) }.orEmpty()
            val game = findDataDir(download, spec.dataDir) ?: error("${spec.dataDir} not found in the download")
            val work = File(context.workFiles, "unitybuild/${recipe.id}").apply { deleteRecursively(); mkdirs() }
            try {
                val assets = File(work, "assets")
                val data = File(assets, "bin/Data")
                val gameDir = il2cppGameDir(folder)
                val streaming = streamingDir(folder)
                val saves = savesDir(folder)

                progress(null, "Preparing the game for Android")
                // Local PC installs can have player saves alongside Unity assets. Keep them out of the APK and data zips.
                val saveFolder = dataSaveFolder(spec.dataDir, recipe.saves?.cloud)
                run("prepare-il2cpp", game.path, player.path, assets.path,
                    env = if (saveFolder == null) emptyMap() else mapOf("PREP_SAVE_FOLDER" to saveFolder))
                // Older patchers ignore PREP_SAVE_FOLDER.
                check(saveFolder == null || data.listFiles()?.none { it.isDirectory && it.name.equals(saveFolder, true) } == true) {
                    "Update PortHub before importing a copy with saved games"
                }
                if (spec.settings.isNotEmpty()) run("settings", File(data, "globalgamemanagers").path, *spec.settings.toTypedArray())
                // "aa/..." patterns name Addressables bundles, which go to the APK's assets/aa
                val (inAa, inData) = spec.gles3.partition { it.startsWith("aa/") }
                if (spec.gles3.isNotEmpty()) convertShaders(
                    gles3Files(data, inData) + gles3Files(assets, inAa), File(work, "shaders"),
                    "Converting the game's shaders", progress, clipFog = il.clipFog
                )

                if (spec.convertTextures && desktopTextures() != true) convertTextures(data, progress)

                progress(null, "Copying the game's code")
                val assembly = File(game.parentFile, "GameAssembly.dll")
                check(assembly.isFile) { "GameAssembly.dll not found next to ${spec.dataDir}: not an IL2CPP build" }
                copyIfChanged(assembly, File(gameDir, "GameAssembly.dll"), unchanged)
                val il2cppData = File(game, "il2cpp_data")
                il2cppData.walkTopDown().filter { it.isFile }.forEach { copyIfChanged(it, File(gameDir, "${spec.dataDir}/il2cpp_data/" + it.relativeTo(il2cppData).invariantSeparatorsPath), unchanged) }
                val stub = File(gameDir, "stub-x64")
                context.assets.open("unity/il2cpp/stub-x64").use { i -> stub.outputStream().use { i.copyTo(it) } }
                if (spec.streaming) copyStreaming(game, streaming, spec, unchanged, progress)

                val zips = if (il.dataZips) writeDataZips(data, dataDir(folder), progress) { it == "boot.config" || it.startsWith("Managed/") } else emptyList()
                saves.mkdirs()
                File(gameDir, "il2cpp.properties").writeText(buildString {
                    append("data=${spec.dataDir}\n")
                    append("pad=${il.pad}\n")
                    append("banks=${streaming.path}\n")
                    if (zips.isNotEmpty()) append("zips=${zips.joinToString("|") { it.path }}\n")
                    append("persistent=${saves.path}\n")
                    if (il.nativeStackRoots) append("nativeStackRoots=1\n")
                    if (il.writableDataPath) append("writableDataPath=1\n")
                    if (il.fmod201To202 && fmodLibs.isNotEmpty()) append("fmod201To202=1\n")
                    if (il.steamId && fromSteam) steamId()?.let { append("steamid=$it\n") }
                    il.computeBuffers?.let { append("computeBuffers=$it\n") }
                    il.renderTargets?.let { append("renderTargets=$it\n") }
                    il.patch?.let { append("patch=$it\n") }
                })

                progress(null, "Converting Unity's player code")
                val dex = unityDex(player, spec.player.classes)
                progress(null, "Getting the game's icon")
                val icon = recipe.steamAppIds.firstOrNull()?.let { icons.forSteamApp(it) }
                progress(null, "Building the game's app")
                val engine = spec.player.libs.associate { File(it).name to File(player, it) }.toMutableMap()
                engine["libil2cpp.so"] = il2cppLoader
                for (f in fmodLibs) engine[f.name] = f
                val env = if (spec.env.isNotEmpty()) "env=${spec.env.joinToString(";")}\n" else ""
                val props = "saves=${saves.path}\nargs=${spec.unityArgs}\nil2cppRoot=${gameDir.path}\n$env" +
                    (if (fmodLibs.isNotEmpty()) "fmod=on\n" else "") + padProperty(il) +
                    (if (spec.noPadFallbackKeys) "padFallback=off\n" else "") + prefsLine(spec) + firstSettingsLine(spec) +
                    steamProperty(recipe, fromSteam)
                val unsigned = File(work, "unsigned.apk")
                assemble(unsigned, recipe, spec, assets, dex, icon, props, engine)
                progress(null, "Signing the game's app")
                val signed = File(context.workFiles, "unitybuild/${recipe.id}.apk")
                sign(unsigned, signed)
                work.deleteRecursively()
                signed
            } catch (t: Throwable) {
                work.deleteRecursively()
                File(context.workFiles, "unitybuild/${recipe.id}.apk").delete()
                throw t
            }
        }

    /** Copies [from] to [to] unless [to] already has the same size and is newer (the game folder survives rebuilds). */
    private fun copyIfChanged(from: File, to: File, unchanged: (File) -> Boolean) {
        if (unchanged(from) && to.exists() && to.length() == from.length() && to.lastModified() >= from.lastModified()) return
        to.parentFile?.mkdirs()
        from.copyTo(to, overwrite = true)
    }

    /**
     * The files [patterns] name under [data]: paths relative to it, where "*" stands for any run of characters other
     * than "/" (Ori and the Blind Forest has 300 levels, each with its own shaders: "level*", "sharedassets*.assets").
     */
    private fun gles3Files(data: File, patterns: List<String>): List<File> = patterns.flatMap { p ->
        if ('*' !in p) listOf(File(data, p)).filter { it.isFile }
        else {
            val re = Regex(p.split('*').joinToString("[^/]*") { Regex.escape(it) })
            data.walkTopDown().filter { it.isFile && re.matches(it.relativeTo(data).invariantSeparatorsPath) }
                .sortedBy { it.relativeTo(data).invariantSeparatorsPath }.toList()
        }
    }.distinct()

    /** The shallowest folder named [name] inside the download. */
    private fun findDataDir(root: File, name: String): File? = dev.porthub.builds.BuildInspector.findDir(root, name)

    private suspend fun run(vararg args: String, env: Map<String, String> = emptyMap(), onLine: (String) -> Unit = {}) {
        // Rewriting a large bundle prints nothing, which takes minutes on a slower phone.
        val r = ProcessRunner.run(listOf(tool.path) + args, env = env, idleLimitMs = 180_000, pollMs = 5_000, quietLimitMs = 1_800_000, onLine = onLine)
        check(r.exit == 0) { "Unity tools failed (${args[0]}): " + r.output.lines().filter { it.isNotBlank() }.takeLast(4).joinToString(" / ") }
    }

    /**
     * Adds OpenGL ES 3 programs to the Direct3D 11-only shaders of [files] (serialized files or asset bundles, rewritten
     * in place) with the patcher's gles3 command, as scripts/unity_gles3.py does it on a PC. One call for all of them,
     * so programs shared between files are translated once; its "file i of n" and "translated d of t" lines give the
     * progress.
     */
    private suspend fun convertShaders(
        files: List<File>, work: File, label: String, progress: (Float?, String) -> Unit,
        video: File? = null, clipFog: Boolean = false
    ) {
        if (files.isEmpty()) return
        work.deleteRecursively()
        val fileLine = Regex("""^file (\d+) of (\d+)""")
        val step = Regex("""translated (\d+) of (\d+)""")
        var index = 0
        var count = files.size
        progress(0f, label)
        val env = buildMap {
            video?.let { put("PATCH_ANDROID_VIDEO", it.path) }
            if (clipFog) put("PATCH_CLIP_FOG", "1")
        }
        run("gles3", shaderTool.path, work.path, *files.map { it.path }.toTypedArray(), env = env) { line ->
            fileLine.find(line)?.let { m ->
                index = m.groupValues[1].toInt() - 1; count = m.groupValues[2].toInt()
                progress(index.toFloat() / count, "$label (${index + 1} of $count)")
            }
            step.find(line)?.let { m ->
                val (done, total) = m.destructured
                val part = done.toFloat() / total.toFloat()
                progress((index + part) / count, "$label (${index + 1} of $count): $done of $total")
            }
        }
        work.deleteRecursively()
    }

    /** [UnitySpec.convertTextures]: rewrites the DXT and BC7 textures of the game's data as ETC2, at the same size, in place. */
    private suspend fun convertTextures(data: File, progress: (Float?, String) -> Unit) {
        // The level files hold no textures of their own; the .resS files are found by the patcher.
        val files = data.listFiles { f -> f.isFile && f.extension == "assets" }.orEmpty().sortedBy { it.name }
        if (files.isEmpty()) return
        val label = "Converting the game's textures for this device"
        val fileLine = Regex("""^file (\d+) of (\d+)""")
        progress(0f, label)
        run("textures", *files.map { it.path }.toTypedArray()) { line ->
            fileLine.find(line)?.let { m -> progress((m.groupValues[1].toFloat() - 1) / m.groupValues[2].toFloat(), label) }
        }
    }

    /**
     * [UnitySpec.streamsInShared]: the patcher's streams command copies the game's .resS and .resource files from the
     * download to [dest] (over 1.9 GB in parts) and points the serialized files in [data] at them. A rebuild keeps the
     * parts that are already there.
     */
    private suspend fun storeStreams(game: File, data: File, dest: File, unchanged: (File) -> Boolean, progress: (Float?, String) -> Unit) {
        fun isStream(n: String) = ".resS" in n || ".resource" in n
        val total = game.listFiles()?.filter { it.isFile && isStream(it.name) }?.sumOf { it.length() } ?: 0
        dest.mkdirs()
        // The tool keeps parts by size and date. Parts are named <file> and <file>.1, .2…
        game.listFiles()?.filter { it.isFile && isStream(it.name) && !unchanged(it) }?.forEach { changed ->
            dest.listFiles()?.filter { it.name == changed.name || it.name.startsWith(changed.name + ".") }?.forEach { it.delete() }
        }
        val there = dest.listFiles()?.filter { isStream(it.name) }?.sumOf { it.length() } ?: 0
        val free = dest.usableSpace
        check(free + there > total + (64L shl 20)) {
            "Not enough space in Internal storage for the game's data: it needs ${total / (1L shl 30) + 1} GB, " +
                "and ${free / (1L shl 30)} GB is free"
        }
        progress(null, "Storing the game's data: ${total / (1L shl 20)} MB")
        val step = Regex("""^stored at (\d+) of (\d+) MB""")
        run("streams", data.path, dest.path, dest.path, game.path) { line ->
            step.find(line)?.let { m ->
                val (done, all) = m.destructured
                progress(done.toFloat() / all.toFloat().coerceAtLeast(1f), "Storing the game's data: $done of $all MB")
            }
        }
    }

    private fun isBundle(f: File): Boolean = f.inputStream().use { i ->
        val b = ByteArray(8)
        i.read(b) == 8 && String(b, Charsets.ISO_8859_1) == "UnityFS\u0000"
    }

    /**
     * Each line has the relative path, then size and modification time of both the original and the converted
     * bundle. The original can be unchanged even after a copy on shared storage was truncated or replaced.
     */
    private fun convertedFile(dest: File) = File(dest, ".porthub-converted")

    private fun readConverted(dest: File): Map<String, String> {
        val lines = convertedFile(dest).takeIf { it.isFile }?.readLines() ?: return emptyMap()
        if (lines.firstOrNull() != CONVERTER) return emptyMap()
        return lines.drop(1).mapNotNull { line ->
            val parts = line.split('\t', limit = 2)
            if (parts.size == 2) parts[0] to parts[1] else null
        }.toMap()
    }

    private fun writeConverted(dest: File, map: Map<String, String>) {
        convertedFile(dest).writeText((listOf(CONVERTER) + map.map { (k, v) -> "$k\t$v" }).joinToString("\n", postfix = "\n"))
    }

    /**
     * Gives converted bundles a time of their own. The converter replaces each file by renaming, and on some devices (AYN
     * Thor, Android 13) shared storage then shows the replaced file's time as soon as the new one is read. The engine takes that for a file
     * changed while open and refuses the bundle until the game's next start.
     */
    private fun settleTimes(files: List<File>) {
        val now = System.currentTimeMillis()
        for (f in files) f.setLastModified(now)
    }

    private fun stamp(from: File, to: File) = "${from.length()}\t${from.lastModified()}\t${to.length()}\t${to.lastModified()}"

    private fun markConverted(dest: File, game: File, converted: List<File>) {
        if (converted.isEmpty()) return
        val src = File(game, "StreamingAssets")
        val map = readConverted(dest).toMutableMap()
        for (f in converted) {
            val rel = f.relativeTo(dest).path
            map[rel] = stamp(File(src, rel), f)
        }
        writeConverted(dest, map)
    }

    /**
     * Copies PortHub's mods for the game ([UnitySpec.mods], folders in assets/unity/mods) to [dest], the Mods folder
     * the game's own mod loader reads, replacing older copies. One the player switched off stays off, and keeps its options.
     */
    private fun installMods(mods: List<String>, dest: File) {
        for (mod in mods) {
            val out = ModFolder(dest).folder(mod)
            out.listFiles()?.filter { it.name !in ModFolder.SETTINGS_FILES }?.forEach { it.deleteRecursively() }
            out.mkdirs()
            for (name in context.assets.list("unity/mods/$mod").orEmpty())
                context.assets.open("unity/mods/$mod/$name").takeUnless { name in ModFolder.SETTINGS_FILES && File(out, name).exists() }?.use { i -> File(out, name).outputStream().use { i.copyTo(it) } }
        }
    }

    /** One of PortHub's own unity-runner add-ons (akplayer, androidinput), shipped in PortHub's assets. */
    private fun assetFile(name: String): File {
        val f = File(context.filesDir, "unity/$name")
        f.parentFile?.mkdirs()
        context.assets.open("unity/$name").use { i -> f.outputStream().use { i.copyTo(it) } }
        return f
    }

    /**
     * Copies the game's bundles (and [UnitySpec.streamingExtras]) to shared storage; unchanged files are skipped.
     * Returns the files copied. With [UnitySpec.gles3Bundles], a bundle counts as unchanged only once converted.
     */
    private suspend fun copyStreaming(game: File, dest: File, spec: UnitySpec, unchanged: (File) -> Boolean, progress: (Float?, String) -> Unit): List<File> {
        val src = File(game, "StreamingAssets")
        val skip = spec.streamingSkip.map { File(src, it) }
        val files = if (src.isDirectory) src.walkTopDown().onEnter { d -> skip.none { it == d } }.filter { it.isFile }.toList() else emptyList()
        val extras = spec.streamingExtras.map { (from, to) ->
            val f = File(game.parentFile, from).takeIf { it.isFile } ?: File(game, from)
            check(f.isFile) { "$from not found in the download" }
            f to File(dest, to)
        }
        val all = files.map { it to File(dest, it.relativeTo(src).path) } + extras
        val converted = if (spec.gles3Bundles) readConverted(dest) else emptyMap()
        val pending = all.filterNot { (from, to) ->
            coroutineContext.ensureActive()
            unchanged(from) && to.isFile && if (spec.gles3Bundles && from.startsWith(src) && isBundle(from))
                converted[to.relativeTo(dest).path] == stamp(from, to)
            else to.length() == from.length() && to.lastModified() >= from.lastModified()
        }
        // Forget these before replacing any files. If conversion is interrupted, even a same-size
        // unconverted copy must go through the converter on the next build.
        if (converted.isNotEmpty()) {
            val keep = converted - pending.map { it.second.relativeTo(dest).path }.toSet()
            if (keep.size != converted.size) writeConverted(dest, keep)
        }
        val total = pending.sumOf { it.first.length() }.coerceAtLeast(1)
        var done = 0L
        for ((from, to) in pending) {
            coroutineContext.ensureActive()
            to.parentFile?.mkdirs()
            from.copyTo(to, overwrite = true)
            done += from.length()
            progress(done.toFloat() / total, "Copying the game's bundles: ${done / (1024 * 1024)} of ${total / (1024 * 1024)} MB")
        }
        return pending.map { it.second }
    }

    /**
     * Unity's player classes as dex, converted once per Unity version with d8 and kept next to the player. Desugaring
     * stays on: Unity 2022's classes are Java 11, whose inner classes call each other's private members directly
     * (nestmates), which Android rejects (IllegalAccessError) unless d8 rewrites those calls.
     */
    private fun unityDex(player: File, classes: String): File {
        File(player, "classes-unity.dex").delete()   // converted without desugaring by older PortHub builds
        val dex = File(player, if (classes.contains("/il2cpp/")) "classes-unity-il2cpp.dex" else "classes-unity-2.dex")
        if (dex.exists()) return dex
        val out = File(player, "d8").apply { deleteRecursively(); mkdirs() }
        D8.run(
            D8Command.builder()
                .addProgramFiles(File(player, classes).toPath())
                .setMinApiLevel(26)
                .setOutput(out.toPath(), OutputMode.DexIndexed)
                .build(),
        )
        check(File(out, "classes.dex").renameTo(dex)) { "d8 produced no dex" }
        out.deleteRecursively()
        return dex
    }

    /**
     * Writes the game's APK: the template's files (manifest and resource table renamed for this game), Unity's
     * player code as classes2.dex, the engine libraries and the game's data. Data and the resource table are
     * stored uncompressed and 4-byte aligned, as the player maps them straight from the APK.
     */
    /**
     * Puts the app together in [out], then deletes [assets]: signing needs as much room again, and three copies of a game
     * don't fit on many devices.
     */
    private suspend fun assemble(out: File, recipe: Recipe, spec: UnitySpec, assets: File, dex: File, icon: ByteArray?, properties: String, libs: Map<String, File>) {
        roomToBuild(assets.walkTopDown().filter { it.isFile }.sumOf { it.length() }, out.parentFile!!.usableSpace)?.let { throw java.io.IOException(it) }
        val counter = CountingStream(BufferedOutputStream(out.outputStream(), 1 shl 16))
        ZipOutputStream(counter).use { zip ->
            fun put(name: String, bytes: ByteArray, store: Boolean) {
                val e = ZipEntry(name)
                if (store) storedEntry(e, bytes.size.toLong(), CRC32().apply { update(bytes) }.value, counter.count, name)
                zip.putNextEntry(e); zip.write(bytes); zip.closeEntry()
            }
            context.assets.open("unity/unity-template.apk").use { raw ->
                ZipInputStream(raw).use { tpl ->
                    while (true) {
                        val e = tpl.nextEntry ?: break
                        if (e.isDirectory || e.name.startsWith("META-INF/")) continue
                        val bytes = tpl.readBytes()
                        when (e.name) {
                            "AndroidManifest.xml" -> put(e.name, ResStrings.setVersionCode(ResStrings.rewrite(bytes) { s ->
                                when {
                                    s == TEMPLATE_PACKAGE -> spec.packageName
                                    s.startsWith("$TEMPLATE_PACKAGE.") -> spec.packageName + s.removePrefix(TEMPLATE_PACKAGE)
                                    else -> s
                                }
                            }, buildVersionCode()), store = false)
                            "resources.arsc" -> put(e.name, ResStrings.renameTablePackage(
                                ResStrings.rewrite(bytes) { s -> if (s == TEMPLATE_TITLE) recipe.game ?: recipe.name else s },
                                spec.packageName,
                            ), store = true)
                            // The template's only PNG is its launcher icon (Gradle shortens resource paths, so
                            // match by type rather than name).
                            else -> if (icon != null && e.name.startsWith("res/") && e.name.endsWith(".png")) {
                                put(e.name, icon, store = e.method == ZipEntry.STORED)
                            } else put(e.name, bytes, store = e.method == ZipEntry.STORED)
                        }
                    }
                }
            }
            put("classes2.dex", dex.readBytes(), store = false)
            // Read by the template's GameActivity (where the saves folder is).
            put("assets/porthub.properties", (properties.trimEnd('\n') + "\n" + PortBridge.saveProperty(recipe, placer.savesDir(recipe)) + hostProperties() +
                (if (recipe.touch) "touch=on\n" else "")).toByteArray(Charsets.UTF_8), store = false)
            if (recipe.touch) put("lib/${spec.player.abi}/$TOUCH_LIB", context.assets.open("unity/pad/${spec.player.abi}/$TOUCH_LIB").use { it.readBytes() }, store = false)
            for ((name, f) in libs) {
                val bytes = f.readBytes()
                NativeLibs.check(name, bytes, spec.player.abi)
                put("lib/${spec.player.abi}/$name", bytes, store = false)
            }
            // assets/bin: the engine's data; assets/aa: Addressables bundles (IL2CPP games), read in place, so stored
            for (dir in listOf("bin", "aa")) for (f in File(assets, dir).walkTopDown().filter { it.isFile }) {
                coroutineContext.ensureActive()
                val name = "assets/$dir/" + f.relativeTo(File(assets, dir)).invariantSeparatorsPath
                val e = ZipEntry(name)
                storedEntry(e, f.length(), crc(f), counter.count, name)
                zip.putNextEntry(e)
                f.inputStream().use { it.copyTo(zip, 1 shl 16) }
                zip.closeEntry()
            }
        }
        assets.deleteRecursively()
    }

    /** Makes [e] a stored entry whose data starts on a 4-byte boundary (padding goes in the extra field). */
    internal fun storedEntry(e: ZipEntry, size: Long, crc: Long, offset: Long, name: String) {
        e.method = ZipEntry.STORED
        e.size = size
        e.compressedSize = size
        e.crc = crc
        val headerEnd = offset + 30 + name.toByteArray(Charsets.UTF_8).size
        val pad = ((4 - headerEnd % 4) % 4).toInt()
        if (pad > 0) e.extra = ByteArray(pad)
    }

    /**
     * The game's data is copied to [work] whole before it's stored. When a build's [total] bytes don't fit there, the data
     * of the last build in [dest] goes first: this build replaces it, and the download it came from stays.
     */
    private fun makeRoom(total: Long, work: File, dest: File) {
        if (roomToBuild(total, work.usableSpace) == null) return
        val last = dest.listFiles().orEmpty().filter(::isDataZip)
        val freed = if (dest.totalSpace == work.totalSpace) last.sumOf { it.length() } else 0
        roomToBuild(total, work.usableSpace + freed)?.let { error(it) }
        last.forEach { it.delete() }
    }

    private fun isDataZip(f: File) = f.name.startsWith("data") && (f.name.endsWith(".zip") || f.name.endsWith(".part"))

    /**
     * Moves the game's data (all of [data] but the player's own settings.xml and splash.png, which stay for the APK)
     * into uncompressed zips in [dest], entries under assets/bin/Data/ and each zip under 2 GB, as Unity 5's player
     * mounts them. Each file is deleted once zipped, so the work folder shrinks as the zips grow. Returns the zips in
     * order (the player takes its data path from the last).
     */
    private suspend fun writeDataZips(
        data: File, dest: File, progress: (Float?, String) -> Unit,
        stays: (String) -> Boolean = { it == "settings.xml" || it == "splash.png" },
    ): List<File> {
        val files = data.walkTopDown().filter { it.isFile && !stays(it.relativeTo(data).invariantSeparatorsPath) }
            .sortedBy { it.relativeTo(data).invariantSeparatorsPath }.toList()
        val total = files.sumOf { it.length() }
        dest.mkdirs()
        dest.listFiles()?.filter(::isDataZip)?.forEach { it.delete() }
        val free = dest.usableSpace
        val sameStorage = dest.totalSpace == data.totalSpace
        val need = roomToStore(total, files.maxOfOrNull { it.length() } ?: 0, sameStorage)
        check(free > need) {
            "Not enough space in Internal storage for the game's data: it needs ${dev.porthub.work.Space.size(need)}, " +
                "and ${dev.porthub.work.Space.size(free)} is free"
        }
        val parts = mutableListOf(mutableListOf<File>())
        var size = 0L
        for (f in files) {
            if (size > 0 && size + f.length() + 512 > ZIP_LIMIT) { parts += mutableListOf<File>(); size = 0 }
            parts.last() += f; size += f.length() + 512
        }
        var done = 0L
        return parts.mapIndexed { i, part ->
            val out = File(dest, "data${i + 1}.zip")
            val tmp = File(dest, "data${i + 1}.part")
            val counter = CountingStream(BufferedOutputStream(tmp.outputStream(), 1 shl 16))
            ZipOutputStream(counter).use { zip ->
                for (f in part) {
                    coroutineContext.ensureActive()
                    val name = "assets/bin/Data/" + f.relativeTo(data).invariantSeparatorsPath
                    val e = ZipEntry(name)
                    storedEntry(e, f.length(), crc(f), counter.count, name)
                    zip.putNextEntry(e)
                    f.inputStream().use { it.copyTo(zip, 1 shl 16) }
                    zip.closeEntry()
                    done += f.length()
                    f.delete()
                    progress(done.toFloat() / total, "Storing the game's data: ${done / (1L shl 20)} of ${total / (1L shl 20)} MB")
                }
            }
            check(tmp.renameTo(out)) { "Couldn't write $out" }
            out
        }
    }

    private fun crc(f: File): Long {
        val c = CRC32()
        f.inputStream().use { s -> val b = ByteArray(1 shl 16); while (true) { val n = s.read(b); if (n < 0) break; c.update(b, 0, n) } }
        return c.value
    }

    /** The certificate game apps are signed with, or null before the first build made the key. */
    fun signingCertificate(): ByteArray? =
        KeyStore.getInstance("AndroidKeyStore").apply { load(null) }.getCertificate(KEY_ALIAS)?.encoded

    /** A file from PortHub's assets/ports, for [ApkPatch.dex]. */
    internal fun portAsset(name: String): ByteArray = context.assets.open("ports/$name").use { it.readBytes() }

    /** Signs with PortHub's game-signing key, created in Android's keystore on first use (it never leaves the device). */
    internal fun sign(unsigned: File, signed: File) {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        if (!ks.containsAlias(KEY_ALIAS)) {
            KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_RSA, "AndroidKeyStore").apply {
                initialize(
                    KeyGenParameterSpec.Builder(KEY_ALIAS, KeyProperties.PURPOSE_SIGN)
                        .setKeySize(2048)
                        .setDigests(KeyProperties.DIGEST_SHA256, KeyProperties.DIGEST_SHA512)
                        .setSignaturePaddings(KeyProperties.SIGNATURE_PADDING_RSA_PKCS1)
                        .setCertificateSubject(X500Principal("CN=PortHub game build"))
                        .setCertificateNotAfter(java.util.Date(System.currentTimeMillis() + 100L * 365 * 24 * 3600 * 1000))
                        .build(),
                )
            }.generateKeyPair()
        }
        val key = ks.getKey(KEY_ALIAS, null) as PrivateKey
        val cert = ks.getCertificate(KEY_ALIAS) as X509Certificate
        signed.delete()
        ApkSigner.Builder(listOf(ApkSigner.SignerConfig.Builder("porthub", key, listOf(cert)).build()))
            .setInputApk(unsigned)
            .setOutputApk(signed)
            .setMinSdkVersion(26)
            .setV1SigningEnabled(false)
            .setV2SigningEnabled(true)
            .setV3SigningEnabled(false)
            .build()
            .sign()
    }

    /** Writes [apk], an app PortHub made, to [out] with [code] as its version, signed again: Android won't replace an app with an older version. */
    suspend fun withVersion(apk: File, out: File, code: Int, progress: (Float?) -> Unit) = withContext(Dispatchers.IO) {
        val unsigned = File(out.path + ".unsigned")
        try {
            val counter = CountingStream(BufferedOutputStream(unsigned.outputStream(), 1 shl 16))
            java.util.zip.ZipFile(apk).use { src ->
                val total = apk.length().coerceAtLeast(1)
                var last = 0
                ZipOutputStream(counter).use { zip ->
                    for (e in src.entries()) {
                        coroutineContext.ensureActive()
                        if (e.isDirectory || e.name.startsWith("META-INF/")) continue
                        val copy = ZipEntry(e.name)
                        if (e.name == "AndroidManifest.xml") {
                            val bytes = ResStrings.setVersionCode(src.getInputStream(e).use { it.readBytes() }, code)
                            zip.putNextEntry(copy); zip.write(bytes)
                        } else {
                            if (e.method == ZipEntry.STORED) storedEntry(copy, e.size, e.crc, counter.count, e.name)
                            zip.putNextEntry(copy)
                            src.getInputStream(e).use { it.copyTo(zip, 1 shl 16) }
                        }
                        zip.closeEntry()
                        val now = (counter.count * 100 / total).toInt()
                        if (now != last) { last = now; progress((counter.count.toFloat() / total).coerceAtMost(1f)) }
                    }
                }
            }
            progress(null)
            sign(unsigned, out)
        } finally {
            unsigned.delete()
        }
    }

    internal class CountingStream(out: OutputStream) : FilterOutputStream(out) {
        var count = 0L
        override fun write(b: Int) { out.write(b); count++ }
        override fun write(b: ByteArray, off: Int, len: Int) { out.write(b, off, len); count += len }
    }

    companion object {
        const val FMOD = "Downloading the FMOD sound engine"
        /** Largest data zip: tested with Unity 5.3's player up to 2.1 GB, and well clear of the zip format's 4 GB. */
        private const val ZIP_LIMIT = 2_000_000_000L
        /** Names the bundle converter in .porthub-converted; raise it when the conversion changes, so bundles are converted again. */
        private const val CONVERTER = "gles3 2"
        private const val KEY_ALIAS = "porthub-game-signing"
        /** Gives a game the touch controls as a controller (tools/bridge/pad). */
        private const val TOUCH_LIB = "libporthub_pad.so"

        /** The template APK's placeholder package name and title (tools/unity-runner/template). */
        const val TEMPLATE_PACKAGE = "dev.porthub.unity.template"
        const val TEMPLATE_TITLE = "PortHub game title placeholder"

        /** Only an entire save folder directly under the data directory can be omitted safely. */
        internal fun dataSaveFolder(dataDir: String, cloud: String?): String? {
            val path = cloud?.replace('\\', '/')?.trimEnd('/') ?: return null
            val prefix = "%GameInstall%$dataDir/"
            if (!path.startsWith(prefix, ignoreCase = true)) return null
            return path.substring(prefix.length).takeIf { it.isNotBlank() && it != "." && it != ".." && '/' !in it }
        }

        internal fun padProperty(il: Il2cppSpec): String = when {
            il.pad == "legacyDualShock" -> "xinput=legacy\n"
            il.hatDpad -> "hatDpad=on\n"
            else -> ""
        }

        /** GameActivity's "firstSettings=<file>|<line>|<line>;<file>|..." line. */
        internal fun firstSettingsLine(spec: UnitySpec): String {
            if (spec.firstSettings.isEmpty()) return ""
            for ((file, lines) in spec.firstSettings) {
                require(file.split('/').none { it.isEmpty() || it == "." || it == ".." }) { "Not a file in the saves folder: $file" }
                require((lines + file).none { text -> text.any { it == '|' || it == ';' || it == '\n' || it == '\r' } }) { "Can't be passed on: $file" }
            }
            return "firstSettings=" + spec.firstSettings.entries.joinToString(";") { (file, lines) -> (listOf(file) + lines).joinToString("|") } + "\n"
        }

        /** Both Unity players check this property in GameActivity before starting the engine. */
        internal fun steamProperty(recipe: Recipe, fromSteam: Boolean): String {
            if (!fromSteam) return ""
            val unity = recipe.unity ?: return ""
            if (!unity.needsSteam && unity.il2cpp?.needsSteam != true) return ""
            val app = requireNotNull(recipe.steamCheck?.takeIf { it > 0 }) { "Steam confirmation needs a Steam app ID" }
            return "steamApp=$app\n"
        }

        /**
         * The room it takes to put [total] bytes of game data in its zips. Each file goes as soon as it's in, so on the
         * [sameStorage] only the [largest] is ever there twice.
         */
        internal fun roomToStore(total: Long, largest: Long, sameStorage: Boolean): Long =
            (if (sameStorage) largest else total) + (64L shl 20)

        /** Why an app with [bytes] of game data can't be put together with [free] bytes left; null when it can. */
        internal fun roomToBuild(bytes: Long, free: Long): String? {
            val need = bytes + dev.porthub.work.Space.MARGIN
            return if (free >= need) null else "It needs ${dev.porthub.work.Space.size(need)} of internal storage, and " +
                "${dev.porthub.work.Space.size(free)} is free. Free up some space and continue. What's downloaded is kept."
        }

        /** Minutes since 1970: each build of a game app gets a higher versionCode than the last. */
        private fun buildVersionCode(): Int = (System.currentTimeMillis() / 60_000).toInt()
    }

/** GameActivity's "prefs=KEY=value;..." line: PlayerPrefs defaults seeded on the game's first start. */
private fun prefsLine(spec: UnitySpec): String =
    if (spec.playerPrefs.isEmpty()) "" else "prefs=" + spec.playerPrefs.entries.joinToString(";") { "${it.key}=${it.value}" } + "\n"

}
