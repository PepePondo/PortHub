package dev.porthub.work

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class WorkFilesTest {
    @get:Rule val tmp = TemporaryFolder()

    @Test
    fun `left-over builds go, waiting apps and other files stay`() {
        val root = tmp.newFolder("work")
        fun file(path: String) = File(root, path).apply { parentFile!!.mkdirs(); writeText("x") }
        val half = file("unitybuild/ori/assets/level0")
        val waiting = file("unitybuild/tunic.apk")
        val old = file("godotbuild/digseum-unsigned.apk")
        val saves = file("hades-keep/Profile1.sav")
        val download = file("apks/port.apk")

        val left = WorkFiles.setAsideLeftOvers(listOf(root, File(tmp.root, "missing")), setOf(waiting))

        assertFalse(half.exists())
        assertFalse(old.exists())
        assertTrue(waiting.exists() && saves.exists() && download.exists())
        assertEquals(listOf(File(root, "left-over")), left)
        assertEquals(2, left.single().listFiles()!!.size)
    }

    @Test
    fun `nothing left over`() {
        assertEquals(emptyList<File>(), WorkFiles.setAsideLeftOvers(listOf(tmp.root), emptySet()))
    }
}
