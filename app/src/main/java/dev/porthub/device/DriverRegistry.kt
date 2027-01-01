package dev.porthub.device

import android.content.Context
import android.net.Uri
import android.os.Build
import dev.porthub.diagnostics.Log
import dev.porthub.backup.ProcessRunner
import dev.porthub.ports.PortJson
import dev.porthub.ports.Recipe
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.security.MessageDigest

/**
 * The graphics drivers the player added, and which game uses which. Android's own driver is never replaced: a game whose
 * runner can load another one ([Recipe.drivers]) gets a copy for itself over the bridge. A driver is only offered after it
 * did some real work on this device's GPU, in a process of its own.
 */
class DriverRegistry(private val context: Context, private val device: DeviceProfiles, scope: CoroutineScope) {
    private val root = File(context.filesDir, "drivers")
    private val prefs = context.getSharedPreferences("drivers", Context.MODE_PRIVATE)
    private val lock = Mutex()
    private val _installed = MutableStateFlow(read())
    val installed: StateFlow<List<InstalledDriver>> = _installed

    init {
        scope.launch(Dispatchers.IO) { lock.withLock { retest() } }
    }

    /**
     * Any ARM64 device with Android 9 or newer can try to load another Vulkan driver through AdrenoTools;
     * it isn't limited by GPU vendor. Every package is actually tested with libgpuprobe before it's accepted.
     */
    fun supported(profile: DeviceProfile = device.profile.value): Boolean =
        profile.sdk >= 28 && "arm64-v8a" in profile.abis

    private fun read(): List<InstalledDriver> = root.listFiles().orEmpty().mapNotNull { d ->
        runCatching { PortJson.decodeFromString(InstalledDriver.serializer(), File(d, RECORD).readText()) }.getOrNull()
            ?.takeIf { it.id == d.name && it.files.keys.all { f -> File(d, f).isFile } }
    }.sortedBy { it.name.lowercase() }

    private fun reread() {
        val now = read()
        if (now == _installed.value) return
        _installed.value = now
        device.answers.update { it + 1 }
    }

    fun folder(d: InstalledDriver) = File(root, d.id)
    fun usable(d: InstalledDriver) = d.gpu != null && d.testedOn == Build.FINGERPRINT
    fun find(id: String?): InstalledDriver? = installed.value.firstOrNull { it.id == id }
    private fun usable(id: String) = supported() && find(id)?.let(::usable) == true

    // --------------------------------------------------------------- choices

    /** The driver for all games that can use one, or [DriverPolicy.SYSTEM]. */
    var global: String
        get() = prefs.getString(GLOBAL, null)?.takeIf(::usable) ?: DriverPolicy.SYSTEM
        set(value) = put(GLOBAL, value.takeIf { it != DriverPolicy.SYSTEM })

    /** The player's choice for [recipe] alone, or null to follow [global]. */
    fun forGame(recipe: Recipe): String? = prefs.getString(recipe.id, null)?.takeIf { it == DriverPolicy.SYSTEM || usable(it) }
    fun setForGame(recipe: Recipe, id: String?) = put(recipe.id, id)
    private fun put(key: String, id: String?) {
        prefs.edit().apply { if (id == null) remove(key) else putString(key, id) }.apply()
        device.answers.update { it + 1 }
    }

    internal val systemProfile: DeviceProfile get() = device.profile.value
    /** Apps built with a driver cannot replace it through the live runner bridge. */
    internal fun packagedDriver(recipe: Recipe): File? {
        if (dev.porthub.ports.OwnApp.of(recipe)?.driver != true) return null
        val selected = find(DriverPolicy.choose(::usable, perGame = forGame(recipe), global = global)) ?: return null
        return File(folder(selected), selected.library).takeIf { it.isFile }
    }

    fun chosen(recipe: Recipe): InstalledDriver? =
        if (!recipe.drivers) null else find(DriverPolicy.choose(::usable, perGame = forGame(recipe), global = global))

    // ------------------------------------------------------------------ library

    /** Adds the package at [uri], or says in an exception why not. */
    suspend fun add(uri: Uri): InstalledDriver = add { context.contentResolver.openInputStream(uri) }
    suspend fun add(file: File): InstalledDriver = add { file.inputStream() }

    private suspend fun add(open: () -> InputStream?): InstalledDriver = lock.withLock {
        withContext(Dispatchers.IO) {
            check(supported()) { "Other graphics drivers only work on 64-bit ARM devices with Android 9 or newer." }
            val zip = File(context.cacheDir, "driver.zip")
            val part = File(root, PART).apply { deleteRecursively(); mkdirs() }
            try {
                val sha = MessageDigest.getInstance("SHA-256")
                (open() ?: throw IOException("That file can't be opened.")).use { input ->
                    zip.outputStream().use { out ->
                        val buf = ByteArray(1 shl 16)
                        var total = 0L
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            total += n
                            if (total > DriverPackage.MOST_BYTES) throw IOException("That file is too big for a driver.")
                            sha.update(buf, 0, n)
                            out.write(buf, 0, n)
                        }
                    }
                }
                val id = sha.digest().joinToString("") { "%02x".format(it) }
                find(id)?.takeIf(::usable)?.let { return@withContext it }
                val found = zip.inputStream().use { DriverPackage.unpack(it, id, part, Build.VERSION.SDK_INT) }
                val tested = test(found, part) ?: throw IOException("${found.name} doesn't work on this device's ${device.profile.value.gpu ?: "GPU"}, so it wasn't added.")
                File(part, RECORD).writeText(PortJson.encodeToString(InstalledDriver.serializer(), tested))
                part.listFiles().orEmpty().forEach { it.setReadOnly() }
                val to = folder(tested).apply { deleteRecursively() }
                if (!part.renameTo(to)) throw IOException("PortHub couldn't keep the driver.")
                reread()
                tested
            } finally {
                zip.delete()
                part.deleteRecursively()
            }
        }
    }

    /** Forgets [d]. Games that used it go back to the default, or to Android's own driver. */
    suspend fun remove(d: InstalledDriver) = lock.withLock {
        withContext(Dispatchers.IO) {
            prefs.edit().apply { prefs.all.forEach { (k, v) -> if (v == d.id) remove(k) } }.apply()
            folder(d).deleteRecursively()
            reread()
        }
    }

    /** After a system update: what worked before may not now. One that fails stays in the list, but isn't used. Also asks drivers from older versions of PortHub what they can do. */
    private suspend fun retest() {
        for (d in installed.value.filter { it.testedOn != Build.FINGERPRINT || it.gpu != null && it.features == null }) {
            val now = test(d, folder(d)) ?: d.copy(gpu = null, vulkan = null, info = null, testedOn = Build.FINGERPRINT)
            val record = File(folder(d), RECORD)
            record.setWritable(true)
            runCatching { record.writeText(PortJson.encodeToString(InstalledDriver.serializer(), now)) }
        }
        reread()
    }

    /** Has libgpuprobe.so load the driver and use it, in a process that may crash or hang. Null when it doesn't work. */
    private suspend fun test(d: InstalledDriver, dir: File): InstalledDriver? = try {
        val libs = context.applicationInfo.nativeLibraryDir
        val r = ProcessRunner.run(listOf(File(libs, "libgpuprobe.so").path, "driver", dir.path, d.library, libs), idleLimitMs = 12_000, pollMs = 1_000)
        val all = r.output.lines().filter { '=' in it }.groupBy({ it.substringBefore('=') }, { it.substringAfter('=') })
        val said = all.mapValues { it.value.last() }
        Log.i(TAG, "${d.name}: ${said["vulkan.gpu"]}, works ${said["driver.works"]}, loaded ${said["driver.loaded"]}, exit ${r.exit}")
        if (r.exit != 0 || said["driver.works"] != "1") null else d.copy(
            gpu = said["vulkan.gpu"] ?: "GPU", vulkan = said["vulkan"],
            info = listOfNotNull(said["vulkan.driverName"], said["vulkan.driverInfo"]?.trim()).joinToString(", ").ifEmpty { null },
            testedOn = Build.FINGERPRINT,
            features = DeviceProfiles.features(all), extensions = all["vulkan.extension"].orEmpty().sorted(),
            bc7 = DeviceProfiles.yesNo(all, "vulkan.bc7"), bc3 = DeviceProfiles.yesNo(all, "vulkan.bc3"),
        )
    } catch (e: kotlinx.coroutines.CancellationException) {
        throw e
    } catch (e: Exception) {
        Log.w(TAG, "testing ${d.name} failed", e)
        null
    }

    private companion object {
        const val TAG = "DriverRegistry"
        const val RECORD = "driver.json"
        const val PART = "part"
        const val GLOBAL = "global"
    }
}
