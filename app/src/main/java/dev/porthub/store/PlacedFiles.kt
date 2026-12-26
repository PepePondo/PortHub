package dev.porthub.store

import dev.porthub.ports.DataSpec
import java.io.File

/** The game's own files in the folder a port reads, as opposed to what the port or the player put there. */
object PlacedFiles {
    /**
     * Under what paths a setup can have put [paths], a build's files, by [spec]. The game may have been a few folders
     * deeper in the download than in the port's folder. Lower case.
     */
    fun names(paths: Collection<String>, spec: DataSpec): Set<String> {
        val out = HashSet<String>()
        for (path in paths) generateSequence(path.replace('\\', '/')) { it.substringAfter('/', "").ifEmpty { null } }.take(DEPTH).forEach { rel ->
            out += rel
            spec.rename[rel]?.let(out::add)
            spec.folders.forEach { (from, to) -> if (rel.startsWith("$from/", ignoreCase = true)) out += to + rel.substring(from.length) }
        }
        out += spec.pack.values
        spec.zipAs?.let(out::add)
        spec.love?.let { out += it.out }
        return out.flatMapTo(HashSet()) { listOf(it.lowercase(), "$it.part".lowercase()) }
    }

    /** The files under [root] that [names] has, except in [keep] (the saves), unless that's [root] itself or around it. */
    fun find(root: File, names: Set<String>, keep: List<File>): List<File> {
        val saves = keep.filter { it != root && it.startsWith(root) }
        return root.walkTopDown().filter { f ->
            f.isFile && f.relativeTo(root).invariantSeparatorsPath.lowercase() in names && saves.none { f.startsWith(it) }
        }.toList()
    }

    /** Deletes [files], and the folders under [roots] that are empty then. */
    fun delete(files: List<File>, roots: List<File>) {
        files.forEach { it.delete() }
        // File.delete leaves a folder that still has something in it.
        for (root in roots) root.walkBottomUp().filter { it.isDirectory }.forEach { it.delete() }
    }

    private const val DEPTH = 4
}
