package dev.porthub.ports

import android.app.PendingIntent
import dev.porthub.BuildConfig
import android.content.BroadcastReceiver
import android.content.ClipData
import android.content.ContentProvider
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.ParcelFileDescriptor
import androidx.core.net.toUri
import dev.porthub.store.GameFiles
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import java.io.File
import java.io.FileNotFoundException
import java.util.UUID
import java.util.zip.ZipInputStream
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext

/**
 * A port that gets an app of its own without the game inside ("data.mode": "private"). PortHub builds the app from the
 * port's release and a small adapter (tools/furi, tools/dishonored). On its first start the app copies the game into its
 * own storage, reading PortHub's download through [OwnAppFiles], or the player's ZIP. No file access to allow, nothing to pick.
 *
 * A new game needs an entry in [all], a recipe and an adapter; nothing else looks at a game's id.
 */
internal sealed class OwnApp(val recipe: String, val steamApp: Int, val game: String) {
    val packageName = "dev.porthub.$template"
    /** The adapter's APK in PortHub's assets, and the end of the app's package name. */
    abstract val template: String
    /** SHA-256 of the one release the adapter fits. */
    abstract val release: String
    /** Files taken from the adapter, and what they're called in the built app. The port's own classes.dex stays. */
    abstract val adapter: Map<String, String>
    /** The player's ZIP goes to the app as it is, without a copy in PortHub's storage first. */
    open val readsZip: Boolean = false
    open val steamActivity: String? = null
    open val usesBridge: Boolean = false
    open val saveSlots: SlotFormat? = null
    open val bundledBase: String? = null
    open val retainedArchive: String? = null
    open val workspaceBytes: Long = 0
    open suspend fun prepareDriver(
        registry: dev.porthub.device.DriverRegistry, recipe: Recipe, fetch: suspend (ResolvedApk, String) -> File,
    ) {}
    /** The port can load a driver built into its app: the one the player set for all games in Settings. */
    open val driver: Boolean = false

    internal fun checkRelease(apk: File) = check(PortBridge.sha256(apk) == release) { "This isn't the release of the $game port that PortHub was made for." }

    /** What a build is made from: the download's files with their place in the game, or the player's ZIP. */
    class Source(val files: List<Pair<File, String>>, val dir: File, val zip: String?, val zipRoot: String, val bytes: Long, val driver: File?)

    /** The files PortHub writes for the adapter, by name. */
    protected abstract suspend fun describe(ctx: Context, source: Source, progress: (Float?, String) -> Unit): Map<String, ByteArray>

    suspend fun build(ctx: Context, recipe: Recipe, source: Source, builder: EmbedBuilder, progress: (Float?, String) -> Unit): File = withContext(Dispatchers.IO) {
        checkRelease(builder.baseApk(recipe))
        checkPaths(source.files.map { it.second })
        val work = File(ctx.cacheDir, "own-app").apply { deleteRecursively(); mkdirs() }
        try {
            val notes = describe(ctx, source, progress).map { (name, bytes) -> File(work, name).apply { writeBytes(bytes) } to name }
            val parts = mutableMapOf<String, File>()
            if (adapter.isNotEmpty()) ZipInputStream(ctx.assets.open("$template/template.apk")).use { apk ->
                while (true) {
                    val entry = apk.nextEntry ?: break
                    val name = adapter[entry.name] ?: continue
                    parts[name] = File(work, "part-$name").apply { outputStream().use { apk.copyTo(it) } }
                }
            }
            check(parts.size == adapter.size) { "PortHub's part for $game is incomplete." }
            source.driver?.let { parts["lib/arm64-v8a/libvulkan_turnip.so"] = it }
            val assets = if (usesBridge) {
                val host = builder.hostPropertiesText()
                check(host.contains("hostCert=")) { "Could not check PortHub's signature." }
                mapOf("assets/porthub.properties" to (host + "touch=on\n").toByteArray())
            } else emptyMap()
            builder.build(recipe, notes, extraAssets = assets, extraFiles = parts, progress = progress)
        } finally {
            work.deleteRecursively()
        }
    }

    /** Lets the app read the game, for as long as it's open, and tell PortHub when it has its own copy. */
    fun grant(ctx: Context, launch: Intent, zip: String?) {
        val source = if (zip != null) zip.toUri().also { require(it.scheme == "content") } else folder(ctx)
        launch.clipData = ClipData.newRawUri(game, source)
        launch.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        if (zip == null) launch.addFlags(Intent.FLAG_GRANT_PREFIX_URI_PERMISSION)
        launch.putExtra("sourceZip", zip != null)
        if (retainedArchive != null) return // The game reads its archive directly on each launch.
        launch.putExtra("importComplete", PendingIntent.getBroadcast(ctx, steamApp, Intent(ctx, OwnAppImported::class.java).putExtra("app", steamApp),
            PendingIntent.FLAG_ONE_SHOT or PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_CANCEL_CURRENT))
    }

    protected fun folder(ctx: Context): Uri = "content://${ctx.packageName}.game/$steamApp/".toUri()
    internal fun library() = LibraryGame(Store.STEAM, steamApp.toString(), game)

    companion object {
        private val isolated get() = BuildConfig.DEBUG && BuildConfig.APPLICATION_ID == "dev.porthub.rp5qa"
        val all: List<OwnApp> by lazy { listOf(Furi, Dishonored) }
        private val supported by lazy { all + Ffx }
        fun bundledEntries(context: Context): List<Recipe> {
            if (BuildConfig.FFX_SHA256.isEmpty()) return emptyList()
            val signers = PortBridge.signers(context, context.packageName)
            return if (Ffx.acceptsHost(android.os.Build.VERSION.SDK_INT, BuildConfig.FFX_HOST_CERT, signers) &&
                context.assets.list("ffx")?.contains("template.apk") == true) listOf(Ffx.entry) else emptyList()
        }

        fun of(recipe: Recipe): OwnApp? = supported.firstOrNull { it.recipe == recipe.id && recipe.data.mode == "private" }
        fun of(steamApp: Int): OwnApp? = supported.firstOrNull { it.steamApp == steamApp }

        internal fun checkPaths(paths: List<String>) = require(paths.toSet().size == paths.size && paths.all { path ->
            path.none { it == '\\' || it.isISOControl() } && path.split('/').none { it.isEmpty() || it == "." || it == ".." }
        }) { "The game's folder has file names PortHub can't use." }
    }

    /** The launcher keeps the VBF where Steam downloaded it. Separate QA and release game keys. */
    object Ffx : OwnApp(if (isolated) "ffx-hd-qa" else "ffx-hd", 359870, "FINAL FANTASY X HD") {
        override val template get() = if (isolated) "ffxrunner" else "ffxrunner.release"
        internal fun acceptsHost(api: Int, expected: String, signers: List<String>) =
            api >= 31 && expected.length == 64 && signers.singleOrNull() == expected
        override val steamActivity = "com.ffxthor.game.StartActivity"
        override val usesBridge = true
        override val saveSlots = SlotFormat(Regex("ffx_[01][0-9]{2}"), 26880)
        private fun graphics(key: String, label: String) = OptionSpec(key, OptionTab.GRAPHICS, label, "game",
            listOf(ChoiceSpec("game", "Keep current setting"),
                ChoiceSpec("on", "On", flags = mapOf(key to true)),
                ChoiceSpec("off", "Off", flags = mapOf(key to false))))
        override val bundledBase = "ffx/template.apk"
        override val retainedArchive = "data/FFX_Data.vbf"
        override val workspaceBytes = 3L shl 30
        internal fun needsFallback(gpu: String?, vulkan: String?): Boolean =
            gpu != null && Regex("""(?i)\bAdreno(?:\s*\(TM\))?\s+650\b""").containsMatchIn(gpu) &&
                vulkan?.split('.')?.take(2)?.joinToString(".") in setOf("1.0", "1.1", "1.2")
        private val turnip = ResolvedApk(
            "https://github.com/K11MCH1/AdrenoToolsDrivers/releases/download/v26.0.0-rc.01/Turnip_v26.0.0_R1.zip",
            "Turnip_v26.0.0_R1.zip", "26.0.0 R1", "0d39ad9138f394f45fc76b7650cea048445a12955bba694cb17b9df38e1f41ab", 3435114,
        )
        override suspend fun prepareDriver(
            registry: dev.porthub.device.DriverRegistry, recipe: Recipe, fetch: suspend (ResolvedApk, String) -> File,
        ) {
            if (registry.packagedDriver(recipe) != null || registry.forGame(recipe) != null) return
            val system = registry.systemProfile
            if (!needsFallback(system.gpu, system.vulkan)) return
            val archive = fetch(turnip, "The built-in driver on this Adreno 650 lacks Vulkan 1.3. " +
                "Download Mesa Turnip 26.0.0 R1 (3.4 MB) from K11MCH1 on GitHub and select it for this game? " +
                "This leaves the system driver and other games unchanged.")
            try {
                check(PortBridge.sha256(archive) == turnip.sha256) { "Unexpected graphics package. Try again." }
                val tested = registry.add(archive)
                check(registry.usable(tested) && tested.vulkan == "1.3.328")
                check(PortBridge.sha256(File(registry.folder(tested), tested.library)) ==
                    "99091da05b4057f69c2b76de6a7f8078ee84defaef6a7e20f94dbdfe518aadb3")
                registry.setForGame(recipe, tested.id)
            } finally { archive.delete() }
        }
        val required = listOf("FFX.exe", retainedArchive, "msvcp110.dll", "msvcr110.dll",
            "fmod_event.dll", "fmodex.dll", "iggy_w32.dll")
        val entry get() = Recipe(recipe, name = game, game = game, steamAppIds = listOf(steamApp),
            steam = SteamSpec(osArch = null, files = required + "magicFiles/FFX/**"),
            apk = ApkSource(packageName = packageName, tag = "0.2.0-ph4"), data = DataSpec("private", requiredFiles = required),
            embed = EmbedSpec("game"), experimental = true,
            saves = SaveSpec("%WinMyDocuments%SQUARE ENIX/FINAL FANTASY X&X-2 HD Remaster/FINAL FANTASY X/",
                "PortHub/Final Fantasy X/Saves", upload = false),
            settings = SettingsSpec(options = listOf(graphics("porthub_shadows", "Shadows"),
                graphics("porthub_fxaa", "Smooth edges (FXAA)"))),
            notes = "Steam only. Downloads FINAL FANTASY X without X-2. Keep the 20 GB download to play. " +
                "Allow 3 GB more internally for setup. Based on the RetroWave64 open-source Android port. " +
                "Requires Vulkan 1.3 with dynamic rendering. Tested on Adreno 650 with Turnip. Other GPUs may fail. The first launch prepares your game on this device and takes several minutes. " +
                "Go online to verify ownership each time. Allow PortHub file access to keep shared saves. Uninstalling deletes private copies.")
        override val release get() = BuildConfig.FFX_SHA256
        override val adapter = emptyMap<String, String>()
        override val driver get() = true
        override suspend fun describe(ctx: Context, source: Source, progress: (Float?, String) -> Unit): Map<String, ByteArray> {
            check(source.zip == null) { "Use the downloaded Steam files." }
            check(File(source.dir, retainedArchive).length() == 20701622962L &&
                source.files.any { it.second.startsWith("magicFiles/FFX/") }) { "Missing or unsupported Steam files." }
            return emptyMap()
        }
    }

    /** One Steam build only: the port changes the game's code, so the adapter compares every file. */
    object Furi : OwnApp("furi-mak340", 423230, "Furi") {
        override val template get() = "furi"
        override val release = "59c173c1418aa9b51dfcdd7ba92766c8b7e91ee6a144b6ed73c5163269a5258a"
        // Unity finds its resources by package name, so the manifest and the table come together.
        override val adapter = mapOf("AndroidManifest.xml" to "AndroidManifest.xml", "resources.arsc" to "resources.arsc", "classes.dex" to "classes2.dex")
        private const val INDEX = "17f5f14e196671170585a5b53a6d40731dbf2ef403cc0caffae7c9796e382475"

        internal fun checkIndex(index: ByteArray) = require(sha256(index) == INDEX) {
            "The Furi port only works with the unchanged Windows version 1.7.224s from Steam (build 8943087). These files are different."
        }

        override suspend fun describe(ctx: Context, source: Source, progress: (Float?, String) -> Unit): Map<String, ByteArray> {
            val lines = StringBuilder()
            source.files.sortedBy { it.second }.forEachIndexed { i, (file, name) ->
                kotlin.coroutines.coroutineContext.ensureActive()
                if (i % 10 == 0) progress(i.toFloat() / source.files.size, "Checking Furi's files…")
                lines.append(PortBridge.sha256(file)).append(' ').append(name).append('\n')
            }
            return mapOf("index.txt" to lines.toString().toByteArray().also(::checkIndex))
        }
    }

    object Dishonored : OwnApp("dishonored-karasuchan", 205100, "Dishonored") {
        override val template get() = "dishonored"
        override val release = "d7572b4aedccf4508aaba9bafef14d3f5fa9e2b9a0837ada95e72bf0703909c8"
        override val adapter = mapOf("AndroidManifest.xml" to "AndroidManifest.xml", "classes.dex" to "classes3.dex")
        override val readsZip get() = true
        override val driver get() = true

        /** The same files give the same [folderName], so building again doesn't import the game a second time. */
        override suspend fun describe(ctx: Context, source: Source, progress: (Float?, String) -> Unit): Map<String, ByteArray> {
            require(source.zipRoot.none { it.isISOControl() })
            val from = source.zip ?: folder(ctx).toString()
            // Where each file is in the download, its size, and its place in the game.
            val list = source.files.sortedBy { it.second }.joinToString("") { (file, name) ->
                "${file.length()}\t${file.relativeTo(source.dir).invariantSeparatorsPath}\t$name\n"
            }
            return mapOf(
                "source.txt" to "$from\n${source.bytes}\n${folderName(if (source.zip == null) list else "$from\n${source.bytes}")}\n${source.zipRoot}".toByteArray(),
                "files.txt" to list.toByteArray(),
            )
        }

        internal fun folderName(source: String): String = UUID.nameUUIDFromBytes(source.toByteArray()).toString()
    }
}

private fun sha256(bytes: ByteArray) = java.security.MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

/** Read-only view of one game's download, wherever it is. Reached only with the grant [OwnApp.grant] gives to the app PortHub signed. */
class OwnAppFiles : ContentProvider() {
    override fun onCreate() = true

    override fun call(method: String, arg: String?, extras: android.os.Bundle?): android.os.Bundle? {
        if (method !in setOf("slots", "readSlot", "writeSlot")) return super.call(method, arg, extras)
        val ctx = requireNotNull(context)
        val app = arg?.toIntOrNull()?.let { OwnApp.of(it) } ?: throw SecurityException()
        val format = app.saveSlots ?: throw SecurityException()
        val services = dev.porthub.PortHubApp.services
        val caller = callingPackage
        val uri = "content://${ctx.packageName}.game/${app.steamApp}/".toUri()
        if (caller != app.packageName || android.os.Build.VERSION.SDK_INT < 28 ||
            ctx.checkCallingUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) != android.content.pm.PackageManager.PERMISSION_GRANTED)
            throw SecurityException("This app has no game grant.")
        val identity = android.os.Binder.clearCallingIdentity()
        try {
            val cert = services.unityBuilder.signingCertificate() ?: throw SecurityException()
            if (!ctx.packageManager.hasSigningCertificate(caller, cert, android.content.pm.PackageManager.CERT_INPUT_RAW_X509))
                throw SecurityException("This app was not signed by PortHub.")
            val recipe = services.recipes.all.single { it.id == app.recipe }
            if (!services.placer.hasAllFilesAccess()) return android.os.Bundle().apply { putBoolean("privateOnly", true) }
            val dir = requireNotNull(services.placer.savesDir(recipe))
            val store = SharedSlots(dir, format)
            return android.os.Bundle().apply {
                when (method) {
                    "slots" -> putStringArray("names", store.names())
                    "readSlot" -> putByteArray("bytes", store.read(requireNotNull(extras?.getString("name"))))
                    "writeSlot" -> store.replace(requireNotNull(extras?.getString("name")), extras?.getByteArray("expected"),
                        requireNotNull(extras?.getByteArray("bytes")))
                }
            }
        } finally { android.os.Binder.restoreCallingIdentity(identity) }
    }

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r") throw FileNotFoundException("Read only")
        val path = uri.pathSegments
        val app = path.firstOrNull()?.toIntOrNull()?.let { OwnApp.of(it) } ?: throw FileNotFoundException()
        val file = inside(GameFiles(requireNotNull(context)).dir(app.library()), path.drop(1)) ?: throw FileNotFoundException()
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY)
    }

    override fun getType(uri: Uri) = "application/octet-stream"
    override fun query(uri: Uri, projection: Array<out String>?, selection: String?, args: Array<out String>?, order: String?) = null
    override fun insert(uri: Uri, values: ContentValues?) = throw UnsupportedOperationException()
    override fun delete(uri: Uri, selection: String?, args: Array<out String>?) = throw UnsupportedOperationException()
    override fun update(uri: Uri, values: ContentValues?, selection: String?, args: Array<out String>?) = throw UnsupportedOperationException()

    internal companion object {
        /** The file at [path] in [dir], or null for anything that leads out of it. */
        fun inside(dir: File, path: List<String>): File? {
            if (path.isEmpty() || path.any { it.isEmpty() || it == "." || it == ".." || '/' in it || '\\' in it }) return null
            val root = dir.canonicalFile
            return File(root, path.joinToString("/")).canonicalFile.takeIf { it.startsWith(root) && it.isFile }
        }
    }
}

/** The app has its own copy of the game now. Only the app PortHub signed gets the one-shot intent that leads here. */
class OwnAppImported : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val app = OwnApp.of(intent.getIntExtra("app", 0)) ?: return
        val result = goAsync()
        Thread {
            try {
                val game = app.library()
                val files = GameFiles(context)
                val local = files.record(game)?.request?.local == true
                files.markPlaced(game)
                if (local || files.deleteAfterSetup) files.delete(game)
                android.util.Log.i("OwnApp", "${app.game} has its own copy")
            } finally {
                result.finish()
            }
        }.start()
    }
}
