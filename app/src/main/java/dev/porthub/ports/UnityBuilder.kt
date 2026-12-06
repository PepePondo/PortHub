package dev.porthub.ports

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import com.android.apksig.ApkSigner
import com.android.tools.r8.D8
import com.android.tools.r8.D8Command
import com.android.tools.r8.OutputMode
import dev.porthub.backup.ProcessRunner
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
) {
    private val tool get() = File(context.applicationInfo.nativeLibraryDir, "libunityprep.so")
    private val shaderTool get() = File(context.applicationInfo.nativeLibraryDir, "libshaderxlat.so")

    /** Where the game reads its bundles: Internal storage/PortHub/<folder>/StreamingAssets. */
    fun streamingDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/StreamingAssets")

    /**
     * Where the game keeps its saves (Application.persistentDataPath): Internal storage/PortHub/<folder>/Saves. Being
     * outside the game app's own folder, saves survive the app being rebuilt, re-signed or uninstalled.
     */
    fun savesDir(folder: String) = File(placer.sharedRoot(), "PortHub/$folder/Saves")

    suspend fun build(recipe: Recipe, download: File, folder: String, progress: (Float?, String) -> Unit): File =
        withContext(Dispatchers.IO) {
            val spec = requireNotNull(recipe.unity)
            check(tool.exists()) { "This PortHub build doesn't include the Unity tools (arm64 devices only)" }
            if (spec.gles3.isNotEmpty()) check(shaderTool.exists()) { "This PortHub build doesn't include the shader translator" }
            val player = playerFiles.ensure(spec.player, progress)
            val libs = spec.classLibs?.let { classLibs.ensure(it, progress) }
            val game = findDataDir(download, spec.dataDir) ?: error("${spec.dataDir} not found in the download")
            val work = File(context.cacheDir, "unitybuild/${recipe.id}").apply { deleteRecursively(); mkdirs() }
            val assets = File(work, "assets")
            val streaming = streamingDir(folder)
            val saves = savesDir(folder)

            progress(null, "Preparing the game for Android")
            run("prepare", game.path, player.path, assets.path, *listOfNotNull(libs?.path).toTypedArray())
            progress(null, "Patching the game")
            val env = buildMap {
                put("PATCH_STREAMING", streaming.path)
                put("PATCH_PERSISTENT", saves.path)
                if (spec.akplayer) put("PATCH_AKPLAYER", assetFile("PortHub.AkPlayer.dll").path)
                if (spec.androidInput) put("PATCH_ANDROID_INPUT", assetFile("PortHub.AndroidInput.dll").path)
            }
            run("patch", File(game, "Managed").path, File(assets, "bin/Data/Managed").path, spec.stubLibs.joinToString(","), env = env)
            if (spec.settings.isNotEmpty()) run("settings", File(assets, "bin/Data/globalgamemanagers").path, *spec.settings.toTypedArray())
            if (spec.gles3.isNotEmpty()) convertShaders(spec, File(assets, "bin/Data"), File(work, "shaders"), progress)
            val engine = spec.player.libs.associate { File(it).name to File(player, it) }.toMutableMap()
            if (spec.player.patchLibunity) {
                val libunity = File(work, "libunity.so")
                run("libunity", File(player, LIBS + "libunity.so").path, libunity.path)
                engine["libunity.so"] = libunity
            }

            copyStreaming(game, streaming, spec, progress)

            progress(null, "Converting Unity's player code")
            val dex = unityDex(player)

            progress(null, "Building the game's app")
            val unsigned = File(work, "unsigned.apk")
            assemble(unsigned, recipe, spec, assets, dex, "saves=${saves.path}\nargs=${spec.unityArgs}\n", engine)
            progress(null, "Signing the game's app")
            val signed = File(context.cacheDir, "unitybuild/${recipe.id}.apk")
            sign(unsigned, signed)
            work.deleteRecursively()
            signed
        }

    /** The shallowest folder named [name] inside the download. */
    private fun findDataDir(root: File, name: String): File? {
        var level = listOf(root)
        repeat(4) {
            level.firstNotNullOfOrNull { d -> File(d, name).takeIf { it.isDirectory } }?.let { return it }
            level = level.flatMap { it.listFiles()?.filter(File::isDirectory).orEmpty() }
        }
        return null
    }

    private suspend fun run(vararg args: String, env: Map<String, String> = emptyMap(), onLine: (String) -> Unit = {}) {
        val r = ProcessRunner.run(listOf(tool.path) + args, env = env, idleLimitMs = 180_000, pollMs = 5_000, onLine = onLine)
        check(r.exit == 0) { "Unity tools failed (${args[0]}): " + r.output.lines().filter { it.isNotBlank() }.takeLast(4).joinToString(" / ") }
    }

    /**
     * Adds OpenGL ES 3 programs to the Direct3D 11-only shaders of [UnitySpec.gles3] (the patcher's gles3 command, as
     * scripts/unity_gles3.py does it on a PC), one file at a time so progress can be shown.
     */
    private suspend fun convertShaders(spec: UnitySpec, data: File, work: File, progress: (Float?, String) -> Unit) {
        val files = spec.gles3.map { File(data, it) }.filter { it.isFile }
        files.forEachIndexed { i, f ->
            val label = "Converting the game's shaders (${i + 1} of ${files.size})"
            progress(null, label)
            work.deleteRecursively()
            val step = Regex("""translated (\d+) of (\d+)""")
            run("gles3", shaderTool.path, work.path, f.path) { line ->
                step.find(line)?.let { m ->
                    val (done, total) = m.destructured
                    progress(done.toFloat() / total.toFloat(), "$label: $done of $total")
                }
            }
        }
        work.deleteRecursively()
    }

    /** One of PortHub's own unity-runner add-ons (akplayer, androidinput), shipped in PortHub's assets. */
    private fun assetFile(name: String): File {
        val f = File(context.filesDir, "unity/$name")
        f.parentFile?.mkdirs()
        context.assets.open("unity/$name").use { i -> f.outputStream().use { i.copyTo(it) } }
        return f
    }

    /** Copies the game's bundles (and [UnitySpec.streamingExtras]) to shared storage; unchanged files are skipped. */
    private suspend fun copyStreaming(game: File, dest: File, spec: UnitySpec, progress: (Float?, String) -> Unit) {
        val src = File(game, "StreamingAssets")
        val files = if (src.isDirectory) src.walkTopDown().filter { it.isFile }.toList() else emptyList()
        val extras = spec.streamingExtras.map { (from, to) ->
            val f = File(game.parentFile, from).takeIf { it.isFile } ?: File(game, from)
            check(f.isFile) { "$from not found in the download" }
            f to File(dest, to)
        }
        val all = files.map { it to File(dest, it.relativeTo(src).path) } + extras
        val total = all.sumOf { it.first.length() }.coerceAtLeast(1)
        var done = 0L
        for ((from, to) in all) {
            coroutineContext.ensureActive()
            if (!(to.exists() && to.length() == from.length() && to.lastModified() >= from.lastModified())) {
                to.parentFile?.mkdirs()
                from.copyTo(to, overwrite = true)
            }
            done += from.length()
            progress(done.toFloat() / total, "Copying the game's bundles: ${done / (1024 * 1024)} of ${total / (1024 * 1024)} MB")
        }
    }

    /**
     * Unity's player classes as dex, converted once per Unity version with d8 and kept next to the player. Desugaring
     * stays on: Unity 2022's classes are Java 11, whose inner classes call each other's private members directly
     * (nestmates), which Android rejects (IllegalAccessError) unless d8 rewrites those calls.
     */
    private fun unityDex(player: File): File {
        File(player, "classes-unity.dex").delete()   // converted without desugaring by older PortHub builds
        val dex = File(player, "classes-unity-2.dex")
        if (dex.exists()) return dex
        val out = File(player, "d8").apply { deleteRecursively(); mkdirs() }
        D8.run(
            D8Command.builder()
                .addProgramFiles(File(player, "Variations/mono/Release/Classes/classes.jar").toPath())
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
    private suspend fun assemble(out: File, recipe: Recipe, spec: UnitySpec, assets: File, dex: File, properties: String, libs: Map<String, File>) {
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
                            "AndroidManifest.xml" -> put(e.name, ResStrings.rewrite(bytes) { s ->
                                when {
                                    s == TEMPLATE_PACKAGE -> spec.packageName
                                    s.startsWith("$TEMPLATE_PACKAGE.") -> spec.packageName + s.removePrefix(TEMPLATE_PACKAGE)
                                    else -> s
                                }
                            }, store = false)
                            "resources.arsc" -> put(e.name, ResStrings.renameTablePackage(
                                ResStrings.rewrite(bytes) { s -> if (s == TEMPLATE_TITLE) recipe.game ?: recipe.name else s },
                                spec.packageName,
                            ), store = true)
                            else -> put(e.name, bytes, store = e.method == ZipEntry.STORED)
                        }
                    }
                }
            }
            put("classes2.dex", dex.readBytes(), store = false)
            // Read by the template's GameActivity (where the saves folder is).
            put("assets/porthub.properties", properties.toByteArray(Charsets.UTF_8), store = false)
            for ((name, f) in libs) put("lib/armeabi-v7a/$name", f.readBytes(), store = false)
            val root = File(assets, "bin")
            for (f in root.walkTopDown().filter { it.isFile }) {
                coroutineContext.ensureActive()
                val name = "assets/bin/" + f.relativeTo(root).invariantSeparatorsPath
                val e = ZipEntry(name)
                storedEntry(e, f.length(), crc(f), counter.count, name)
                zip.putNextEntry(e)
                f.inputStream().use { it.copyTo(zip, 1 shl 16) }
                zip.closeEntry()
            }
        }
    }

    /** Makes [e] a stored entry whose data starts on a 4-byte boundary (padding goes in the extra field). */
    private fun storedEntry(e: ZipEntry, size: Long, crc: Long, offset: Long, name: String) {
        e.method = ZipEntry.STORED
        e.size = size
        e.compressedSize = size
        e.crc = crc
        val headerEnd = offset + 30 + name.toByteArray(Charsets.UTF_8).size
        val pad = ((4 - headerEnd % 4) % 4).toInt()
        if (pad > 0) e.extra = ByteArray(pad)
    }

    private fun crc(f: File): Long {
        val c = CRC32()
        f.inputStream().use { s -> val b = ByteArray(1 shl 16); while (true) { val n = s.read(b); if (n < 0) break; c.update(b, 0, n) } }
        return c.value
    }

    /** The certificate game apps are signed with, or null before the first build made the key. */
    fun signingCertificate(): ByteArray? =
        KeyStore.getInstance("AndroidKeyStore").apply { load(null) }.getCertificate(KEY_ALIAS)?.encoded

    /** Signs with PortHub's game-signing key, created in Android's keystore on first use (it never leaves the device). */
    private fun sign(unsigned: File, signed: File) {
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

    private class CountingStream(out: OutputStream) : FilterOutputStream(out) {
        var count = 0L
        override fun write(b: Int) { out.write(b); count++ }
        override fun write(b: ByteArray, off: Int, len: Int) { out.write(b, off, len); count += len }
    }

    companion object {
        private const val LIBS = "Variations/mono/Release/Libs/armeabi-v7a/"
        private const val KEY_ALIAS = "porthub-game-signing"
        /** The template APK's placeholder package name and title (tools/unity-runner/template). */
        const val TEMPLATE_PACKAGE = "dev.porthub.unity.template"
        const val TEMPLATE_TITLE = "PortHub game title placeholder"
    }
}
