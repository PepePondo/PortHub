package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.util.Base64
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class TexturePackFolderTest {
    @get:Rule val tmp = TemporaryFolder()
    private val dir by lazy { File(tmp.root, "textures") }
    private val mods by lazy { TexturePackFolder(dir) }
    private val png = Base64.getDecoder().decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=")

    private fun zip(vararg entries: Pair<String, ByteArray>) = ByteArrayOutputStream().apply {
        ZipOutputStream(this).use { z ->
            for ((name, bytes) in entries) {
                z.putNextEntry(ZipEntry(name))
                z.write(bytes)
                z.closeEntry()
            }
        }
    }.toByteArray().inputStream()

    @Test fun packCanBeSwitchedAndNeverOverwritesDisabledPack() {
        assertTrue(mods.exists())
        assertEquals(listOf("Pack"), mods.add(zip("nested/coat.PNG" to png, "preview.jpg" to png), "Pack"))
        assertEquals(setOf("coat.png", "manifest.json"), mods.folder("Pack").list()!!.toSet())
        assertTrue(mods.list().single().on)
        assertEquals("coat.png", mods.list().single().texturePreview?.name)
        mods.allOff()
        assertFalse(mods.list().single().on)
        assertTrue(mods.list().single().texturePreview!!.isFile)
        assertThrows(IOException::class.java) { mods.add(zip("new.png" to png), "Pack") }
        mods.backOn()
        assertTrue(File(dir, "Pack/coat.png").readBytes().contentEquals(png))
        assertFalse(File(dir, "Pack/new.png").exists())
    }

    @Test fun interruptedImportIsClearedByTheNextOne() {
        val left = File(dir, ".import-1").apply { mkdirs() }
        File(left, "coat.png").writeBytes(png)
        mods.add(zip("coat.png" to png), "Pack")
        assertEquals(listOf("Pack"), dir.list()!!.toList())
    }

    @Test fun invalidEntriesLeaveNothingBehind() {
        for (bad in listOf("../escape.png", "/escape.png", "a\\b.png", "a/../b.png", "plugin.dll",
            "manifest.json", "a/COAT.png", "b.exe", ".hidden.png", "what?.png", "a|b.png")) {
            assertThrows(IOException::class.java) { mods.add(zip("coat.png" to png, bad to png), "Pack") }
        }
        assertThrows(IOException::class.java) { mods.add(zip("coat.png" to png), "../outside") }
        assertThrows(IOException::class.java) { mods.add(zip("cover.jpg" to png), "Empty") }
        for (bad in listOf(ByteArray(65), png.copyOf(24), png.clone().apply { this[18] = 5 }, ByteArray(4194305))) {
            assertThrows(IOException::class.java) { mods.add(zip("coat.png" to bad), "Pack") }
        }
        assertTrue(dir.listFiles()!!.isEmpty())
        assertFalse(File(tmp.root, "escape.png").exists())
    }
}
