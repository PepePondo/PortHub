package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder

class GodotPackTest {
    private fun pack(flags: Int = 0) = ByteBuffer.allocate(100).order(ByteOrder.LITTLE_ENDIAN)
        .put("GDPC".toByteArray()).putInt(2).putInt(4).putInt(1).putInt(1).putInt(flags).array()

    private fun read(bytes: ByteArray) = File.createTempFile("pack", null).let { f -> f.writeBytes(bytes); GodotPack.read(f).also { f.delete() } }

    @Test fun `a pack is found alone and at the end of a program`() {
        assertEquals(GodotPack("4.1.1", false), read(pack()))
        val end = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN).putLong(100).put("GDPC".toByteArray()).array()
        assertEquals(GodotPack("4.1.1", false), read(ByteArray(5000) + pack() + end))
        assertEquals(true, read(pack(flags = 1))?.encrypted)
    }

    @Test fun `anything else has none`() {
        assertNull(read(ByteArray(0)))
        assertNull(read(ByteArray(5000)))
        val lies = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN).putLong(1L shl 40).put("GDPC".toByteArray()).array()
        assertNull(read(ByteArray(5000) + lies))
    }

    @Test fun `PortHub has a template for every Godot game's version`() {
        val lists = listOf("build.gradle.kts", "../tools/godot-runner/template/build.gradle.kts").map { File(it).readText() }
        val godot = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).mapNotNull { it.godot }
        assertTrue(godot.isNotEmpty())
        for (g in godot) assertTrue(g.version, lists.all { "\"${g.version}\"" in it } && "/${g.version}.stable/" in g.engine.url)
    }
}
