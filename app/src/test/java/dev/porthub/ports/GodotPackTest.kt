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

    @Test fun `files are read from both kinds of pack`() {
        fun entry(name: String, from: Long, size: Long, flags: Int = 0) = ByteBuffer.allocate(4 + 24 + 36).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(24).put(name.toByteArray().copyOf(24)).putLong(from).putLong(size).put(ByteArray(16)).putInt(flags).array()
        val list = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(3).array() +
            entry("res://project.binary", 0, 5) + entry(".godot/uid_cache.bin", 5, 3) + entry("secret", 0, 2, flags = 1)
        val data = "HELLOuid".toByteArray()
        fun header(format: Int, base: Long, table: Long) = ByteBuffer.allocate(96).order(ByteOrder.LITTLE_ENDIAN)
            .put("GDPC".toByteArray()).putInt(format).putInt(4).putInt(6).putInt(0).putInt(2).putLong(base).putLong(table).array()
        for (bytes in listOf(header(3, 96, 96L + data.size) + data + list, header(2, 96L + list.size, 0) + list + data)) {
            val f = File.createTempFile("pack", null).apply { writeBytes(bytes) }
            val found = GodotPack.files(f, setOf("project.binary", ".godot/uid_cache.bin", "secret", "missing")).also { f.delete() }
            assertEquals(mapOf("project.binary" to "HELLO", ".godot/uid_cache.bin" to "uid"), found.mapValues { String(it.value) })
        }
    }

    @Test fun `PortHub has a template for every Godot game's version`() {
        val lists = listOf("build.gradle.kts", "../tools/godot-runner/template/build.gradle.kts").map { File(it).readText() }
        val godot = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).mapNotNull { it.godot }
        assertTrue(godot.isNotEmpty())
        for (g in godot) assertTrue(g.version, lists.all { "\"${g.version}\"" in it } && "/${g.version}.stable/" in g.engine.url)
    }
}
