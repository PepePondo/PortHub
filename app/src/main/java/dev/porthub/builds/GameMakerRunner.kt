package dev.porthub.builds

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/**
 * assets/gamemaker_functions.json, made by tools/gamemaker_check.py: the functions our GameMaker player [has], and by recipe those the
 * tested version of a game names although the player lacks them ([fine]). Every game has some of these and plays, so only others are
 * worth telling about.
 */
@Serializable
class GameMakerRunner(val release: String, private val has: String, private val fine: Map<String, String> = emptyMap()) {
    private val known by lazy { has.split(' ').toHashSet() }

    /** The [named] functions the player lacks and [recipe]'s tested version doesn't name. Empty when that version isn't on the list. */
    fun lacking(recipe: String, named: Set<String>): List<String> {
        val before = fine[recipe]?.split(' ')?.toHashSet() ?: return emptyList()
        return named.filter { it !in known && it !in before && !CONSOLE.containsMatchIn(it) }.sorted()
    }

    companion object {
        private val JSON = Json { ignoreUnknownKeys = true }
        /** A game only calls these on that console. */
        private val CONSOLE = Regex("^(psn|ps4|ps5|psvita|xboxone|xboxlive|xboxseries|switch|uwp|win8)_")
        private const val NAMED = 3

        fun parse(text: String): GameMakerRunner = JSON.decodeFromString(serializer(), text)

        /** What [lacking] means for the player, in one or two sentences. */
        fun explain(lacking: List<String>): String {
            val names = lacking.take(NAMED).joinToString() + if (lacking.size > NAMED) " and ${lacking.size - NAMED} more" else ""
            return (if (lacking.size == 1) "It uses a GameMaker function that the tested version doesn't and the player app doesn't support: $names."
            else "It uses ${lacking.size} GameMaker functions that the tested version doesn't and the player app doesn't support: $names.") +
                " The game, or parts of it, might not work."
        }
    }
}
