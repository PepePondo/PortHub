package dev.porthub.ui

import dev.porthub.setup.Readiness

internal enum class HeroAction(val heading: String, val label: String, val launch: Boolean = false) {
    PROGRESS("In progress", "See progress"),
    FINISH("Setup incomplete", "Finish setup"),
    REVIEW("Check installation", "View game"),
    INSTALLED("Installed", "Play", true),
    READY("Ready to play", "Play", true),
    CONTINUE("Continue playing", "Play", true),
}

internal fun heroAction(ready: Readiness, played: Long): HeroAction = when (ready) {
    Readiness.REPLACED, Readiness.NOT_INSTALLED -> HeroAction.REVIEW
    Readiness.UNFINISHED -> HeroAction.FINISH
    // In-port steps aren't observable. Keep previously launched ports accessible.
    Readiness.STEPS_LEFT -> if (played > 0) HeroAction.INSTALLED else HeroAction.FINISH
    // Older installs predate the setup journal.
    Readiness.UNKNOWN -> HeroAction.INSTALLED
    Readiness.READY -> if (played > 0) HeroAction.CONTINUE else HeroAction.READY
}

/** An explicit choice may open a port to finish its own setup. A shortcut cannot consent for the player. */
internal enum class LaunchChoice { SHORTCUT, PLAY, PLAY_ANYWAY }

internal fun launchAllowed(ready: Readiness, played: Boolean, choice: LaunchChoice): Boolean = when (choice) {
    LaunchChoice.SHORTCUT -> heroAction(ready, if (played) 1L else 0L).launch
    LaunchChoice.PLAY -> ready == Readiness.READY || ready == Readiness.UNKNOWN || ready == Readiness.STEPS_LEFT
    LaunchChoice.PLAY_ANYWAY -> ready == Readiness.UNFINISHED || ready == Readiness.REPLACED
}
