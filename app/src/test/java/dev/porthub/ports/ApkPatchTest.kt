package dev.porthub.ports

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream

class ApkPatchTest {
    @get:Rule val tmp = TemporaryFolder()

    private val lib = ByteArray(300_000) { (it % 251).toByte() }
    private val other = "other".toByteArray()

    private fun apk(stored: Boolean = true): File = tmp.newFile().also { f ->
        ZipOutputStream(f.outputStream()).use { z ->
            z.putNextEntry(ZipEntry("classes.dex")); z.write(other); z.closeEntry()
            val e = ZipEntry("lib/arm64-v8a/a.so")
            if (stored) {
                e.method = ZipEntry.STORED; e.size = lib.size.toLong(); e.compressedSize = e.size
                e.crc = CRC32().apply { update(lib) }.value
            }
            z.putNextEntry(e); z.write(lib); z.closeEntry()
        }
    }

    private fun hex(at: Int) = lib.copyOfRange(at, at + 4).joinToString("") { "%02x".format(it) }
    private fun patch(at: Int = 1000, from: String = hex(at), entry: String = "lib/arm64-v8a/a.so") =
        ApkPatch("", entry, listOf(ApkPatch.Change(at.toLong(), from, "1f2003d5", "")))

    @Test fun changesOnlyTheGivenBytesAndLeavesAReadableApk() {
        val f = apk()
        val size = f.length()
        patch().apply(f)
        assertEquals(size, f.length())
        val want = lib.copyOf().also { byteArrayOf(0x1f, 0x20, 0x03, 0xd5.toByte()).copyInto(it, 1000) }
        // ZipFile and the stream reader check the sums in the central directory and the local header.
        ZipFile(f).use { z ->
            val e = z.getEntry("lib/arm64-v8a/a.so")
            assertEquals(CRC32().apply { update(want) }.value, e.crc)
            assertArrayEquals(want, z.getInputStream(e).readBytes())
            assertArrayEquals(other, z.getInputStream(z.getEntry("classes.dex")).readBytes())
        }
        java.util.zip.ZipInputStream(f.inputStream()).use { z -> while (z.nextEntry != null) z.readBytes() }
    }

    @Test fun refusesAnotherVersion() {
        val f = apk()
        val before = f.readBytes()
        assertThrows(IllegalStateException::class.java) { patch(from = "deadbeef").apply(f) }
        assertThrows(IllegalStateException::class.java) { patch(entry = "lib/x86/a.so").apply(f) }
        assertThrows(IllegalStateException::class.java) { ApkPatch("", "lib/arm64-v8a/a.so", listOf(ApkPatch.Change(lib.size - 2L, hex(1000), "1f2003d5", ""))).apply(f) }
        // One wrong change stops the others too.
        assertThrows(IllegalStateException::class.java) { patch().let { it.copy(changes = it.changes + patch(at = 2000, from = "deadbeef").changes) }.apply(f) }
        assertArrayEquals(before, f.readBytes())
    }

    @Test fun putsItsOwnClassesBeforeTheAuthors() {
        val f = apk()
        val mine = "mine, an odd length".toByteArray()
        patch().addDex(f, mine)
        ZipFile(f).use { z ->
            assertArrayEquals(mine, z.getInputStream(z.getEntry("classes.dex")).readBytes())
            assertArrayEquals(other, z.getInputStream(z.getEntry("classes2.dex")).readBytes())
            assertArrayEquals(lib, z.getInputStream(z.getEntry("lib/arm64-v8a/a.so")).readBytes())
            assertEquals(3, z.size())
        }
        // A second round moves both up.
        patch().addDex(f, lib)
        ZipFile(f).use { z ->
            assertArrayEquals(lib, z.getInputStream(z.getEntry("classes.dex")).readBytes())
            assertArrayEquals(mine, z.getInputStream(z.getEntry("classes2.dex")).readBytes())
            assertArrayEquals(other, z.getInputStream(z.getEntry("classes3.dex")).readBytes())
        }
    }

    @Test fun refusesACompressedFile() {
        assertThrows(IllegalStateException::class.java) { patch().apply(apk(stored = false)) }
    }

    /** "latest" would move on to a release the fix doesn't fit, and Set up would stop working. */
    @Test fun fixedPortsArePinnedToTheirRelease() {
        val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        for (r in recipes) r.apk.patch?.let { p ->
            assertTrue(r.id, r.apk.tag !in setOf("latest", "newest", "continuous"))
            assertTrue(r.id, Regex("[0-9a-f]{64}").matches(p.sha256))
            assertTrue(r.id, p.changes.isNotEmpty())
            p.dex?.let { assertTrue(r.id, File("src/main/assets/ports/$it").isFile) }
            for (c in p.changes) assertTrue(r.id, c.from.length == c.to.length && Regex("([0-9a-f]{2})+").matches(c.from + c.to))
        }
    }
}
