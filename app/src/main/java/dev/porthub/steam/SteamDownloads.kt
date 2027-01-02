package dev.porthub.steam

import dev.porthub.diagnostics.Log
import `in`.dragonbra.javasteam.depotdownloader.DepotDownloader
import `in`.dragonbra.javasteam.depotdownloader.IDownloadListener
import `in`.dragonbra.javasteam.depotdownloader.data.AppItem
import `in`.dragonbra.javasteam.depotdownloader.data.DownloadItem
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.future.await
import kotlinx.coroutines.job
import kotlinx.coroutines.withContext
import java.io.File
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicLong
import java.util.concurrent.atomic.AtomicReference

/** Downloads a Steam app's depots into a directory (see [dev.porthub.store.GameFiles]). */
class SteamDownloads(private val steam: SteamManager) {

    /** Downloads (or updates/verifies) [appId] into [dir]. [onProgress] gets 0..1 and a status line. Throws on failure. */
    suspend fun download(
        appId: Int,
        dir: File,
        os: String,
        branch: String,
        osArch: String? = "64",
        depots: List<Int> = emptyList(),
        /** Glob patterns (relative to the game folder) of the only files to download; empty: everything. */
        files: List<String> = emptyList(),
        previousRunCompleted: Boolean = false,
        onReady: () -> Unit,
        /** Gets the game's size and what of it isn't here yet, before the first byte. It throws when that won't fit. */
        onSize: (total: Long, missing: Long) -> Unit = { _, _ -> },
        onProgress: (Float, String) -> Unit,
    ) = withContext(Dispatchers.IO) {
        val priority = steam.depotPriority.start(this)
        try {
            transfer(appId, dir, os, branch, osArch, depots, files, previousRunCompleted, onReady, priority, onSize, onProgress)
        } finally {
            priority.close()
        }
    }

    private suspend fun transfer(
        appId: Int, dir: File, os: String, branch: String, osArch: String?, depots: List<Int>,
        files: List<String>, previousRunCompleted: Boolean, onReady: () -> Unit,
        priority: AutoCloseable, onSize: (Long, Long) -> Unit, onProgress: (Float, String) -> Unit,
    ) {
        val firstLicenses = steam.awaitDownloadReady { onProgress(0f, it) }
        onProgress(0f, "Checking Steam game files…")
        onReady()
        dir.mkdirs()
        // DepotDownloader 1.8.0 pre-allocates files and can record a depot as installed before its
        // chunks land, so an interrupted run leaves zero-filled files that later runs trust (its
        // `verify` flag is an unimplemented TODO). Without that install record it falls back to
        // checking every existing file chunk-by-chunk and re-fetching bad chunks, so drop it, unless
        // PortHub saw the last run finish ([previousRunCompleted]). Then the record is right, and
        // keeping it lets an unchanged game skip the check: re-checking gigabytes reads every chunk
        // into memory (hundreds of MB of garbage a second) and, on files that are no longer there,
        // downloads the whole game again.
        if (!previousRunCompleted) File(dir, ".DepotDownloader").deleteRecursively()

        // Progress is measured from the bytes actually present on disk: DepotDownloader's own percent counts
        // missing/preallocated files while resuming, and can go past 100% before the first chunk is written.
        // An SD card can't tell: exFAT counts a file as written once it has its size, and asking for thousands of
        // files every second is slow there. So what was there at the start and what has arrived since are added up.
        val arrived = ConcurrentHashMap<Int, Long>()
        val finished = ConcurrentHashMap<Int, Long>()
        val atStart = ConcurrentHashMap<String, Long>()
        val card = SlowCard.isCard(dir)
        val depotSizes = ConcurrentHashMap<Int, Long>()
        var failure: Throwable? = null
        // Closing the downloader can report cancelled chunks after a space check stopped it.
        val sizeFailure = AtomicReference<java.io.IOException?>()
        val progressFiles = AtomicReference<List<String>>(emptyList())
        val initialDisk = AtomicLong(0)
        val measuredDisk = AtomicLong(0)
        val lastDiskMeasure = AtomicLong(0)
        val lastProgress = AtomicLong(android.os.SystemClock.elapsedRealtime())
        val lastUiUpdate = AtomicLong(0)
        val firstChunk = AtomicLong(0)
        steam.lastDownloadError = null

        fun report(force: Boolean = false, status: String? = null) {
            val now = android.os.SystemClock.elapsedRealtime()
            lastProgress.set(now)
            val previous = lastUiUpdate.get()
            if (!force && (now - previous < 250 || !lastUiUpdate.compareAndSet(previous, now))) return
            if (force) lastUiUpdate.set(now)
            val total = depotSizes.values.sum()
            if (total > 0) {
                val before = lastDiskMeasure.get()
                if (force || now - before >= 1_000) {
                    if (force || lastDiskMeasure.compareAndSet(before, now)) {
                        measuredDisk.set(
                            if (card) initialDisk.get() + receivedBytes(arrived, finished) else dev.porthub.work.Space.taken(dir, progressFiles.get()),
                        )
                    }
                }
            }
            val taken = measuredDisk.get()
            val fraction = progressFraction(taken, total)
            val mb = taken / 1_048_576.0
            val grownMb = (taken - initialDisk.get()).coerceAtLeast(0L) / 1_048_576.0
            val secs = (now - firstChunk.get()) / 1000.0
            val line = when {
                mb <= 0 || firstChunk.get() == 0L -> status ?: "Preparing download…"
                secs < 1 -> "%.0f MiB downloaded".format(mb)
                else -> "%.0f MiB · %.1f MiB/s".format(mb, grownMb / secs)
            }
            onProgress(fraction, line)
        }

        // Bringing a half-downloaded file of several gigabytes back to size takes minutes on a card, and has to count as progress.
        if (card) SlowCard.prepare(dir)
        if (card) SlowCard.limit(dir) { made ->
            report(status = "Making room on the SD card" + if (made < 1L shl 20) "…" else " · %d MiB".format(made shr 20))
        }.let { limit -> currentCoroutineContext().job.invokeOnCompletion { limit.close() } }

        fun listener(wake: CompletableDeferred<Unit>) = object : IDownloadListener {
            private val folders = java.util.concurrent.atomic.AtomicBoolean()

            override fun onStatusUpdate(message: String) {
                Log.i(TAG, message)
                // Sent for every file. By the first one, all depots' file lists are here and their folders made.
                if (message.startsWith("Allocating file: ") || message.startsWith("Validating: ")) synchronized(folders) {
                    if (folders.compareAndSet(false, true)) {
                        val listed = SteamBuilds.listed(dir)
                        clearFolders(dir, listed)
                        depotSizes.putAll(SteamBuilds.sizes(dir, files))
                        val wanted = files.map(dev.porthub.ports.DataPlacer::globToRegex)
                        val selected = if (wanted.isEmpty()) listed.toList() else listed.filter { path -> wanted.any { it.matches(path) } }
                        progressFiles.set(selected)
                        val taken = selected.sumOf { path ->
                            dev.porthub.work.Space.taken(dir, listOf(path)).also { if (card && it > 0) atStart[File(dir, path).path] = it }
                        }
                        initialDisk.set(taken)
                        measuredDisk.set(taken)
                        val total = depotSizes.values.sum()
                        try {
                            onSize(total, (total - taken).coerceAtLeast(0))
                        } catch (e: java.io.IOException) {
                            sizeFailure.set(e)
                            wake.complete(Unit)
                        }
                    }
                }
                report(status = message)
            }

            override fun onChunkCompleted(depotId: Int, depotPercentComplete: Float, compressedBytes: Long, uncompressedBytes: Long) {
                if (firstChunk.compareAndSet(0L, android.os.SystemClock.elapsedRealtime())) priority.close()
                // The bytes of this depot so far, not of this chunk.
                arrived.merge(depotId, uncompressedBytes, ::maxOf)
                report()
            }

            // Sent instead of onChunkCompleted for a file's last chunk, so a game of small files may send nothing else.
            override fun onFileCompleted(depotId: Int, fileName: String, depotPercentComplete: Float) {
                if (firstChunk.compareAndSet(0L, android.os.SystemClock.elapsedRealtime())) priority.close()
                if (card) {
                    val file = File(fileName).let { if (it.isAbsolute) it else File(dir, fileName) }
                    finished.merge(depotId, (file.length() - (atStart.remove(file.path) ?: 0L)).coerceAtLeast(0L), Long::plus)
                }
                report()
            }

            override fun onDepotCompleted(depotId: Int, compressedBytes: Long, uncompressedBytes: Long) {
                report(force = true)
            }

            override fun onDownloadFailed(item: DownloadItem, error: Throwable) {
                Log.e(TAG, "download failed", error)
                failure = error
                wake.complete(Unit)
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
            depot = depots,
        )

        // Steam sometimes answers the first app-info request without the depot list, and
        // DepotDownloader then reports that it found no depots; asking again moments later works.
        var stalls = 0
        for (attempt in 1..DEPOT_LIST_ATTEMPTS) {
        var stalled = false
        steam.lastDownloadError = null
        val licenses = if (attempt == 1) firstLicenses else steam.awaitDownloadReady { onProgress(0f, it) }
        failure = null
        // What arrived in the last try is on disk now and gets measured again.
        arrived.clear()
        finished.clear()
        atStart.clear()
        initialDisk.set(0)
        measuredDisk.set(0)
        firstChunk.set(0)
        val wake = CompletableDeferred<Unit>()
        val listener = listener(wake)
        lastProgress.set(android.os.SystemClock.elapsedRealtime())
        DepotDownloader(
            steamClient = steam.client,
            licenses = licenses,
            // debug = true routes DepotDownloader's internal errors to logcat; without it a failed
            // chunk is swallowed silently.
            debug = true,
            maxDownloads = 8,
            // VZipUtil's LZMA windows are capped at four by LzmaWindows (8 MB each), so four decompressions
            // fit the same heap budget and leave LZMA depots (like Blasphemous) from becoming the next cap.
            maxDecompress = if (LzmaWindows.installed()) 4 else 2,
            maxFileWrites = if (card) 1 else 2,
            androidEmulation = true,
        ).use { dd ->
            if (files.isNotEmpty()) onlyFiles(dd, files)
            dd.addListener(listener)
            dd.add(item)
            dd.finishAdding()
            // DepotDownloader 1.8.0 waits forever if a chunk fails (its pending counter never drops),
            // so watch for progress ourselves and give up with the last error it logged.
            val completion = dd.getCompletion()
            // Wake immediately on either completion or failure. The timer only checks for stalls.
            completion.whenComplete { _, _ -> wake.complete(Unit) }
            var room = dir.usableSpace
            while (withTimeoutOrNull(2_000) { wake.await() } == null) {
                // All folders are made before the first file, without a word about it. A slow card takes 0.3 s for each of TUNIC's
                // thousands, longer than the limit even over several tries. Each takes up room, which shows that it's still going.
                if (card && firstChunk.get() == 0L) {
                    val now = dir.usableSpace
                    if (now < room) {
                        lastProgress.set(android.os.SystemClock.elapsedRealtime())
                        onProgress(0f, "Making the game's folders on the SD card…")
                    }
                    room = now
                }
                if (android.os.SystemClock.elapsedRealtime() - lastProgress.get() > STALL_MS) {
                    if (retryStall(attempt, stalls, firstChunk.get() != 0L)) {
                        stalled = true
                        break
                    }
                    val why = steam.lastDownloadError?.let { ": $it" } ?: ""
                    throw IllegalStateException("Download stalled (no progress for ${STALL_MS / 1000} s)$why")
                }
            }
            if (sizeFailure.get() == null && failure == null && !stalled) {
                try {
                    completion.await()
                } catch (e: Exception) {
                    if (e is java.util.concurrent.CancellationException && !e.isSteamTimeout()) throw e
                    failure = e
                }
            }
            dd.removeListener(listener)
        }
        sizeFailure.get()?.let { throw it }
        // Two things can stop a download before its first byte (both seen with RimWorld 1.6): Steam's servers answer 503
        // for the file list of an old build, and making a game's thousands of folders on an SD card (33 ms each) takes
        // longer than the limit. Folders already made stay, so the next try gets past them quickly.
        if (stalled) {
            stalls++
            Log.w(TAG, "nothing downloaded on attempt $attempt, asking Steam again: ${steam.lastDownloadError}")
            failure = null
            onProgress(0f, "This is taking a while, trying again…")
            continue
        }
        val retrySeconds = depotRetrySeconds(attempt, failure?.message, firstChunk.get() != 0L)
        if (retrySeconds != null) {
            Log.w(TAG, "no depot list on attempt $attempt, asking Steam again", failure)
            for (seconds in retrySeconds downTo 1) {
                onProgress(0f, "Waiting for Steam · Retry in ${seconds}s")
                delay(1000L)
            }
            onProgress(0f, "Checking Steam files · Attempt ${attempt + 1} of $DEPOT_LIST_ATTEMPTS")
            lastProgress.set(android.os.SystemClock.elapsedRealtime())
            continue
        }
        // A request inside DepotDownloader that Steam didn't answer in time (JavaSteam cancels it, with no
        // message). Files already written are kept, so another run picks up where this one stopped.
        if (attempt < TIMEOUT_ATTEMPTS && failure?.isSteamTimeout() == true) {
            Log.w(TAG, "Steam request timed out on attempt $attempt, trying again", failure)
            onProgress(0f, "Steam didn't answer in time, trying again…")
            delay(3_000L * attempt)
            continue
        }
        break
        }

        failure?.let { error ->
            // As it is, JavaSteam's cancellation would look like the player stopped the setup.
            if (error.isSteamTimeout()) throw java.io.IOException("Steam didn't answer in time. Try again in a few minutes; what's downloaded is kept.", error)
            // DepotDownloader's wording doesn't say what it looked for, which is what tells a wrong
            // recipe from an account without that build.
            if (error.message?.startsWith("Couldn't find any depots") == true) {
                throw IllegalStateException(
                    "Steam lists no ${osArch?.let { "$it-bit " }.orEmpty()}$os depot of app $appId for this account " +
                        "(branch $branch)", error,
                )
            }
            throw error
        }
        onProgress(1f, "Download complete")
    }

    /**
     * DepotDownloader 1.8.0 can download only the files that match a list (its -filelist option), but JavaSteam's
     * API doesn't expose it: the switch and the patterns are in its private Config, which each item's settings are
     * copied from. Set them there. Fails loudly if a JavaSteam update renames them.
     */
    private fun onlyFiles(dd: DepotDownloader, globs: List<String>) {
        val cfgField = DepotDownloader::class.java.getDeclaredField("config").apply { isAccessible = true }
        val cfg = cfgField.get(dd)
        val c = cfg.javaClass
        c.getDeclaredField("usingFileList").apply { isAccessible = true }.setBoolean(cfg, true)
        val regex = globs.map(dev.porthub.ports.DataPlacer::globToRegex)
        c.getDeclaredField("filesToDownloadRegex").apply { isAccessible = true }.set(cfg, regex)
        Log.i(TAG, "downloading only files matching ${globs.joinToString()}")
    }

    companion object {
        private const val TAG = "SteamDownloads"

        /**
         * Deletes empty folders in [dir] that stand where one of [files] goes. One depot of Fallout 2 lists a folder
         * "master.dat", another the file, and DepotDownloader makes all folders first, so it couldn't write the file.
         */
        internal fun clearFolders(dir: File, files: Collection<String>) {
            val root = dir.canonicalFile
            for (path in files) {
                val f = File(root, path)
                if (f.isDirectory && f.canonicalFile.startsWith(root) && f.canonicalFile != root) f.delete()
            }
        }
        // The first five requests returned no depots during a cold Hades library refresh.
        private const val DEPOT_LIST_ATTEMPTS = 10
        // While a library of 1,962 games was still being read (up to 178 seconds), it took seven.
        private const val TIMEOUT_ATTEMPTS = 10
        private const val STALL_MS = 120_000L
        private const val STALL_RETRIES = 3

        /** Bytes that arrived per depot. The chunk count is cumulative and takes in finished files with the next chunk, so the larger one counts. */
        internal fun receivedBytes(chunks: Map<Int, Long>, files: Map<Int, Long>): Long =
            (chunks.keys + files.keys).sumOf { maxOf(chunks[it] ?: 0L, files[it] ?: 0L) }

        /** Completed fraction from the bytes present in the download folder; 100% is only reported by the success path. */
        internal fun progressFraction(taken: Long, total: Long): Float =
            if (total <= 0) 0f else (taken.toDouble() / total).toFloat().coerceIn(0f, .99f)

        /** Whether a download without progress is worth another try: only before any of the game has arrived. */
        internal fun retryStall(attempt: Int, stalls: Int, started: Boolean): Boolean =
            !started && stalls < STALL_RETRIES && attempt < DEPOT_LIST_ATTEMPTS

        internal fun depotRetrySeconds(attempt: Int, message: String?, started: Boolean): Int? {
            if (started || attempt !in 1 until DEPOT_LIST_ATTEMPTS || message == null) return null
            val missing = message.startsWith("Couldn't find any depots") ||
                (message.startsWith("Depot ") && message.contains(" not listed for app "))
            return if (missing) minOf(2 * attempt, 10) else null
        }
    }
}
