package dev.porthub.ports

import java.io.IOException

/** Decompresses LZX as Microsoft's cabinets use it ([MS-PATCH] describes the format). */
internal class Lzx(private val input: ByteArray, private val windowBits: Int) {
    private var at = 0
    private var bits = 0
    private var left = 0

    private fun bit(): Int {
        if (left == 0) {
            // Little-endian 16-bit words, read from their highest bit.
            if (at > input.size) throw IOException("damaged data")
            bits = byte(at) or (byte(at + 1) shl 8)
            at += 2
            left = 16
        }
        return bits shr --left and 1
    }

    private fun bits(n: Int): Int {
        var v = 0
        repeat(n) { v = v shl 1 or bit() }
        return v
    }

    private fun byte(i: Int) = if (i < input.size) input[i].toInt() and 0xFF else 0

    /** A canonical Huffman code, from the length of each symbol's code. */
    private class Code(lengths: IntArray, from: Int = 0, to: Int = lengths.size) {
        val count = IntArray(17)
        val symbols: IntArray

        init {
            for (i in from until to) count[lengths[i]]++
            count[0] = 0
            val next = IntArray(18)
            for (l in 1..16) next[l + 1] = next[l] + count[l]
            symbols = IntArray(next[17])
            for (i in from until to) if (lengths[i] != 0) symbols[next[lengths[i]]++] = i - from
        }
    }

    private fun symbol(c: Code): Int {
        var code = 0
        var first = 0
        var index = 0
        for (l in 1..16) {
            code = code or bit()
            val n = c.count[l]
            if (code - first < n) return c.symbols[index + code - first]
            index += n
            first = first + n shl 1
            code = code shl 1
        }
        throw IOException("damaged data")
    }

    /** Reads the code lengths [from] until [to], given as differences from the last block's. */
    private fun lengths(into: IntArray, from: Int, to: Int) {
        val pre = Code(IntArray(20) { bits(4) })
        var i = from
        while (i < to) {
            val s = symbol(pre)
            val (run, value) = when (s) {
                17 -> 4 + bits(4) to 0
                18 -> 20 + bits(5) to 0
                19 -> (4 + bits(1)).let { it to (into[i] - symbol(pre) + 17) % 17 }
                else -> 1 to (into[i] - s + 17) % 17
            }
            if (i + run > to) throw IOException("damaged data")
            into.fill(value, i, i + run)
            i += run
        }
    }

    fun decompress(size: Int): ByteArray {
        if (windowBits !in 15..21) throw IOException("wrong window size")
        val slots = intArrayOf(30, 32, 34, 36, 38, 42, 50)[windowBits - 15]
        val extra = IntArray(slots) { if (it < 4) 0 else minOf((it shr 1) - 1, 17) }
        val base = IntArray(slots)
        for (i in 1 until slots) base[i] = base[i - 1] + (1 shl extra[i - 1])

        val translated = if (bit() == 1) (bits(16) shl 16) or bits(16) else 0
        val mainLengths = IntArray(256 + 8 * slots)
        val lengthLengths = IntArray(249)
        var main = Code(mainLengths)
        var length = Code(lengthLengths)
        var aligned = Code(IntArray(8))
        val recent = intArrayOf(1, 1, 1)
        val out = ByteArray(size)
        var pos = 0
        var type = 0
        var blockEnd = 0
        var oddRaw = false
        while (pos < size) {
            if (pos == blockEnd) {
                if (oddRaw) { at++; oddRaw = false }
                type = bits(3)
                val blockSize = bits(24)
                if (blockSize == 0) throw IOException("damaged data")
                blockEnd = pos + blockSize
                when (type) {
                    1, 2 -> {
                        if (type == 2) aligned = Code(IntArray(8) { bits(3) })
                        lengths(mainLengths, 0, 256)
                        lengths(mainLengths, 256, mainLengths.size)
                        main = Code(mainLengths)
                        lengths(lengthLengths, 0, lengthLengths.size)
                        length = Code(lengthLengths)
                    }
                    3 -> {
                        if (left == 0) at += 2 // a whole word of padding
                        left = 0
                        for (i in 0..2) {
                            recent[i] = byte(at) or (byte(at + 1) shl 8) or (byte(at + 2) shl 16) or (byte(at + 3) shl 24)
                            at += 4
                        }
                        oddRaw = blockSize % 2 == 1
                    }
                    else -> throw IOException("damaged data")
                }
            }
            // The bits start on a new word after every 32 KB.
            val frameEnd = minOf((pos / FRAME + 1) * FRAME, size)
            val end = minOf(blockEnd, frameEnd)
            if (type == 3) {
                if (at + end - pos > input.size) throw IOException("damaged data")
                System.arraycopy(input, at, out, pos, end - pos)
                at += end - pos
                pos = end
            } else while (pos < end) {
                val s = symbol(main)
                if (s < 256) { out[pos++] = s.toByte(); continue }
                val run = 2 + (s - 256 and 7).let { if (it == 7) 7 + symbol(length) else it }
                val slot = s - 256 shr 3
                val offset: Int
                if (slot < 3) {
                    offset = recent[slot]
                    recent[slot] = recent[0]
                } else {
                    val n = extra[slot]
                    offset = base[slot] - 2 +
                        if (type == 2 && n >= 3) (bits(n - 3) shl 3) + symbol(aligned) else bits(n)
                    recent[2] = recent[1]
                    recent[1] = recent[0]
                }
                recent[0] = offset
                if (offset !in 1..pos || pos + run > end) throw IOException("damaged data")
                repeat(run) { out[pos] = out[pos - offset]; pos++ }
            }
            if (pos == frameEnd && type != 3) left = 0
        }
        if (translated != 0) restoreCalls(out, translated)
        return out
    }

    /** The compressor made the targets of x86 CALL instructions absolute, which packs better. Makes them relative again. */
    private fun restoreCalls(out: ByteArray, size: Int) {
        for (frame in 0 until minOf((out.size + FRAME - 1) / FRAME, 32768)) {
            val end = minOf((frame + 1) * FRAME, out.size) - 10
            var i = frame * FRAME
            while (i < end) {
                if (out[i] != 0xE8.toByte()) { i++; continue }
                var target = 0
                for (k in 4 downTo 1) target = target shl 8 or (out[i + k].toInt() and 0xFF)
                if (target >= -i && target < size) {
                    val relative = if (target >= 0) target - i else target + size
                    for (k in 1..4) out[i + k] = (relative shr 8 * (k - 1)).toByte()
                }
                i += 5
            }
        }
    }

    private companion object {
        const val FRAME = 32 * 1024
    }
}
