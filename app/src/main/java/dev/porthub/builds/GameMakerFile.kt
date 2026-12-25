package dev.porthub.builds

import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What a GameMaker game's data file says about it. */
data class GameMakerBuild(
    /** The name the game gives itself; null when it has none. */
    val title: String?,
    /** The oldest GameMaker it can be from: versions after 2.0 often still write 2.0. */
    val version: String,
    /** The number of the data format, 17 for everything newer than 2018. */
    val format: Int,
    /**
     * True when the game's code is compiled into its program (YYC), which only runs on the system it was made for. False for
     * bytecode in the data file, which a GameMaker runner can play. Null when the file ends before that shows.
     */
    val compiled: Boolean?,
)

/** Reads data.win: "FORM", then parts of a four-letter name, a size and contents. Only the first bytes of each part are read. */
object GameMakerFile {
    const val NAME = "data.win"
    private const val MAX_PARTS = 80
    private const val MAX_PART = 16L shl 20
    private const val MAX_FUNCTIONS = 100_000
    private const val MAX_NAME = 4096
    private const val WINDOW = 1 shl 16

    /** [file]'s description; null when it isn't a GameMaker data file. */
    fun read(file: File): GameMakerBuild? = runCatching {
        RandomAccessFile(file, "r").use { f ->
            read { at, size ->
                f.seek(at)
                val bytes = ByteArray(size)
                var n = 0
                while (n < size) { val got = f.read(bytes, n, size - n); if (got < 0) break; n += got }
                bytes.copyOf(n)
            }
        }
    }.getOrNull()

    /** The same through [bytes], which gets a position and a size and may return fewer. Positions mostly go up. */
    fun read(bytes: (Long, Int) -> ByteArray): GameMakerBuild? = runCatching {
        val start = bytes(0, 128)
        if (start.size < 20 || word(start, 0) != "FORM" || word(start, 8) != "GEN8") return@runCatching null
        val format = start[GEN8 + 1].toInt() and 0xFF
        val whole = start.size == 128 && format > 9
        val version = if (whole) (0..3).joinToString(".") { int(start, GEN8 + 44 + it * 4).toString() } else "1.0"
        val compiled = runCatching { compiled(bytes, GEN8 + (int(start, 12).toLong() and 0xFFFFFFFFL)) }.getOrNull()
        val title = if (whole) runCatching { string(bytes, int(start, GEN8 + 100).toLong() and 0xFFFFFFFFL) }.getOrNull() else null
        GameMakerBuild(title, version, format, compiled)
    }.getOrNull()

    /** Bytecode is in a part named CODE, before the strings (STRG). A compiled game has none, or an empty one. */
    private fun compiled(bytes: (Long, Int) -> ByteArray, from: Long): Boolean? {
        var at = from
        repeat(MAX_PARTS) {
            val head = bytes(at, 8)
            if (head.size < 8) return null
            val size = int(head, 4).toLong() and 0xFFFFFFFFL
            when (word(head, 0)) {
                "CODE" -> return size <= 4
                "STRG" -> return true
            }
            if (!NAME_OF_PART.matches(word(head, 0))) return null
            at += 8 + size
        }
        return null
    }

    /**
     * The GameMaker functions the code in [file] names, without the game's own scripts; null when they can't be read. The same list
     * tools/gamemaker_check.py makes. A game may name one it never calls.
     */
    fun functions(file: File): Set<String>? = runCatching {
        RandomAccessFile(file, "r").use { f -> functions { at, size -> f.seek(at); ByteArray(size).let { b -> var n = 0; while (n < size) { val got = f.read(b, n, size - n); if (got < 0) break; n += got }; b.copyOf(n) } } }
    }.getOrNull()

    /** The same through [bytes], as in [read]. Positions only go up: what it reads may be packed in a zip. */
    fun functions(bytes: (Long, Int) -> ByteArray): Set<String>? = runCatching {
        val start = bytes(0, 128)
        if (start.size < 20 || word(start, 0) != "FORM" || word(start, 8) != "GEN8") return@runCatching null
        val format = start[GEN8 + 1].toInt() and 0xFF
        var at = GEN8 + (int(start, 12).toLong() and 0xFFFFFFFFL)
        val scripts = ArrayList<Long>()
        repeat(MAX_PARTS) {
            val head = bytes(at, 8)
            if (head.size < 8 || !NAME_OF_PART.matches(word(head, 0))) return@runCatching null
            val size = int(head, 4).toLong() and 0xFFFFFFFFL
            val from = at + 8
            when (word(head, 0)) {
                // A list of positions, then the scripts, which start with the position of their name.
                "SCPT" -> if (size in 4..MAX_PART) {
                    val part = bytes(from, size.toInt())
                    for (i in 1..int(part, 0)) scripts += pointer(part, (pointer(part, i * 4) - from).toInt())
                }
                "FUNC" -> {
                    val counted = format > 14
                    val count = if (counted && size >= 4) int(bytes(from, 4), 0) else (size / 12).toInt()
                    if (count !in 0..MAX_FUNCTIONS) return@runCatching null
                    val part = bytes(if (counted) from + 4 else from, count * 12)
                    val names = strings(bytes, scripts + (0 until count).map { pointer(part, it * 12) })
                    val own = scripts.mapTo(HashSet()) { names[it] }
                    return@runCatching (0 until count).mapNotNullTo(HashSet()) { names[pointer(part, it * 12)] }
                        .filterTo(HashSet()) { it.isNotEmpty() && !it.startsWith("gml_") && !it.startsWith("@@") && it !in own }
                }
                "STRG" -> return@runCatching null
            }
            at = from + size
        }
        null
    }.getOrNull()

    /** The texts at [positions], read in one go from the first to the last. */
    private fun strings(bytes: (Long, Int) -> ByteArray, positions: List<Long>): Map<Long, String> {
        val out = HashMap<Long, String>()
        var from = 0L
        var held = ByteArray(0)
        for (at in positions.distinct().sorted()) {
            val begin = at - 4
            fun need(size: Int) {
                val end = from + held.size
                if (begin >= end) { from = begin; held = bytes(begin, WINDOW) }
                else if (begin + size > end) { held = held.copyOfRange((begin - from).toInt(), held.size) + bytes(end, WINDOW); from = begin }
            }
            need(4)
            val size = int(held, (begin - from).toInt())
            if (size !in 0..MAX_NAME) continue
            need(4 + size)
            out[at] = String(held, (at - from).toInt(), size, Charsets.UTF_8)
        }
        return out
    }

    private fun pointer(b: ByteArray, at: Int) = int(b, at).toLong() and 0xFFFFFFFFL

    /** The text whose first letter is at [at]; its length is right before it. */
    private fun string(bytes: (Long, Int) -> ByteArray, at: Long): String? {
        val size = int(bytes(at - 4, 4), 0)
        return if (size !in 1..200) null else String(bytes(at, size), Charsets.UTF_8).ifBlank { null }
    }

    private fun word(b: ByteArray, at: Int) = String(b, at, 4, Charsets.US_ASCII)
    private fun int(b: ByteArray, at: Int) = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(at)
    private const val GEN8 = 16
    private val NAME_OF_PART = Regex("[A-Z0-9]{4}")
}
