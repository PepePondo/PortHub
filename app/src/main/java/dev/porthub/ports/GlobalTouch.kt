package dev.porthub.ports

import android.content.Context
import dev.porthub.touch.TouchSettings
import dev.porthub.touch.TouchStore

/**
 * The touch layout every game uses, unless it has one of its own. PortHub keeps it and gives a copy to each game's app, which keeps
 * that in the same format.
 */
class GlobalTouch(private val context: Context) {
    private val prefs = context.getSharedPreferences("global_touch_sync", Context.MODE_PRIVATE)
    private val file = java.io.File(context.filesDir, "porthub_touch.json")

    /** The shared layout, or the standard one if the player hasn't saved any. */
    fun load(): TouchSettings = TouchStore.load(context) ?: TouchSettings.standard()

    /** Whether the player saved a shared layout. */
    fun kept(): Boolean = file.isFile

    fun save(settings: TouchSettings): Boolean = TouchStore.save(context, settings)

    /** What [pkg]'s app was last given, to tell a change made in the game from our own copy. */
    fun lastSynced(pkg: String): String? = prefs.getString(pkg, null)

    fun markSynced(pkg: String, json: String) { prefs.edit().putString(pkg, json).apply() }

    /** Whether [pkg] has a layout of its own. */
    fun custom(pkg: String): Boolean = prefs.getBoolean("custom:$pkg", false)

    fun setCustom(pkg: String, on: Boolean) { prefs.edit().putBoolean("custom:$pkg", on).apply() }

    /** Whether [pkg]'s app still has to get the shared layout. Known without asking it, so opening a game doesn't wait for nothing. */
    fun waiting(pkg: String): Boolean = kept() && !custom(pkg) && lastSynced(pkg) != load().toJson()
}

/** Whose layout wins when a game's app and PortHub have different ones. */
object GlobalTouchSync {
    enum class Action { NONE, KEEP_LOCAL, PUSH_GLOBAL }

    /**
     * [local] is what the game's app has now, [last] what it was last given (null: nothing yet), [global] the shared layout,
     * [standards] what an app has before anything was changed, also after it was installed again, and [custom] whether the game has a
     * layout of its own. What the player changed in a game stays.
     */
    fun decide(local: String, last: String?, global: String, standards: Set<String>, custom: Boolean): Action = when {
        local == global -> Action.NONE
        custom -> Action.KEEP_LOCAL
        local in standards || local == last -> Action.PUSH_GLOBAL
        else -> Action.KEEP_LOCAL
    }
}
