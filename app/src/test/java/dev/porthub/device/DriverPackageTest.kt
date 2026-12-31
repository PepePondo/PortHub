package dev.porthub.device

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class DriverPackageTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun elf(bits: Int = 2, type: Int = 3, machine: Int = 0xB7) = ByteArray(128).also {
        byteArrayOf(0x7F, 'E'.code.toByte(), 'L'.code.toByte(), 'F'.code.toByte(), bits.toByte(), 1).copyInto(it)
        it[16] = type.toByte(); it[18] = machine.toByte()
    }
    private fun meta(library: String = "vulkan.so", minApi: String = "27", schema: String = "1") =
        """{"schemaVersion":$schema,"name":"Turnip","vendor":"Mesa","driverVersion":"Vulkan 1.4","minApi":$minApi,"libraryName":"$library"}""".toByteArray()

    private fun zip(vararg files: Pair<String, ByteArray>) = ByteArrayOutputStream().also { out ->
        ZipOutputStream(out).use { z -> for ((n, b) in files) { z.putNextEntry(ZipEntry(n)); z.write(b); z.closeEntry() } }
    }.toByteArray()
    private fun unpack(vararg files: Pair<String, ByteArray>, sdk: Int = 33): Pair<File, InstalledDriver> {
        val dir = tmp.newFolder()
        return dir to DriverPackage.unpack(zip(*files).inputStream(), "id", dir, sdk)
    }
    private fun refused(vararg files: Pair<String, ByteArray>, sdk: Int = 33): String =
        assertThrows(IOException::class.java) { unpack(*files, sdk = sdk) }.message!!

    @Test fun aGoodPackageIsRead() {
        val (dir, d) = unpack("vulkan.so" to elf(), "helper.so" to elf(), "meta.json" to meta(), "LICENSE" to ByteArray(3))
        assertEquals("Turnip", d.name); assertEquals("Mesa", d.vendor); assertEquals("Vulkan 1.4", d.version)
        assertEquals("vulkan.so", d.library); assertEquals(setOf("vulkan.so", "helper.so"), d.files.keys); assertEquals(256, d.bytes)
        assertTrue(d.files.values.all { it.length == 64 })
        assertEquals("only libraries are kept", setOf("vulkan.so", "helper.so"), dir.list()!!.toSet())
    }

    @Test fun nothingIsWrittenOutsideItsFolder() {
        for (name in listOf("../evil.so", "lib/vulkan.so", "/vulkan.so", "..\\evil.so"))
            assertTrue(name, "folders" in refused(name to elf(), "meta.json" to meta()))
        assertEquals("no file got out", emptyList<String>(), tmp.root.walk().filter { it.isFile }.map { it.name }.toList())
    }

    @Test fun otherArchitecturesAreRefused() {
        for (bad in listOf(elf(bits = 1), elf(type = 2), elf(machine = 0x3E), "not a library".toByteArray()))
            assertTrue("64-bit ARM" in refused("vulkan.so" to bad, "meta.json" to meta()))
    }

    @Test fun theDescriptionHasToFit() {
        assertTrue("no meta.json" in refused("vulkan.so" to elf()))
        assertTrue("can't be read" in refused("vulkan.so" to elf(), "meta.json" to "{".toByteArray()))
        assertTrue("too long" in refused("vulkan.so" to elf(), "meta.json" to ByteArray(70_000)))
        assertTrue("newer format" in refused("vulkan.so" to elf(), "meta.json" to meta(schema = "2")))
        assertTrue("its description names" in refused("vulkan.so" to elf(), "meta.json" to meta(library = "other.so")))
        assertTrue("This device has Android" in refused("vulkan.so" to elf(), "meta.json" to meta(minApi = "35")))
    }

    @Test fun tooManyFilesAreRefused() {
        val many = Array(DriverPackage.MOST_FILES + 1) { "l$it.so" to elf() }
        assertTrue("too many" in refused("meta.json" to meta(library = "l0.so"), *many))
    }

    /** The packages the player has, when they're on this computer. */
    @Test fun realPackages() {
        val zips = File("B:/Work/v7/drv/pk").listFiles { f -> f.extension == "zip" }.orEmpty()
        assumeTrue(zips.isNotEmpty())
        for (z in zips) {
            val d = DriverPackage.unpack(z.inputStream(), "id", tmp.newFolder(), 36)
            println("${z.name}: $d")
            assertTrue(d.library in d.files)
            if (d.minApi > 33) assertThrows(IOException::class.java) { DriverPackage.unpack(z.inputStream(), "id", tmp.newFolder(), 33) }
        }
    }

    @Test fun aDriverIsOnlySuggestedForItsOwnChip() {
        assertEquals("RADV for Xclipse", DriverSource.of("Samsung Xclipse 940")?.name)
        for (gpu in listOf("Adreno (TM) 650", "Mali-G68 MC4", null)) assertEquals(null, DriverSource.of(gpu))
    }

    /** The files of v1.9.5 and v1.8.0: the ones for Wayland and desktop Linux aren't for games here. */
    @Test fun onlyTheAndroidPackageOfAReleaseIsTaken() {
        val rx = Regex(DriverSource.of("Samsung Xclipse 940")!!.asset)
        val files = listOf("radv-xclipse-27.0.0-devel-1fb017b.zip", "radv-xclipse-glibc-27.0.0-devel-1fb017b.zip", "radv-xclipse-wayland-27.0.0-devel-1fb017b.zip")
        assertEquals(files.take(1), files.filter { rx.containsMatchIn(it) })
        assertTrue(rx.containsMatchIn("radv-xclipse-27.0.0-devel-269238e.zip"))
    }

    @Test fun aChipsKnownTroubleIsSaidFirst() {
        fun caution(gpu: String) = DriverSource.of(gpu)!!.caution(gpu)
        assertEquals(null, caution("Samsung Xclipse 940"))
        assertTrue(caution("Samsung Xclipse 960")!!.contains("ray tracing"))
        assertTrue(caution("Samsung Xclipse 970")!!.contains("doesn't name"))
        assertTrue(caution("Xclipse")!!.contains("doesn't name"))
    }
}
