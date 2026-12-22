package dev.porthub

/** Which screen PortHub shows when it opens or a step is finished. No account is ever needed to get past one. */
internal object StartScreen {
    const val SETUP = "setup"
    const val ACCOUNTS = "accounts"
    const val LIBRARY = "library"

    /** [hasGames]: a store is signed in or console backups are added, from a version that may not have had the guide yet. */
    fun first(setupDone: Boolean, hasGames: Boolean) = if (setupDone || hasGames) LIBRARY else SETUP

    /** After the guide, which the player finished or skipped. [addGames]: they chose to sign in or add backups now. */
    fun afterSetup(addGames: Boolean) = if (addGames) ACCOUNTS else LIBRARY
}
