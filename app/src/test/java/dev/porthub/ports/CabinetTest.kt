package dev.porthub.ports

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.Deflater

class CabinetTest {
    @get:Rule val tmp = TemporaryFolder()

    private val first = ByteArray(5_000) { (it % 7).toByte() }
    private val dll = ByteArray(100_000) { (it * 31 / 97 % 251).toByte() }

    /** A cabinet like the DirectX package's: reserved header space, one MSZIP folder, blocks that refer back. */
    private fun cab(): File {
        val all = first + dll
        val blocks = ByteArrayOutputStream()
        var at = 0
        var count = 0
        while (at < all.size) {
            val size = minOf(32768, all.size - at)
            val d = Deflater(9, true)
            if (at > 0) d.setDictionary(all, at - 32768, 32768)
            d.setInput(all, at, size); d.finish()
            val buf = ByteArray(40_000)
            val n = d.deflate(buf); d.end()
            blocks.write(le(8) { putInt(0); putShort((n + 2).toShort()); putShort(size.toShort()) })
            blocks.write("CK".toByteArray()); blocks.write(buf, 0, n)
            at += size; count++
        }
        val reserve = 20
        val names = listOf("a.cat" to (first.size to 0), "d3dx9_27.dll" to (dll.size to first.size))
        val entries = names.map { (n, p) ->
            le(16) { putInt(p.first); putInt(p.second); putShort(0); putInt(0); putShort(0x20) } + n.toByteArray() + 0
        }.reduce(ByteArray::plus)
        val filesAt = 40 + reserve + 8
        val data = blocks.toByteArray()
        val head = le(40) {
            put("MSCF".toByteArray()); putInt(0); putInt(filesAt + entries.size + data.size); putInt(0); putInt(filesAt); putInt(0)
            put(3); put(1); putShort(1); putShort(2); putShort(4); putInt(0); putShort(reserve.toShort()); putShort(0)
        }
        val folder = le(8) { putInt(filesAt + entries.size); putShort(count.toShort()); putShort(1) }
        return tmp.newFile().apply { writeBytes(head + ByteArray(reserve) + folder + entries + data) }
    }

    private fun le(size: Int, fill: ByteBuffer.() -> Unit) =
        ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN).apply(fill).array()

    @Test fun takesOneFileOutAcrossBlocks() = assertArrayEquals(dll, Cabinet.read(cab(), "D3DX9_27.dll"))

    @Test fun saysWhenTheFileIsMissing() { assertThrows(IOException::class.java) { Cabinet.read(cab(), "other.dll") } }

    @Test fun aCutOffCabinetIsAnError() {
        val c = cab()
        c.writeBytes(c.readBytes().copyOf(3_000))
        assertThrows(IOException::class.java) { Cabinet.read(c, "d3dx9_27.dll") }
    }

    /** The real package, where Steam has put it on this PC. */
    @Test fun readsMicrosoftsOwnCabinet() {
        val real = File(steamCopy, "Aug2005_d3dx9_27_x86.cab")
        org.junit.Assume.assumeTrue(real.isFile)
        val sha = java.security.MessageDigest.getInstance("SHA-1").digest(Cabinet.read(real, "d3dx9_27.dll"))
        org.junit.Assert.assertEquals("14705b638e1af81ddda5dc52f68c61ebfce5e9e3", sha.joinToString("") { "%02x".format(it) })
    }

    @Test fun recipesNameFilesThePackageHas() {
        org.junit.Assume.assumeTrue(steamCopy.isDirectory)
        val named = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).flatMap { it.data.directX }
        assertTrue(named.isNotEmpty())
        for (d in named) {
            val bytes = Cabinet.read(File(steamCopy, d.archive), d.file)
            assertTrue(d.file, bytes.size > 10_000)
            // Windows' own copy, where a game has installed it.
            val installed = File("C:/Windows/SysWOW64", d.file)
            if (installed.isFile) assertArrayEquals(d.file, installed.readBytes(), bytes)
        }
    }

    private val steamCopy = File("C:/Program Files (x86)/Steam/steamapps/common/Steamworks Shared/_CommonRedist/DirectX/Jun2010")
}
