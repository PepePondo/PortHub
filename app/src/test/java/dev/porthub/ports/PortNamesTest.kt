package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class PortNamesTest {
    private fun short(title: String, game: String, repo: String? = "owner/Repo") = PortNames.short(title, game, repo)

    @Test fun namesThePortNotTheGame() {
        assertEquals("CelesteAndroid", short("Celeste (CelesteAndroid)", "Celeste"))
        assertEquals("pop-sot-android", short("Prince of Persia: The Sands of Time (pop-sot-android)", "Prince of Persia: The Sands of Time"))
        assertEquals("Ship of Harkinian", short("Ocarina of Time (Ship of Harkinian)", "The Legend of Zelda: Ocarina of Time"))
        assertEquals("Androidborn", short("Skyrim (Androidborn)", "The Elder Scrolls V: Skyrim"))
        assertEquals("Julius", short("Caesar III (Julius)", "Caesar 3"))
        assertEquals("halo-ce-universal", short("Halo: Combat Evolved (halo-ce-universal, bnunu)", "Halo: Combat Evolved"))
    }

    @Test fun theGameMayBeInTheBrackets() {
        assertEquals("Aerofoil", short("Aerofoil (Glider PRO)", "Glider PRO"))
        assertEquals("BlueWake", short("BlueWake (The Wind Waker)", "The Legend of Zelda: The Wind Waker"))
        assertEquals("SymphonyRecomp", short("SymphonyRecomp (Symphony of the Night, sergiomanzur)", "Castlevania: Symphony of the Night"))
    }

    @Test fun aKindIsNotAName() {
        assertEquals("rePOP", short("Prince of Persia: The Sands of Time (Android)", "Prince of Persia: The Sands of Time", "FulGerNet/rePOP"))
        assertEquals("2 Ship 2 Harkinian", short("2 Ship 2 Harkinian (Android)", "The Legend of Zelda: Majora's Mask"))
        assertEquals("Celeste (Android)", short("Celeste (Android)", "Celeste", null))
        assertEquals("Repo", short("Ocarina of Time (Switch 2, Android)", "The Legend of Zelda: Ocarina of Time"))
    }

    @Test fun whatIsntClearStaysWhole() {
        assertEquals("2 Ship 2 Harkinian (Outdated)", short("2 Ship 2 Harkinian (Outdated)", "The Legend of Zelda: Majora's Mask"))
        assertEquals("Half-Life via Xash3D FWGS", short("Half-Life via Xash3D FWGS", "Half-Life"))
    }

    @Test fun licencesAreOnlyWhatTheCatalogSays() {
        assertNull(PortNames.licence(null))
        assertEquals("MIT", PortNames.licence(CatalogLicense("MIT")))
        assertEquals("Not specified", PortNames.licence(CatalogLicense("NOASSERTION", "no SPDX license in the repository")))
        assertEquals("Not specified", PortNames.licence(CatalogLicense("NOASSERTION", "license not declared")))
        assertEquals("Custom, see its source", PortNames.licence(CatalogLicense("NOASSERTION", "revival project with a custom license statement")))
    }
}
