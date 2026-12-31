package dev.porthub.device

import dev.porthub.ports.PortJson
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.intOrNull
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.RandomAccessFile
import java.security.MessageDigest
import java.util.zip.ZipInputStream

/** A Vulkan driver the player added, kept in PortHub's own storage. [id] is the package's SHA-256. */
@Serializable
data class InstalledDriver(
    val id: String,
    val name: String,
    val vendor: String = "",
    val author: String = "",
    val version: String = "",
    val minApi: Int = 0,
    /** The file to load. The others are what it needs. */
    val library: String,
    /** File name to SHA-256. */
    val files: Map<String, String>,
    val bytes: Long,
    /** What the test on this device said. */
    val gpu: String? = null,
    val vulkan: String? = null,
    val info: String? = null,
    /** The firmware it was tested on. A system update can change what it relies on, so it's tested again then. */
    val testedOn: String = "",
    /** What it can do, as in [DeviceProfile]. Null [features]: it was tested before PortHub asked. */
    val features: List<String>? = null,
    val extensions: List<String> = emptyList(),
    val bc7: Boolean? = null,
    val bc3: Boolean? = null,
)

/**
 * A project that makes a driver for a kind of graphics chip, with its source and a licence. PortHub hosts none of it: when the
 * player asks, it gets the newest release from the project's own page.
 */
class DriverSource(
    val name: String, val author: String, val about: String, val repo: String,
    /** The file to take from a release: projects publish others next to it, for other kinds of apps. */
    val asset: String,
    /** The oldest Android its package accepts. */
    val minApi: Int,
    private val chip: Regex,
    /** The chips the project names, by number, with what a player of each has to know. */
    private val chips: Map<Int, String?>,
) {
    val page get() = "https://github.com/$repo"
    /** Whether [d] came from this project, whoever downloaded it. */
    fun made(d: InstalledDriver) = d.author == author

    /** What a player with [gpu] should know first. */
    fun caution(gpu: String?): String? {
        val number = gpu?.let { chip.find(it) }?.groupValues?.get(1)?.toIntOrNull()
        return if (number in chips) chips[number] else "The project doesn't name ${gpu ?: "this chip"}, so it may not work."
    }

    companion object {
        private const val RAYS = "On this chip, leave ray tracing off in games: with this driver it can hang the device."
        private val XCLIPSE = DriverSource(
            "RADV for Xclipse", "JimVulkan", "An open-source driver for Samsung's Xclipse graphics, made from the one Linux uses for AMD graphics.",
            "JimVulkan/radv-xclipse", "^radv-xclipse-[0-9][^/]*\\.zip$", 34, Regex("Xclipse\\s*(\\d+)?", RegexOption.IGNORE_CASE),
            mapOf(920 to null, 530 to null, 940 to null, 540 to null, 550 to null, 950 to RAYS, 960 to RAYS),
        )
        /** For the chip Vulkan calls [gpu], like "Samsung Xclipse 940". */
        fun of(gpu: String?): DriverSource? = listOf(XCLIPSE).firstOrNull { gpu != null && it.chip.containsMatchIn(gpu) }
    }
}

/**
 * The package format of AdrenoTools, which emulators use too: a zip of .so files and a meta.json. Nothing in it is run
 * here. Anything that isn't plainly a driver for this device is refused with the reason.
 */
object DriverPackage {
    const val MOST_FILES = 32
    const val MOST_BYTES = 256L shl 20
    private const val META = "meta.json"
    private const val META_BYTES = 64 shl 10
    private val LIBRARY = Regex("[A-Za-z0-9_][A-Za-z0-9._+@-]{0,100}\\.so")

    /** Unpacks [zip] into [dir], which must be empty, and checks it against this device's Android version, [sdk]. */
    fun unpack(zip: InputStream, id: String, dir: File, sdk: Int): InstalledDriver {
        val files = linkedMapOf<String, String>()
        var meta: JsonObject? = null
        var left = MOST_BYTES
        ZipInputStream(zip).use { z ->
            while (true) {
                val e = z.nextEntry ?: break
                if (e.isDirectory) continue
                val name = e.name
                when {
                    name == META -> {
                        if (meta != null) refuse("It has two descriptions.")
                        val bytes = z.readNBytesCompat(META_BYTES + 1)
                        if (bytes.size > META_BYTES) refuse("Its description is too long.")
                        meta = runCatching { PortJson.parseToJsonElement(bytes.decodeToString()) as JsonObject }.getOrNull() ?: refuse("Its description can't be read.")
                    }
                    // Only files at the top, with plain names: nothing can be written outside [dir].
                    LIBRARY.matches(name) -> {
                        if (files.size == MOST_FILES || name in files) refuse("It has too many files.")
                        val sha = MessageDigest.getInstance("SHA-256")
                        File(dir, name).outputStream().use { out ->
                            val buf = ByteArray(1 shl 16)
                            while (true) {
                                val n = z.read(buf)
                                if (n < 0) break
                                left -= n
                                if (left < 0) refuse("It's too big for a driver.")
                                sha.update(buf, 0, n)
                                out.write(buf, 0, n)
                            }
                        }
                        if (!arm64Library(File(dir, name))) refuse("$name isn't made for 64-bit ARM devices.")
                        files[name] = sha.digest().joinToString("") { "%02x".format(it) }
                    }
                    name.endsWith(".so") -> refuse("It keeps its files in folders.")
                    // A licence or a readme.
                    else -> Unit
                }
            }
        }
        val m = meta ?: refuse("It has no meta.json. PortHub reads the packages made for AdrenoTools.")
        fun text(key: String) = (m[key] as? JsonPrimitive)?.contentOrNull?.filterNot(Char::isISOControl)?.trim()?.take(120).orEmpty()
        fun number(key: String) = (m[key] as? JsonPrimitive)?.let { it.intOrNull ?: it.contentOrNull?.toDoubleOrNull()?.toInt() }
        if (number("schemaVersion") != 1) refuse("It's in a newer format than PortHub knows.")
        val library = text("libraryName")
        if (library !in files) refuse("It doesn't have the driver its description names.")
        val minApi = number("minApi") ?: 0
        if (minApi > sdk) refuse("It needs Android ${CompatibilityResolver.androidName(minApi)}. This device has Android ${CompatibilityResolver.androidName(sdk)}.")
        return InstalledDriver(
            id = id, name = text("name").ifEmpty { library }, vendor = text("vendor"), author = text("author"), version = text("driverVersion"),
            minApi = minApi, library = library, files = files, bytes = MOST_BYTES - left,
        )
    }

    private fun refuse(why: String): Nothing = throw IOException("PortHub can't use this package. $why")

    /** A 64-bit little-endian ELF shared object for AArch64. */
    internal fun arm64Library(f: File): Boolean = RandomAccessFile(f, "r").use { r ->
        val h = ByteArray(20)
        if (r.length() < 64) return false
        r.readFully(h)
        h[0] == 0x7F.toByte() && h[1] == 'E'.code.toByte() && h[2] == 'L'.code.toByte() && h[3] == 'F'.code.toByte() &&
            h[4] == 2.toByte() && h[5] == 1.toByte() && h[16] == 3.toByte() && h[17] == 0.toByte() && h[18] == 0xB7.toByte() && h[19] == 0.toByte()
    }

    /** InputStream.readNBytes came with Android 13. */
    private fun InputStream.readNBytesCompat(most: Int): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        val buf = ByteArray(4096)
        while (out.size() < most) {
            val n = read(buf, 0, minOf(buf.size, most - out.size()))
            if (n < 0) break
            out.write(buf, 0, n)
        }
        return out.toByteArray()
    }
}
