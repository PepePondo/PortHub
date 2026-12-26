package dev.porthub.saves

import dev.porthub.saves.SaveKeeper.Why
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException

class SaveKeeperTest {
    @get:Rule val tmp = TemporaryFolder()
    private lateinit var root: File
    private lateinit var backups: File
    private var time = 1_700_000_000_000L

    @Before fun folders() { root = tmp.newFolder("Game"); backups = File(root, "Save backups/port") }

    private fun put(path: String, text: String) = File(root, path).apply { parentFile?.mkdirs(); writeText(text); setLastModified(1_600_000_000_000L) }
    private fun find(exclude: List<String> = emptyList(), game: Set<String> = emptySet()) = SaveKeeper.find(root, root, listOf(backups.parentFile!!), exclude, game)
    private fun keep(why: Why = Why.UPDATE, free: Long = Long.MAX_VALUE) = SaveKeeper(backups, { time.also { time += 60_000 } }, { free }).keep(find(), why)

    @Test fun `saves are copied with their folders and times`() {
        put("a/one.sav", "1"); put("two.sav", "2")
        val dir = keep()!!.dir
        assertTrue(dir.name.endsWith(" before update"))
        assertEquals("1", File(dir, "a/one.sav").readText())
        assertEquals(1_600_000_000_000L, File(dir, "two.sav").lastModified())
        assertEquals(listOf(dir), SaveKeeper.list(backups))
    }

    @Test fun `no saves, no backup`() {
        assertNull(keep())
        assertFalse(backups.exists())
    }

    @Test fun `the same saves aren't copied twice, changed or removed ones are`() {
        put("one.sav", "1"); put("two.sav", "2")
        val first = keep()!!
        assertEquals(SaveKeeper.Kept(first.dir, false), keep(Why.VERSION))
        put("one.sav", "x")
        assertTrue(keep()!!.fresh)
        File(root, "two.sav").delete()
        assertTrue(keep()!!.fresh)
        assertEquals(3, SaveKeeper.list(backups).size)
    }

    @Test fun `only the oldest copies of the same kind go`() {
        val synced = File(backups, "2020-01-01 00-00-00 device").apply { mkdirs() }
        put("one.sav", "v"); val version = keep(Why.VERSION)!!.dir
        repeat(SaveKeeper.MOST + 3) { put("one.sav", "$it"); keep() }
        assertEquals(SaveKeeper.MOST + 2, SaveKeeper.list(backups).size)
        assertTrue(synced.isDirectory)
        assertTrue(version.isDirectory)
        assertEquals("${SaveKeeper.MOST + 2}", File(SaveKeeper.list(backups).first(), "one.sav").readText())
    }

    @Test fun `without room nothing is left behind, and the old copies stay`() {
        put("one.sav", "1"); val first = keep()!!.dir
        put("one.sav", "2")
        assertThrows(IOException::class.java) { keep(free = 1000) }
        assertEquals(listOf(first.name), backups.list()!!.toList())
    }

    @Test fun `a copy that was cut off isn't offered and goes with the next one`() {
        File(backups, ".part 2023-01-01 00-00-00").mkdirs()
        assertEquals(emptyList<File>(), SaveKeeper.list(backups))
        put("one.sav", "1"); keep()
        assertEquals(1, backups.list()!!.size)
    }

    @Test fun `the game's own files and the backups aren't saves`() {
        put("Engine.exe", "game"); put("Save1.dat", "s"); put("logs/a.txt", "l"); put("Save backups/port/2020 device/Save1.dat", "old"); put("Save2.dat.porthub-part", "p")
        assertEquals(setOf("Save1.dat"), find(listOf("logs\\"), setOf("engine.exe")).keys)
    }
}
