package dev.porthub.steam

import dev.porthub.ports.SaveSpec
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class SteamCloudPathTest {
    @Test fun withoutAMappingTheRootTokenBecomesAFolder() {
        assertEquals("GameInstall/Saves/0.celeste", SteamCloudSaves.localPath("%GameInstall%Saves/0.celeste", null))
        assertEquals("WinAppDataLocal/Game/a.sav", SteamCloudSaves.localPath("%WinAppDataLocal%Game\\a.sav", null))
    }

    @Test fun aMappingKeepsOnlyFilesUnderItsPrefix() {
        val spec = SaveSpec(cloud = "%GameInstall%Saves/", target = "PortHub/Celeste/Saves")
        assertEquals("0.celeste", SteamCloudSaves.localPath("%GameInstall%Saves/0.celeste", spec))
        assertEquals("sub/1.celeste", SteamCloudSaves.localPath("%GameInstall%saves/sub/1.celeste", spec))
        assertNull(SteamCloudSaves.localPath("%GameInstall%Other/x", spec))
        assertNull(SteamCloudSaves.localPath("%GameInstall%Saves/../../evil", spec))
    }

    @Test fun anEmptyPrefixTakesFilesWrittenThroughTheCloudApi() {
        // Games that save with SteamRemoteStorage (Bomb Rush Cyberfunk) have bare cloud file names, no root token.
        val spec = SaveSpec(cloud = "", target = "PortHub/Bomb Rush Cyberfunk/Saves/SaveData")
        assertEquals("GameProgress0.brp", SteamCloudSaves.localPath("GameProgress0.brp", spec))
        assertNull(SteamCloudSaves.localPath("../evil", spec))
    }
}
