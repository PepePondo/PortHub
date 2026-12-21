package dev.porthub.ports

import android.content.ContentResolver
import android.net.Uri
import android.provider.DocumentsContract
import java.io.IOException
import java.util.Locale

/**
 * Exports native PortHub apps for ES-DE's Android frontend.
 *
 * ES-DE launches Android apps from `.app` files (ports, androidgames or androidapps systems):
 * each is a plain text file containing only the package name, optionally followed by `/activity`.
 * A port whose launcher needs intent extras, or whose start activity skips its own file-access
 * prompt, can't be started that way; it isn't exported (see [directActivity]).
 * (`.steam` files are different: they hold a Steam App ID and launch Steam games through
 * GameNative/GameHub Lite/WinNative, not PortHub's apps.)
 */
object EsdeExport {
    data class App(val recipeId: String, val title: String, val packageName: String, val activity: String? = null)

    data class Shortcut(val fileName: String, val packageName: String, val activity: String? = null) {
        /** Exact contents ES-DE reads via `%ANDROIDAPP%=%FILEINJECT%`. */
        val contents: String get() = if (activity.isNullOrBlank()) packageName else "$packageName/$activity"
    }

    private val invalidChars = Regex("""[\\/:*?"<>|\u0000-\u001f\u007f]""")
    private val whitespace = Regex("""\s+""")

    private fun truncateBytes(text: String, maxBytes: Int): String {
        var bytes = 0
        val out = StringBuilder()
        var i = 0
        while (i < text.length) {
            val cp = text.codePointAt(i)
            val len = String(Character.toChars(cp)).toByteArray(Charsets.UTF_8).size
            if (bytes + len > maxBytes) break
            out.appendCodePoint(cp)
            bytes += len
            i += Character.charCount(cp)
        }
        return out.toString()
    }

    /** A safe ES-DE display name (the `.app` stem); never empty. */
    internal fun baseName(title: String, fallback: String): String {
        var clean = invalidChars.replace(title, " ")
        clean = truncateBytes(whitespace.replace(clean, " ").trim().trim('.', ' '), 120).trim()
        if (clean.isNotEmpty()) return clean
        clean = invalidChars.replace(fallback, " ").let { whitespace.replace(it, " ") }.trim().trim('.', ' ')
        return truncateBytes(clean, 120).trim().ifEmpty { "game" }
    }

    /**
     * The [StartSpec.activity] ES-DE can start on its own: the `.app` format carries no intent
     * extras, and an activity that skips the port's file-access prompt only works once the player
     * has allowed it (as in [dev.porthub.Actions.openPort]). Null: start it from PortHub instead.
     */
    internal fun directActivity(start: StartSpec?, fileAccessGranted: Boolean): String? =
        start?.takeIf { it.extras.isEmpty() && (!it.needsFileAccess || fileAccessGranted) }?.activity

    /** What [select] found: exportable apps, and installed games ES-DE can't launch (yet) directly. */
    internal data class Selection(val apps: List<App>, val needHome: List<String>, val notDirect: List<String>)

    /**
     * Picks the installed games ES-DE can launch, from [recipes] plus per-recipe evidence.
     *
     * A package being installed isn't enough on its own: several recipes share one app (the
     * Butterscotch and Rotating Art Launcher runners, Alabaster Dawn/CrossCode), so a shared
     * package only counts for a recipe with its own finished setup ([journalDone]), or recorded
     * by a setup of its own ([recorded], which a companion install also writes — those only count
     * with a finished setup of their own). A package only one recipe declares counts on its own,
     * for installs made before any record.
     * Installed apps with no bundled recipe (generic catalog installs, whose records outlive the
     * recipe) come from [journalDone]/[recorded] with a title in [extraTitles].
     *
     * [installed] and [launchable] are package names; [homePackages] maps a shared-runner recipe
     * to its home-screen app's package. [fileAccessGranted] is asked per start activity.
     */
    internal fun select(
        recipes: List<Recipe>,
        journalDone: Map<String, String>,
        recorded: Map<String, String>,
        installed: Set<String>,
        homePackages: Map<String, String>,
        launchable: Set<String>,
        extraTitles: Map<String, String> = emptyMap(),
        fileAccessGranted: (String) -> Boolean = { false },
    ): Selection {
        val explicitUsers = recipes.mapNotNull { it.apk.packageName }.groupingBy { it }.eachCount()
        val companionIds = recipes.flatMapTo(HashSet()) { it.companions }
        // A companion's app is installed during another game's setup (and recorded under the
        // companion's id), so for those recipes only their own finished setup counts.
        fun countsAsInstalled(recipe: Recipe, pkg: String): Boolean =
            journalDone[recipe.id] == pkg ||
                (recipe.id !in companionIds && (recorded[recipe.id] == pkg ||
                    (recipe.apk.packageName == pkg && (explicitUsers[pkg] ?: 0) <= 1)))
        fun title(recipe: Recipe): String = recipe.game?.takeIf { it.isNotBlank() } ?: recipe.name

        val apps = mutableListOf<App>()
        val needHome = mutableListOf<String>()
        val notDirect = mutableListOf<String>()
        for (recipe in recipes) {
            val pkg = recipe.apk.packageName ?: journalDone[recipe.id] ?: recorded[recipe.id] ?: continue
            if (pkg !in installed) continue
            if (recipe.launch != null) {
                val home = homePackages[recipe.id]
                if (home != null && home in installed) {
                    apps += App(recipe.id, title(recipe), home)
                } else if (countsAsInstalled(recipe, pkg)) {
                    needHome += title(recipe)
                }
                continue
            }
            if (!countsAsInstalled(recipe, pkg)) continue
            val start = recipe.start
            if (start != null) {
                val activity = directActivity(start, fileAccessGranted(pkg))
                if (activity == null) notDirect += title(recipe) else apps += App(recipe.id, title(recipe), pkg, activity)
            } else if (pkg in launchable) {
                apps += App(recipe.id, title(recipe), pkg)
            }
        }
        val knownIds = recipes.mapTo(HashSet()) { it.id }
        for (id in (journalDone.keys + recorded.keys) - knownIds) {
            val pkg = journalDone[id] ?: recorded[id] ?: continue
            val name = extraTitles[id]?.takeIf { it.isNotBlank() } ?: continue
            if (pkg in installed && pkg in launchable) apps += App(id, name, pkg)
        }
        return Selection(apps, needHome.distinct(), notDirect.distinct())
    }

    /** One shortcut per distinct installed app target, with deterministic unique filenames. */
    fun shortcuts(apps: List<App>): List<Shortcut> {
        val usedNames = HashSet<String>()
        val usedTargets = HashSet<String>()
        val result = mutableListOf<Shortcut>()
        for (app in apps) {
            val pkg = app.packageName.trim()
            if (pkg.isEmpty() || pkg.any { it.isWhitespace() }) continue
            val activity = app.activity?.trim()?.takeIf { it.isNotEmpty() }
            val target = if (activity == null) pkg else "$pkg/$activity"
            if (!usedTargets.add(target)) continue
            val base = baseName(app.title, app.recipeId)
            var fileName = "$base.app"
            if (!usedNames.add(fileName.lowercase(Locale.ROOT))) {
                val suffix = baseName(app.recipeId, "port")
                fileName = "$base ($suffix).app"
                var n = 2
                while (!usedNames.add(fileName.lowercase(Locale.ROOT))) {
                    fileName = "$base ($suffix $n).app"
                    n++
                }
            }
            result += Shortcut(fileName, pkg, activity)
        }
        return result
    }

    /** Writes or overwrites every shortcut directly inside the selected SAF folder. */
    fun write(resolver: ContentResolver, tree: Uri, shortcuts: List<Shortcut>): Int {
        val root = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree))
        val query = DocumentsContract.buildChildDocumentsUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree))
        // Keyed by lower-case name: providers on case-insensitive storage must overwrite, not duplicate.
        val existing = HashMap<String, Pair<Uri, Boolean>>()
        resolver.query(query, arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE,
        ), null, null, null)?.use { cursor ->
            while (cursor.moveToNext()) {
                val name = cursor.getString(1) ?: continue
                val id = cursor.getString(0) ?: continue
                existing[name.lowercase(Locale.ROOT)] = DocumentsContract.buildDocumentUriUsingTree(tree, id) to
                    (cursor.getString(2) == DocumentsContract.Document.MIME_TYPE_DIR)
            }
        } ?: throw IOException("Can't open the selected folder")
        // Fail before writing anything, not halfway through the folder.
        for (shortcut in shortcuts) {
            if (existing[shortcut.fileName.lowercase(Locale.ROOT)]?.second == true)
                throw IOException("There's a folder named ${shortcut.fileName} in the selected folder")
        }
        var written = 0
        for (shortcut in shortcuts) {
            val key = shortcut.fileName.lowercase(Locale.ROOT)
            try {
                val uri = existing[key]?.first
                    ?: DocumentsContract.createDocument(resolver, root, "application/octet-stream", shortcut.fileName)
                        ?.also { existing[key] = it to false }
                    ?: throw IOException("Can't create ${shortcut.fileName}")
                val bytes = shortcut.contents.toByteArray(Charsets.UTF_8)
                resolver.openOutputStream(uri, "wt")?.use { it.write(bytes) }
                    ?: throw IOException("Can't write ${shortcut.fileName}")
            } catch (e: IOException) {
                throw IOException(
                    if (written == 0) e.message else "${e.message} ($written shortcut${if (written == 1) "" else "s"} already written)",
                    e,
                )
            }
            written++
        }
        return written
    }
}
