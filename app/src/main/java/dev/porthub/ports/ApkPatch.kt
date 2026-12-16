package dev.porthub.ports

import kotlinx.serialization.Serializable
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32

/**
 * Fixes PortHub makes in a port's own APK on the device, for bugs its author hasn't fixed yet. The APK still comes
 * from the author's page, and PortHub signs the fixed copy with its own key. Pin [ApkSource.tag] to the release the
 * offsets were read from: any other file is refused.
 */
@Serializable
data class ApkPatch(
    /** SHA-256 of the author's APK. */
    val sha256: String,
    /** The file inside the APK to change. It has to be stored uncompressed, as native libraries usually are. */
    val entry: String,
    val changes: List<Change>,
    /** A dex file in PortHub's assets/ports whose classes replace the author's of the same name. */
    val dex: String? = null,
) {
    @Serializable
    data class Change(
        /** Where the bytes are in [entry]. */
        val offset: Long,
        /** The bytes there now, and the ones to put in their place, in hex. */
        val from: String,
        val to: String,
        /** What it fixes. */
        val why: String,
    )

    /** Changes [apk] in place. Its signature no longer fits afterwards, so it has to be signed again. */
    fun apply(apk: File) {
        require(changes.isNotEmpty() && changes.all { it.from.isNotEmpty() && it.from.length == it.to.length }) { "A fix has to keep the file's size" }
        RandomAccessFile(apk, "rw").use { f ->
            val central = find(f)
            val header = read(f, central, 46)
            check(header.getShort(10).toInt() == 0) { "$entry is compressed, so it can't be fixed in place" }
            val size = header.getInt(24).toLong() and 0xffffffffL
            val localAt = header.getInt(42).toLong() and 0xffffffffL
            val local = read(f, localAt, 30)
            val data = localAt + 30 + (local.getShort(26).toInt() and 0xffff) + (local.getShort(28).toInt() and 0xffff)
            for (c in changes) {
                val old = bytes(c.from)
                check(c.offset >= 0 && c.offset + old.size <= size) { "The fix is outside $entry" }
                check(read(f, data + c.offset, old.size).array().contentEquals(old)) { "$entry isn't the version this fix was made for" }
            }
            for (c in changes) {
                f.seek(data + c.offset)
                f.write(bytes(c.to))
            }
            val crc = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(crc(f, data, size).toInt()).array()
            f.seek(central + 16)
            f.write(crc)
            // With a data descriptor the local header's sum is 0 and the central directory's counts.
            if (local.getShort(6).toInt() and 8 == 0) {
                f.seek(localAt + 14)
                f.write(crc)
            }
        }
    }

    /**
     * Puts [dex] into [apk] as classes.dex and moves the author's classes one number up: Android takes a class from the
     * first file that has it. The moved files are copied to the end, and the old copies stay behind unlisted.
     */
    fun addDex(apk: File, dex: ByteArray) {
        RandomAccessFile(apk, "rw").use { f ->
            val end = end(f)
            val tail = read(f, end, (f.length() - end).toInt())
            val count = tail.getShort(10).toInt() and 0xffff
            var readAt = tail.getInt(16).toLong() and 0xffffffffL
            val records = (0 until count).map {
                val h = read(f, readAt, 46)
                check(h.getInt(0) == 0x02014b50) { "Not an APK" }
                val nameSize = h.getShort(28).toInt() and 0xffff
                val size = 46 + nameSize + (h.getShort(30).toInt() and 0xffff) + (h.getShort(32).toInt() and 0xffff)
                val record = read(f, readAt, size)
                readAt += size
                String(record.array(), 46, nameSize, Charsets.UTF_8) to record
            }
            check(records.any { it.first == "classes.dex" }) { "The APK has no classes.dex" }
            var at = tail.getInt(16).toLong() and 0xffffffffL
            fun add(name: String, method: Int, crc: Int, data: ByteArray, size: Int): ByteArray {
                val n = name.toByteArray()
                // Stored files start on a multiple of 4.
                val pad = ((4 - (at + 30 + n.size) % 4) % 4).toInt()
                val local = ByteBuffer.allocate(30 + n.size + pad).order(ByteOrder.LITTLE_ENDIAN)
                local.putInt(0x04034b50).putShort(20).putShort(0).putShort(method.toShort()).putShort(0).putShort(DOS_DATE)
                    .putInt(crc).putInt(data.size).putInt(size).putShort(n.size.toShort()).putShort(pad.toShort()).put(n)
                f.seek(at)
                f.write(local.array())
                f.write(data)
                val record = ByteBuffer.allocate(46 + n.size).order(ByteOrder.LITTLE_ENDIAN)
                record.putInt(0x02014b50).putShort(20).putShort(20).putShort(0).putShort(method.toShort()).putShort(0).putShort(DOS_DATE)
                    .putInt(crc).putInt(data.size).putInt(size).putShort(n.size.toShort())
                record.putInt(42, at.toInt())
                record.position(46)
                record.put(n)
                at += local.capacity() + data.size
                return record.array()
            }
            // Read before anything is written over the old list.
            val moved = records.map { (name, record) ->
                val number = DEX_NAME.matchEntire(name)?.let { it.groupValues[1].ifEmpty { "1" }.toInt() } ?: return@map null
                val localAt = record.getInt(42).toLong() and 0xffffffffL
                val local = read(f, localAt, 30)
                val from = localAt + 30 + (local.getShort(26).toInt() and 0xffff) + (local.getShort(28).toInt() and 0xffff)
                number to read(f, from, record.getInt(20)).array()
            }
            val list = ArrayList<ByteArray>()
            val crc = CRC32().apply { update(dex) }.value.toInt()
            list += add("classes.dex", 0, crc, dex, dex.size)
            records.forEachIndexed { i, (_, record) ->
                val (number, data) = moved[i] ?: run { list += record.array(); return@forEachIndexed }
                list += add("classes${number + 1}.dex", record.getShort(10).toInt(), record.getInt(16), data, record.getInt(24))
            }
            val listAt = at
            f.seek(at)
            list.forEach { f.write(it) }
            tail.putShort(8, list.size.toShort()).putShort(10, list.size.toShort())
                .putInt(12, list.sumOf { it.size }).putInt(16, listAt.toInt())
            f.write(tail.array())
            f.setLength(f.filePointer)
        }
    }

    /** Where the zip's end record starts. */
    private fun end(f: RandomAccessFile): Long {
        val size = minOf(f.length(), 22L + 0xffff).toInt()
        val tail = read(f, f.length() - size, size)
        return f.length() - size + ((size - 22 downTo 0).firstOrNull { tail.getInt(it) == 0x06054b50 } ?: error("Not an APK"))
    }

    /** Where [entry]'s record in the zip's central directory starts. */
    private fun find(f: RandomAccessFile): Long {
        val end = read(f, end(f), 22)
        var at = end.getInt(16).toLong() and 0xffffffffL
        repeat(end.getShort(10).toInt() and 0xffff) {
            val h = read(f, at, 46)
            check(h.getInt(0) == 0x02014b50) { "Not an APK" }
            val nameSize = h.getShort(28).toInt() and 0xffff
            if (String(read(f, at + 46, nameSize).array(), Charsets.UTF_8) == entry) return at
            at += 46 + nameSize + (h.getShort(30).toInt() and 0xffff) + (h.getShort(32).toInt() and 0xffff)
        }
        error("The APK has no $entry")
    }

    private fun read(f: RandomAccessFile, at: Long, size: Int): ByteBuffer {
        val b = ByteArray(size)
        f.seek(at)
        f.readFully(b)
        return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN)
    }

    private fun crc(f: RandomAccessFile, at: Long, size: Long): Long {
        val sum = CRC32()
        val b = ByteArray(1 shl 18)
        var left = size
        f.seek(at)
        while (left > 0) {
            val n = f.read(b, 0, minOf(left, b.size.toLong()).toInt())
            check(n > 0) { "Not an APK" }
            sum.update(b, 0, n)
            left -= n
        }
        return sum.value
    }

    private companion object {
        /** 1 January 1981, which is what Android's own tools write. */
        const val DOS_DATE: Short = 0x0221
        val DEX_NAME = Regex("classes(\\d*)\\.dex")
    }

    private fun bytes(hex: String) = ByteArray(hex.length / 2) { hex.substring(it * 2, it * 2 + 2).toInt(16).toByte() }
}
