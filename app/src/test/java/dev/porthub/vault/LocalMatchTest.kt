package dev.porthub.vault

import dev.porthub.ports.ApkSource
import dev.porthub.ports.DataSpec
import dev.porthub.ports.Recipe
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import dev.porthub.vault.LocalMatch.Verdict
import org.junit.Assert.assertEquals
import org.junit.Test

class LocalMatchTest {
    private val game = LibraryGame(Store.STEAM, "1", "Game")
    private val recipe = Recipe(id = "p", name = "Port", apk = ApkSource(), data = DataSpec(mode = "shared", target = "Port"))

    @Test fun `each result has its own verdict, the best one first`() {
        val all = listOf(
            LocalMatch(game, recipe, problem = "Another game", otherGame = true), LocalMatch(game, recipe, problem = "The Linux version"),
            LocalMatch(game, recipe, 5, listOf("data.win")), LocalMatch(game, recipe, 5),
        )
        assertEquals(listOf(Verdict.READY, Verdict.MISSING, Verdict.WRONG_VERSION, Verdict.OTHER_GAME), all.map { it.verdict }.sorted())
    }
}
