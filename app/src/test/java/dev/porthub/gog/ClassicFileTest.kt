package dev.porthub.gog

import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Response
import okhttp3.ResponseBody.Companion.toResponseBody
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class ClassicFileTest {
    @get:Rule val folder = TemporaryFolder()
    private val urls = listOf("https://example.invalid/main.bin")
    private fun sample(path: String = "/DATA/asset", off: Long = 201) = ClassicFile.parse("7",
        Json.parseToJsonElement("""{"path":"$path","offset":$off,"size":3,"hash":"900150983cd24fb0d6963f7d28e17f72","url":"7/main.bin"}""").jsonObject)
    private fun server(body: String, range: String = "bytes 201-203/500") =
        OkHttpClient.Builder().addInterceptor { chain ->
            val r = chain.request()
            assertEquals("bytes=201-203", r.header("Range"))
            assertEquals("identity", r.header("Accept-Encoding"))
            assertNull(r.header("Authorization"))
            Response.Builder().request(r).protocol(Protocol.HTTP_1_1).code(206).message("Partial Content")
                .header("Content-Range",range).body(body.toResponseBody()).build()
        }.build()

    @Test fun downloadsExactlyOneVerifiedRange() {
        val dir = folder.newFolder()
        var received = 0L
        runBlocking { sample().download(dir, server("abc"), urls) { received += it } }
        assertEquals("abc", File(dir, "DATA/asset").readText())
        assertEquals(3L, received)
    }

    @Test fun badDataPreservesExistingFiles() {
        val dir = folder.newFolder()
        val file = File(dir, "DATA/asset")
        file.parentFile!!.mkdirs()
        file.writeText("existing")
        assertThrows(IllegalStateException::class.java) {
            runBlocking { sample().download(dir, server("abd"), urls) {} }
        }
        assertEquals("existing", file.readText())
        assertEquals(listOf("asset"),file.parentFile!!.list()!!.toList())
    }

    @Test fun rejectsUnsafePathsAndOffsets() {
        assertThrows(java.io.IOException::class.java) { sample("/../outside") }
        assertThrows(IllegalStateException::class.java) { sample(off = Long.MAX_VALUE) }
        assertThrows(IllegalStateException::class.java) { sample(off = -1) }
    }
}
