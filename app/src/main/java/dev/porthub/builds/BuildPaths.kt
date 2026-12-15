package dev.porthub.builds

import java.io.File
import java.io.IOException

/** Checks on the file names stores send, which become paths on the device. */
object BuildPaths {

    /**
     * [name] as a path below the game's folder, with forward slashes. Throws when it would land outside that folder
     * (a drive, "..", a NUL), which no store should send.
     */
    fun normalize(name: String): String {
        val path = name.replace('\\', '/').trimStart('/')
        val parts = path.split('/').filter { it.isNotEmpty() && it != "." }
        if (parts.isEmpty() || parts.any { it == ".." } || '\u0000' in path || Regex("^[A-Za-z]:").containsMatchIn(path)) {
            throw IOException("The store's file list has an unsafe path: $name")
        }
        return parts.joinToString("/")
    }

    /** [name] below [dir]; see [normalize]. */
    fun resolve(dir: File, name: String): File = File(dir, normalize(name))

    /** One of the notes GOG adds about a game (goggame-<id>.info), which aren't part of the game. */
    fun isGogNote(path: String) = path.startsWith("goggame-", ignoreCase = true) && '/' !in path

    /**
     * [items] with repeats of the same file dropped. Android's shared storage ignores case, so "Data/a.pak" and
     * "data/A.pak" are one file there: two that differ in content can't both be kept, and the build is refused.
     */
    fun <T> unique(items: List<T>, path: (T) -> String, content: (T) -> Any?): List<T> {
        val seen = LinkedHashMap<String, T>()
        for (item in items) {
            val first = seen.putIfAbsent(path(item).lowercase(), item) ?: continue
            if (content(first) != content(item)) {
                throw IOException("The store lists two different files for ${path(item)}")
            }
        }
        return seen.values.toList()
    }
}
