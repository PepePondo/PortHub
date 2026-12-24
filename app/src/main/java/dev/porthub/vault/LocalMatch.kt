package dev.porthub.vault

import dev.porthub.ports.Recipe
import dev.porthub.store.LibraryGame

/**
 * What the check of the player's own files says about [game]. Only about the files: how the port fits the device is another question.
 * [tested]: whether its code is the same as a version PortHub tested; null when there's none to compare with. It's only told, never a reason
 * to refuse: updates and other stores change these files too. [missing]: files the port looks for that aren't there. [problem]: why this copy can't be used at all.
 */
data class LocalMatch(
    val game: LibraryGame, val recipe: Recipe, val bytes: Long = 0, val missing: List<String> = emptyList(), val problem: String? = null, val otherGame: Boolean = false,
    val tested: Boolean? = null,
    /** Where the files are, to read them again. */
    val build: LocalBuild? = null,
) {
    enum class Verdict { READY, MISSING, WRONG_VERSION, OTHER_GAME }

    val verdict get() = when {
        otherGame -> Verdict.OTHER_GAME
        problem != null -> Verdict.WRONG_VERSION
        missing.isNotEmpty() -> Verdict.MISSING
        else -> Verdict.READY
    }
}
