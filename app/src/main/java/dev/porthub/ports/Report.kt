package dev.porthub.ports

import java.io.File
import java.io.RandomAccessFile

/** The end of [file], at most [max] bytes of it, from a whole line on. */
internal fun logTail(file: File, max: Int = 256 * 1024): String = RandomAccessFile(file, "r").use { f ->
    val size = f.length()
    val bytes = ByteArray(minOf(size, max.toLong()).toInt())
    f.seek(size - bytes.size)
    f.readFully(bytes)
    val text = String(bytes, Charsets.UTF_8)
    if (size > max) text.substringAfter('\n') else text
}

private val steamId = Regex("""(?<!\d)7656119\d{10}(?!\d)""")
private val email = Regex("""[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}""")

/** [text] without Steam ids and email addresses, which games like to write to their logs. */
internal fun withoutAccounts(text: String): String = text.replace(steamId, "[Steam id]").replace(email, "[email]")
