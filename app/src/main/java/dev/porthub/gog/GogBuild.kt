package dev.porthub.gog

import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonPrimitive

/** The choices made in GOG's lists of a game's versions and files. */
internal object GogBuild {
    /** The one of [builds], newest first, to download: [version], or the newest that isn't a beta. Null: GOG doesn't have [version]. */
    fun pick(builds: List<JsonObject>, version: String?): JsonObject? {
        val public = builds.filter { it["branch"] == null || it["branch"] is JsonNull }
        return if (version == null) public.firstOrNull() ?: builds.firstOrNull()
        else public.firstOrNull { it["version_name"]?.jsonPrimitive?.contentOrNull == version }
    }

    /**
     * Where a file GOG marks as "support" belongs in the game's folder. GOG's installer copies what's under "app" there, which for
     * Singularity is the game's own program. Null for the rest: installers for DirectX, PhysX and the like, and the settings and high
     * scores a game starts with, which a second download would put over the player's own.
     */
    fun supportPath(path: String, flags: List<String>): String? =
        if ("executable" in flags && path.startsWith("app/", ignoreCase = true)) path.substring(4).ifEmpty { null } else null

    /** [files] and those of [support] whose place isn't taken: they can come once per language, and the game's own files come first. */
    fun <T> withSupport(files: List<T>, support: List<T>, path: (T) -> String): List<T> {
        val taken = files.mapTo(HashSet()) { path(it).lowercase() }
        return files + support.filter { taken.add(path(it).lowercase()) }
    }
}
