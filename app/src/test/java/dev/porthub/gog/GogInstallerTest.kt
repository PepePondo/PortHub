package dev.porthub.gog

import dev.porthub.builds.BuildCheck
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FilterInputStream
import java.io.IOException
import java.io.InputStream
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** Made-up installers laid out like GOG's: a shell script, then a zip. */
class GogInstallerTest {
    @get:Rule val tmp = TemporaryFolder()
    private val script = "#!/bin/sh\necho installer\nexit 0\n".repeat(500).toByteArray()
    private val game = mapOf(
        "Game_Data/globalgamemanagers" to ByteArray(300_000) { (it * 7).toByte() },
        "Game_Data/Managed/Assembly-CSharp.dll" to "MZ code ".repeat(9_000).toByteArray(),
        "start.x86_64" to ByteArray(5) { 1 },
        "empty.txt" to ByteArray(0),
    )

    private fun zip(files: Map<String, ByteArray>, stored: Set<String> = emptySet()) = ByteArrayOutputStream().also { out ->
        ZipOutputStream(out).use { z ->
            for ((name, data) in files) {
                val e = ZipEntry(name)
                if (name in stored) { e.method = ZipEntry.STORED; e.size = data.size.toLong(); e.crc = CRC32().apply { update(data) }.value }
                z.putNextEntry(e); z.write(data); z.closeEntry()
            }
        }
    }.toByteArray()

    private fun installer(files: Map<String, ByteArray> = game) = script + zip(
        mapOf("meta/gameinfo" to "x".toByteArray(), "scripts/install.sh" to "rm -rf".toByteArray()) +
            files.mapKeys { GogInstaller.GAME + it.key }, stored = setOf(GogInstaller.GAME + "start.x86_64"),
    )

    private fun reader(data: ByteArray, open: (Long, Long) -> InputStream = { from, n -> ByteArrayInputStream(data, from.toInt(), n.toInt()) }) =
        GogInstaller(data.size.toLong(), open)

    private fun extract(g: GogInstaller, dir: File): Long {
        var read = 0L
        g.batches(g.entries()).forEach { g.extract(it, dir) { n -> read += n } }
        return read
    }

    @Test fun `only the game's files come out, unchanged`() {
        val g = reader(installer()); val dir = tmp.newFolder()
        val read = extract(g, dir)
        for ((name, data) in game) assertArrayEquals(name, data, File(dir, name).readBytes())
        assertEquals(game.keys, dir.walkTopDown().filter { it.isFile }.map { it.relativeTo(dir).invariantSeparatorsPath }.toSet())
        assertEquals("progress adds up", g.entries().sumOf { it.packed }, read)
        for (e in g.entries()) assertEquals(e.file.hash, BuildCheck.hash(File(dir, e.path), "crc32"))
    }

    @Test fun `nearby files share a request`() {
        var requests = 0
        val data = installer()
        val g = reader(data) { from, n -> requests++; ByteArrayInputStream(data, from.toInt(), n.toInt()) }
        val entries = g.entries(); requests = 0
        g.batches(entries).forEach { g.extract(it, tmp.newFolder()) {} }
        assertEquals(1, requests)
    }

    @Test fun `a connection that keeps dropping is picked up where it stopped`() {
        val data = installer(); val dir = tmp.newFolder()
        val g = reader(data) { from, n ->
            object : FilterInputStream(ByteArrayInputStream(data, from.toInt(), n.toInt())) {
                var left = 200_000
                override fun read(b: ByteArray, off: Int, len: Int): Int {
                    if (left <= 0) throw IOException("reset")
                    return super.read(b, off, minOf(len, left)).also { left -= it }
                }
            }
        }
        extract(g, dir)
        for ((name, bytes) in game) assertArrayEquals(name, bytes, File(dir, name).readBytes())
    }

    @Test fun `a damaged file is refused and not left behind`() {
        val data = installer(mapOf("a.bin" to ByteArray(5_000) { it.toByte() }))
        val g = reader(data); val e = g.entries().single()
        val stored = script + zip(mapOf(GogInstaller.GAME + "a.bin" to ByteArray(5_000) { it.toByte() }), setOf(GogInstaller.GAME + "a.bin"))
        val s = reader(stored); val at = s.entries().single()
        stored[at.offset.toInt() + 2_000] = (stored[at.offset.toInt() + 2_000] + 1).toByte()
        val dir = tmp.newFolder()
        assertThrows(IOException::class.java) { s.extract(listOf(at), dir) {} }
        assertTrue(dir.walkTopDown().none { it.isFile })
        assertFalse(e.stored)
    }

    @Test fun `zip64 file lists are read`() {
        val many = (0 until 66_000).associate { "f$it" to ByteArray(0) } + ("last" to "end".toByteArray())
        val entries = reader(installer(many)).entries()
        assertEquals(66_001, entries.size)
        val dir = tmp.newFolder()
        val g = reader(installer(many))
        g.extract(g.entries().filter { it.path == "last" }, dir) {}
        assertEquals("end", File(dir, "last").readText())
    }

    @Test fun `names that leave the game's folder and other files are refused`() {
        assertThrows(IOException::class.java) { reader(installer(mapOf("../../x" to ByteArray(1)))).entries() }
        assertThrows(IOException::class.java) { reader(script).entries() }
        assertThrows(IOException::class.java) { reader(script + zip(mapOf("meta/x" to ByteArray(1)))).entries() }
        val cut = installer().copyOf(script.size + 100_000)
        assertThrows(IOException::class.java) { reader(cut).entries() }
    }
}
