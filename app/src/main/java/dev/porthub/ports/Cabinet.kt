package dev.porthub.ports

import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.Inflater

/**
 * Takes one file out of a Microsoft cabinet (.cab), such as a DLL of the DirectX package games install on Windows.
 * Only what that package uses: one cabinet per archive, stored, MSZIP- or LZX-compressed.
 */
object Cabinet {
    private const val WINDOW = 32 * 1024
    private const val HAS_PREVIOUS = 1
    private const val HAS_NEXT = 2
    private const val HAS_RESERVE = 4

    /** The bytes of [name] (any case) in [cab]. Throws [IOException] when it isn't there or the cabinet is damaged. */
    fun read(cab: File, name: String): ByteArray = try {
        read(ByteBuffer.wrap(cab.readBytes()).order(ByteOrder.LITTLE_ENDIAN), name)
    } catch (e: RuntimeException) { // an offset outside the file
        throw IOException("${cab.name} is damaged", e)
    } catch (e: java.util.zip.DataFormatException) {
        throw IOException("${cab.name} is damaged", e)
    }

    private fun read(b: ByteBuffer, name: String): ByteArray {
        if (b.getInt(0) != 0x4643534D) throw IOException("not a cabinet") // "MSCF"
        val filesAt = b.getInt(16)
        val folders = b.u16(26)
        val files = b.u16(28)
        val flags = b.u16(30)
        if (flags and (HAS_PREVIOUS or HAS_NEXT) != 0) throw IOException("a cabinet in several parts isn't supported")
        val reserve = flags and HAS_RESERVE != 0
        val folderReserve = if (reserve) b.u8(38) else 0
        val dataReserve = if (reserve) b.u8(39) else 0
        val foldersAt = 36 + if (reserve) 4 + b.u16(36) else 0

        var at = filesAt
        repeat(files) {
            val end = (at + 16 until b.limit()).first { b.get(it) == 0.toByte() }
            if (String(b.array(), at + 16, end - at - 16, Charsets.ISO_8859_1).equals(name, ignoreCase = true)) {
                val folder = b.u16(at + 8)
                if (folder >= folders) throw IOException("a cabinet in several parts isn't supported")
                val size = b.getInt(at)
                val start = b.getInt(at + 4)
                return unpack(b, foldersAt + folder * (8 + folderReserve), dataReserve, start + size).copyOfRange(start, start + size)
            }
            at = end + 1
        }
        throw IOException("$name isn't in the cabinet")
    }

    /** The first [length] bytes of the folder described at [folderAt]. */
    private fun unpack(b: ByteBuffer, folderAt: Int, dataReserve: Int, length: Int): ByteArray {
        var at = b.getInt(folderAt)
        val blocks = b.u16(folderAt + 4)
        val method = b.u16(folderAt + 6)
        val type = method and 0xF
        if (type != 0 && type != 1 && type != 3) throw IOException("compression type $type isn't supported")
        if (length < 0 || length > blocks * WINDOW) throw IOException("wrong size")
        if (type == 3) {
            // The blocks of an LZX folder are one stream.
            val packed = java.io.ByteArrayOutputStream()
            var size = 0
            repeat(blocks) {
                val n = b.u16(at + 4)
                packed.write(b.array(), at + 8 + dataReserve, n)
                size += b.u16(at + 6)
                at += 8 + dataReserve + n
            }
            if (length > size) throw IOException("the cabinet ends early")
            return Lzx(packed.toByteArray(), method shr 8 and 0x1F).decompress(size)
        }
        val out = ByteArray(blocks * WINDOW)
        var done = 0
        var block = 0
        while (done < length) {
            if (block++ == blocks) throw IOException("the cabinet ends early")
            val packed = b.u16(at + 4)
            val size = b.u16(at + 6)
            val data = at + 8 + dataReserve
            if (type == 0) System.arraycopy(b.array(), data, out, done, size)
            else {
                if (b.u16(data) != 0x4B43) throw IOException("damaged block") // "CK"
                // Each block is its own deflate stream that may refer back to the 32 KB before it.
                val inflater = Inflater(true)
                try {
                    val window = minOf(done, WINDOW)
                    if (window > 0) inflater.setDictionary(out, done - window, window)
                    inflater.setInput(b.array(), data + 2, packed - 2)
                    var n = 0
                    while (n < size) {
                        val got = inflater.inflate(out, done + n, size - n)
                        if (got == 0) throw IOException("damaged block")
                        n += got
                    }
                } finally {
                    inflater.end()
                }
            }
            done += size
            at = data + packed
        }
        return out
    }

    private fun ByteBuffer.u8(at: Int) = get(at).toInt() and 0xFF
    private fun ByteBuffer.u16(at: Int) = getShort(at).toInt() and 0xFFFF
}
