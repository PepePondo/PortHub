package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class OffersOrderTest {

    private fun recipe(id: String, mode: String, unavailable: String? = null) =
        Recipe(id = id, name = id, apk = ApkSource(repo = "x/$id"), data = DataSpec(mode = mode), unavailable = unavailable)

    @Test fun automaticInstallersLeadAndTheRestBecomeAlternatives() {
        val (primary, alternatives) = Offers.primaryAndAlternatives(
            listOf(recipe("picker", "stage"), recipe("auto", "shared"), recipe("broken", "shared", unavailable = "gone"))
        )
        assertEquals(listOf("auto"), primary.map { it.id })
        assertEquals(listOf("picker", "broken"), alternatives.map { it.id })
    }

    @Test fun withoutAnAutomaticInstallerNothingIsFoldedAway() {
        val all = listOf(recipe("a", "stage"), recipe("b", "none"))
        val (primary, alternatives) = Offers.primaryAndAlternatives(all)
        assertEquals(all, primary)
        assertTrue(alternatives.isEmpty())
    }

    @Test fun celesteLeadsWithTheRotatingArtLauncherBuild() {
        val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        val celeste = recipes.filter { 504230 in it.steamAppIds }
        val (primary, alternatives) = Offers.primaryAndAlternatives(celeste)
        assertEquals(listOf("rotating-art-celeste"), primary.map { it.id })
        assertEquals(listOf("celeste-android"), alternatives.map { it.id })
        assertEquals(listOf(504233), primary.single().steam.depots)
    }
}
