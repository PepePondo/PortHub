package dev.porthub.steam

import java.io.ByteArrayOutputStream
import java.io.OutputStream
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Test

class ManifestFileTest {
    @Test
    fun manySmallWritesReachTheFileAsOne() {
        var writes = 0
        val file = ByteArrayOutputStream()
        val slow = object : OutputStream() {
            override fun write(b: Int) { writes++; file.write(b) }
            override fun write(b: ByteArray, off: Int, len: Int) { writes++; file.write(b, off, len) }
        }
        ManifestFile.inOneGo(slow) { out -> repeat(1000) { out.write(it) } }
        assertEquals(1, writes)
        assertArrayEquals(ByteArray(1000) { it.toByte() }, file.toByteArray())
    }
}
