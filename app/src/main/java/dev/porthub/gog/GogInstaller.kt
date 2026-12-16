package dev.porthub.gog

import dev.porthub.builds.BuildPaths
import dev.porthub.builds.FileEntry
import java.io.EOFException
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32
import java.util.zip.Inflater
import java.util.zip.InflaterInputStream

/**
 * GOG sells Linux games only as installer scripts (.sh) with a zip attached at the end; the game is the zip's
 * data/noarch/game folder. This reads the zip's index and fetches only the game's files, in pieces, so the script is never
 * run or even stored, and no second copy of the game is needed. (The approach is heroic-gogdl's.)
 *
 * [open] streams the installer from a position for a number of bytes. It may break off: reading carries on from there.
 */
class GogInstaller(private val size: Long, private val open: (from: Long, length: Long) -> InputStream) {

    /** One file of the game. [offset] is where its zip entry starts in the installer. */
    data class Entry(val path: String, val offset: Long, val packed: Long, val size: Long, val crc: Long, val stored: Boolean) {
        val file get() = FileEntry(path, size, "crc32:%08x".format(crc))
    }

    /** The game's files. Throws when the installer isn't laid out as expected. */
    fun entries(): List<Entry> {
        val tailSize = minOf(size, TAIL)
        val tail = bytes(size - tailSize, tailSize.toInt())
        val end = (tail.limit() - 22 downTo 0).firstOrNull { tail.getInt(it) == END && it + 22 + tail.u16(it + 20) == tail.limit() }
            ?: throw IOException("GOG's installer has no file list PortHub can read")
        var count = tail.u16(end + 10).toLong()
        var listSize = tail.u32(end + 12)
        var listOffset = tail.u32(end + 16)
        var listEnd = size - tailSize + end
        if (count == 0xFFFFL || listSize == MAX32 || listOffset == MAX32) {
            // Zip64: a larger record sits before the normal one, with a 20-byte locator in between.
            val at = (end - 20 - 56 downTo 0).firstOrNull { tail.getInt(it) == END64 }
                ?: throw IOException("GOG's installer has no file list PortHub can read")
            count = tail.getLong(at + 32); listSize = tail.getLong(at + 40); listOffset = tail.getLong(at + 48)
            listEnd = size - tailSize + at
        }
        if (listSize !in 0..MAX_LIST || listSize > listEnd) throw IOException("GOG's installer has an unexpected file list")
        // Offsets may count from the zip's own start or from the script's: the list's real place tells which.
        val base = listEnd - listSize - listOffset
        val list = bytes(listEnd - listSize, listSize.toInt())

        val found = ArrayList<Entry>()
        var at = 0
        repeat(count.toInt()) {
            if (at + 46 > list.limit() || list.getInt(at) != LISTED) throw IOException("GOG's installer has a damaged file list")
            val nameLength = list.u16(at + 28); val extraLength = list.u16(at + 30)
            val name = String(list.array(), at + 46, nameLength, Charsets.UTF_8)
            val method = list.u16(at + 10)
            val mode = list.getInt(at + 38) ushr 16
            var packed = list.u32(at + 20); var full = list.u32(at + 24); var offset = list.u32(at + 42)
            var x = at + 46 + nameLength
            val extraEnd = x + extraLength
            while (x + 4 <= extraEnd) {
                val id = list.u16(x); val length = list.u16(x + 2)
                if (id == 1) {
                    var v = x + 4
                    if (full == MAX32) { full = list.getLong(v); v += 8 }
                    if (packed == MAX32) { packed = list.getLong(v); v += 8 }
                    if (offset == MAX32) offset = list.getLong(v)
                }
                x += 4 + length
            }
            val crc = list.u32(at + 16)
            at = extraEnd + list.u16(at + 32)
            // Links aren't needed by ports, as with GOG's other builds.
            if (!name.startsWith(GAME) || name.endsWith("/") || mode and 0xF000 == 0xA000) return@repeat
            if (method != 0 && method != 8) throw IOException("GOG's installer packs $name in a way PortHub can't read")
            if (packed < 0 || full < 0 || base + offset !in 0 until size) throw IOException("GOG's installer has a damaged file list")
            found += Entry(BuildPaths.normalize(name.removePrefix(GAME)), base + offset, packed, full, crc, method == 0)
        }
        if (found.isEmpty()) throw IOException("GOG's installer has no game files where PortHub looks for them")
        return BuildPaths.unique(found, { it.path }, { if (BuildPaths.isGogNote(it.path)) null else it.crc to it.size })
    }

    /** [entries] in runs that are next to each other in the installer, so many small files come with one request. */
    fun batches(entries: List<Entry>): List<List<Entry>> {
        val runs = ArrayList<MutableList<Entry>>()
        for (e in entries.sortedBy { it.offset }) {
            val run = runs.lastOrNull()
            val last = run?.last()
            if (last != null && e.offset - (last.offset + last.packed) < GAP && e.offset - run.first().offset < BATCH) run += e
            else runs += mutableListOf(e)
        }
        return runs
    }

    /** Writes [batch] below [dir], checking each file's CRC. [onBytes] hears of packed bytes as they're used; it may throw to stop. */
    fun extract(batch: List<Entry>, dir: File, onBytes: (Long) -> Unit) {
        val last = batch.last()
        // The last entry's own header is a little longer than its listing says; the stream stops when nothing more is read.
        val input = Resuming(batch.first().offset, minOf(size, last.offset + last.packed + GAP))
        input.use {
            for (e in batch) {
                input.skipTo(e.offset)
                val head = ByteBuffer.wrap(input.exactly(30)).order(ByteOrder.LITTLE_ENDIAN)
                if (head.getInt(0) != ENTRY) throw IOException("GOG's installer doesn't have ${e.path} where its list says")
                input.skipTo(e.offset + 30 + head.u16(26) + head.u16(28))
                val out = BuildPaths.resolve(dir, e.path)
                out.parentFile?.mkdirs()
                val part = File(out.path + ".part")
                val end = input.position + e.packed
                val crc = part.outputStream().buffered(1 shl 18).use { unpack(input.limited(e.packed, onBytes), e, it) }
                if (crc != e.crc) { part.delete(); throw IOException("${e.path} arrived damaged. Try again.") }
                input.skipTo(end)
                out.delete()
                if (!part.renameTo(out)) throw IOException("Couldn't write ${e.path}")
            }
        }
    }

    private fun unpack(packed: InputStream, e: Entry, out: OutputStream): Long {
        val crc = CRC32()
        var left = e.size
        val inflater = if (e.stored) null else Inflater(true)
        try {
            val input = if (inflater == null) packed else InflaterInputStream(packed, inflater, 1 shl 16)
            val buf = ByteArray(1 shl 16)
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                left -= n
                if (left < 0) throw IOException("${e.path} is larger than GOG's list says")
                crc.update(buf, 0, n); out.write(buf, 0, n)
            }
        } finally { inflater?.end() }
        if (left != 0L) throw IOException("${e.path} is shorter than GOG's list says")
        return crc.value
    }

    private fun bytes(from: Long, length: Int): ByteBuffer =
        ByteBuffer.wrap(Resuming(from, from + length).use { it.exactly(length) }).order(ByteOrder.LITTLE_ENDIAN)

    /** The installer's bytes from [position] to [end], asked for again from where they broke off. */
    private inner class Resuming(var position: Long, private val end: Long) : InputStream() {
        private var source: InputStream? = null
        private var failures = 0

        override fun read(): Int { val b = ByteArray(1); return if (read(b, 0, 1) < 0) -1 else b[0].toInt() and 0xFF }

        override fun read(b: ByteArray, off: Int, len: Int): Int {
            if (len == 0) return 0
            if (position >= end) return -1
            while (true) {
                try {
                    val s = source ?: open(position, end - position).also { source = it }
                    val n = s.read(b, off, minOf(len.toLong(), end - position).toInt())
                    if (n < 0) throw EOFException("The connection to GOG closed early")
                    position += n
                    failures = 0
                    return n
                } catch (e: IOException) {
                    close()
                    if (++failures >= TRIES) throw e
                    Thread.sleep(RETRY_MS * failures)
                }
            }
        }

        fun exactly(n: Int): ByteArray {
            val out = ByteArray(n)
            var at = 0
            while (at < n) { val r = read(out, at, n - at); if (r < 0) throw EOFException("GOG's installer ended early"); at += r }
            return out
        }

        fun skipTo(target: Long) {
            if (target < position) throw IOException("GOG's installer lists files that overlap")
            val buf = ByteArray(1 shl 14)
            while (position < target) if (read(buf, 0, minOf(buf.size.toLong(), target - position).toInt()) < 0) throw EOFException("GOG's installer ended early")
        }

        /** The next [length] bytes as a stream of their own. */
        fun limited(length: Long, onBytes: (Long) -> Unit) = object : InputStream() {
            private val stop = position + length
            override fun read(): Int { val b = ByteArray(1); return if (read(b, 0, 1) < 0) -1 else b[0].toInt() and 0xFF }
            override fun read(b: ByteArray, off: Int, len: Int): Int {
                if (position >= stop) return -1
                val n = this@Resuming.read(b, off, minOf(len.toLong(), stop - position).toInt())
                if (n > 0) onBytes(n.toLong())
                return n
            }
        }

        override fun close() { runCatching { source?.close() }; source = null }
    }

    companion object {
        /** Where GOG's installers keep the game itself; the rest is the installer's own scripts and documents. */
        const val GAME = "data/noarch/game/"
        private const val END = 0x06054B50
        private const val END64 = 0x06064B50
        private const val LISTED = 0x02014B50
        private const val ENTRY = 0x04034B50
        private const val MAX32 = 0xFFFFFFFFL
        private const val TAIL = 70_000L
        private const val MAX_LIST = 64L shl 20
        private const val GAP = 128L shl 10
        private const val BATCH = 32L shl 20
        private const val TRIES = 5
        private const val RETRY_MS = 1000L

        private fun ByteBuffer.u16(at: Int) = getShort(at).toInt() and 0xFFFF
        private fun ByteBuffer.u32(at: Int) = getInt(at).toLong() and MAX32
    }
}
