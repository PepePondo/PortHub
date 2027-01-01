package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class GameLogsTest {
    @get:Rule val tmp = TemporaryFolder()
    private fun put(path: String, at: Long, text: String = "x") = File(tmp.root, path).apply { parentFile!!.mkdirs(); writeText(text); setLastModified(at) }
    private fun found(before: Boolean = false) = GameLogs.find(listOf(File(tmp.root, "missing"), tmp.root), before)?.relativeTo(tmp.root)?.invariantSeparatorsPath

    @Test fun anotherEnginesLogIsFound() {
        assertNull(found())
        put("CHANGELOG.txt", 9_000_000); put("Saves/dialog.txt", 9_000_000); put("Saves/save.dat", 9_000_000); put("Saves/deep/er/x.log", 9_000_000); put("empty.log", 9_000_000, "")
        assertNull(found())
        put("Saves/logs/godot2026.log", 2_000_000); assertEquals("Saves/logs/godot2026.log", found()); assertEquals("the only one there is", "Saves/logs/godot2026.log", found(true))
        put("Saves/logs/godot.log", 3_000_000); assertEquals("Saves/logs/godot.log", found()); assertEquals("Saves/logs/godot2026.log", found(true))
        put("crash_report.txt", 4_000_000); assertEquals("crash_report.txt", found()); put("log.txt", 5_000_000); assertEquals("log.txt", found())
    }

    @Test fun androidsChatterIsLeftOut() {
        val said = "12-31 16:47:37.834 I/Unity   (14082): Built from\n12-31 16:47:43.530 E/CCodec  (14082): it failed\n\tat a.b.C\n12-31 16:47:58.896 E/AndroidRuntime(14082): FATAL EXCEPTION: main"
        val log = put("last-run.log", 1, "12-31 16:47:43.531 D/CCodec  (14082):   int32_t level = 0\n12-31 16:47:43.530 W/Codec2Client(14082): query -- param skipped\nm0: objc: -[MTLStencilDescriptor setReadMask:] stored as property\n12-25 15:37:29.896 I/porthub-il2cpp(22438): [cbuf] trace 7: done\n$said\n12-31 16:47:43.539 D/CCodecBuffers(14082): }")
        assertEquals(said, GameLogs.tail(log))
    }

    @Test fun ourOwnComesFirst() {
        put("Saves/logs/godot.log", 9_000_000); put("last-run.log", 1_000_000); put("previous-run.log", 500_000)
        assertEquals("last-run.log", found()); assertEquals("previous-run.log", found(true))
    }

    @Test fun desktopLogIsBesideTheGameFolderEvenWhenTheStoreTitleDiffers() {
        val root = File(tmp.root, "PortHub/ShortName/Game")
        val dirs = listOf(File(tmp.root, "PortHub/Long Store Title"), root)
        val last = put("PortHub/ShortName/Logs/game.log", 3_000_000)
        val previous = put("PortHub/ShortName/Logs/game.prev.log", 2_000_000)
        assertNull(GameLogs.find(dirs))
        put("PortHub/ShortName/Logs/unrelated.log", 4_000_000)
        assertEquals(last, GameLogs.desktopLog(root))
        assertEquals(last, GameLogs.find(dirs, desktopRoot = root))
        assertEquals(previous, GameLogs.find(dirs, before = true, desktopRoot = root))
        last.writeText("")
        assertEquals(previous, GameLogs.find(dirs, desktopRoot = root))
        previous.writeText("")
        assertNull(GameLogs.find(dirs, desktopRoot = root))
        val other = put("PortHub/ShortName/Game/crash.log", 5_000_000)
        assertEquals(other, GameLogs.find(dirs, desktopRoot = root))
    }
}
