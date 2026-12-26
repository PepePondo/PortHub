package dev.porthub.work

import android.content.Context
import java.io.File

/**
 * What a job needs until it's done: builds, copies of saves, downloads it's about to use. Not in the cache folder, which
 * Android empties whenever space runs low, also in the middle of a build that is what's using the space up.
 */
val Context.workFiles: File get() = File(filesDir, "work").apply { mkdirs() }

object WorkFiles {
    /** Folders of builds. Each build has a folder or files named after its recipe in one of them. */
    private val BUILDS = listOf("unitybuild", "macbuild", "godotbuild", "embed", "home-apps", "restore")
    private const val LEFT = "left-over"

    /**
     * Sets aside what builds left behind when Android stopped PortHub, except apps that are built and wait for their
     * install ([waiting]). Only renames, so it can run before any job starts. Returns what to delete.
     * [roots]: the work folder, and the cache folder, where builds were before.
     */
    fun setAsideLeftOvers(roots: List<File>, waiting: Set<File>): List<File> = roots.map { root ->
        val left = File(root, LEFT)
        for (f in BUILDS.flatMap { File(root, it).listFiles().orEmpty().toList() }.filter { it !in waiting }) {
            left.mkdirs()
            f.renameTo(File(left, "${f.parentFile!!.name}-${f.name}-${System.nanoTime()}"))
        }
        left
    }.filter { it.exists() }
}
