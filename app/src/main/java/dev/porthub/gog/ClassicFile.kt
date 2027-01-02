package dev.porthub.gog

import dev.porthub.builds.BuildCheck
import dev.porthub.builds.BuildPaths
import dev.porthub.builds.FileEntry
import java.io.File
import java.io.IOException
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonPrimitive
import okhttp3.OkHttpClient
import okhttp3.Request

internal data class ClassicFile(val file: FileEntry, val offset: Long) {
    companion object {
        fun parse(id: String, item: JsonObject): ClassicFile {
            fun value(key: String) = item.getValue(key).jsonPrimitive.content
            val path = BuildPaths.normalize(value("path"))
            val size = value("size").toLong()
            val start = value("offset").toLong()
            val hash = value("hash").lowercase()
            check(start >= 0 && size >= 0 && start <= Long.MAX_VALUE - size && value("url") == "$id/main.bin")
            check(hash.matches(Regex("[0-9a-f]{32}")))
            return ClassicFile(FileEntry(path, size, "md5:$hash"), start)
        }
    }

    suspend fun download(dir: File, client: OkHttpClient, urls: List<String>, progress: (Long) -> Unit) {
        val out = File(dir, file.path)
        out.parentFile!!.mkdirs()
        val tmp = File.createTempFile("gog", ".part", out.parentFile)
        val job = currentCoroutineContext()
        try {
            tmp.outputStream().buffered().use { sink ->
                var pos = 0L
                val buffer = ByteArray(128 * 1024)
                var failures = 0
                while (pos < file.size) {
                    job.ensureActive()
                    val start = offset + pos
                    val end = start + minOf(file.size - pos, 8L * 1024 * 1024) - 1
                    val request = Request.Builder().url(urls[failures % urls.size])
                        .header("Range", "bytes=$start-$end").header("Accept-Encoding", "identity").build()
                    try {
                        client.newCall(request).execute().use { r ->
                            if (r.code != 206 || r.header("Content-Range")?.substringBefore('/') != "bytes $start-$end")
                                throw IOException("GOG returned HTTP ${r.code} or an unexpected range")
                            val stream = r.body.byteStream()
                            while (offset + pos <= end) {
                                job.ensureActive()
                                val n = stream.read(buffer, 0, minOf(buffer.size.toLong(), end - offset - pos + 1).toInt())
                                if (n <= 0) throw IOException("Incomplete GOG response")
                                sink.write(buffer, 0, n)
                                pos += n
                                progress(n.toLong())
                            }
                        }
                        failures = 0
                    } catch (e: IOException) {
                        if (++failures >= 4) throw IOException("GOG download stopped at ${file.path}. " + e.message?.substringBefore("https://"))
                        delay(failures * 500L)
                    }
                }
            }
            val actual = tmp.inputStream().use { BuildCheck.hash(it, "md5") { job.ensureActive() } }
            check(actual == file.hash) { "GOG checksum mismatch for ${file.path}" }
            job.ensureActive()
            check(tmp.renameTo(out)) { "Could not save ${file.path}" }
        } finally {
            tmp.delete()
        }
    }
}
