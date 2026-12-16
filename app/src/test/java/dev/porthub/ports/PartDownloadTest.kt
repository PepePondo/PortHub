package dev.porthub.ports

import kotlinx.coroutines.runBlocking
import okhttp3.Interceptor
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Request
import okhttp3.Response
import okhttp3.ResponseBody.Companion.toResponseBody
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.IOException
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicLong
import kotlin.random.Random

class PartDownloadTest {

    @get:Rule val tmp = TemporaryFolder()

    private val data = Random(7).nextBytes(100_003)
    private val url = "https://example.test/port.apk"

    /** A server that answers with [answer], given the request and the range asked for. */
    private fun loader(smallest: Long = 1, answer: (Request, IntRange) -> Response) = PartDownload(
        OkHttpClient.Builder().addInterceptor(Interceptor { chain ->
            val (a, b) = chain.request().header("Range")!!.removePrefix("bytes=").split('-').map { it.toInt() }
            answer(chain.request(), a..b)
        }).build(),
        pieceSize = 10_000, smallest = smallest, retryDelayMs = 0,
    )

    private fun reply(request: Request, code: Int, body: ByteArray, range: IntRange? = null) = Response.Builder()
        .request(request).protocol(Protocol.HTTP_1_1).code(code).message("").header("ETag", "\"v1\"")
        .apply { if (range != null) header("Content-Range", "bytes ${range.first}-${range.last}/${data.size}") }
        .body(body.toResponseBody("application/octet-stream".toMediaType())).build()

    private fun part(request: Request, range: IntRange) = reply(request, 206, data.sliceArray(range), range)

    @Test fun piecesMakeUpTheWholeFile() = runBlocking {
        val out = tmp.newFile()
        val most = AtomicLong()
        val ok = loader { r, range -> part(r, range) }.fetch(url, out) { done, total ->
            assertEquals(data.size.toLong(), total); most.accumulateAndGet(done, ::maxOf)
        }
        assertTrue(ok)
        assertArrayEquals(data, out.readBytes())
        assertEquals(data.size.toLong(), most.get())
    }

    @Test fun aDroppedConnectionCarriesOn() = runBlocking {
        val out = tmp.newFile()
        val dropped = ConcurrentHashMap.newKeySet<Int>()
        val ok = loader { r, range ->
            // Every piece's first answer stops 100 bytes in.
            if (range.last > 0 && range.first % 10_000 == 0 && dropped.add(range.first))
                reply(r, 206, data.sliceArray(range.first..minOf(range.first + 99, range.last)), range)
            else part(r, range)
        }.fetch(url, out) { _, _ -> }
        assertTrue(ok)
        assertEquals(11, dropped.size)
        assertArrayEquals(data, out.readBytes())
    }

    @Test fun aServerThatKeepsFailingEndsTheDownload() {
        val asked = AtomicInteger()
        val failed = runCatching {
            runBlocking {
                loader { r, range -> if (range.last == 0) part(r, range) else { asked.incrementAndGet(); throw IOException("gone") } }
                    .fetch(url, tmp.newFile()) { _, _ -> }
            }
        }
        assertTrue(failed.exceptionOrNull() is IOException)
        assertTrue("asked ${asked.get()} times", asked.get() <= 40)
    }

    @Test fun aFileReplacedHalfwayIsNotMixed() {
        val failed = runCatching {
            runBlocking {
                loader { r, range ->
                    if (range.last == 0) part(r, range)
                    else { assertEquals("\"v1\"", r.header("If-Range")); reply(r, 200, data) }
                }.fetch(url, tmp.newFile()) { _, _ -> }
            }
        }
        assertTrue(failed.exceptionOrNull() is IOException)
    }

    @Test fun smallFilesAndServersWithoutPiecesAreLeftToTheCaller() = runBlocking {
        assertFalse(loader(smallest = 1_000_000) { r, range -> part(r, range) }.fetch(url, tmp.newFile()) { _, _ -> })
        assertFalse(loader { r, _ -> reply(r, 200, data) }.fetch(url, tmp.newFile()) { _, _ -> })
    }

    @Test fun aRedirectToPlainHttpIsRefused() {
        val failed = runCatching {
            runBlocking {
                loader { r, range -> part(r.newBuilder().url("http://example.test/port.apk").build(), range) }
                    .fetch(url, tmp.newFile()) { _, _ -> }
            }
        }
        assertTrue(failed.exceptionOrNull() is InsecureDownloadException)
    }
}
