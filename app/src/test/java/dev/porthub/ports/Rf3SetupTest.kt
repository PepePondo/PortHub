package dev.porthub.ports

import java.io.File
import org.junit.Assert.*
import org.junit.Test

class Rf3SetupTest {
    private val draft = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == Rf3Setup.ID }

    @Test fun onlyBundledBuildOffersAutomaticSetup() {
        assertFalse(draft.automatic)
        val ready = Rf3Setup.bundled(draft)
        assertTrue(ready.automatic)
        assertFalse(ready.verified)
        assertTrue(ready.experimental)
        assertEquals("dev.porthub.rf3s", ready.apk.packageName)
        assertEquals("private", ready.data.mode)
        assertEquals(ready.steam.files, ready.data.include)
        assertThrows(IllegalArgumentException::class.java) { Rf3Setup.bundled(draft.copy(steamAppIds = listOf(1))) }
    }

    @Test fun onlyCompleteSetsAllowed() {
        val paths = listOf("GameAssembly.dll", "folder/game.bundle")
        Rf3Setup.checkPaths(paths, paths.reversed())
        for (invalid in listOf(paths.drop(1), paths + "extra", paths + paths, paths.map { "GameAssembly.dll" })) {
            assertThrows(IllegalArgumentException::class.java) { Rf3Setup.checkPaths(paths, invalid) }
        }
    }

    @Test fun noEscapeFromGameDirectory() {
        for (name in listOf("/root", "../x", "x/../y", "./x", "x\\y", "x//y", "")) {
            assertThrows(IllegalArgumentException::class.java) { Rf3Setup.checkPaths(listOf(name), listOf(name)) }
        }
    }
}
