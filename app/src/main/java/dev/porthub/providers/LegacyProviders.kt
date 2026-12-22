package dev.porthub.providers

import dev.porthub.ports.Recipe
import dev.porthub.setup.SetupStep
import dev.porthub.store.LibraryGame

/** Kinds of port whose work is still in [dev.porthub.Actions]. They only describe themselves here. */
sealed class LegacyProvider(
    final override val id: String,
    final override val ownApp: Boolean,
    private val steps: List<SetupStep>,
    final override val counted: Int = 3,
) : PortProvider {
    final override fun steps(recipe: Recipe) = steps
    final override suspend fun prepare(host: SetupHost) = host.legacy()
}

/** macOS games: the files go to shared storage, then PortHub builds the app that runs them there. */
object MacProvider : LegacyProvider("macos", true, listOf(SetupStep.PREPARE, SetupStep.BUILD, SetupStep.INSTALL)) {
    override fun handles(recipe: Recipe) = recipe.macos != null
}

/** Hades' Windows version, in PortHub's own runner. */
object HadesProvider : LegacyProvider("hades", true, listOf(SetupStep.BUILD, SetupStep.INSTALL)) {
    override fun handles(recipe: Recipe) = recipe.hadesAudio != null
}

/** Ports that import a game built into their own app. Building and installing are one step in the journal. */
object EmbedProvider : LegacyProvider("embed", false, listOf(SetupStep.BUILD), counted = 2) {
    override fun handles(recipe: Recipe) = recipe.embed != null
    override fun nextStep(recipe: Recipe, game: LibraryGame) = " — the port imports the game the first time it opens"
}
