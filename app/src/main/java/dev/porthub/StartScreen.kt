package dev.porthub

/**
 * PortHub's pages, and which one Back returns to: the last one of the list is on screen. The hub (Home, Library, Discover) is always
 * the first. No account is ever needed to get past a page.
 */
internal object StartScreen {
    const val SETUP = "setup"
    const val ACCOUNTS = "accounts"
    const val LIBRARY = "library"
    /** "Where are your games?": a store, PC files or console files. */
    const val ADD = "add"
    const val ADD_FILES = "add:files"
    /** The same page, at its list of games. */
    const val ADD_LIST = "add:list"
    const val ADD_CONSOLE = "add:console"

    /** How the first-run guide was left. */
    enum class After { ADD, BROWSE, SKIP }

    /** [hasGames]: a store is signed in or console backups are added, from a version that may not have had the guide yet. */
    fun first(setupDone: Boolean, hasGames: Boolean) = if (setupDone || hasGames) LIBRARY else SETUP

    fun afterSetup(how: After): List<String> = if (how == After.ADD) arrayListOf(LIBRARY, ADD) else arrayListOf(LIBRARY)

    /** Another copy of a game takes the place of the one on screen, so Back doesn't walk through copies. */
    fun open(pages: List<String>, next: String): List<String> = when {
        pages.lastOrNull() == next -> pages
        next.startsWith("game:") && pages.last().startsWith("game:") -> ArrayList(pages.dropLast(1) + next)
        else -> ArrayList(pages + next)
    }

    fun back(pages: List<String>): List<String> = if (pages.size > 1) ArrayList(pages.dropLast(1)) else arrayListOf(LIBRARY)
}
