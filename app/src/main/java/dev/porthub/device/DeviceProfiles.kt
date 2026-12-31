package dev.porthub.device

import android.app.ActivityManager
import android.content.Context
import android.content.pm.PackageManager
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

/** This device's [DeviceProfile], kept between starts, and what the bundled rules say about each recipe on it. */
class DeviceProfiles(private val context: Context, scope: CoroutineScope) {
    private val file = File(context.filesDir, "device.json")
    private val prefs = context.getSharedPreferences("device", Context.MODE_PRIVATE)
    private val lock = Mutex()

    val rules: CompatibilityRules = runCatching {
        context.assets.open("compatibility.json").use { PortJson.decodeFromString(CompatibilityRules.serializer(), it.readBytes().decodeToString()) }
    }.onFailure { Log.e(TAG, "compatibility rules can't be read", it) }.getOrDefault(CompatibilityRules())

    private val _profile = MutableStateFlow(saved() ?: basics())
    val profile: StateFlow<DeviceProfile> = _profile

    /** Counts up whenever [check] may say something else: the device was looked at again, or its graphics drivers changed. */
    val answers = MutableStateFlow(0)

    init {
        // After a system update the old answers may be wrong: ask again, without bothering anyone.
        if (!_profile.value.probed) scope.launch { rescan() }
    }

    private fun saved(): DeviceProfile? = runCatching { PortJson.decodeFromString(DeviceProfile.serializer(), file.readText()) }
        .getOrNull()?.takeIf { it.schema == DeviceProfile.SCHEMA && it.firmware == Build.FINGERPRINT }

    /** What Android itself knows, at once. */
    private fun basics(): DeviceProfile {
        val am = context.getSystemService(ActivityManager::class.java)
        val gles = am.deviceConfigurationInfo.reqGlEsVersion
        val mode = runCatching { context.getSystemService(android.hardware.display.DisplayManager::class.java).getDisplay(0)?.mode }.getOrNull()
        return DeviceProfile(
            manufacturer = Build.MANUFACTURER, model = Build.MODEL, sdk = Build.VERSION.SDK_INT,
            abis = Build.SUPPORTED_ABIS.toList(), firmware = Build.FINGERPRINT,
            soc = if (Build.VERSION.SDK_INT >= 31) Build.SOC_MODEL.takeIf { it != Build.UNKNOWN } else null,
            ramMb = ActivityManager.MemoryInfo().also(am::getMemoryInfo).totalMem shr 20,
            screen = mode?.let { "${maxOf(it.physicalWidth, it.physicalHeight)}x${minOf(it.physicalWidth, it.physicalHeight)} at ${it.refreshRate.toInt()} Hz" },
            webView = runCatching { android.webkit.WebView.getCurrentWebViewPackage()?.let { "${it.packageName} ${it.versionName}" } }.getOrNull(),
            gles = if (gles > 0) "${gles shr 16}.${gles and 0xFFFF}" else null,
            vulkan = declaredVulkan(),
            cpuFeatures = runCatching { cpuFeatures(File("/proc/cpuinfo").readText()) }.getOrDefault(emptyList()),
            pageSize = runCatching { android.system.Os.sysconf(android.system.OsConstants._SC_PAGESIZE) }.getOrNull(),
            schema = DeviceProfile.SCHEMA,
        )
    }

    /** The Vulkan version the maker declares. Absent says little: some devices leave it out. */
    private fun declaredVulkan(): String? = context.packageManager.systemAvailableFeatures
        .firstOrNull { it.name == PackageManager.FEATURE_VULKAN_HARDWARE_VERSION }
        ?.version?.takeIf { it > 0 }?.let { "${it shr 22}.${(it shr 12) and 0x3FF}" }

    suspend fun rescan(): DeviceProfile = lock.withLock {
        withContext(Dispatchers.IO) {
            val vk = probe("vulkan")
            val gl = probe("gles")
            val basics = basics()
            val found = vk["vulkan"]?.firstOrNull()
            fun sampled(key: String) = yesNo(vk, key)
            val profile = basics.copy(
                // A driver the maker declares but the probe can't find isn't proof that games can't either.
                vulkan = when (found) {
                    null -> basics.vulkan
                    DeviceProfile.NONE -> basics.vulkan ?: DeviceProfile.NONE
                    else -> found.split('.').take(2).joinToString(".")
                },
                gpu = vk["vulkan.gpu"]?.firstOrNull() ?: gl["gles.gpu"]?.firstOrNull(),
                vulkanDriver = listOfNotNull(
                    vk["vulkan.driverName"]?.firstOrNull(), vk["vulkan.driverInfo"]?.firstOrNull()?.trim(),
                ).filter { it.isNotBlank() }.joinToString(", ").ifEmpty { vk["vulkan.driver"]?.firstOrNull() },
                glesDriver = gl["gles"]?.firstOrNull(),
                vulkanExtensions = vk["vulkan.extension"].orEmpty().sorted(),
                bc7 = sampled("vulkan.bc7"),
                bc7Srgb = sampled("vulkan.bc7.srgb"),
                bc3 = sampled("vulkan.bc3"),
                bc3Srgb = sampled("vulkan.bc3.srgb"),
                vulkanFeatures = features(vk),
                probed = true,
            )
            runCatching { file.writeText(PortJson.encodeToString(DeviceProfile.serializer(), profile)) }
            Log.i(TAG, "${profile.model}: ${profile.gpu}, Vulkan ${profile.vulkan}, OpenGL ES ${profile.gles}, ${profile.vulkanExtensions.size} extensions")
            _profile.value = profile
            answers.update { it + 1 }
            profile
        }
    }

    /** Runs libgpuprobe.so (tools/gpu-probe) as its own process: a driver that crashes or hangs takes only that down. */
    private suspend fun probe(api: String): Map<String, List<String>> = try {
        val r = ProcessRunner.run(
            listOf(File(context.applicationInfo.nativeLibraryDir, "libgpuprobe.so").path, api), idleLimitMs = 8_000, pollMs = 1_000,
        )
        if (r.exit != 0) Log.w(TAG, "the $api probe ended with ${r.exit}")
        r.output.lines().filter { '=' in it }.groupBy({ it.substringBefore('=') }, { it.substringAfter('=') })
    } catch (e: kotlinx.coroutines.CancellationException) {
        throw e
    } catch (e: Exception) {
        Log.w(TAG, "the $api probe gave no answer", e)
        emptyMap()
    }

    /** The driver the player chose for a game, or null for Android's own. Set by the app, as [DriverRegistry] needs this class first. */
    var driver: (Recipe) -> InstalledDriver? = { null }

    /** This device as [recipe]'s game would see it, with the driver the player chose. */
    fun seenBy(recipe: Recipe): DeviceProfile = profile.value.let { p -> driver(recipe)?.let(p::with) ?: p }

    fun check(recipe: Recipe, release: String? = null) = CompatibilityResolver.check(recipe, seenBy(recipe), rules, release)

    fun runtime(recipe: Recipe, wanted: String? = null) = RuntimeResolver.resolve(recipe, profile.value, rules, wanted)

    // ------------------------------------------------------------- warnings

    private fun warningKey(recipe: Recipe, c: Compatibility) = "warned_${recipe.id}_${(c.unmet + c.advice + profile.value.firmware).hashCode()}"
    /** The player already chose to go on despite exactly these warnings, on this firmware. */
    fun wasWarned(recipe: Recipe, c: Compatibility) = prefs.getBoolean(warningKey(recipe, c), false)
    fun markWarned(recipe: Recipe, c: Compatibility) = prefs.edit().putBoolean(warningKey(recipe, c), true).apply()

    /** The player chose to install this port although its code isn't public. */
    fun acceptedNoSource(recipe: Recipe) = prefs.getBoolean("no_source_${recipe.id}", false)
    fun acceptNoSource(recipe: Recipe) = prefs.edit().putBoolean("no_source_${recipe.id}", true).apply()

    /** Ask before setting up a game that may not work here. */
    var warnings: Boolean
        get() = prefs.getBoolean("warnings", true)
        set(value) = prefs.edit().putBoolean("warnings", value).apply()

    // ----------------------------------------------------------- first setup

    /** The first-run guide was finished or skipped. Kept apart from the app version, so updates never show it again. */
    var setupDone: Boolean
        get() = prefs.getBoolean("setup_done", false)
        set(value) = prefs.edit().putBoolean("setup_done", value).apply()

    /** Set from Settings to open the guide again. */
    val guideRequested = MutableStateFlow(false)

    /** The page the guide was left on, to carry on from there. */
    var setupPage: Int
        get() = prefs.getInt("setup_page", 0)
        set(value) = prefs.edit().putInt("setup_page", value).apply()

    /** What a tester can paste into a bug report. No serial numbers, accounts or game names. */
    fun report(): String = profile.value.let { p ->
        // Qualcomm writes its driver's version as V@0676.42, which would be taken out as an email address.
        fun texture(format: String, supported: Boolean?) = supported?.let { "Vulkan $format sampling: ${if (it) "yes" else "no"}" }
        listOfNotNull(
            "${p.manufacturer} ${p.model}", "Android ${CompatibilityResolver.androidName(p.sdk)} (API ${p.sdk})", p.soc?.let { "Chip: $it" },
            "CPU: ${p.abis.joinToString()}", "32-bit apps: ${if (p.abis.any { "64" !in it }) "yes" else "no"}", "GPU: ${p.gpu ?: "not known"}", "Vulkan: ${p.vulkan ?: "not known"}",
            p.vulkanDriver?.let { "System Vulkan driver: $it" },
            texture("BC7 UNORM", p.bc7), texture("BC7 sRGB", p.bc7Srgb),
            texture("BC3 UNORM", p.bc3), texture("BC3 sRGB", p.bc3Srgb),
            missing(p, rules)?.let { "Vulkan driver lacks: $it" },
            "OpenGL ES: ${p.gles ?: "not known"}", p.glesDriver?.let { "OpenGL ES driver: ${it.replace("V@", "V")}" },
            p.ramMb?.let { "Memory: $it MB" },
            p.screen?.let { "Screen: $it" }, p.webView?.let { "WebView: $it" }, "Firmware: ${p.firmware}",
            "PortHub ${dev.porthub.BuildConfig.VERSION_NAME}",
        ).joinToString("\n")
    }

    internal companion object {
        private const val TAG = "DeviceProfiles"

        /** A yes or no of the graphics probe. Null when it didn't say. */
        fun yesNo(said: Map<String, List<String>>, key: String): Boolean? = when (said[key]?.firstOrNull()) {
            "1" -> true
            "0" -> false
            else -> null
        }

        /** The features the graphics probe listed. Null when it didn't get to the end of the list. */
        fun features(said: Map<String, List<String>>): List<String>? =
            if (yesNo(said, "vulkan.features") == true) said["vulkan.feature"].orEmpty().sorted() else null

        /** What any game asks for and [p]'s Vulkan driver doesn't have. Null: nothing, or not known. */
        fun missing(p: DeviceProfile, rules: CompatibilityRules): String? = (
            p.vulkanFeatures?.let { has -> rules.needs.flatMap { it.features }.filter { it !in has } }.orEmpty() +
                p.vulkanExtensions.takeIf { it.isNotEmpty() }?.let { has -> rules.needs.flatMap { it.extensions }.filter { it !in has } }.orEmpty()
            ).distinct().joinToString().ifEmpty { null }

        /** What every core in /proc/cpuinfo can do. */
        fun cpuFeatures(cpuinfo: String): List<String> = cpuinfo.lines().filter { it.startsWith("Features") }
            .map { it.substringAfter(':').trim().split(' ').filter(String::isNotEmpty).toSet() }
            .reduceOrNull { a, b -> a intersect b }.orEmpty().sorted()
    }
}
