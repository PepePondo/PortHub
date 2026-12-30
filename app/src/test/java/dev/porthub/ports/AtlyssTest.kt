package dev.porthub.ports

import dev.porthub.steam.SteamCloudSaves
import dev.porthub.saves.SaveKeeper
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class AtlyssTest {
    @get:Rule val temp = TemporaryFolder()
    private val game = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).single { it.id == "atlyss-unity" }

    @Test fun characterFilesStaySeparateFromHostSettingsAndMods() {
        val saves = requireNotNull(game.saves)
        val prefix = "%GameInstall%ATLYSS_Data/profileCollections/"
        for (name in listOf("atl_characterProfile_0", "atl_characterProfile_0_bak", "atl_itemBank", "tutorialProfile.json")) {
            assertEquals(name, SteamCloudSaves.localPath(prefix + name, saves))
        }
        assertNull(SteamCloudSaves.localPath(prefix + "steam_autocloud.vdf", saves))
        assertNull(SteamCloudSaves.localPath(prefix + "../Settings/hostSettings.json", saves))
        assertFalse(saves.upload)
        assertTrue(requireNotNull(game.unity).alignMirror)
        assertEquals(ModsSpec("PortHub/ATLYSS/modTextures", kind = "textures"), game.mods)
        assertEquals(setOf("ATLYSS_Data/Settings/**", "ATLYSS_Data/profileCollections/**"), game.data.exclude.toSet())
    }

    @Test fun beforeUpdateCopiesProfilesInsteadOfCrashLogs() {
        val root = temp.newFolder()
        val persistent = File(root, "PortHub/ATLYSS/Saves").apply { mkdirs() }
        File(persistent, "tombstone_00").writeText("crash log")
        val spec = requireNotNull(game.saves)
        val profiles = File(root, spec.target).apply { mkdirs() }
        File(profiles, "atl_characterProfile_0").writeText("progress")
        File(profiles, "steam_autocloud.vdf").writeText("metadata")
        val own = SaveKeeper.unityRoot(persistent, profiles)
        val files = SaveKeeper.find(own, own, emptyList(), spec.exclude, emptySet())
        val backup = requireNotNull(SaveKeeper(temp.newFolder()).keep(files, SaveKeeper.Why.UPDATE))
        assertEquals(setOf("atl_characterProfile_0"), files.keys)
        assertEquals("progress", File(backup.dir, "atl_characterProfile_0").readText())
        assertEquals(persistent, SaveKeeper.unityRoot(persistent, null))
        assertEquals(persistent, SaveKeeper.unityRoot(persistent, persistent.parentFile))
        assertEquals(persistent, SaveKeeper.unityRoot(persistent, File(persistent, "SaveData")))
    }

    @Test fun settingsCanBeChangedAndRestoredWithoutChangingTheCharacter() {
        val root = temp.newFolder()
        val slot = File(root, requireNotNull(game.saves).target + "/atl_characterProfile_0")
        slot.parentFile!!.mkdirs()
        slot.writeText("progress")
        val files = requireNotNull(game.config).files.map { File(root, it) }
        assertEquals(setOf("settings.json", "inputProfile.json"), files.map { it.name }.toSet())
        val config = ConfigFiles(temp.newFolder())
        val settings = files.single { it.name == "settings.json" }
        settings.parentFile!!.mkdirs()
        val original = """{"_inputStrafeMode":0,"_setGamepadType":1}"""
        settings.writeText(original)
        assertEquals(settings, config.find(emptyList(), files).single().file)
        config.set(settings, mapOf(listOf("_inputStrafeMode") to "1"))
        assertEquals("1", config.read(settings)!!.value("_inputStrafeMode"))
        config.restore(settings)
        assertEquals(original, settings.readText())
        assertEquals("progress", slot.readText())
    }
}
