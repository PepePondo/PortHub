package dev.porthub.ports

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException

class UnityPartialTest {
    @get:Rule val temp = TemporaryFolder()

    @Test fun cancelledPlayerDownloadKeepsThePreviousArchive() {
        val dest = temp.newFile("unity.pkg").apply { writeText("complete") }
        val stale = unityPartial(dest).apply { writeText("interrupted") }
        assertThrows(CancellationException::class.java) {
            runBlocking {
                withUnityPartial(dest) { tmp ->
                    assertFalse(tmp.exists())
                    tmp.writeText("unfinished")
                    throw CancellationException()
                }
            }
        }
        assertFalse(stale.exists())
        assertEquals("complete", dest.readText())
    }

    @Test fun failedLibraryExtractionAndRetry() {
        val dest = File(temp.root, "libraries")
        val other = temp.newFile("another-version.part")
        assertThrows(IOException::class.java) {
            runBlocking {
                withUnityPartial(dest) { tmp ->
                    tmp.mkdirs()
                    File(tmp, "library").writeText("partial")
                    throw IOException("interrupted stream")
                }
            }
        }
        assertFalse(unityPartial(dest).exists())
        runBlocking {
            withUnityPartial(dest) { tmp ->
                tmp.mkdirs()
                File(tmp, "library").writeText("ready")
                assertTrue(tmp.renameTo(dest))
            }
        }
        assertEquals("ready", File(dest, "library").readText())
        assertTrue(other.isFile)
    }
}
