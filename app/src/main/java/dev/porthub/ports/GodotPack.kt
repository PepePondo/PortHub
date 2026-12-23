package dev.porthub.ports

import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What a Godot game's pack says about itself, read from a .pck or from the end of an .exe with the pack inside. */
data class GodotPack(val version: String, val encrypted: Boolean) {
    companion object {
        private const val MAGIC = 0x43504447 // "GDPC"
        private const val ENCRYPTED = 1

        /** Null: there's no pack in [file]. */
        fun read(file: File): GodotPack? = RandomAccessFile(file, "r").use { f ->
            fun at(from: Long, count: Int): ByteBuffer? {
                if (from < 0 || from + count > f.length()) return null
                val bytes = ByteArray(count)
                f.seek(from)
                f.readFully(bytes)
                return ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            }
            val alone = at(0, HEADER)?.takeIf { it.getInt(0) == MAGIC }
            // An .exe ends with the pack, its length and the magic again.
            val head = alone ?: at(f.length() - 12, 12)?.takeIf { it.getInt(8) == MAGIC }
                ?.let { at(f.length() - 12 - it.getLong(0), HEADER) }?.takeIf { it.getInt(0) == MAGIC } ?: return null
            val format = head.getInt(4)
            GodotPack("${head.getInt(8)}.${head.getInt(12)}.${head.getInt(16)}", format >= 2 && head.getInt(20) and ENCRYPTED != 0)
        }

        private const val HEADER = 24
    }
}
