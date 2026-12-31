package dev.porthub.saves

import java.io.File
import java.io.IOException
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Copies a port's saves aside before PortHub replaces its app or its game files. The copies are in [backups], next to those
 * a sync makes, and are put back the same way ([SaveSync.restore]).
 */
class SaveKeeper(private val backups: File, private val now: () -> Long = System::currentTimeMillis, private val free: (File) -> Long = File::getUsableSpace) {
    enum class Why(val label: String) { UPDATE("before update"), VERSION("before version change"), GOING_BACK("before going back") }

    /** [dir] has the saves as they are now. Not [fresh]: an earlier copy already did, so none was made. */
    data class Kept(val dir: File, val fresh: Boolean)

    /** Copies [files] (path in the backup to file), all or none. Null when there are none. */
    fun keep(files: Map<String, File>, why: Why): Kept? {
        if (files.isEmpty()) return null
        val hashes = files.mapValues { SaveSync.sha1(it.value) }
        list(backups).firstOrNull()?.takeIf { same(it, files, hashes) }?.let { return Kept(it, fresh = false) }
        backups.mkdirs()
        // What a copy that was cut off left behind.
        backups.listFiles { f -> f.name.startsWith(PART) }.orEmpty().forEach { it.deleteRecursively() }
        val bytes = files.values.sumOf { it.length() }
        if (free(backups) < bytes + ROOM) throw IOException("There isn't enough free space")
        val stamp = SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.US).format(Date(now()))
        val part = File(backups, "$PART$stamp")
        try {
            for ((path, file) in files) {
                val to = SaveSync.resolve(part, path)
                to.parentFile?.mkdirs()
                file.copyTo(to)
                to.setLastModified(file.lastModified())
                if (SaveSync.sha1(to) != hashes[path] || SaveSync.sha1(file) != hashes[path]) throw IOException("${file.name} changed while it was copied. Is the game still open?")
            }
            val dir = generateSequence(1) { it + 1 }.map { File(backups, "$stamp ${why.label}" + if (it > 1) " ($it)" else "") }.first { !it.exists() }
            if (!part.renameTo(dir)) throw IOException("The copy couldn't be finished")
            // Only copies of this kind, never one that a sync or an import made.
            list(backups).filter { it.name.substring(minOf(STAMP, it.name.length)).startsWith(" ${why.label}") }.drop(MOST).forEach { it.deleteRecursively() }
            return Kept(dir, fresh = true)
        } finally { part.deleteRecursively() }
    }

    private fun same(dir: File, files: Map<String, File>, hashes: Map<String, String>): Boolean {
        val there = dir.walkTopDown().filter { it.isFile }.associateBy { it.relativeTo(dir).invariantSeparatorsPath }
        return there.keys == files.keys && there.all { (path, f) -> f.length() == files.getValue(path).length() && SaveSync.sha1(f) == hashes[path] }
    }

    companion object {
        // Some Unity games keep profiles beside persistentDataPath, which may hold only crash reports.
        // Preserve the usual parent/child handling when the two folders overlap.
        internal fun unityRoot(persistent: File, synced: File?): File =
            if (synced != null && !synced.startsWith(persistent) && !persistent.startsWith(synced)) synced else persistent

        /** How many copies of each kind are kept. */
        const val MOST = 5
        private const val PART = ".part "
        private const val STAMP = 19
        private const val ROOM = 64L shl 20

        /** The finished backups in [backups], newest first. */
        fun list(backups: File): List<File> = backups.listFiles { f -> f.isDirectory && !f.name.startsWith(".") }.orEmpty().sortedByDescending { it.name }

        /** The files under [from] that may be saves, by their path from [root]. [skip]: folders that hold none. [game]: the game's own files, by lowercase path from [root]. */
        fun find(root: File, from: File, skip: List<File>, exclude: List<String>, game: Set<String>): Map<String, File> =
            from.walkTopDown().onEnter { it !in skip }.filter { it.isFile && !it.name.endsWith(".porthub-part") }
                .associateBy { it.relativeTo(root).invariantSeparatorsPath }
                .filterKeys { path -> path.lowercase() !in game && exclude.none { path.startsWith(it.replace('\\', '/'), ignoreCase = true) } }
    }
}
