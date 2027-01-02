package dev.porthub.ports

import java.io.File

internal fun unityPartial(dest: File) = File(dest.path + ".part")

/** Neither Unity download resumes. Drop unfinished bytes on cancellation or error.
 * A process kill can skip finally, so the cache screen also counts these paths. */
internal suspend fun withUnityPartial(dest: File, write: suspend (File) -> Unit) {
    val part = unityPartial(dest)
    if (part.exists()) check(part.deleteRecursively()) { "Couldn't clear Unity's interrupted download" }
    try {
        write(part)
    } finally {
        if (part.exists()) part.deleteRecursively()
    }
}
