package dev.porthub.gog

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class GogBuildTest {
    private fun builds(text: String) = Json.parseToJsonElement(text).jsonArray.map { it.jsonObject }
    private fun id(b: kotlinx.serialization.json.JsonObject?) = b?.get("build_id")?.toString()?.trim('"')

    private val versions = builds(
        """[{"build_id":"4","branch":"beta","version_name":"1.3"},{"build_id":"3","branch":null,"version_name":"1.2.16"},
            {"build_id":"2","version_name":"1.1.8"},{"build_id":"1","branch":"old","version_name":"1.0"}]""",
    )

    @Test fun theNewestPublicVersionUnlessOneIsAskedFor() {
        assertEquals("3", id(GogBuild.pick(versions, null)))
        assertEquals("2", id(GogBuild.pick(versions, "1.1.8")))
    }

    @Test fun aVersionGogNoLongerHasIsNotReplacedByAnother() {
        assertNull(GogBuild.pick(versions, "1.1.7"))
        assertNull("a beta's name isn't a public version", GogBuild.pick(versions, "1.3"))
    }

    @Test fun onlyProgramsGogsInstallerPutsInTheGameFolderAreKept() {
        // From GOG's list for Singularity.
        val program = listOf("support", "executable")
        assertEquals("Binaries/Singularity.exe", GogBuild.supportPath("app/Binaries/Singularity.exe", program))
        assertNull(GogBuild.supportPath("add/PhysX-9.16.0318-SystemSoftware.exe", program))
        assertNull(GogBuild.supportPath("galaxy_singularity_2.0.0.5.exe", program))
        assertNull(GogBuild.supportPath("application/a.exe", program))
        // RollerCoaster Tycoon 2's: the player's own may be there by now.
        assertNull(GogBuild.supportPath("app/Saved Games/scores.dat", listOf("support")))
    }

    @Test fun theGamesOwnFilesComeBeforeTheInstallers() {
        val files = listOf("game.ini" to "game", "a.pak" to "game")
        val support = listOf("Game.ini" to "installer", "game.exe" to "english", "game.exe" to "german")
        assertEquals(files + ("game.exe" to "english"), GogBuild.withSupport(files, support) { it.first })
    }
}
