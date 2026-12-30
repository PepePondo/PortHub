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
        assertTrue(loader.hatDpad)
        assertTrue(loader.padWasd)
        assertTrue(loader.clipFog)
        assertFalse(Il2cppSpec().clipFog)
        assertFalse(Il2cppSpec().padWasd)
        assertEquals("BUTTON_L1", loader.padBindings["BUTTON_START"])
        assertEquals("BUTTON_Y", loader.padBindings["BUTTON_X"])
        assertEquals("BUTTON_R1", loader.padBindings["BUTTON_Y"])
        assertEquals("C", loader.padBindings["BUTTON_L1"])
        assertEquals("R", loader.padBindings["BUTTON_R1"])
        assertTrue(loader.nativeStackRoots)
        assertFalse(Il2cppSpec().nativeStackRoots)
        assertEquals("", UnityBuilder.padProperty(Il2cppSpec().padBindings))
        assertEquals("gamepad", loader.pad)
    }

    @Test fun padBindingsRejectSystemKeysAndExtraProperties() {
        assertEquals("padBindings=BUTTON_Y:BUTTON_R1,BUTTON_R1:R\n",
            UnityBuilder.padProperty(mapOf("BUTTON_Y" to "BUTTON_R1", "BUTTON_R1" to "R")))
        for ((src, dst) in listOf("HOME" to "C", "BUTTON_X" to "POWER", "BUTTON_X" to "R\nargs=x")) {
            assertThrows(IllegalArgumentException::class.java) { UnityBuilder.padProperty(mapOf(src to dst)) }
        }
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
