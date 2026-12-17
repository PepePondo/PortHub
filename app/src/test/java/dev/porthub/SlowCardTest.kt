package dev.porthub

import dev.porthub.steam.SlowCard
import okio.Path.Companion.toOkioPath
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.io.File
import java.io.IOException
import java.io.RandomAccessFile

class SlowCardTest {
    private fun temp() = File.createTempFile("slowcard", null).apply { deleteOnExit() }

    @Test fun fillsToTheExactLengthAndKeepsWhatWasThere() {
        val file = temp().apply { writeBytes(byteArrayOf(1, 2, 3)) }
        val length = (17L shl 20) + 7
        val seen = mutableListOf<Long>()
        RandomAccessFile(file, "rw").use { raf -> SlowCard.fill(raf, length) { seen += it } }
        assertEquals(length, file.length())
        assertArrayEquals(byteArrayOf(1, 2, 3, 0), file.inputStream().use { i -> ByteArray(4).also { i.read(it) } })
        assertEquals(3, seen.size)
    }

    @Test fun shortensAFileThatIsTooLong() {
        val file = temp().apply { writeBytes(ByteArray(100)) }
        RandomAccessFile(file, "rw").use { raf -> SlowCard.fill(raf, 10) {} }
        assertEquals(10, file.length())
    }

    @Test fun chunksOutOfOrderStillMakeTheRightFile() {
        val file = temp()
        val data = ByteArray((20 shl 20) + 5) { (it * 31 + it / 999).toByte() }
        val size = 1 shl 20
        val chunks = data.indices.step(size).toList()
        SlowCard.limit(file.parentFile!!) {}.use {
            okio.FileSystem.SYSTEM.openReadWrite(file.toOkioPath()).use { handle ->
                // Neighbours swapped, as two downloads at once do, and the last chunk first.
                (listOf(chunks.last()) + chunks.dropLast(1).chunked(2).flatMap { it.reversed() }).forEach {
                    SlowCard.write(handle, it.toLong(), data, it, minOf(size, data.size - it))
                }
            }
        }
        assertArrayEquals(data, file.readBytes())
    }

    @Test fun stopsWhenTheDownloadDoes() {
        val file = temp()
        RandomAccessFile(file, "rw").use { raf ->
            assertThrows(IOException::class.java) {
                SlowCard.fill(raf, 100L shl 20) { if (it > 0) throw IOException("stopped") }
            }
        }
        assertEquals(8L shl 20, file.length())
    }
}
