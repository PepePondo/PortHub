package dev.porthub.ports

import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class KenshiSetupTest {
    @get:Rule val tmp = TemporaryFolder()
    private val stock = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).single { it.id == "kenshidroid" }

    @Test fun onlyTheCompanionCanStartAManagedInstance() {
        assertNotNull(stock.unavailable)
        assertNull(stock.start)
        assertNotNull(KenshiSetup.bundled(stock, 29).unavailable)
        val qa = KenshiSetup.bundled(stock, 30)
        assertNull(qa.unavailable)
        assertFalse(qa.verified)
        assertEquals("com.kenshidroid.porthub", qa.apk.packageName)
        assertNull(qa.apk.repo)
        assertEquals(StartSpec("com.kenshidroid.LauncherActivity", mapOf("instance" to "PortHub")), qa.start)
        assertTrue(qa.data.besideDownload)
        assertEquals("shared", qa.data.mode)
        assertNull(qa.data.zipAs)
        assertFalse(qa.data.move)
    }

    @Test fun onlyTheSteamGameFilesArePlaced() {
        val root = tmp.newFolder()
        val core = listOf("data/gamedata.base", "resources.cfg", "kenshi_x64.exe")
        val extra = listOf("data/terrain/file.bin", "locale/en_US/strings.po")
        val excluded = listOf("save/a", "mods/a", "data/mods.cfg", "data/__mods.list", "data/a.dll",
            "data/sub/tool.EXE", "locale/test.bat", "data/report.log", "settings.cfg", "Meitou/save")
        fun plan() = DataPlacer.planFiles(root, stock.data)
        for (rel in extra + excluded + core) {
            if (rel in core) assertTrue(rel in plan().missing)
            File(root, rel).apply { parentFile!!.mkdirs(); writeText("fixture") }
        }
        assertTrue(plan().missing.isEmpty())
        assertEquals((extra + core).toSet(), plan().files.map { it.second }.toSet())
    }

    @Test fun aRepeatPlacementWithdrawsTheCompletionMarkerUntilFinished() {
        val root = tmp.newFolder()
        val marker = File(root, ".porthub-ready")
        val save = File(root, "test-save").apply { writeText("unchanged") }
        DataPlacer.writeDefaults(root, stock.data)
        assertTrue(marker.isFile)
        DataPlacer.removeLeftovers(root, stock.data)
        assertFalse(marker.exists())
        DataPlacer.writeDefaults(root, stock.data)
        assertTrue(marker.isFile)
        assertEquals("unchanged", save.readText())
    }
}
