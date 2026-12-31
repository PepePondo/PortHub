package dev.porthub.ports

import dev.porthub.gog.GogCloudSaves
import dev.porthub.steam.SteamCloudSaves
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class MonsterTrainTest {
    @get:Rule val temp = TemporaryFolder()
    private val game = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "monster-train-unity" }

    @Test fun steamAndGogKeepSeparateProgressUnderTheSamePlayerRoot() {
        val steam = requireNotNull(game.saves)
        val gog = requireNotNull(steam.forGog())
        val base = "%WinAppDataLocalLow%Shiny Shoe/MonsterTrain/"
        val places = listOf(GogCloudSaves.Place("saves", base + "sync/"))
        for (slot in listOf("metagameSave.json", "saves/save-singlePlayer.json", "run-history/runHistory.db", "run-history/runHistoryData00.db")) {
            assertEquals(slot, SteamCloudSaves.localPath(base + slot, steam))
            val path = requireNotNull(GogCloudSaves.place("saves/$slot", places))
            assertEquals("sync/$slot", SteamCloudSaves.localPath(path, gog))
        }
        assertFalse(steam.upload || gog.upload)
        assertNull(SteamCloudSaves.localPath(base + "production_save/preferences-local.json", steam))
        assertNull(GogCloudSaves.place("saves/../other", places))
    }

    @Test fun editingPreferencesLeavesProgressAlone() {
        val folder = temp.newFolder()
        val root = File(folder, requireNotNull(game.saves).target)
        val config = ConfigFiles(temp.newFolder())
        val paths = requireNotNull(game.config).files.map { File(folder, it) }
        val slot = File(root, "saves/save-singlePlayer.json")
        slot.parentFile!!.mkdirs()
        slot.writeText("""{"progress":123}""")
        assertTrue(config.find(emptyList(), paths).isEmpty())
        for (name in listOf("preferences.json", "sync/preferences.json")) {
            val file = File(root, name)
            file.parentFile!!.mkdirs()
            val original = """{"enableCameraShake":true,"scrollSensitivity":1.0}"""
            file.writeText(original)
            val settings = config.find(emptyList(), paths).single()
            assertEquals(file, settings.file)
            config.set(file, mapOf(listOf("enableCameraShake") to "false"))
            assertEquals("false", config.read(file)!!.value("enableCameraShake"))
            config.restore(file)
            assertEquals(original, file.readText())
            file.delete()
        }
        assertEquals("""{"progress":123}""", slot.readText())
    }
}
