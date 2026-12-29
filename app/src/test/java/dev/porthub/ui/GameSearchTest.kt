package dev.porthub.ui

import dev.porthub.ports.Recipe
import dev.porthub.ports.RecipeRepository
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class GameSearchTest {
    @Test fun literalAndNormalisedSearchWorkWithoutAnInstaller() {
        val none = emptyList<Recipe>()
        assertTrue(GameSearch("  ").matches("Half-Life", none))
        assertTrue(GameSearch(" half LIFE ").matches("Half-Life", none))
        assertTrue(GameSearch("III").matches("Heroes 3", none))
        assertTrue(GameSearch("日本").matches("日本語", none))
        assertFalse(GameSearch("!!!").matches("Half-Life", none))
        assertFalse(GameSearch("the").matches("Half-Life", none))
    }

    @Test fun importAndLibrarySearchTheSameNames() {
        val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).first()
            .copy(game = "Deus Ex", aliases = listOf("Deus Ex GOTY"))
        for (query in listOf("deus-ex", " GOTY ")) {
            val search = GameSearch(query)
            assertTrue(search.matches("Store title", recipe))
            assertTrue(search.matches("Store title", listOf(recipe)))
        }
        assertFalse(GameSearch("GOTY").matches("Store title", emptyList()))
    }
}
