package dev.porthub.steam

import android.util.Log
import `in`.dragonbra.javasteam.depotdownloader.DepotDownloader
import `in`.dragonbra.javasteam.depotdownloader.IDownloadListener
import `in`.dragonbra.javasteam.depotdownloader.data.AppItem
import `in`.dragonbra.javasteam.depotdownloader.data.DownloadItem
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.future.await
import kotlinx.coroutines.withContext
import java.io.File
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicLong

/** Downloads a Steam app's depots into a directory (see [dev.porthub.store.GameFiles]). */
class SteamDownloads(private val steam: SteamManager) {

    /** Downloads (or updates/verifies) [appId] into [dir]. [onProgress] gets 0..1 and a status line. Throws on failure. */
    suspend fun download(
        appId: Int,
        dir: File,
        os: String,
        branch: String,
        osArch: String? = "64",
        onProgress: (Float, String) -> Unit,
    ) = withContext(Dispatchers.IO) {
        check(steam.licenses.isNotEmpty()) { "Not signed in to Steam (no licenses yet)" }
        steam.awaitOnline()
        dir.mkdirs()
        // DepotDownloader 1.8.0 pre-allocates files and can record a depot as installed before its
        // chunks land, so an interrupted run leaves zero-filled files that later runs trust (its
        // `verify` flag is an unimplemented TODO). Without that install record it falls back to
        // checking every existing file chunk-by-chunk and re-fetching bad chunks, so drop it.
        File(dir, ".DepotDownloader").deleteRecursively()

        // DepotDownloader reports depot progress as a 0..1 fraction (100 = percent only on its
        // validation path) and cumulative compressed bytes per depot.
        val depotFraction = ConcurrentHashMap<Int, Float>()
        val depotBytes = ConcurrentHashMap<Int, Long>()
        var failure: Throwable? = null
        val lastProgress = AtomicLong(System.currentTimeMillis())
        val lastUiUpdate = AtomicLong(0)
        val started = System.currentTimeMillis()
        steam.lastDownloadError = null

        fun report(force: Boolean = false, status: String? = null) {
            val now = System.currentTimeMillis()
            lastProgress.set(now)
            if (!force && now - lastUiUpdate.get() < 250) return
            lastUiUpdate.set(now)
            val fraction = if (depotFraction.isEmpty()) 0f else depotFraction.values.average().toFloat()
            val mb = depotBytes.values.sum() / 1_048_576.0
            val secs = (now - started) / 1000.0
            val line = status ?: if (mb > 0) "%.0f MB · %.1f MB/s".format(mb, if (secs > 0) mb / secs else 0.0) else "Preparing…"
            onProgress(fraction.coerceIn(0f, 1f), line)
        }

        fun asFraction(v: Float) = if (v > 1f) v / 100f else v

        val listener = object : IDownloadListener {
            override fun onStatusUpdate(message: String) {
                Log.i(TAG, message)
                report(status = message)
            }

            override fun onChunkCompleted(depotId: Int, depotPercentComplete: Float, compressedBytes: Long, uncompressedBytes: Long) {
                depotFraction[depotId] = asFraction(depotPercentComplete)
                depotBytes[depotId] = compressedBytes
                report()
            }

            override fun onFileCompleted(depotId: Int, fileName: String, depotPercentComplete: Float) {
                depotFraction[depotId] = asFraction(depotPercentComplete)
                report()
            }

            override fun onDepotCompleted(depotId: Int, compressedBytes: Long, uncompressedBytes: Long) {
                depotFraction[depotId] = 1f
                depotBytes[depotId] = compressedBytes
                report(force = true)
            }

            override fun onDownloadFailed(item: DownloadItem, error: Throwable) {
                Log.e(TAG, "download failed", error)
                failure = error
            }
        }

        val item = AppItem(
            appId = appId,
            installToGameNameDirectory = false,
            installDirectory = dir.absolutePath,
            branch = branch,
            os = os,
            osArch = osArch,
            language = "english",
        )

        DepotDownloader(
            steamClient = steam.client,
            licenses = steam.licenses,
            // debug = true routes DepotDownloader's internal errors to logcat; without it a failed
            // chunk is swallowed silently.
            debug = true,
            maxDownloads = 8,
            androidEmulation = true,
        ).use { dd ->
            dd.addListener(listener)
            dd.add(item)
            dd.finishAdding()
            // DepotDownloader 1.8.0 waits forever if a chunk fails (its pending counter never drops),
            // so watch for progress ourselves and give up with the last error it logged.
            val completion = dd.getCompletion()
            while (!completion.isDone) {
                delay(2_000)
                if (failure != null) break
                if (System.currentTimeMillis() - lastProgress.get() > STALL_MS) {
                    val why = steam.lastDownloadError?.let { ": $it" } ?: ""
                    throw IllegalStateException("Download stalled (no progress for ${STALL_MS / 1000} s)$why")
                }
            }
            if (failure == null) completion.await()
            dd.removeListener(listener)
        }

        failure?.let { throw it }
        onProgress(1f, "Download complete")
    }

    companion object {
        private const val TAG = "SteamDownloads"
        private const val STALL_MS = 120_000L
    }
}
