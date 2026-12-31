package dev.porthub.ports

import dev.porthub.builds.Platform
import dev.porthub.steam.SteamCloudSaves
import org.junit.Assert.*
import org.junit.Test
import java.io.File

class SignalisTest {
    private val game = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "signalis-unity" }

    @Test fun windowsSteamOwnershipAndSharedControls() {
        val unity = requireNotNull(game.unity)
        val loader = requireNotNull(unity.il2cpp)
        assertEquals(Platform.WINDOWS, game.platform)
        assertEquals("steamApp=1262350\n", UnityBuilder.steamProperty(game, true))
        assertEquals("", UnityBuilder.steamProperty(game, false))
        assertNull(loader.patch)
        // SIGNALIS queries achievements at chapter boundaries even when the client failed to initialize.
        assertTrue(loader.steamId)
        assertTrue(loader.needsSteam)
        assertTrue(loader.fmod201To202)
        assertEquals(2, requireNotNull(loader.fmod).files.size)
        assertFalse(Il2cppSpec().fmod201To202)
        assertFalse(Il2cppSpec().writableDataPath)
        assertEquals("dev.porthub.signalis", game.touchPackage)
        assertEquals(game.apk.packageName, game.touchPackage)
        assertTrue(loader.clipFog)
        assertFalse(Il2cppSpec().clipFog)
        assertEquals("rgb10a2", loader.renderTargets)
        assertNull(Il2cppSpec().renderTargets)
        assertEquals(mapOf("save/01/settings.ini" to listOf("fogfx=false", "mirrorfx=false")), unity.firstSettings)
        assertTrue(loader.nativeStackRoots)
        assertFalse(Il2cppSpec().nativeStackRoots)
        assertEquals("legacyDualShock", loader.pad)
        assertEquals("xinput=legacy\n", UnityBuilder.padProperty(loader))
    }

    @Test fun legacyPadIsOptInAndDoesNotDuplicateHatEvents() {
        assertEquals("hatDpad=on\n", UnityBuilder.padProperty(Il2cppSpec()))
        assertEquals("hatDpad=on\n", UnityBuilder.padProperty(Il2cppSpec(pad = "incontrol")))
        assertEquals("", UnityBuilder.padProperty(Il2cppSpec(hatDpad = false)))
        assertEquals("xinput=legacy\n", UnityBuilder.padProperty(Il2cppSpec(pad = "legacyDualShock", hatDpad = false)))
    }

    @Test fun firstSettingsStayInsideTheSavesFolder() {
        assertEquals("", UnityBuilder.firstSettingsLine(UnitySpec(player = game.unity!!.player, dataDir = "D", packageName = "p")))
        val spec = requireNotNull(game.unity)
        val line = UnityBuilder.firstSettingsLine(spec.copy(firstSettings = mapOf("save/a.ini" to listOf("x=1", "y=2"), "b.ini" to listOf("z=3"))))
        assertEquals("firstSettings=save/a.ini|x=1|y=2;b.ini|z=3\n", line)
        for (bad in listOf("../a.ini", "/a.ini", "save/../../a.ini", "a|b.ini"))
            assertThrows(IllegalArgumentException::class.java) { UnityBuilder.firstSettingsLine(spec.copy(firstSettings = mapOf(bad to listOf("x=1")))) }
    }

    @Test fun onlySteamSaveTreeMapsAndUploadsStayOff() {
        val saves = requireNotNull(game.saves)
        val unity = requireNotNull(game.unity)
        assertEquals("save", UnityBuilder.dataSaveFolder(unity.dataDir, saves.cloud))
        assertTrue(requireNotNull(unity.il2cpp).writableDataPath)
        assertEquals("PortHub/SIGNALIS/Saves/save", saves.target)
        assertEquals("slot/1", SteamCloudSaves.localPath("%GameInstall%SIGNALIS_Data/save/slot/1", saves))
        assertNull(SteamCloudSaves.localPath("%GameInstall%SIGNALIS_Data/save-old/slot/1", saves))
        assertNull(SteamCloudSaves.localPath("%GameInstall%SIGNALIS_Data/save/../other", saves))
        assertFalse(saves.upload || saves.gogUpload)
    }
}
