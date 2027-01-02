package dev.porthub.device

import dev.porthub.ports.Recipe
import kotlinx.serialization.Serializable

/**
 * What PortHub knows about this device. Null means not known, which is never treated as "doesn't have it". Nothing here
 * identifies the device or its owner, and it's only stored on the device.
 */
@Serializable
data class DeviceProfile(
    val manufacturer: String,
    val model: String,
    val sdk: Int,
    val abis: List<String>,
    val soc: String? = null,
    /** Android's build fingerprint: it changes with every system update, which may bring a new graphics driver. */
    val firmware: String = "",
    val ramMb: Long? = null,
    val screen: String? = null,
    val webView: String? = null,
    /** "3.2" */
    val gles: String? = null,
    val gpu: String? = null,
    /** "1.1", or [NONE] when the device has no Vulkan driver at all. */
    val vulkan: String? = null,
    val vulkanDriver: String? = null,
    val vulkanExtensions: List<String> = emptyList(),
    /** Whether the system Vulkan driver can sample BC7 UNORM textures. Null means unknown. */
    val bc7: Boolean? = null,
    /** What every core can do, in Linux's names ("i8mm"). Empty: not known. */
    val cpuFeatures: List<String> = emptyList(),
    /** The graphics probe has run, whether or not the drivers answered. */
    val probed: Boolean = false,
    /** [SCHEMA] when made by this version. Not the default: PortJson leaves defaults out, and old files must not pass for new. */
    val schema: Int = 0,
    /** Additional texture formats for the hardware report. They don't decide which game files to install. */
    val bc7Srgb: Boolean? = null,
    val bc3: Boolean? = null,
    val bc3Srgb: Boolean? = null,
    val glesDriver: String? = null,
    /** The core features the Vulkan driver has, in Vulkan's names ("shaderClipDistance"). Null: not known. */
    val vulkanFeatures: List<String>? = null,
    /** Bytes in a memory page: 4096, or 16384 on some newer devices. */
    val pageSize: Long? = null,
) {
    /** This device as a game sees it that uses [driver] instead of Android's own. */
    fun with(driver: InstalledDriver) = copy(
        gpu = driver.gpu ?: gpu, vulkan = driver.vulkan?.split('.')?.take(2)?.joinToString(".") ?: vulkan,
        vulkanDriver = driver.name, vulkanExtensions = driver.extensions, vulkanFeatures = driver.features,
        bc7 = driver.bc7, bc3 = driver.bc3, bc7Srgb = null, bc3Srgb = null,
    )

    /** Whether the Vulkan driver can read a texture format of [NeedRule.textures]. Null: not known. */
    fun reads(texture: String): Boolean? = when (texture) { "BC7" -> bc7; "BC3" -> bc3; else -> null }

    companion object {
        const val SCHEMA = 5
        const val NONE = "none"
    }
}

/** What a port's release needs, read from its APK (tools/port_needs.py). */
@Serializable
data class PortNeeds(
    val release: String,
    val apk: String,
    val minSdk: Int = 1,
    /** CPU types it has native code for; any one will do. Empty: it has none, so it runs on all. */
    val abis: List<String> = emptyList(),
    val gles: String? = null,
    val vulkan: String? = null,
)

/**
 * A need written down by hand. For graphics, [tested] is when PortHub's own runner has it; otherwise it's what the port's
 * page says. [cpu] is a processor feature that [release] was seen to crash without; a later release may not need it.
 * [gpu] is how the graphics chip's name has to start ("Adreno"), as the port's author says.
 *
 * It's about one [recipe], or about every game on a [runner] of ours: "windows", "macos" or "hades". A runner's rule holds
 * for the games added to it later. The Vulkan version says little about what a driver can do, so a rule can also name the
 * [features] and [extensions] it can't do without, and the PC [textures] ("BC7", "BC3") of which it reads any one; without them the runner converts the pictures.
 */
@Serializable
data class NeedRule(
    val recipe: String? = null, val runner: String? = null, val vulkan: String? = null, val gles: String? = null,
    val features: List<String> = emptyList(), val extensions: List<String> = emptyList(), val textures: List<String> = emptyList(),
    val cpu: String? = null, val gpu: String? = null, val release: String? = null, val tested: Boolean = false, val evidence: String,
) {
    fun isFor(r: Recipe) = if (runner != null) runner == runnerOf(r) else recipe == r.id

    companion object {
        val RUNNERS = setOf("windows", "macos", "hades")
        fun runnerOf(r: Recipe): String? = when {
            r.windows != null -> "windows"
            r.macos != null -> "macos"
            r.hadesAudio != null -> "hades"
            else -> null
        }
    }
}

/** Something seen to go wrong with [recipe] on [model]. */
@Serializable
data class IssueRule(val recipe: String, val model: String, val text: String, val evidence: String)

/** [recipe] was set up and played on [model] with that firmware's own driver. */
@Serializable
data class TestedRule(val recipe: String, val model: String, val date: String)

/** assets/compatibility.json. Facts only: what to compare and what to say, nothing that runs. */
@Serializable
data class CompatibilityRules(
    val version: Int = 1,
    val ports: Map<String, PortNeeds> = emptyMap(),
    val needs: List<NeedRule> = emptyList(),
    val issues: List<IssueRule> = emptyList(),
    val tested: List<TestedRule> = emptyList(),
)

enum class Fit(val label: String) {
    TESTED("Played on this model"),
    MEETS("Meets the port's requirements"),
    LIMITED("May not work on this device"),
    UNKNOWN("Not known if it runs on this device"),
    UNFIT("Probably won't run on this device"),
}

/** How a recipe fits a device. [unmet] needs are proven, [advice] isn't. Both only warn: the player can always go on. */
data class Compatibility(val fit: Fit, val unmet: List<String> = emptyList(), val advice: List<String> = emptyList()) {
    val warns: Boolean get() = unmet.isNotEmpty() || advice.isNotEmpty()
}

object CompatibilityResolver {

    /**
     * Checks [recipe] against [device]. A port's needs are only certain for the release they were read from: pass the
     * [release] about to be installed to have them block. Without it, or with another release, they're advice.
     */
    fun check(recipe: Recipe, device: DeviceProfile, rules: CompatibilityRules, release: String? = null): Compatibility {
        val unmet = mutableListOf<String>()
        val advice = mutableListOf<String>()
        var known = false
        var unknown = false

        fun graphics(name: String, need: String?, have: String?, certain: Boolean, source: String) {
            if (need == null) return
            known = true
            when {
                have == null -> unknown = true
                have == DeviceProfile.NONE -> (if (certain) unmet else advice) += "Needs $name $need$source. This device has no $name driver."
                !atLeast(have, need) -> (if (certain) unmet else advice) += "Needs $name $need$source. This device has $name $have."
            }
        }

        rules.ports[recipe.id]?.takeIf { recipe.apk.repo != null }?.let { port ->
            known = true
            val certain = release == port.release || release == null && fixed(recipe.apk.tag) && recipe.apk.tag == port.release
            val source = if (certain) "" else " (as of release ${port.release})"
            val out = if (certain) unmet else advice
            if (device.sdk < port.minSdk) out += "Needs Android ${androidName(port.minSdk)}$source. This device has Android ${androidName(device.sdk)}."
            if (port.abis.isNotEmpty() && port.abis.none { it in device.abis }) {
                out += "Made for ${port.abis.joinToString(" or ", transform = ::cpuName)} devices$source. This one is ${cpuName(device.abis.firstOrNull().orEmpty())}."
            }
            graphics("OpenGL ES", port.gles, device.gles, certain, source)
            graphics("Vulkan", port.vulkan, device.vulkan, certain, source)
        }
        // Games PortHub builds itself: what its own tools and the game's engine need.
        val built = recipe.unity != null || recipe.desktop != null || recipe.godot != null
        if (built) {
            known = true
            if ("arm64-v8a" !in device.abis) unmet += "PortHub builds this game with tools for 64-bit ARM devices. This one is ${cpuName(device.abis.firstOrNull().orEmpty())}."
            else recipe.unity?.player?.abi?.let { abi ->
                if (abi !in device.abis) unmet +=
                    if (abi == "armeabi-v7a") "This game runs on a 32-bit engine, and Android on this device only runs 64-bit apps."
                    else "The game's engine is ${cpuName(abi)} code, which this device can't run."
            }
            if (recipe.windows != null) {
                // Its picture is drawn on a layer that Android 12 brought, and DXVK needs Vulkan 1.1.
                if (device.sdk < 31) unmet += "Needs Android 12. This device has Android ${androidName(device.sdk)}."
                graphics("Vulkan", "1.1", device.vulkan, certain = true, source = "")
            }
            recipe.godot?.let { godot ->
                // GodotBuilder sets the compatibility renderer for games that opt into OpenGL.
                if (godot.opengl) graphics("OpenGL ES", "3.0", device.gles, certain = true, source = "")
                else graphics("Vulkan", "1.0", device.vulkan, certain = true, source = "")
            }
            if (!recipe.unity?.gles3.isNullOrEmpty()) graphics("OpenGL ES", "3.0", device.gles, certain = true, source = "")
        }
        if (recipe.hadesAudio != null) {
            known = true
            if ("arm64-v8a" !in device.abis) unmet += "Hades needs a 64-bit ARM device. This one is ${cpuName(device.abis.firstOrNull().orEmpty())}."
            if (device.sdk < 31) unmet += "Hades needs Android 12 to show its picture again after leaving the game. This device has Android ${androidName(device.sdk)}."
            graphics("Vulkan", "1.1", device.vulkan, certain = true, source = "")
            if (device.pageSize != null && device.pageSize != 4096L) unmet += "Hades' sound libraries are made for memory pages of 4 KB. This device has ${device.pageSize / 1024} KB ones."
        }
        rules.needs.filter { it.isFor(recipe) }.forEach { n ->
            val source = if (n.tested) "" else " (says the port's page)"
            graphics("Vulkan", n.vulkan, device.vulkan, n.tested, source)
            graphics("OpenGL ES", n.gles, device.gles, n.tested, source)
            val out = if (n.tested) unmet else advice
            val driver = "This device's graphics driver" + device.gpu?.let { " ($it)" }.orEmpty()
            val other = if (recipe.drivers && device.sdk >= 28 && "arm64-v8a" in device.abis) " Another graphics driver, added in Settings, may help." else ""
            if (n.features.isNotEmpty() || n.extensions.isNotEmpty()) {
                known = true
                val lacks = mutableListOf<String>()
                // Every driver that draws on the screen has an extension, so an empty list means nobody asked.
                if (device.vulkanFeatures == null && n.features.isNotEmpty() || device.vulkanExtensions.isEmpty() && n.extensions.isNotEmpty()) unknown = true
                device.vulkanFeatures?.let { has -> lacks += n.features.filter { it !in has } }
                device.vulkanExtensions.takeIf { it.isNotEmpty() }?.let { has -> lacks += n.extensions.filter { it !in has } }
                if (lacks.isNotEmpty()) out += "$driver lacks what this game asks for, so it probably won't start: ${lacks.joinToString()}.$other"
            }
            if (n.textures.isNotEmpty()) {
                known = true
                val reads = n.textures.map(device::reads)
                if (true !in reads) {
                    if (null in reads) unknown = true
                    else advice += "$driver can't read this game's pictures as they are, so they're converted while it loads. That takes longer and more memory, and the game may run slowly.$other"
                }
            }
            if (n.gpu != null) {
                known = true
                val chip = device.gpu
                if (chip == null) unknown = true
                else if (!chip.contains(n.gpu, ignoreCase = true)) {
                    advice += "Its author made it for ${n.gpu} graphics chips. This device has $chip."
                }
            }
            if (n.cpu != null) {
                known = true
                if (device.cpuFeatures.isEmpty()) unknown = true
                else if (n.cpu !in device.cpuFeatures) {
                    advice += "Release ${n.release} crashes on processors without ${n.cpu}, like this device's. A newer release may fix it."
                }
            }
        }
        val issues = rules.issues.filter { it.recipe == recipe.id && it.model.equals(device.model, ignoreCase = true) }.map { it.text }
        advice += issues

        val fit = when {
            unmet.isNotEmpty() -> Fit.UNFIT
            advice.isNotEmpty() -> Fit.LIMITED
            // The tests were with the recipe's own player.
            recipe.unity?.runtime == null && rules.tested.any { it.recipe == recipe.id && it.model.equals(device.model, ignoreCase = true) } -> Fit.TESTED
            known && !unknown -> Fit.MEETS
            else -> Fit.UNKNOWN
        }
        return Compatibility(fit, unmet.distinct(), advice.distinct())
    }

    /** Whether a release [tag] names one version. "latest" and "continuous" move on, and so does what they need. */
    private fun fixed(tag: String) = tag.any { it.isDigit() }

    internal fun atLeast(have: String, need: String): Boolean {
        fun parts(v: String) = v.split('.').map { it.toIntOrNull() ?: 0 }.let { it.getOrElse(0) { 0 } to it.getOrElse(1) { 0 } }
        val (h, n) = parts(have) to parts(need)
        return h.first > n.first || h.first == n.first && h.second >= n.second
    }

    fun androidName(sdk: Int): String = when (sdk) {
        in 33..Int.MAX_VALUE -> (sdk - 20).toString()
        32 -> "12L"; 31 -> "12"; 30 -> "11"; 29 -> "10"; 28 -> "9"; 27 -> "8.1"; 26 -> "8"
        else -> "7 or older"
    }

    fun cpuName(abi: String): String = when (abi) {
        "arm64-v8a" -> "64-bit ARM"; "armeabi-v7a", "armeabi" -> "32-bit ARM"; "x86_64" -> "64-bit Intel"; "x86" -> "32-bit Intel"
        else -> abi.ifEmpty { "an unknown type" }
    }
}

/** Which graphics driver a game uses. Only Android's own works so far; a runner that can load others adds them. */
object DriverPolicy {
    const val SYSTEM = "system"

    /**
     * The first of these that can be used: what the game can't do without, the player's choice for the game, a tested
     * recommendation, the player's choice for all games, the port's own default. Else Android's driver, always.
     */
    fun choose(
        usable: (String) -> Boolean, required: String? = null, perGame: String? = null, recommended: String? = null,
        global: String? = null, portDefault: String? = null,
    ): String = listOfNotNull(required, perGame, recommended, global, portDefault).firstOrNull { it == SYSTEM || usable(it) } ?: SYSTEM
}
