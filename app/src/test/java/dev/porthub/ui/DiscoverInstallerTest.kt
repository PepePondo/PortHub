package dev.porthub.ui

import dev.porthub.device.Fit
import dev.porthub.ports.RecipeRepository
import dev.porthub.ports.SetupLevel
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Test
import java.io.File

class DiscoverInstallerTest {
    private val tested = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .first().copy(id = "tested", verified = true)
    private val easy = tested.copy(id = "easy", verified = false)
    private val row = LibRow(LibraryGame(Store.STEAM, "1", "Example"), 2, 2,
        installable = listOf(tested, easy))

    @Test fun neverCombineCapabilitiesFromDifferentInstallers() {
        assertNull(row.matchingInstaller(listOf(Refinement.TESTED, Refinement.EASY), emptyMap()) {
            if (it === easy) SetupLevel.ONE_CLICK else SetupLevel.MANUAL
        })
    }

    @Test fun deviceFilterReturnsTheQualifyingInstallerForTheCard() {
        for (fit in listOf(Fit.TESTED, Fit.MEETS)) {
            val fits = mapOf(tested to Fit.BLOCKED, easy to fit)
            assertSame(easy, row.matchingInstaller(listOf(Refinement.DEVICE), fits) { null })
            assertNull(row.matchingInstaller(listOf(Refinement.DEVICE, Refinement.TESTED), fits) { null })
        }
    }

    @Test fun missingLimitedAndUnknownAreNotPositiveDeviceMatches() {
        for (fit in listOf(Fit.UNKNOWN, Fit.LIMITED, Fit.BLOCKED)) {
            assertNull(row.matchingInstaller(listOf(Refinement.DEVICE), mapOf(tested to fit)) { null })
        }
    }
}
