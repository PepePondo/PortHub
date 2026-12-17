package dev.porthub.ports

import dev.porthub.builds.WrongBuildException
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipFile

class PackFolderTest {
    private val source = Files.createTempDirectory("pack").toFile().apply {
        File(this, "audio/sub").mkdirs()
        File(this, "audio/a.bank").writeBytes(ByteArray(3_000_000) { (it * 7).toByte() })
        File(this, "audio/sub/a.toml").writeText("stream = true")
        File(this, "other.txt").writeText("no")
    }
    private val out = File(source, "audio.zip")
    private fun pack(from: String) = DataPlacer.packFolder(
        DataPlacer.planFiles(source, DataSpec("shared")), "audio", out, mapOf("audio/sub/a.toml" to listOf(listOf(from, "stream = false"))),
    )

    @Test fun storesTheFolderWithItsEdits() {
        pack("stream = true")
        ZipFile(out).use { zip ->
            assertEquals(setOf("a.bank", "sub/a.toml"), zip.entries().asSequence().map { it.name }.toSet())
            assertEquals(ZipEntry.STORED, zip.getEntry("a.bank").method)
            assertArrayEquals(File(source, "audio/a.bank").readBytes(), zip.getInputStream(zip.getEntry("a.bank")).readBytes())
            assertEquals("stream = false", zip.getInputStream(zip.getEntry("sub/a.toml")).reader().readText())
        }
    }

    @Test fun refusesAGameThatChanged() {
        assertThrows(WrongBuildException::class.java) { pack("stream = maybe") }
    }
}
