package dev.porthub.ports

import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Request
import okhttp3.Response
import java.io.File
import java.io.IOException
import java.io.RandomAccessFile
import java.util.concurrent.atomic.AtomicLong

/**
 * Downloads one big file in pieces over several connections. GitHub limits the speed of each connection, so a 500 MB
 * port took about ten minutes over one.
 */
class PartDownload(
    http: OkHttpClient,
    private val pieceSize: Long = 8L shl 20,
    private val smallest: Long = 24L shl 20,
    private val retryDelayMs: Long = 1_000,
) {
    /** HTTP/2 would send every piece over one shared connection, and gain nothing. */
    private val http = http.newBuilder().protocols(listOf(Protocol.HTTP_1_1)).build()

    private class Source(val size: Long, val etag: String?)

    /**
     * Writes [url] to [out], reporting the bytes done and the total. False when the file is small or the server can't
     * send pieces: nothing is downloaded then, and the caller fetches it in one go.
     */
    suspend fun fetch(url: String, out: File, onProgress: (Long, Long) -> Unit): Boolean {
        val source = probe(url) ?: return false
        if (source.size < smallest) return false
        RandomAccessFile(out, "rw").use { it.setLength(source.size) }
        val next = AtomicLong(0)
        val done = AtomicLong(0)
        coroutineScope {
            List(CONNECTIONS) {
                async {
                    while (true) {
                        val from = next.getAndAdd(pieceSize)
                        if (from >= source.size) break
                        piece(url, source, out, from, minOf(from + pieceSize, source.size)) { n -> onProgress(done.addAndGet(n), source.size) }
                    }
                }
            }.awaitAll()
        }
        return true
    }

    private fun probe(url: String): Source? = open(url, "bytes=0-0", null).use { r ->
        if (r.code != 206) return null
        val size = r.header("Content-Range")?.substringAfterLast('/')?.toLongOrNull() ?: return null
        Source(size, r.header("ETag")?.takeUnless { it.startsWith("W/") })
    }

    /** Fetches [start] until [end]. A dropped connection carries on from the last byte that arrived. */
    private suspend fun piece(url: String, source: Source, out: File, start: Long, end: Long, onBytes: (Long) -> Unit) {
        val job = currentCoroutineContext()
        var at = start
        var failures = 0
        RandomAccessFile(out, "rw").use { file ->
            while (at < end) {
                val before = at
                try {
                    // If-Range: a file replaced halfway is sent whole (200) instead of being mixed with the old one.
                    open(url, "bytes=$at-${end - 1}", source.etag).use { r ->
                        if (r.code != 206 || r.header("Content-Range")?.startsWith("bytes $at-") != true)
                            throw IOException("Download failed: HTTP ${r.code}")
                        val input = r.body.byteStream()
                        val buf = ByteArray(128 * 1024)
                        file.seek(at)
                        while (at < end) {
                            job.ensureActive()
                            val n = input.read(buf, 0, minOf(buf.size.toLong(), end - at).toInt())
                            if (n < 0) throw IOException("The download stopped early")
                            file.write(buf, 0, n)
                            at += n
                            onBytes(n.toLong())
                        }
                    }
                } catch (e: IOException) {
                    job.ensureActive()
                    failures = if (at > before) 1 else failures + 1
                    if (failures > RETRIES) throw e
                    delay(retryDelayMs * failures)
                }
            }
        }
    }

    private fun open(url: String, range: String, etag: String?): Response {
        val request = Request.Builder().url(url).header("Range", range).apply { if (etag != null) header("If-Range", etag) }
        val r = http.newCall(request.build()).execute()
        // OkHttp may follow a redirect from HTTPS to HTTP.
        if (!r.request.url.isHttps) {
            r.close()
            throw InsecureDownloadException(r.request.url.toString())
        }
        return r
    }

    private companion object {
        const val CONNECTIONS = 8
        const val RETRIES = 4
    }
}

/** The server sent the download on to a plain HTTP address. */
class InsecureDownloadException(val url: String) : IllegalStateException("Not downloading over plain HTTP: $url")
