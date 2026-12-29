package dev.porthub.ui

import dev.porthub.ports.Catalog
import dev.porthub.ports.Recipe

/** Search the displayed title and the names of the ports offered for this copy. */
internal class GameSearch(query: String) {
    private val words = query.trim()
    private val plain = Catalog.normalize(words)

    private fun matchesName(name: String): Boolean =
        name.contains(words, ignoreCase = true) ||
            (plain.isNotEmpty() && plain in Catalog.normalize(name))

    private fun matchesRecipe(recipe: Recipe): Boolean =
        recipe.game?.let(::matchesName) == true || recipe.aliases.any(::matchesName)

    fun matches(title: String, recipes: List<Recipe>): Boolean =
        matchesName(title) || recipes.any(::matchesRecipe)

    fun matches(title: String, recipe: Recipe): Boolean =
        matchesName(title) || matchesRecipe(recipe)
}
