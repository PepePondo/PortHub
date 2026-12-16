package dev.porthub.store

import android.content.Context
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/** What the player chose about a game: whether it's a favourite, and which of its installed ports Play starts. Kept on the device only. */
class Shelf(context: Context) {
    private val prefs = context.getSharedPreferences("shelf", Context.MODE_PRIVATE)
    private val _favourites = MutableStateFlow(prefs.getStringSet("favourites", null).orEmpty().toSet())
    /** Game keys ([LibraryGame.key]). */
    val favourites: StateFlow<Set<String>> = _favourites

    fun setFavourite(game: String, on: Boolean) {
        _favourites.value = if (on) _favourites.value + game else _favourites.value - game
        prefs.edit().putStringSet("favourites", _favourites.value).apply()
    }

    /** The id of the recipe Play starts, if one was chosen. */
    fun port(game: String): String? = prefs.getString("port_$game", null)
    fun setPort(game: String, recipe: String) = prefs.edit().putString("port_$game", recipe).apply()
}
