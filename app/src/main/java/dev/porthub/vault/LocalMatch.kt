package dev.porthub.vault

import dev.porthub.ports.Recipe
import dev.porthub.store.LibraryGame

/** A [game] found in the player's own files. [problem]: what's wrong with this copy; not [usable]: its port can't take it. */
data class LocalMatch(val game: LibraryGame, val recipe: Recipe, val bytes: Long, val problem: String?, val usable: Boolean)
