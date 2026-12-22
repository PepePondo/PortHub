package dev.porthub

import dev.porthub.builds.BuildCheck
import dev.porthub.builds.BuildInspector
import dev.porthub.builds.BuildRecord
import dev.porthub.builds.BuildRequest
import dev.porthub.builds.FileEntry
import dev.porthub.builds.StoreBuild
import dev.porthub.builds.WrongBuildException
import dev.porthub.builds.accountKey
import dev.porthub.ports.InstallNotConfirmedException
import dev.porthub.ports.PortBridge
import dev.porthub.ports.PortJson
import dev.porthub.ports.PortStatus
import dev.porthub.setup.BuiltApp
import dev.porthub.setup.Readiness
import dev.porthub.setup.SetupStatus
import dev.porthub.setup.SetupStep
import dev.porthub.steam.isSteamTimeout
import dev.porthub.steam.SteamBuilds
import dev.porthub.store.StoreDownloader
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import dev.porthub.ports.LaunchSpec
import dev.porthub.ports.ApkSource
import dev.porthub.ports.DEFAULT_APK_PATTERN
import dev.porthub.ports.CatalogPort
import dev.porthub.ports.Cabinet
import dev.porthub.ports.DirectXFile
import dev.porthub.ports.DataSpec
import dev.porthub.ports.Recipe
import dev.porthub.ports.HadesSetup
import dev.porthub.ports.HadesSaves
import dev.porthub.providers.ApkProvider
import dev.porthub.providers.GameBuild
import dev.porthub.providers.Providers
import dev.porthub.providers.SetupHost
import dev.porthub.providers.SetupPart
import dev.porthub.providers.UnityProvider
import dev.porthub.providers.UnityTools
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import dev.porthub.steam.rootMessage
import dev.porthub.vault.Listing
import dev.porthub.vault.LocalCheck
import dev.porthub.vault.LocalSource
import dev.porthub.vault.SourceGoneException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.withLock

/** Asks the UI for a yes/no, with an optional link to read first ([url]); [result] gets the answer. */
class ConfirmRequest(
    val title: String,
    val text: String,
    val confirm: String,
    val url: String? = null,
    val urlLabel: String? = null,
    val result: CompletableDeferred<Boolean>,
)

/** Asks the UI to show the system folder picker; [result] gets the chosen tree, or null. */
class TreeRequest(val initialUri: Uri?, val title: String, val result: CompletableDeferred<Uri?>)

/**
 * The steps of setting up a port. Each step can run on its own (the per-step buttons) or as part
 * of [setUp], which chains them and only pauses where Android needs the user (install
 * confirmation, folder picker).
 */
class Actions(private val ctx: Context) {
    internal val foreground = MutableStateFlow(false)
    private val s get() = PortHubApp.services

    private val _treeRequest = MutableStateFlow<TreeRequest?>(null)
    val treeRequest: StateFlow<TreeRequest?> = _treeRequest

    private val _confirmRequest = MutableStateFlow<ConfirmRequest?>(null)
    val confirmRequest: StateFlow<ConfirmRequest?> = _confirmRequest

    private val questions = kotlinx.coroutines.sync.Mutex()

    /** Asks the player a yes/no. Setups run side by side and there's one dialog, so each question waits for the one before. */
    private suspend fun ask(title: String, text: String, confirm: String, url: String? = null, urlLabel: String? = null): Boolean = questions.withLock {
        val answer = CompletableDeferred<Boolean>()
        _confirmRequest.value = ConfirmRequest(title, text, confirm, url, urlLabel, answer)
        try { answer.await() } finally { _confirmRequest.value = null }
    }

    /** Called by the UI when the player answers a [ConfirmRequest]. */
    fun completeConfirmRequest(yes: Boolean) {
        _confirmRequest.value?.result?.complete(yes)
        _confirmRequest.value = null
    }

    fun downloadKey(game: LibraryGame) = "dl:${game.key}"
    fun apkKey(recipe: Recipe) = "apk:${recipe.id}"
    fun dataKey(recipe: Recipe) = "data:${recipe.id}"
    fun setupKey(recipe: Recipe) = "setup:${recipe.id}"
    /** What a setup of [recipe] is busy with, from [jobs]: its download, build, copy or home-screen app. */
    fun setupPart(game: LibraryGame, recipe: Recipe, jobs: Map<String, JobState>): JobState? =
        listOf(downloadKey(game), apkKey(recipe), dataKey(recipe), homeKey(recipe)).firstNotNullOfOrNull { k -> jobs[k]?.takeIf { it.running } }
    fun homeKey(recipe: Recipe) = "home:${recipe.id}"
    fun isoKey(recipe: Recipe) = "iso:${recipe.id}"
    fun cloudKey(game: LibraryGame) = "cloud:${game.key}"

    private fun hadesSaves() = HadesSaves(ctx, s.bridge, s.unityBuilder.signingCertificate())

    /** Hades' saves as .sav files, to or from Files -> PortHub Saves. */
    fun transferHades(game: LibraryGame, restore: Boolean) {
        require(game.steamAppId == 1145360)
        launchJob(cloudKey(game), "Hades saves") {
            if (!restore) return@launchJob hadesSaves().export()
            val uri = pickFile() ?: return@launchJob "Import cancelled"
            val answer = ask(
                "Import this Hades save?", "The same slot is replaced. A backup goes to Files → PortHub Saves first. Steam Cloud stays unchanged.", "Import"
            )
            if (!answer) return@launchJob "Cancelled"
            hadesSaves().restore(uri)
        }
    }

    /** Both copies of a game's saves changed: the player picks one, or null to leave both. */
    class SaveChoice(val plan: dev.porthub.saves.SavePlan, val canUpload: Boolean, val result: CompletableDeferred<dev.porthub.saves.Side?>)

    private val _saveChoice = MutableStateFlow<SaveChoice?>(null)
    val saveChoice: StateFlow<SaveChoice?> = _saveChoice

    fun completeSaveChoice(side: dev.porthub.saves.Side?) {
        _saveChoice.value?.result?.complete(side)
        _saveChoice.value = null
    }

    private fun gameFolder(game: LibraryGame) =
        game.name.replace(Regex("[^A-Za-z0-9 ._-]"), "").trim().ifEmpty { "Game${game.steamAppId}" }

    private fun saveBackups(game: LibraryGame, recipe: Recipe) =
        java.io.File(android.os.Environment.getExternalStorageDirectory(), "PortHub/${gameFolder(game)}/Save backups/${recipe.id}")

    /** Scoped to the Steam account, the game, the port and its app: none of them may pass for another's last sync. */
    private fun saveSync(game: LibraryGame, recipe: Recipe): dev.porthub.saves.SaveSync {
        val appId = requireNotNull(game.steamAppId)
        val account = s.steam.steamId64() ?: throw java.io.IOException("Sign in to Steam first")
        val hades = recipe.hadesAudio != null
        val scope = "$account-$appId-${recipe.id}-${s.installer.knownPackage(recipe)}".replace(Regex("[^A-Za-z0-9._-]"), "_")
        return dev.porthub.saves.SaveSync(
            s.cloudSaves, appId, if (hades) dev.porthub.ports.SaveSpec("", "", upload = true) else requireNotNull(recipe.saves),
            root = if (hades) hadesCopy else requireNotNull(s.placer.savesDir(recipe)),
            backups = saveBackups(game, recipe),
            state = java.io.File(ctx.filesDir, "save-sync/$scope.json"),
            staging = java.io.File(ctx.cacheDir, "save-sync/$scope"),
            place = if (hades) HadesSaves::slot else { path -> dev.porthub.steam.SteamCloudSaves.localPath(path, recipe.saves) },
            deliver = { names -> if (hades) hadesSaves().install(hadesCopy, names) },
        )
    }

    /** Hades keeps its saves in its own storage, so a sync works on this copy of them. */
    private val hadesCopy get() = java.io.File(ctx.cacheDir, "hades-copy")

    /** [saveSync] with the saves as they are now. */
    private suspend fun freshSaveSync(game: LibraryGame, recipe: Recipe): dev.porthub.saves.SaveSync {
        if (recipe.hadesAudio != null) hadesSaves().snapshot(hadesCopy)
        return saveSync(game, recipe)
    }

    /** Whether the port's saves can be touched now. */
    enum class SaveGate {
        NO_ACCESS, SETTING_UP,
        /** The game is open, if only in the background. */
        OPEN,
        /** It wrote a save moments ago. */
        WRITING,
        /** This port can't say whether it's open, so the player has to. */
        UNKNOWN,
        CLOSED,
    }

    suspend fun saveGate(game: LibraryGame, recipe: Recipe): SaveGate = when {
        !s.placer.hasAllFilesAccess() -> SaveGate.NO_ACCESS
        s.jobs.isRunning(setupKey(recipe)) -> SaveGate.SETTING_UP
        else -> {
            val running = portStatus(recipe)?.running
            val writing = recipe.saves != null && s.steam.steamId64() != null &&
                kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { runCatching { saveSync(game, recipe).justWritten() }.getOrDefault(false) }
            when {
                running == true -> SaveGate.OPEN
                writing -> SaveGate.WRITING
                running == null -> SaveGate.UNKNOWN
                else -> SaveGate.CLOSED
            }
        }
    }

    /** Checked again right before saves are read or changed. [SaveGate.UNKNOWN] passes: the panel had the player confirm it. */
    private suspend fun requireSavesFree(game: LibraryGame, recipe: Recipe) {
        throw java.io.IOException(when (saveGate(game, recipe)) {
            SaveGate.NO_ACCESS -> "PortHub needs All files access to reach the saves"
            SaveGate.SETTING_UP -> "Wait for Set up to finish first"
            SaveGate.OPEN -> "The game is open again. Quit it, then try again."
            SaveGate.WRITING -> "The game is still saving. Try again in a few seconds."
            SaveGate.UNKNOWN, SaveGate.CLOSED -> return
        })
    }

    /** Compares the port's saves with Steam Cloud and brings the older side up to date. Only ever started by the player. */
    fun syncSaves(game: LibraryGame, recipe: Recipe, want: dev.porthub.saves.Side? = null) {
        launchJob(cloudKey(game), "Syncing saves") { key ->
            s.steam.awaitOnline()
            val r = freshSaveSync(game, recipe).sync(
                want = want,
                choose = { plan ->
                    val answer = CompletableDeferred<dev.porthub.saves.Side?>()
                    _saveChoice.value = SaveChoice(plan, recipe.canUploadSaves, answer)
                    try { answer.await() } finally { _saveChoice.value = null }
                },
                safe = { requireSavesFree(game, recipe) },
                progress = { m -> s.jobs.update(key) { it.copy(message = m) } },
            ) ?: return@launchJob "Cancelled. Nothing was changed."
            when (r.from) {
                null -> "Saves on this device match Steam Cloud"
                dev.porthub.saves.Side.CLOUD -> "Copied ${r.files} save file(s) from Steam Cloud"
                dev.porthub.saves.Side.DEVICE -> "Sent ${r.files} save file(s) to Steam Cloud"
            } + (r.backup?.let { ". What they replaced is kept under \"${it.name}\"" } ?: "") +
                (if (r.goneFromCloud > 0) ". ${r.goneFromCloud} file(s) on this device are no longer in Steam Cloud; they were left alone" else "")
        }
    }

    /** When the port's saves last matched Steam Cloud: 0 if never, null while signed out of Steam. */
    fun lastSynced(game: LibraryGame, recipe: Recipe): Long? =
        if (s.steam.steamId64() == null) null else runCatching { saveSync(game, recipe).read().syncedAt }.getOrNull()

    fun exportSaves(game: LibraryGame, recipe: Recipe) {
        val stamp = java.text.SimpleDateFormat("yyyy-MM-dd HH-mm-ss", java.util.Locale.US).format(java.util.Date())
        val zip = java.io.File(android.os.Environment.getExternalStorageDirectory(), "PortHub/${gameFolder(game)}/Save exports/$stamp.zip")
        launchJob(cloudKey(game), "Exporting saves") {
            val n = freshSaveSync(game, recipe).export(zip) { requireSavesFree(game, recipe) }
            "Exported $n save file(s) to Internal storage/PortHub/${gameFolder(game)}/Save exports/${zip.name}"
        }
    }

    fun importSaves(game: LibraryGame, recipe: Recipe) {
        launchJob(cloudKey(game), "Importing saves") {
            val uri = pickFile() ?: return@launchJob "Import cancelled"
            val answer = ask(
                "Import these saves?", "Saves with the same name on this device are replaced, and backed up first. Steam Cloud stays as it is.",
                "Import"
            )
            if (!answer) return@launchJob "Import cancelled"
            val input = ctx.contentResolver.openInputStream(uri) ?: throw java.io.IOException("Can't open that file")
            val kept = input.use { freshSaveSync(game, recipe).import(it) { requireSavesFree(game, recipe) } }
            "Imported the saves" + (kept?.let { ". What they replaced is kept under \"${it.name}\"" } ?: "")
        }
    }

    /** The port's save backups, newest first. */
    fun listSaveBackups(game: LibraryGame, recipe: Recipe): List<java.io.File> =
        saveBackups(game, recipe).listFiles { f -> f.isDirectory }.orEmpty().sortedByDescending { it.name }

    fun restoreSaves(game: LibraryGame, recipe: Recipe, backup: java.io.File) {
        launchJob(cloudKey(game), "Restoring saves") {
            val kept = freshSaveSync(game, recipe).restore(backup) { requireSavesFree(game, recipe) }
            "Restored the saves from ${backup.name}" + (kept?.let { ". What they replaced is kept under \"${it.name}\"" } ?: "")
        }
    }

    /** Keeps a separate copy of the game's cloud files in PortHub/<game>/Steam Cloud. No port reads it. */
    fun copyCloudSaves(game: LibraryGame) {
        val appId = game.steamAppId ?: return
        val mirror = java.io.File(android.os.Environment.getExternalStorageDirectory(), "PortHub/${gameFolder(game)}/Steam Cloud")
        launchJob(cloudKey(game), "Getting Steam Cloud saves") { key ->
            val r = s.cloudSaves.pull(appId, null, mirror) { m -> s.jobs.update(key) { it.copy(message = m) } }
            val where = r.folder.path.removePrefix(android.os.Environment.getExternalStorageDirectory().path).trimStart('/')
            "Copied ${r.copied} Steam Cloud file(s) to Internal storage/$where" +
                (if (r.skipped > 0) ", ${r.skipped} already up to date" else "") +
                (if (r.failed > 0) ", ${r.failed} couldn't be downloaded" else "") +
                (r.backup?.let { ". Replaced files are backed up in ${it.name}" } ?: "")
        }
    }

    /**
     * Converts the user's own .nsp/.xci (plus an optional update) into exefs/romfs folders in [dest] with
     * hactool and their imported keys, then adds that folder as [game]'s backup. Same job key as ISO
     * extraction, so step 1 shows its progress. Result: the folder's path, or null on failure.
     */
    fun convertSwitch(recipe: Recipe, game: LibraryGame, base: java.io.File, update: java.io.File?, dest: java.io.File): CompletableDeferred<String?> {
        val done = CompletableDeferred<String?>()
        val key = isoKey(recipe)
        if (s.jobs.isRunning(key)) return done.apply { complete(null) }
        val label = "Converting ${base.name}"
        s.jobs.set(key, JobState(label, cancellable = true))
        WorkService.start(ctx)
        val job = s.appScope.launch {
            try {
                track(key, label) { k ->
                    val msg = s.switchConvert.convert(base, update, dest) { m -> s.jobs.update(k) { it.copy(progress = null, message = m) } }
                    s.backups.addGameFolderPath(dest.path)
                    if (recipe.backup == null) s.backups.assign(dest.path, game.name, game.meta["system"].orEmpty())
                    "$msg. Your .nsp/.xci is unchanged."
                }
                done.complete(dest.path)
            } catch (t: Throwable) {
                if (t is kotlinx.coroutines.CancellationException) {
                    s.jobs.set(key, JobState(label, null, "Cancelled. Your .nsp/.xci is unchanged.", running = false))
                }
                done.complete(null)
            }
        }
        s.jobs.attach(key, job)
        return done
    }

    /**
     * Extracts an Xbox / Xbox 360 disc image into [dest] for ports that want the disc's files as a folder,
     * then adds that folder as [game]'s backup. Runs in the app scope (survives leaving the screen); the
     * result is the folder's path, or null if it failed (the error is on the job).
     */
    fun extractIso(recipe: Recipe, game: LibraryGame, iso: java.io.File, dest: java.io.File): CompletableDeferred<String?> {
        val done = CompletableDeferred<String?>()
        val key = isoKey(recipe)
        if (s.jobs.isRunning(key)) return done.apply { complete(null) }
        val label = "Extracting ${iso.name}"
        s.jobs.set(key, JobState(label))
        WorkService.start(ctx)
        s.appScope.launch {
            try {
                track(key, label) { k ->
                    val n = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                        dev.porthub.backup.Xiso.extract(iso, dest) { p, m -> s.jobs.update(k) { it.copy(progress = p, message = m) } }
                    }
                    s.backups.addGameFolderPath(dest.path)
                    s.backups.assign(dest.path, game.name, game.meta["system"].orEmpty())
                    "Extracted $n files to ${dest.path}. Your ISO is unchanged."
                }
                done.complete(dest.path)
            } catch (_: Throwable) {
                done.complete(null)
            }
        }
        return done
    }

    fun branchFor(recipe: Recipe, game: LibraryGame) = s.recipes.chooseBranch(recipe, game.branches, s.gameSettings.branch(recipe))

    /** The versions of [game] the player can choose for [recipe]: those Steam has now. Fewer than two is no choice. */
    fun versions(recipe: Recipe, game: LibraryGame): List<dev.porthub.ports.VersionSpec> =
        if (game.store != Store.STEAM) emptyList()
        else recipe.steam.versions.filter { game.branches.isEmpty() || it.branch in game.branches }.takeIf { it.size > 1 }.orEmpty()

    /** The Steam branch [recipe]'s copy of the game came from, or its download when it has no copy. Null: not known. */
    fun branchInPlace(recipe: Recipe, game: LibraryGame): String? =
        recipe.data.target?.let { s.files.placedBuild(it)?.request?.branch } ?: s.files.downloadedBranch(game)

    /** The build [recipe] needs of [game]. */
    /** [recipe] with the files this device's graphics driver needs. */
    private fun fitted(recipe: Recipe) = HadesSetup.fitted(recipe, s.device.profile.value.bc7)

    fun requestFor(recipe: Recipe, game: LibraryGame): BuildRequest {
        val request = fitted(recipe).buildRequest(game, branchFor(recipe, game))
        return if (ownFolder(recipe, game) == null) request else request.copy(files = LocalCheck.wanted(recipe), local = true)
    }

    /** The player's own folder or zip [recipe] is set up from; null: [game]'s store. */
    fun ownFolder(recipe: Recipe, game: LibraryGame): LocalSource? =
        if (game.store != Store.BACKUP && LocalCheck.supports(recipe)) s.vault.source(game) else null

    // ------------------------------------------------------------------ one-tap

    /**
     * Download → install (if needed) → copy → launch. The journal records where it is, so a setup that's cut off can say so
     * and carry on. Every step is safe to run again: what's already right isn't downloaded, copied or built twice.
     */
    fun setUp(game: LibraryGame, recipe: Recipe, refreshSteam: Boolean = false) = setUp(game, recipe, refreshSteam, again = false)

    private fun setUp(game: LibraryGame, recipe: Recipe, refreshSteam: Boolean, again: Boolean) {
        val key = setupKey(recipe)
        launchJob(key, "Setting up ${recipe.name}") { recorded(game, recipe, refreshSteam, again) { runSetUp(game, recipe, refreshSteam, key) } }
    }

    /** Stops a setup that's waiting or downloading until the player resumes it, also when PortHub is closed. What's downloaded is kept. */
    fun pause(recipe: Recipe) {
        val key = setupKey(recipe)
        if (s.jobs.state.value[key]?.let { it.running && it.pausable } != true) return
        s.journal.pause(recipe.id)
        s.jobs.cancel(key)
    }

    fun pauseAll() = s.jobs.state.value.filterValues { it.running && it.pausable }.keys.forEach { key ->
        s.journal.pause(key.removePrefix("setup:"))
        s.jobs.cancel(key)
    }

    /** Carries on with a paused setup, at the end of the queue. */
    fun resume(game: LibraryGame, recipe: Recipe) = setUp(game, recipe, s.journal[recipe.id]?.refresh == true)

    /** Leaves a paused setup for good. The game page still offers to carry on from what's there. */
    fun drop(recipe: Recipe) { if (s.journal[recipe.id]?.status == SetupStatus.PAUSED) s.journal.stop(recipe.id, null) }

    /**
     * Carries on with what was waiting or downloading when PortHub went away: Android closed it, or the device restarted.
     * The rest needs the player, so it stays under "Needs attention".
     */
    fun carryOn() {
        val cutOff = s.journal.cutOff
        if (cutOff.isEmpty()) return
        launchJob("resume:all", "Carrying on with your downloads") { key ->
            s.jobs.update(key) { it.copy(message = "Reading your library") }
            // PortHub's screen normally does this, and Android may have started PortHub without it.
            s.steam.resume()
            var started = 0
            for (r in cutOff) {
                val game = kotlinx.coroutines.withTimeoutOrNull(LIBRARY_MS) { s.library.first { all -> all.any { it.key == r.game } } }
                    ?.first { it.key == r.game } ?: continue
                val recipe = recipesOf(game).firstOrNull { it.id == r.recipe } ?: continue
                // The player was quicker, or has cancelled it since.
                if (s.journal[r.recipe]?.status != SetupStatus.INTERRUPTED) continue
                setUp(game, recipe, r.refresh, again = true)
                started++
                // In line before the next one starts, or that one could get in first.
                kotlinx.coroutines.withTimeoutOrNull(IN_LINE_MS) {
                    s.jobs.state.first { all -> all[downloadKey(game)]?.let { it.running && (it.idle || it.message.isNotEmpty() || s.journal[r.recipe]?.step == SetupStep.ACQUIRE) } == true || all[setupKey(recipe)]?.running != true }
                }
            }
            if (started == 0) "Nothing left to carry on with" else "Carried on with $started"
        }
    }

    private fun recipesOf(game: LibraryGame): List<Recipe> =
        dev.porthub.ports.Offers.forGame(game, s.recipes, s.catalog.matchesFor(game.name)).let { o -> o.recipes + o.generic.mapNotNull { genericRecipe(it, game) } }

    /** Puts PortHub's newer Hades runner under the installed game, without the Steam download ([HadesSetup.rebuild]). */
    fun updateHadesRunner(game: LibraryGame, recipe: Recipe) {
        val key = setupKey(recipe)
        launchJob(key, "Updating ${recipe.name}") {
            recorded(game, recipe) {
                preflight(recipe, key)
                s.journal.step(recipe.id, SetupStep.BUILD)
                val apk = HadesSetup.rebuild(ctx, recipe, s.embedBuilder) { m -> s.jobs.update(key) { it.copy(message = m, setupStep = 1) } }
                try {
                    s.journal.step(recipe.id, SetupStep.INSTALL)
                    s.jobs.update(key) { it.copy(message = "Getting the app ready to install…", setupStep = 2, cancellable = false) }
                    check(installSaying(apk, key) == HadesSetup.PACKAGE)
                } finally {
                    apk.delete()
                }
                recordDone(recipe)
                "Updated"
            }
        }
    }

    fun canUpdateHadesRunner(): Boolean = HadesSetup.canUpdateRunner(ctx, s.installer, s.unityBuilder.signingCertificate())

    /** Runs [work] as a setup the journal follows. [work] marks it done itself. */
    private suspend fun recorded(game: LibraryGame, recipe: Recipe, refresh: Boolean = false, again: Boolean = false, work: suspend () -> String): String {
        val journal = s.journal
        journal.begin(recipe.id, game.key, game.name, refresh, again)
        try {
            return work()
        } catch (t: Throwable) {
            // The game itself opening can't fail a setup that's done.
            if (journal[recipe.id]?.status !in listOf(SetupStatus.DONE, SetupStatus.PAUSED)) {
                journal.stop(recipe.id, if (t is kotlinx.coroutines.CancellationException) null else t.rootMessage())
            }
            throw t
        }
    }

    /** The port is installed and its files are in place. */
    private fun recordDone(recipe: Recipe) {
        val pkg = s.installer.knownPackage(recipe)
        check(s.installer.isInstalled(pkg)) { "${recipe.name} isn't installed, so it can't be opened. Set up again to install it." }
        s.journal.update(recipe.id) { it.copy(packageName = pkg, signer = s.installer.signer(pkg)) }
        s.journal.done(recipe.id)
    }

    private suspend fun runSetUp(game: LibraryGame, recipe: Recipe, refreshSteam: Boolean, key: String): String {
            val journal = s.journal
            val provider = Providers.of(recipe)
            // First, while the player is still here to answer: the rest may run hours later.
            preflight(recipe, key)
            return s.work.alone(game.key, { queue(recipe, key, "Waiting for the other setup of ${game.name}") }) { setUpFiles(game, recipe, refreshSteam, key, provider, journal) }
    }

    private suspend fun setUpFiles(
        game: LibraryGame, recipe: Recipe, refreshSteam: Boolean, key: String, provider: dev.porthub.providers.PortProvider, journal: dev.porthub.setup.SetupJournal,
    ): String {
            unqueue(recipe, key)
            var localPlan: dev.porthub.ports.DataPlacer.Plan? = null
            if (recipe.hadesAudio != null) {
                check(game.steamAppId == 1145360)
                (recipe.unavailable ?: HadesSetup.incompatibility(ctx))?.let { error(it) }
                s.jobs.update(key) { it.copy(message = "Looking for downloaded files") }
                if (!refreshSteam && s.files.isDownloadedFor(game, requestFor(recipe, game))) {
                    val plan = s.placer.plan(s.files.dir(game), fitted(recipe).data)
                    if (HadesSetup.canReuse(ctx, plan)) localPlan = plan
                    else s.files.markStarted(game) // Force chunk checks instead of trusting Steam's install record.
                }
            }
            if (recipe.needsGameFiles && localPlan == null) {
                val own = ownFolder(recipe, game)
                val step1 = when {
                    own != null -> "checking your files"
                    game.store == Store.BACKUP -> "importing your backup"
                    else -> "downloading from ${game.store.label}"
                }
                val steps = provider.counted
                val message = if (recipe.hadesAudio != null) "Checking the Steam file list" else "Step 1 of $steps: $step1"
                s.jobs.update(key) { it.copy(message = message) }
                track(downloadKey(game), if (own != null) "Copying your files" else "Downloading ${game.name}") { acquire(game, recipe, it, key) }
            }
            journal.update(recipe.id) { it.copy(build = s.files.record(game)?.fingerprint) }
            // The copy of the player's own folder is only there for this setup, so its files can be moved on: no second copy.
            val moves = ownFolder(recipe, game) != null && provider == ApkProvider && recipe.data.mode in listOf("shared", "stage")
            val used = if (moves) recipe.copy(data = recipe.data.copy(move = true)) else recipe
            val host = Host(game, used, key) { legacySetUp(game, recipe, key, localPlan) }
            s.work.builds.take({ s.jobs.update(key) { it.copy(message = "Waiting for another game's setup to finish") } }) {
                provider.prepare(host)
                host.installCompanions()
            }
            // Games played inside a shared runner get an app of their own, so they show on the home screen.
            // Declining Android's install dialog only skips that; the game page offers it again.
            if (recipe.launch != null && !hasHomeApp(recipe)) {
                s.jobs.update(key) { it.copy(message = "Adding ${game.name} to the home screen") }
                runCatching { track(homeKey(recipe), "Adding ${game.name} to the home screen") { doHomeApp(game, recipe, it) } }
            }
            // Opening the game would take the memory the other setups need, and nobody may be looking.
            if (s.jobs.state.value.any { (k, j) -> k != key && j.running && k.startsWith("setup:") }) {
                journal.step(recipe.id, SetupStep.LAUNCH)
                recordDone(recipe)
                return "Ready" + provider.nextStep(recipe, game)
            }
            if (recipe.hadesAudio != null) {
                s.jobs.update(key) { it.copy(setupStep = 3, message = if (foreground.value) "Opening Hades" else "Return to PortHub to open Hades") }
                foreground.first { it }
            }
            journal.step(recipe.id, SetupStep.LAUNCH)
            // Before opening it: a big game can push PortHub out of memory, which isn't a failed setup.
            recordDone(recipe)
            val launched = launchPort(recipe, game)
            if (recipe.hadesAudio != null) check(launched) { "Could not launch the signed Hades runner" }
            return "Ready" + provider.nextStep(recipe, game)
    }

    /** The setup of the kinds of port that have no provider of their own yet ([dev.porthub.providers.LegacyProvider]). */
    private suspend fun legacySetUp(game: LibraryGame, recipe: Recipe, key: String, localPlan: dev.porthub.ports.DataPlacer.Plan?) {
        if (recipe.macos != null) {
            // macOS games: the files go to shared storage, then PortHub builds the game's app, which runs them there.
            s.journal.step(recipe.id, SetupStep.PREPARE)
            s.jobs.update(key) { it.copy(message = "Step 2 of 3: putting the game files in place") }
            track(dataKey(recipe), "Moving game files") { doPlaceMac(game, recipe, it) }
            s.journal.step(recipe.id, SetupStep.BUILD)
            s.jobs.update(key) { it.copy(message = "Step 3 of 3: building ${game.name} for Android") }
            track(apkKey(recipe), "Building ${game.name}") { doMacBuild(game, recipe, it) }
        } else if (recipe.hadesAudio != null) {
            s.journal.step(recipe.id, SetupStep.BUILD)
            s.jobs.update(key) { it.copy(message = "Preparing Hades", setupStep = 1) }
            track(apkKey(recipe), "Preparing Hades") { k ->
                val root = s.files.dir(game)
                val plan = localPlan ?: s.placer.plan(root, fitted(recipe).data)
                val apk = HadesSetup.build(ctx, recipe, root, plan, s.embedBuilder) { p, m ->
                    s.jobs.update(k) { it.copy(progress = p, message = m) }
                }
                try {
                    s.journal.step(recipe.id, SetupStep.INSTALL)
                    s.jobs.update(key) { it.copy(message = "Getting the app ready to install…", setupStep = 2, cancellable = false) }
                    check(installSaying(apk, k, key) == HadesSetup.PACKAGE)
                } finally {
                    apk.delete()
                }
                "Installed Hades"
            }
        } else if (recipe.embed != null) {
            // Ports that import a game built into their APK: the game goes into the port's app, nothing is copied.
            s.journal.step(recipe.id, SetupStep.BUILD)
            s.jobs.update(key) { it.copy(message = "Step 2 of 2: adding ${game.name} to the port's app") }
            track(apkKey(recipe), "Building ${recipe.name}") { doEmbedBuild(game, recipe, it) }
        }
    }

    /** The shared folder [recipe]'s game files go to, as [GameFiles] knows it. */
    private fun sharedTarget(game: LibraryGame, recipe: Recipe): String? =
        Providers.of(recipe).sharedFolder(recipe, folderName(game))

    fun readiness(game: LibraryGame, recipe: Recipe): Readiness = Readiness.of(
        s.journal[recipe.id], s.installer.signer(s.installer.knownPackage(recipe)),
        placing = sharedTarget(game, recipe)?.let { s.files.placing(it) } != null, automatic = recipe.automatic,
    )

    /** What the game's own app says about itself; null when it has no bridge ([PortBridge]). Only apps PortHub built are asked. */
    suspend fun portStatus(recipe: Recipe): PortStatus? {
        return s.bridge.status(recipe.bridgePackage ?: return null, s.unityBuilder.signingCertificate())
    }

    /** Whether [recipe]'s game can be started without the player's settings, going by its [status]. */
    fun canStartSafe(recipe: Recipe, status: PortStatus?): Boolean = recipe.settings?.usable(recipe).orEmpty().let { options ->
        if (recipe.bridgePackage != null) status?.safe == true && (options.any { status.settings.orEmpty().containsAll(it.runner) } || status.drivers)
        else recipe.launch != null && options.isNotEmpty()
    }

    /**
     * Starts the game once as if the player had changed nothing: PortHub's settings at their defaults and Android's own
     * graphics driver. The settings stay as they are, and so do the game's files and saves. Says in an exception why it can't.
     */
    suspend fun startSafe(recipe: Recipe, game: LibraryGame) {
        val pkg = recipe.bridgePackage
        if (pkg != null) {
            val status = portStatus(recipe)
            check(status?.running != true) { "The game is open. Quit it first." }
            check(canStartSafe(recipe, status) && s.bridge.startSafe(pkg, s.unityBuilder.signingCertificate())) { "The game's app didn't answer. Set it up again to use safe mode." }
        }
        check(launchPort(recipe, game, safe = true)) { "The game couldn't be started." }
    }

    /**
     * Has [recipe]'s app use the driver the player chose. It keeps the one it has when that's the same, so one that failed
     * isn't tried again unless [again]. Null: it's too old for this, or didn't answer.
     */
    suspend fun sendDriver(recipe: Recipe, again: Boolean = false): PortStatus? {
        val pkg = recipe.bridgePackage?.takeIf { recipe.drivers } ?: return null
        val status = portStatus(recipe)?.takeIf { it.drivers } ?: return null
        val want = s.drivers.chosen(recipe)
        if (status.driver == want?.id && !again) return status
        if (!s.bridge.setDriver(pkg, s.unityBuilder.signingCertificate(), want, want?.let(s.drivers::folder))) return null
        return portStatus(recipe)
    }

    /** The game's touch controls, after replacing them with [set] if that's given. Null: its app is too old or didn't answer. */
    suspend fun touch(recipe: Recipe, set: dev.porthub.touch.TouchSettings? = null): dev.porthub.touch.TouchSettings? =
        recipe.bridgePackage?.takeIf { recipe.touch }?.let { s.bridge.touch(it, s.unityBuilder.signingCertificate(), set) }

    /** Games that can use another driver and are installed. */
    fun driverGames(): List<Recipe> = s.recipes.all.filter { it.drivers && s.installer.isInstalled(s.installer.knownPackage(it)) }

    /** After the default driver changed, or one was removed. */
    suspend fun sendDrivers() = driverGames().forEach { sendDriver(it) }

    /** Starts the port; [game], when known, is remembered as played for the library's Continue row and sorting. */
    fun launchPort(recipe: Recipe, game: LibraryGame? = null, safe: Boolean = false): Boolean {
        val pkg = s.installer.knownPackage(recipe) ?: return false
        // A companion is what reads the game files, and only its own first screen asks for access to them.
        val waiting = companions(recipe).mapNotNull(s.installer::knownPackage)
            .firstOrNull { s.installer.isInstalled(it) && !dev.porthub.ports.FileAccess.granted(ctx, it) }
        val start = recipe.start?.takeIf { !it.needsFileAccess || dev.porthub.ports.FileAccess.granted(ctx, pkg) }
        // Runners (PortHub's LÖVE build) are started with the path of the game PortHub prepared.
        val intent = recipe.launch?.let { l ->
            Intent().setClassName(pkg, l.activity)
                .apply {
                    val (extras, flags) = if (safe) launchExtras(recipe, l) to launchFlags(l) else launchSettings(recipe, l)
                    extras.forEach { (k, v) -> putExtra(k, v) }
                    flags.forEach { (k, v) -> putExtra(k, v) }
                }
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        } ?: waiting?.let { s.installer.launchIntent(it) }?.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            ?: start?.let { st ->
                Intent().setClassName(pkg, st.activity).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    .apply { st.extras.forEach { (k, v) -> putExtra(k, v) } }
            }
            ?: s.installer.launchIntent(pkg)?.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK) ?: return false
        if (recipe.hadesAudio != null) {
            val cert = s.unityBuilder.signingCertificate() ?: return false
            if (pkg != HadesSetup.PACKAGE || android.os.Build.VERSION.SDK_INT < 30 ||
                !ctx.packageManager.hasSigningCertificate(pkg, cert, android.content.pm.PackageManager.CERT_INPUT_RAW_X509)) return false
            if (game?.steamAppId == 1145360) {
                val root = HadesSetup.sourceUri(ctx, s.files.dir(game))
                intent.clipData = android.content.ClipData.newRawUri("Hades", root)
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PREFIX_URI_PERMISSION)
            }
        }
        ctx.startActivity(intent)
        if (!safe) s.gameSettings.markApplied(recipe, dev.porthub.ports.GameSettings.LAUNCH)
        game?.let { s.history.played(it.key) }
        // Semi-automatic: float the steps left to do inside the port over it (when the player turned that on).
        if (!recipe.automatic) StepOverlay.show(ctx, recipe.name, StepOverlay.overlaySteps(dev.porthub.ports.withStorageName(recipe.stepsInPort(), dev.porthub.ports.storageName(ctx))))
        return true
    }

    /** What a runner is started with: the path of the game PortHub prepared, and on-screen controls. */
    private fun launchExtras(recipe: Recipe, l: LaunchSpec): Map<String, String> = buildMap {
        put("porthub_game_path", java.io.File(s.placer.sharedRoot(), l.gamePath).path)
        l.touch?.let { put("porthub_touch", it) }
        l.title?.let { put("porthub_title", it) }
        l.layout?.let { put("porthub_layout", it.toString()) }
        // The port's save folder, and the SteamID64 for games that keep saves under it (as Steam Cloud does).
        s.placer.savesDir(recipe)?.let { put("porthub_saves_path", it.path) }
        runCatching { s.steam.client.steamID?.convertToUInt64() }.getOrNull()?.takeIf { it != 0L }
            ?.let { put("porthub_steam_id", it.toString()) }
    }

    /** A runner's boolean extras (Butterscotch reads "porthub_pad_mouse" with getBooleanExtra). */
    private fun launchFlags(l: LaunchSpec): Map<String, Boolean> = buildMap {
        if (l.padMouse) put("porthub_pad_mouse", true)
    }

    /** [launchExtras] and [launchFlags] with the player's settings for the port. */
    private fun launchSettings(recipe: Recipe, l: LaunchSpec): Pair<Map<String, String>, Map<String, Boolean>> {
        val extras = launchExtras(recipe, l).toMutableMap()
        val flags = launchFlags(l).toMutableMap()
        s.gameSettings.apply(recipe, extras, flags)
        return extras to flags
    }

    /** True when [recipe] is played in a shared runner and its home-screen app is installed. */
    fun hasHomeApp(recipe: Recipe) = recipe.launch != null && s.installer.isInstalled(s.homeApps.packageName(recipe))

    /** Makes and installs the home-screen app for a game played in a shared runner ([HomeApps]). */
    fun addToHomeScreen(game: LibraryGame, recipe: Recipe) =
        launchJob(homeKey(recipe), "Adding ${game.name} to the home screen") { doHomeApp(game, recipe, it) }

    private suspend fun doHomeApp(game: LibraryGame, recipe: Recipe, key: String): String {
        val launch = requireNotNull(recipe.launch) { "${recipe.name} has its own app" }
        val runner = s.installer.knownPackage(recipe) ?: error("Install ${recipe.name} first")
        s.jobs.update(key) { it.copy(progress = null, message = "Making the ${game.name} app") }
        val (extras, flags) = launchSettings(recipe, launch)
        val apk = s.homeApps.build(recipe, game.name, runner, launch, extras, flags)
        try {
            val pkg = s.homeApps.packageName(recipe)
            // Made by an earlier PortHub install (another signing key): Android only replaces it after an uninstall.
            val cert = s.unityBuilder.signingCertificate()
            if (cert != null && s.installer.signedByOtherKey(pkg, cert)) check(s.installer.uninstall(pkg)) {
                "The old ${game.name} home-screen app wasn't uninstalled"
            }
            installSaying(apk, key)
            s.gameSettings.markApplied(recipe, dev.porthub.ports.GameSettings.HOME)
        } finally {
            apk.delete()
        }
        return "${game.name} is on the home screen"
    }

    // -------------------------------------------------- the game's settings page

    /**
     * Gives a Unity game's app the settings it keeps itself, so they also count when it's started from the home screen.
     * Returns the ones it follows; null when its app is from before PortHub could do this, and needs Set up again.
     */
    suspend fun sendSettings(recipe: Recipe): Set<String>? {
        val values = s.gameSettings.runner(recipe) ?: return emptySet()
        return s.bridge.configure(recipe.unity!!.packageName, s.unityBuilder.signingCertificate(), values)
    }

    fun cacheKey(recipe: Recipe) = "cache:${recipe.id}"
    fun reportKey(recipe: Recipe) = "report:${recipe.id}"

    /** The game's mods, for games whose mod loader reads a folder PortHub can reach; null for the others. */
    fun mods(game: LibraryGame, recipe: Recipe): dev.porthub.ports.ModFolder? {
        val dir = recipe.mods?.let { java.io.File(s.placer.sharedRoot(), it.dir) }
            ?: recipe.unity?.takeIf { it.mods.isNotEmpty() }?.let { java.io.File(s.unityBuilder.savesDir(folderName(game)), "Mods") }
        return dir?.let { dev.porthub.ports.ModFolder(it) }
    }

    fun modsKey(recipe: Recipe) = "mods:${recipe.id}"

    /** Puts mods into the game's files, for games without a mod loader; null for the others. */
    fun modInstaller(recipe: Recipe): dev.porthub.ports.MistriaMods? {
        val mods = recipe.mods?.takeIf { it.installer == "mistria" } ?: return null
        val root = s.placer.sharedRoot()
        return dev.porthub.ports.MistriaMods(ctx, java.io.File(root, recipe.data.target ?: return null), java.io.File(root, mods.dir))
    }

    fun applyMods(recipe: Recipe) = launchJob(modsKey(recipe), "Putting mods in the game") { key ->
        check(s.placer.hasAllFilesAccess()) { "PortHub needs All files access to change the game's files" }
        modInstaller(recipe)!!.apply { phase -> s.jobs.update(key) { it.copy(message = phase) } }
    }

    /** What PortHub keeps in its own storage to build the port's app again. Never the game's files or saves. */
    private fun buildCache(recipe: Recipe): List<java.io.File> =
        recipe.unity?.let { s.unityBuilder.kept(it) }.orEmpty() + listOfNotNull(recipe.embed?.let { s.embedBuilder.baseApk(recipe) })

    fun buildCacheBytes(recipe: Recipe): Long = buildCache(recipe).sumOf { f -> f.walkTopDown().filter { it.isFile }.sumOf { it.length() } }

    fun clearBuildCache(recipe: Recipe) = launchJob(cacheKey(recipe), "Clearing the build cache") { key ->
        check(s.jobs.state.value.none { (k, j) -> k != key && j.running }) { "Wait for PortHub's other work to finish first" }
        kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { buildCache(recipe).forEach { it.deleteRecursively() } }
        "Cleared the build cache. The next build downloads it again."
    }

    /** Writes what's useful in a bug report to the game's PortHub folder: the device, the port, its settings and its last log. */
    fun exportReport(game: LibraryGame, recipe: Recipe) = launchJob(reportKey(recipe), "Making a report") {
        check(s.placer.hasAllFilesAccess()) { "PortHub needs All files access to write the report" }
        val status = portStatus(recipe)
        kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
            val pkg = s.installer.knownPackage(recipe)
            val version = pkg?.let { runCatching { ctx.packageManager.getPackageInfo(it, 0).versionName }.getOrNull() }
            val record = s.journal.records.value[recipe.id]
            val dir = java.io.File(s.placer.sharedRoot(), "PortHub/${folderName(game)}")
            val log = listOf("last-run.log", "Logs/game.log").map { java.io.File(dir, it) }.firstOrNull { it.isFile }
                ?: if (recipe.hadesAudio != null && pkg != null) hadesSaves().log() else null
            val text = listOfNotNull(
                s.device.report(), "",
                "Game: ${game.name} (${game.store.label})", "Port: ${recipe.name} [${recipe.id}]",
                "App: ${if (version == null) "not installed" else "$pkg $version" + (s.installer.runsAs(pkg!!)?.let { ", $it" } ?: "")}",
                dev.porthub.device.RuntimeResolver.engine(recipe)?.let { "Runs on: $it" },
                status?.let { "Open: ${it.running ?: "not known"}, storage access: ${it.storage ?: "not known"}, has run: ${it.ran ?: "not known"}" },
                status?.takeIf { it.drivers }?.let { st ->
                    "Graphics driver: " + (st.driver?.let { id -> s.drivers.find(id)?.let { "${it.name} (${it.version})" } ?: id.take(12) } ?: "Android's own") +
                        (st.driverUsed?.let { ", last start used $it" } ?: "") + if (st.driverFailed) ", crashed while starting" else ""
                },
                status?.failedAt?.let { "The last start ended in a crash" },
                s.gameSettings.values(recipe).takeIf { it.isNotEmpty() }?.let { v -> "Settings: " + v.entries.joinToString { "${it.key}=${it.value}" } },
                (s.jobs.state.value[setupKey(recipe)]?.takeIf { it.running })?.let { "Now: " + (setupPart(game, recipe, s.jobs.state.value)?.message?.ifBlank { null } ?: it.message) },
                "May install apps: ${if (s.installer.canInstall()) "yes" else "no"}" +
                    s.dialogs.requests.value.joinToString("") { ". Waiting for: ${it.title} (opened ${it.opened} times, ${if (it.seen) "shown" else "not seen"})" },
                record?.let { "Last setup: ${it.step} ${it.status}" + (it.error?.let { e -> " ($e)" } ?: "") },
                dev.porthub.diagnostics.Log.tail { e -> e.work?.substringAfter(':') in setOf(recipe.id, game.key) }
                    .ifEmpty { null }?.let { "\nPortHub's log for this game:\n$it" },
                log?.let { "\nThe game's last log:\n" + dev.porthub.ports.logTail(it) },
            ).joinToString("\n")
            val stamp = java.text.SimpleDateFormat("yyyy-MM-dd HH-mm-ss", java.util.Locale.US).format(java.util.Date())
            dir.mkdirs()
            java.io.File(dir, "Report $stamp.txt").writeText(dev.porthub.diagnostics.ReportCleaner.clean(text))
            "Saved Internal storage/PortHub/${folderName(game)}/Report $stamp.txt. Read it before you share it."
        }
    }

    // ------------------------------------------------------------- single steps

    fun downloadGame(game: LibraryGame, recipe: Recipe) =
        launchJob(downloadKey(game), "Downloading ${game.name}") { key -> preflight(recipe, key); s.work.alone(game.key, {}) { acquire(game, recipe, key) } }

    fun buildUnity(game: LibraryGame, recipe: Recipe) =
        launchJob(apkKey(recipe), "Building ${game.name}") { key ->
            recorded(game, recipe) {
                preflight(recipe, key)
                s.journal.step(recipe.id, SetupStep.BUILD)
                s.work.alone(game.key, {}) {
                    s.work.builds.take({ s.jobs.update(key) { it.copy(message = "Waiting for another game's setup to finish") } }) { UnityProvider.build(Host(game, recipe, key)) }
                }.also { recordDone(recipe) }
            }
        }

    /** The game page's Build button: puts the downloaded files in place first if they aren't yet. */
    fun buildMac(game: LibraryGame, recipe: Recipe) =
        launchJob(apkKey(recipe), "Building ${game.name}") { key ->
            check(!s.jobs.isRunning(setupKey(recipe)) && !s.jobs.isRunning(dataKey(recipe))) {
                "Set up is still putting the game files in place; it builds the app when that's done"
            }
            s.work.builds.take({ s.jobs.update(key) { it.copy(message = "Waiting for another game's setup to finish") } }) {
                if (!s.macBuilder.isPlaced(requireNotNull(recipe.macos))) {
                    s.jobs.update(key) { it.copy(progress = null, message = "Moving the game files into place") }
                    doPlaceMac(game, recipe, key)
                }
                doMacBuild(game, recipe, key)
            }
        }

    fun installApk(recipe: Recipe) =
        launchJob(apkKey(recipe), "Installing ${recipe.name}") { key ->
            preflight(recipe, key)
            doInstall(recipe, key).also { missingCompanions(recipe).forEach { app -> doInstall(app, key) } }
        }

    private fun companions(recipe: Recipe): List<Recipe> = recipe.companions.mapNotNull { id -> s.recipes.all.firstOrNull { it.id == id } }

    /** Apps [recipe]'s port runs in that aren't installed. */
    fun missingCompanions(recipe: Recipe): List<Recipe> =
        companions(recipe).filterNot { s.installer.isInstalled(s.installer.knownPackage(it)) }

    fun placeData(game: LibraryGame, recipe: Recipe) =
        launchJob(dataKey(recipe), "Copying game files") { doPlace(game, recipe, it) }

    private val _fileRequest = MutableStateFlow<CompletableDeferred<Uri?>?>(null)
    val fileRequest: StateFlow<CompletableDeferred<Uri?>?> = _fileRequest

    /** Shows the system file picker and waits for the user's choice. */
    suspend fun pickFile(): Uri? {
        val request = CompletableDeferred<Uri?>()
        _fileRequest.value = request
        return request.await()
    }

    fun completeFileRequest(uri: Uri?) {
        _fileRequest.value?.complete(uri)
        _fileRequest.value = null
    }

    /** Shows the system folder picker and waits for the user's choice. */
    suspend fun pickFolder(title: String, initial: Uri? = null): Uri? {
        val request = TreeRequest(initial, title, CompletableDeferred())
        _treeRequest.value = request
        return request.result.await()
    }

    /** Called by the UI when the folder picker returns. */
    fun completeTreeRequest(uri: Uri?) {
        _treeRequest.value?.result?.complete(uri)
        _treeRequest.value = null
    }

    // ------------------------------------------------------------------- bodies

    /**
     * Checks the device before anything big is downloaded. Throws when it certainly can't run [recipe]; asks once when
     * it may not. What a port needs is read from one of its releases, so first look up which one would be installed.
     */
    private suspend fun preflight(recipe: Recipe, key: String) {
        check(portStatus(recipe)?.running != true) {
            "${recipe.game ?: recipe.name} is open. Save and quit it first, so its files and saves aren't changed while it's playing."
        }
        var fit = s.device.check(recipe)
        val installed = s.installer.isInstalled(s.installer.knownPackage(recipe))
        if (!installed && fit.advice.isNotEmpty() && recipe.apk.repo != null) {
            s.jobs.update(key) { it.copy(message = "Checking this device") }
            // Offline or rate-limited: carry on with what's known; the install step looks it up again.
            val release = try { s.installer.resolve(recipe.apk).version } catch (e: java.io.IOException) { null }
            fit = s.device.check(recipe, release)
        }
        check(fit.blocks.isEmpty()) { fit.blocks.joinToString(" ") }
        if (recipe.noSource && !installed && !s.device.acceptedNoSource(recipe)) {
            s.jobs.update(key) { it.copy(progress = null, message = "Waiting for your answer…") }
            val accepted = ask(
                title = "${recipe.name} has no public source",
                text = "Its author shares the app but not its code, so PortHub can't check what's in it. " +
                    "It comes from the author's page, github.com/${recipe.apk.repo}. Install it only if you trust them.",
                confirm = "Install anyway"
            )
            check(accepted) { "Not set up: ${recipe.name} has no public source" }
            s.device.acceptNoSource(recipe)
        }
        if (installed || fit.advice.isEmpty() || !s.device.warnings || s.device.wasWarned(recipe, fit)) return
        s.jobs.update(key) { it.copy(progress = null, message = "Waiting for your answer…") }
        val answer = ask(
            title = "${recipe.name} may not work here",
            text = fit.advice.joinToString("\n\n") + "\n\nYou can still set it up and try.",
            confirm = "Set up anyway"
        )
        check(answer) { "Not set up: it may not work on this device" }
        s.device.markWarned(recipe, fit)
    }

    /** Shows a setup as waiting for its turn. */
    private fun queue(recipe: Recipe, key: String, message: String) {
        s.journal.queued(recipe.id, true)
        s.jobs.update(key) { it.copy(message = message, pausable = true, idle = true) }
    }

    private fun unqueue(recipe: Recipe, key: String) {
        if (s.journal[recipe.id]?.status == SetupStatus.QUEUED) s.journal.queued(recipe.id, false)
        s.jobs.update(key) { it.copy(pausable = false, idle = false) }
    }

    /**
     * Gets the game's files when it's their turn. A store's download only runs while the network and battery allow it, and
     * carries on by itself after that. [setup]: the setup's own job, when it's part of one.
     */
    private suspend fun acquire(game: LibraryGame, recipe: Recipe, key: String, setup: String? = null): String {
        val store = game.store != Store.BACKUP && ownFolder(recipe, game) == null
        val turns = if (store) s.work.downloads else s.work.builds
        fun pausable(on: Boolean) { if (setup != null) s.jobs.update(setup) { it.copy(pausable = on) } }
        var fits = false
        try {
            while (true) {
                try {
                    return turns.take({ ahead ->
                        if (setup != null) queue(recipe, setup, "In the queue")
                        s.jobs.update(key) { it.copy(progress = null, idle = true, message = if (ahead == 0) "Next in the queue" else "In the queue, $ahead ahead of it") }
                    }, since = s.journal[recipe.id]?.takeIf { setup != null }?.askedAt ?: System.currentTimeMillis()) {
                        if (setup != null) { unqueue(recipe, setup); s.journal.step(recipe.id, SetupStep.ACQUIRE) }
                        s.jobs.update(key) { it.copy(idle = false, message = "") }
                        if (!store) return@take doDownload(game, recipe, key, fits)
                        pausable(true)
                        dev.porthub.work.whileAllowed(s.work.hold, onHold = { why ->
                            s.jobs.update(key) { it.copy(progress = null, idle = true, message = why.message) }
                        }) {
                            s.jobs.update(key) { it.copy(idle = false) }
                            doDownload(game, recipe, key, fits)
                        }
                    }
                } catch (e: dev.porthub.work.TightSpace) {
                    // Asked outside the turn, so a question nobody answers doesn't hold up the other downloads.
                    pausable(false)
                    if (!askPlayer(key, "${game.name} may not fit", "${e.message} Setup would stop part-way unless you free up some space.", "Download anyway")) throw e
                    fits = true
                }
            }
        } finally {
            pausable(false)
        }
    }

    /**
     * About how much internal storage putting the download in place takes, and where; null when it takes none. An installed
     * game is replaced, so it already has most of its space.
     */
    private fun laterSpace(game: LibraryGame, recipe: Recipe): Pair<Long, java.io.File>? {
        val provider = Providers.of(recipe)
        if (s.installer.isInstalled(s.installer.knownPackage(recipe)) || recipe.data.move) return null
        if (provider == ApkProvider && recipe.data.mode !in listOf("shared", "stage", "saf")) return null
        val shared = android.os.Environment.getExternalStorageDirectory()
        val there = sharedTarget(game, recipe)?.let { java.io.File(shared, it) }?.takeIf { it.isDirectory }
            ?.walkTopDown()?.filter { it.isFile }?.sumOf { it.length() } ?: 0L
        return there to shared
    }

    /** [fits]: the player said to go on although putting the game in place may not fit. */
    private suspend fun doDownload(game: LibraryGame, recipe: Recipe, key: String, fits: Boolean): String = withContext(Dispatchers.IO) {
        try { download(game, recipe, key, fits) } finally { s.work.space.release(key) }
    }

    private suspend fun download(game: LibraryGame, recipe: Recipe, key: String, fits: Boolean): String {
        val dir = s.files.settle(game)
        val progress: (Float, String) -> Unit = { p, msg ->
            s.work.space.progress(key, p)
            s.jobs.update(key) { it.copy(progress = p, message = msg) }
        }
        /** The store said how big the game is: all of it, and what isn't here yet. */
        val size: (Long, Long) -> Unit = { total, missing ->
            val later = if (fits) null else laterSpace(game, recipe)
            s.work.space.claim(key, game.name, dir, missing, later?.let { (total - it.first).coerceAtLeast(0) } ?: 0, later?.second)
        }
        val request = requestFor(recipe, game)
        ownFolder(recipe, game)?.let { return copyOwnFiles(game, recipe, request, it, dir, key, progress) }
        check(!game.isUnowned) { "Choose the folder you have ${game.name} in: it isn't in your library, so there's nothing to download" }
        s.vault.forgetCopy(game)
        return when (game.store) {
            Store.STEAM -> {
                val branch = request.branch!!
                // Read before markStarted clears it. Steam's own install record is kept only while the files it describes
                // are still right; without it, every file is checked against Steam's list.
                val intact = intactSteamDownload(game, recipe, request, key)
                s.steamDownloads.download(
                    game.steamAppId!!, dir, recipe.steam.os, branch, recipe.steam.osArch, recipe.steam.depots,
                    files = fitted(recipe).steam.files,
                    previousRunCompleted = intact, onProgress = progress, onSize = size,
                    onReady = {
                        s.files.markStarted(game)
                        if (recipe.hadesAudio != null) HadesSetup.invalidate(ctx)
                    },
                )
                val build = SteamBuilds.read(dir, fitted(recipe).steam.files)
                // Without Steam's list the download still works; its files are just all checked again next time.
                if (build == null) dev.porthub.diagnostics.Log.w("PortHub", "Steam's file list for ${game.key} couldn't be read")
                val record = BuildRecord.of(request, build ?: StoreBuild(), accountOf(game), System.currentTimeMillis())
                val damaged = BuildCheck.damaged(record.build.files, contents = false) { locate(game, recipe, record, it) }
                check(damaged.isEmpty()) {
                    "Steam's download finished, but ${damaged.size} files are missing or incomplete (${damaged.first()}). Try again to fetch them."
                }
                if (build != null) removeStale(dir, SteamBuilds.read(dir)?.files)
                s.files.markDone(game, branch, record)
                inspect(game, recipe, record)
                "Downloaded and verified (branch: $branch)"
            }
            Store.GOG, Store.EPIC -> {
                val store: StoreDownloader = if (game.store == Store.GOG) s.gog else s.epic
                check(request.platform in store.platforms) {
                    "${recipe.name} needs the game's ${request.platform.label} build, and PortHub can only download " +
                        "${store.platforms.joinToString { it.label }} files from ${game.store.label}"
                }
                s.files.markStarted(game)
                val build = store.download(game, request, dir, size, progress)
                removeStale(dir, build.files)
                // Read after the download: signing in again, or a first download since updating, has named the account by now.
                val record = BuildRecord.of(request, build, store.account, System.currentTimeMillis())
                s.files.markDone(game, record = record)
                inspect(game, recipe, record)
                "Downloaded and verified from ${game.store.label}"
            }
            Store.BACKUP -> {
                s.files.markStarted(game)
                val msg = s.backups.import(game, recipe, dir, progress); s.files.markDone(game); msg
            }
        }
    }

    /**
     * Checks the player's own folder and copies what [recipe] needs from it to [dir], in place of a store's download. The
     * folder is only read, and nothing is copied before it's known to be the right game.
     */
    private suspend fun copyOwnFiles(
        game: LibraryGame, recipe: Recipe, request: BuildRequest, source: LocalSource, dir: java.io.File, key: String, progress: (Float, String) -> Unit,
    ): String {
        s.jobs.update(key) { it.copy(progress = null, message = "Looking through \"${source.name}\"") }
        val listing = try {
            s.vault.list(source) { n -> s.jobs.update(key) { it.copy(message = "Looking through \"${source.name}\": $n files") } }
        } catch (e: SourceGoneException) {
            // The copy from last time may still be here, whole.
            val record = s.files.record(game)
            if (record == null || !s.files.isDownloadedFor(game, request) || !s.vault.holds(game, source) ||
                BuildCheck.damaged(record.build.files, contents = false) { java.io.File(dir, it) }.isNotEmpty()) throw e
            return "\"${source.name}\" can't be opened now, so PortHub used the copy it already had"
        }
        listing.use { return copyListed(game, recipe, request, source, it, dir, key, progress) }
    }

    private suspend fun copyListed(
        game: LibraryGame, recipe: Recipe, request: BuildRequest, source: LocalSource, listing: Listing, dir: java.io.File, key: String,
        progress: (Float, String) -> Unit,
    ): String {
        s.jobs.update(key) { it.copy(message = "Checking your files") }
        val build = LocalCheck.find(listing.files, recipe, request, game.name, listing::read)
        if (build.missing.isNotEmpty()) check(
            askPlayer(
                key, "Some files are missing",
                "Your copy of ${game.name} doesn't have ${build.missing.joinToString()}, which ${recipe.name} looks for. It may be another " +
                    "version of the game, or not all of it. You can still set it up and try.",
                "Set up anyway",
            ),
        ) { "Your copy of ${game.name} doesn't have ${build.missing.joinToString()}. Your files weren't changed." }
        if (s.files.isDownloaded(game) && s.files.record(game)?.request?.local != true) check(
            askPlayer(
                key, "Replace the download?",
                "PortHub already has ${game.name} from ${game.store.label}. Setting up from your own files deletes that download. " +
                    "You can get it again from ${game.store.label}.",
                "Use my files",
            ),
        ) { "Your files weren't used: PortHub kept the download from ${game.store.label}" }
        s.files.markStarted(game)
        // First, so the space these take is free for the copy.
        removeStale(dir, build.files.map { FileEntry(it.path, it.size) })
        val files = s.vault.copy(game, source, listing, build, dir, progress)
        val record = BuildRecord.of(request, StoreBuild(files = files), account = null, savedAt = System.currentTimeMillis())
        s.files.markDone(game, request.branch, record)
        inspect(game, recipe, record)
        return "Checked and copied ${files.size} files from \"${source.name}\""
    }

    /** Asks a yes/no while the job [key] waits. */
    private suspend fun askPlayer(key: String, title: String, text: String, confirm: String): Boolean {
        s.jobs.update(key) { it.copy(progress = null, message = "Waiting for your answer…") }
        val answer = ask(title = title, text = text, confirm = confirm)
        return answer
    }

    private fun accountOf(game: LibraryGame): String? = when (game.store) {
        Store.STEAM -> s.steam.steamId64()?.let { accountKey(Store.STEAM, it.toString()) }
        Store.GOG -> s.gog.account
        Store.EPIC -> s.epic.account
        Store.BACKUP -> null
    }

    /**
     * Where [path] of [record]'s build is now: in the download, or already moved to where the port reads it, for setups
     * that move the files ([dev.porthub.ports.DataSpec.move]) and were interrupted, or finished before.
     */
    private fun locate(game: LibraryGame, recipe: Recipe, record: BuildRecord, path: String): java.io.File? {
        val file = java.io.File(s.files.dir(game), path)
        val target = recipe.data.target
        if (file.exists() || !recipe.data.move || target == null) return file
        val there = s.files.placing(target) ?: s.files.placedBuild(target)?.fingerprint
        return if (there == record.fingerprint) java.io.File(java.io.File(s.placer.rootFor(recipe.data, s.files.dir(game)), target), path) else file
    }

    /** Deletes what an earlier build left in the download folder, which is PortHub's own: no saves or settings are there. */
    private fun removeStale(dir: java.io.File, files: List<FileEntry>?) {
        if (files.isNullOrEmpty()) return
        val stale = BuildCheck.stale(dir, files)
        stale.forEach { it.delete() }
        if (stale.isNotEmpty()) dev.porthub.diagnostics.Log.i("PortHub", "removed ${stale.size} files of an earlier build from $dir")
    }

    /**
     * Whether the Steam files on the device are still exactly the last finished download for [request]. A download from
     * before PortHub kept records is checked in full once, against the file list Steam sent with it.
     */
    private fun intactSteamDownload(game: LibraryGame, recipe: Recipe, request: BuildRequest, key: String): Boolean {
        if (!s.files.isDownloaded(game)) return false
        val record = s.files.record(game) ?: adoptSteamDownload(game, recipe, request, key) ?: return false
        if (record.build.files.isEmpty()) return false
        val why = BuildCheck.mismatch(record, request, accountOf(game))
            ?: BuildCheck.damaged(record.build.files, contents = false) { locate(game, recipe, record, it) }
                .takeIf { it.isNotEmpty() }?.let { "${it.size} files are missing or changed size" }
        if (why != null) dev.porthub.diagnostics.Log.i("PortHub", "checking every file of ${game.key}: $why")
        return why == null
    }

    /** Gives a finished Steam download without a record one, if every file still matches Steam's list for it. */
    private fun adoptSteamDownload(game: LibraryGame, recipe: Recipe, request: BuildRequest, key: String): BuildRecord? {
        if (s.files.downloadedBranch(game) != request.branch) return null
        val dir = s.files.dir(game)
        val build = SteamBuilds.read(dir, request.files) ?: return null
        if (request.depots.isNotEmpty() && build.manifests.keys != request.depots.map { it.toString() }.toSet()) return null
        val found = BuildInspector.inspect(dir)
        if (found.platforms.isNotEmpty() && request.platform !in found.platforms) return null
        val total = build.files.sumOf { it.size }.coerceAtLeast(1)
        s.jobs.update(key) { it.copy(progress = 0f, message = "Checking the files you already have") }
        val damaged = BuildCheck.damaged(build.files, contents = true, onProgress = { done ->
            s.jobs.update(key) { it.copy(progress = (done.toFloat() / total).coerceAtMost(1f)) }
        }) { java.io.File(dir, it) }
        s.jobs.update(key) { it.copy(progress = null) }
        if (damaged.isNotEmpty()) {
            dev.porthub.diagnostics.Log.i("PortHub", "old download of ${game.key}: ${damaged.size} files don't match Steam's list")
            return null
        }
        // Whose account it was isn't known, so it isn't claimed.
        return BuildRecord.of(request, build, account = null, savedAt = System.currentTimeMillis())
            .also { s.files.markDone(game, request.branch, it) }
    }

    /** Looks inside the download and throws, saying what's different, unless it's a build [recipe] works with. */
    private fun inspect(game: LibraryGame, recipe: Recipe, record: BuildRecord) {
        val unity = recipe.unity
        val found = BuildInspector.inspect(s.files.dir(game), unity?.dataDir)
        BuildCheck.requirePlatform(found, record.request, game.name)
        if (unity != null) BuildCheck.requireUnity(found, unity.player.version, unity.il2cpp != null, game.name)
        if (recipe.builds.isNotEmpty()) {
            val variant = BuildCheck.match(recipe.builds, record, found, { locate(game, recipe, record, it) }, game.name)
            dev.porthub.diagnostics.Log.i("PortHub", "${recipe.id}: build ${variant.id}")
        }
    }

    /**
     * The download's record, once it's known to be complete and the build [recipe] needs; every step that uses the files
     * asks for it. Null for console backups, whose dumps are checked by their own hashes.
     */
    private suspend fun checkedBuild(game: LibraryGame, recipe: Recipe, key: String): BuildRecord? = withContext(Dispatchers.IO) {
        if (game.store == Store.BACKUP) return@withContext null
        check(s.files.isDownloaded(game)) { "The game files aren't fully downloaded yet. Download them first." }
        val request = requestFor(recipe, game)
        val record = s.files.record(game)
            ?: (if (game.store == Store.STEAM && !request.local) adoptSteamDownload(game, recipe, request, key) else null)
            ?: error("These files were downloaded by an older PortHub and couldn't be checked. Run the download step again: files that are still right aren't downloaded twice.")
        BuildCheck.mismatch(record, request, accountOf(game))?.let {
            throw WrongBuildException("The downloaded files can't be used for ${recipe.name}: $it. Run the download step again to get the right ones.")
        }
        val damaged = BuildCheck.damaged(record.build.files, contents = false) { locate(game, recipe, record, it) }
        check(damaged.isEmpty()) {
            "${damaged.size} downloaded files are missing or incomplete (${damaged.first()}). Run the download step again to fetch them."
        }
        inspect(game, recipe, record)
        record
    }

    /** For [target]: whether a downloaded file is the same in the build copied there last. True when that isn't known. */
    private fun unchangedSince(game: LibraryGame, target: String, record: BuildRecord?): (java.io.File) -> Boolean {
        val before = s.files.placedBuild(target)
        if (record == null || before == null || before.fingerprint == record.fingerprint) return { true }
        val root = s.files.dir(game)
        val old = before.build.files.associate { it.path.lowercase() to it.hash }
        val new = record.build.files.associate { it.path.lowercase() to it.hash }
        return { f -> f.relativeTo(root).invariantSeparatorsPath.lowercase().let { p -> p in new && new[p] == old[p] } }
    }

    /** What providers use to set up [recipe] ([dev.porthub.providers.SetupHost]). [setup] is the job the player follows. */
    private inner class Host(
        override val game: LibraryGame, override val recipe: Recipe, private val setup: String,
        private val old: suspend () -> Unit = { error("${recipe.name} has a provider") },
    ) : SetupHost {
        override val folder = folderName(game)
        override val unity = object : UnityTools {
            override fun needsTerms(spec: dev.porthub.ports.UnitySpec): Boolean {
                val needsLibs = spec.classLibs?.let { !s.unityClassLibs.isReady(it) } ?: false
                return !s.unityPlayer.termsAccepted && (!s.unityPlayer.isReady(spec.player) || needsLibs)
            }

            override fun acceptTerms() { s.unityPlayer.termsAccepted = true }

            override suspend fun build(recipe: Recipe, folder: String, from: GameBuild) =
                s.unityBuilder.build(recipe, from.files, folder, from.unchanged, from.progress)
        }

        private fun key(part: SetupPart) = when (part) {
            SetupPart.APP -> apkKey(recipe)
            SetupPart.FILES -> dataKey(recipe)
        }

        override fun step(step: SetupStep) = s.journal.step(recipe.id, step)

        override fun say(message: String) = s.jobs.update(setup) { it.copy(message = message) }

        override fun progress(part: SetupPart, progress: Float?, message: String) =
            s.jobs.update(key(part)) { it.copy(progress = progress, message = message) }

        override suspend fun run(part: SetupPart, label: String, work: suspend () -> String) = track(key(part), label) { work() }

        override suspend fun ask(waiting: String, title: String, text: String, confirm: String, url: String?, urlLabel: String?): Boolean {
            progress(SetupPart.APP, null, waiting)
            val answer = this@Actions.ask(title, text, confirm, url, urlLabel)
            return answer
        }

        override fun needsInstall() = needsInstall(recipe)

        override suspend fun installPort() = doInstall(recipe, key(SetupPart.APP))

        override suspend fun installCompanions() {
            for (app in missingCompanions(recipe)) {
                say("Installing ${app.name}, which ${recipe.name} runs in")
                track(apkKey(app), "Installing ${app.name}") { doInstall(app, it) }
            }
        }

        override suspend fun placeFiles() = doPlace(game, recipe, key(SetupPart.FILES))

        override suspend fun installBuilt(packageName: String, build: suspend (GameBuild) -> java.io.File) {
            val key = key(SetupPart.APP)
            val record = checkedBuild(game, recipe, key)
            val inputs = buildInputs(game, recipe, record)
            if (installedBefore(recipe, packageName, inputs)) return
            builtBefore(recipe, packageName, inputs)?.let { return installGameApp(game, recipe, packageName, it, inputs, key) }
            val target = requireNotNull(sharedTarget(game, recipe))
            record?.let { s.files.markPlacing(target, it) }
            val apk = build(GameBuild(s.files.dir(game), unchangedSince(game, target, record)) { p, m -> progress(SetupPart.APP, p, m) })
            record?.let { s.files.markPlacedBuild(target, it) }
            installGameApp(game, recipe, packageName, apk, inputs, key)
        }

        override suspend fun legacy() = old()
    }

    /** Moves a macOS game's files into place, marking them complete only once all are there. */
    private suspend fun doPlaceMac(game: LibraryGame, recipe: Recipe, key: String): String {
        val spec = requireNotNull(recipe.macos)
        s.macBuilder.setPlaced(spec, false)
        val msg = doPlace(game, recipe, key)
        s.macBuilder.setPlaced(spec, true)
        return msg
    }

    /** Builds a macOS game's app ([dev.porthub.ports.MacBuilder]) and installs it; the game files are already in place. */
    private suspend fun doMacBuild(game: LibraryGame, recipe: Recipe, key: String): String {
        val spec = requireNotNull(recipe.macos)
        val progress: (Float?, String) -> Unit = { p, m -> s.jobs.update(key) { it.copy(progress = p, message = m) } }
        val apk = s.macBuilder.build(recipe, progress)
        installGameApp(game, recipe, spec.packageName, apk, buildInputs(game, recipe, s.files.record(game)), key)
        // A new install has none. Not worth failing the setup over: the Graphics settings send it again.
        runCatching { sendDriver(recipe) }
        return "Installed ${game.name}. Its files are in Internal storage/${spec.root}, saves in Internal storage/${spec.home}"
    }

    /** Everything a game app is made from. The same inputs make the same app, so one that's already built can be used. */
    private fun buildInputs(game: LibraryGame, recipe: Recipe, record: BuildRecord?): String = PortBridge.sha256(
        listOf(PortJson.encodeToString(Recipe.serializer(), recipe), record?.fingerprint, accountOf(game), s.installer.updatedAt(ctx.packageName))
            .joinToString("\n").toByteArray(),
    )

    /** Whether Android installed the app after PortHub was cut off waiting for it. */
    private fun installedBefore(recipe: Recipe, packageName: String, inputs: String): Boolean {
        val built = s.journal[recipe.id]?.built ?: return false
        val ours = s.unityBuilder.signingCertificate()?.let(PortBridge::sha256)
        if (built.inputs != inputs || built.packageName != packageName || ours == null) return false
        if (s.installer.updatedAt(packageName) < built.builtAt || s.installer.signer(packageName) != ours) return false
        s.installer.rememberPackage(recipe.id, packageName)
        forgetBuilt(recipe)
        return true
    }

    /** The app built last time, when its install was never confirmed and it's still the right one. */
    private suspend fun builtBefore(recipe: Recipe, packageName: String, inputs: String): java.io.File? = withContext(Dispatchers.IO) {
        val built = s.journal[recipe.id]?.built ?: return@withContext null
        val apk = java.io.File(built.path)
        if (built.inputs == inputs && built.packageName == packageName && apk.isFile && s.installer.sha256(apk) == built.sha256) apk
        else { forgetBuilt(recipe); null }
    }

    private fun forgetBuilt(recipe: Recipe) {
        s.journal[recipe.id]?.built?.let { java.io.File(it.path).delete() }
        s.journal.update(recipe.id) { it.copy(built = null) }
    }

    /**
     * Installs a game app PortHub built and signed, replacing one signed by an earlier install. [apk] is deleted afterwards,
     * unless Android's dialog went unanswered during a setup: then it's kept for the next try.
     */
    private suspend fun installGameApp(game: LibraryGame, recipe: Recipe, packageName: String, apk: java.io.File, inputs: String, key: String) {
        s.journal.step(recipe.id, SetupStep.INSTALL)
        if (s.journal[recipe.id]?.status == SetupStatus.RUNNING) {
            val sha = withContext(Dispatchers.IO) { s.installer.sha256(apk) }
            s.journal.update(recipe.id) { it.copy(built = BuiltApp(apk.path, sha, packageName, inputs, System.currentTimeMillis())) }
        }
        var keep = false
        try {
        // The signing key lives in this device's keystore, so a reinstalled PortHub (or one restored to a new device)
        // signs with a new key, and Android won't update the game app signed with the old one. It has to be
        // uninstalled first. Saves are in shared storage, so they're kept.
        val cert = s.unityBuilder.signingCertificate()
        if (cert != null && s.installer.signedByOtherKey(packageName, cert)) {
            s.jobs.update(key) { it.copy(progress = null, message = "Waiting for you to remove the old ${game.name} app…") }
            val answer = ask(
                title = "Replace the old ${game.name} app",
                text = "The ${game.name} app on this device was built by an earlier PortHub install, so Android won't " +
                    "update it. Uninstall it, then PortHub installs the new one. Saves in " +
                    "Internal storage/PortHub/${folderName(game)} are kept.",
                confirm = "Uninstall the old app"
            )
            check(answer) { "The old ${game.name} app is still installed, so the new one couldn't be installed" }
            check(s.installer.uninstall(packageName)) { "The old ${game.name} app wasn't uninstalled" }
        }
        val pkg = installSaying(apk, key)
        s.installer.rememberPackage(recipe.id, pkg)
        } catch (e: InstallNotConfirmedException) {
            keep = s.journal[recipe.id]?.built != null
            throw e
        } finally {
            if (!keep) { apk.delete(); forgetBuilt(recipe) } // hundreds of MB
        }
    }

    // ------------------------------------------------------------ embedded game

    fun slimKey(recipe: Recipe) = "slim:${recipe.id}"
    private val embedPrefs get() = ctx.getSharedPreferences("embedded", android.content.Context.MODE_PRIVATE)

    /** Bytes of game inside [recipe]'s installed port app (PortHub's build with the game embedded), or 0. */
    fun embeddedBytes(recipe: Recipe): Long {
        if (recipe.embed == null) return 0
        val pkg = s.installer.knownPackage(recipe) ?: return 0
        val cert = s.unityBuilder.signingCertificate() ?: return 0
        if (!s.installer.isInstalled(pkg) || s.installer.signedByOtherKey(pkg, cert)) return 0
        return embedPrefs.getLong(recipe.id, 0)
    }

    /** Replaces the port app with the same app minus the embedded game ([dev.porthub.ports.EmbedBuilder]); its data stays. */
    fun removeEmbeddedCopy(recipe: Recipe) =
        launchJob(slimKey(recipe), "Freeing space in ${recipe.name}") { key ->
            val progress: (Float?, String) -> Unit = { p, m -> s.jobs.update(key) { it.copy(progress = p, message = m) } }
            if (!s.embedBuilder.baseApk(recipe).isFile) downloadBaseApk(recipe, key)
            val apk = s.embedBuilder.build(recipe, emptyList(), progress)
            try {
                installSaying(apk, key, confirm = "Confirm the update in Android's dialog…")
            } finally {
                apk.delete()
            }
            embedPrefs.edit().remove(recipe.id).apply()
            "Removed the game copy inside ${recipe.name}; the game it imported and your saves are kept"
        }

    private suspend fun downloadBaseApk(recipe: Recipe, key: String) {
        val apk = s.installer.resolve(recipe.apk)
        s.jobs.update(key) { it.copy(progress = null, message = "Downloading ${apk.fileName} ${apk.version}") }
        val file = s.installer.download(apk) { p -> s.jobs.update(key) { it.copy(progress = p) } }
        val base = s.embedBuilder.baseApk(recipe)
        file.copyTo(base, overwrite = true)
        file.delete()
    }

    /**
     * Builds [recipe]'s port app with [game] inside ([dev.porthub.ports.EmbedBuilder]) and installs it; the port
     * imports the game the first time it opens. An install of the port signed by someone else (its own release)
     * has to be uninstalled first, which deletes its data, so the player is asked.
     */
    private suspend fun doEmbedBuild(game: LibraryGame, recipe: Recipe, key: String): String {
        val spec = requireNotNull(recipe.embed)
        checkedBuild(game, recipe, key)
        val plan = s.placer.plan(s.files.dir(game), recipe.data)
        check(plan.missing.isEmpty()) { "Missing ${plan.missing.joinToString()}. Is the download complete?" }
        val files = s.embedBuilder.embedded(plan, spec)
        val bytes = files.sumOf { it.first.length() }
        // The unsigned build and the signed copy exist together for a moment.
        val free = ctx.cacheDir.usableSpace
        check(free > bytes * 2 + (200L shl 20)) {
            "Needs about ${(bytes * 2) shr 30} GB free to build ${recipe.name}; there's ${free shr 30} GB"
        }
        downloadBaseApk(recipe, key)
        val pkg = requireNotNull(s.installer.packageNameOf(s.embedBuilder.baseApk(recipe))) { "Not a valid APK" }
        val progress: (Float?, String) -> Unit = { p, m -> s.jobs.update(key) { it.copy(progress = p, message = m) } }
        val apk = s.embedBuilder.build(recipe, files, progress)
        try {
            val cert = s.unityBuilder.signingCertificate()
            if (cert != null && s.installer.signedByOtherKey(pkg, cert)) {
                s.jobs.update(key) { it.copy(progress = null, message = "Waiting for you to replace ${recipe.name}…") }
                val answer = ask(
                    title = "Replace ${recipe.name}",
                    text = "${recipe.name} is already installed from its own release, so Android won't let PortHub's " +
                        "build replace it until it's uninstalled. Uninstalling deletes its saves: if you've played, " +
                        "cancel, open it and use Backup saves first, then Import PC saves after setup.",
                    confirm = "Uninstall and continue"
                )
                check(answer) { "${recipe.name} is still installed, so PortHub's build couldn't be installed" }
                check(s.installer.uninstall(pkg)) { "${recipe.name} wasn't uninstalled" }
            }
            installSaying(apk, key)
            s.installer.rememberPackage(recipe.id, pkg)
            embedPrefs.edit().putLong(recipe.id, bytes).apply()
        } finally {
            apk.delete()
        }
        return "Installed ${recipe.name} with ${game.name} inside; it imports the game the first time it opens" + afterPlaced(game)
    }

    fun folderName(game: LibraryGame) =
        game.name.replace(Regex("[^A-Za-z0-9 ._-]"), "").trim().ifEmpty { "Game${game.id}" }

    /**
     * Installs [apk] and says on the jobs [keys] what's really happening: handing a game of gigabytes to Android takes a
     * while before there's a dialog to confirm, and so can what comes after it.
     */
    private suspend fun installSaying(apk: java.io.File, vararg keys: String, confirm: String = "Confirm the install in Android's dialog…"): String {
        fun say(progress: Float?, message: String) = keys.forEach { k -> s.jobs.update(k) { it.copy(progress = progress, message = message) } }
        say(null, "Getting the app ready to install…")
        return s.installer.install(apk, { say(it, "Getting the app ready to install…") }, { say(null, confirm) }).also { say(null, "Installed. Finishing up…") }
    }

    private suspend fun doInstall(recipe: Recipe, key: String): String {
        val apk = s.installer.resolve(recipe.apk)
        s.jobs.update(key) { it.copy(message = "Downloading ${apk.fileName} ${apk.version}") }
        val file = s.installer.download(apk) { p -> s.jobs.update(key) { it.copy(progress = p) } }
        recipe.apk.packageName?.let { expected ->
            val found = s.installer.packageNameOf(file)
            check(found == expected) { file.delete(); "${apk.fileName} is ${found ?: "not an app"}, not $expected, so it wasn't installed" }
        }
        val ready = recipe.apk.patch?.let { patched(it, file, recipe, key) } ?: file
        try {
            replaceOtherKey(recipe, ready, key)
            val pkg = installSaying(ready, key)
            s.installer.rememberPackage(recipe.id, pkg)
            return "Installed $pkg"
        } finally {
            ready.delete()
            file.delete()
        }
    }

    /** False when [recipe]'s app is installed, unless it's the author's own copy of one that PortHub fixes. */
    private fun needsInstall(recipe: Recipe): Boolean {
        val pkg = s.installer.knownPackage(recipe)
        if (pkg == null || !s.installer.isInstalled(pkg)) return true
        return recipe.apk.patch != null && (s.unityBuilder.signingCertificate()?.let { s.installer.signedByOtherKey(pkg, it) } ?: true)
    }

    /** The author's APK with PortHub's fix in it, signed with PortHub's own key. */
    private suspend fun patched(patch: dev.porthub.ports.ApkPatch, file: java.io.File, recipe: Recipe, key: String): java.io.File = withContext(Dispatchers.IO) {
        s.jobs.update(key) { it.copy(progress = null, message = "Fixing ${recipe.name}…") }
        check(s.installer.sha256(file) == patch.sha256) {
            file.delete()
            "${file.name} isn't the version PortHub's fix was made for, so it wasn't installed"
        }
        patch.apply(file)
        patch.dex?.let { name -> patch.addDex(file, s.unityBuilder.portAsset(name)) }
        java.io.File(file.parentFile, "fixed-${file.name}").also { s.unityBuilder.sign(file, it) }
    }

    /**
     * Android won't replace the author's copy of a port with one PortHub fixed, or the other way round: they're signed
     * with different keys. The old one has to be uninstalled, which deletes its data, so the player is asked.
     */
    private suspend fun replaceOtherKey(recipe: Recipe, apk: java.io.File, key: String) {
        val pkg = s.installer.packageNameOf(apk) ?: return
        val cert = s.unityBuilder.signingCertificate() ?: return
        if (!s.installer.isInstalled(pkg) || s.installer.signedByOtherKey(pkg, cert) != (recipe.apk.patch != null)) return
        s.jobs.update(key) { it.copy(progress = null, message = "Waiting for you to replace ${recipe.name}…") }
        val answer = ask(
            title = "Replace ${recipe.name}",
            text = (if (recipe.apk.patch != null) "The author's own version of ${recipe.name} is installed. "
                else "The version of ${recipe.name} that PortHub fixed is installed. ") +
                "Android can't update one to the other, so it has to be uninstalled first. That deletes its saves and " +
                "the game files it imported.",
            confirm = "Uninstall and continue"
        )
        check(answer) { "${recipe.name} wasn't changed" }
        check(s.installer.uninstall(pkg)) { "${recipe.name} wasn't uninstalled" }
    }

    private suspend fun doPlace(game: LibraryGame, recipe: Recipe, key: String): String {
        if (recipe.data.mode == "source") {
            // Big console dumps (Switch) are used where they are; the port's own importer reads them.
            return "Nothing to copy: pick ${game.meta["path"]} when the port asks"
        }
        val record = checkedBuild(game, recipe, key)
        val target = recipe.data.target.orEmpty()
        // checkedBuild found every file, so ones not in the download were moved into place by an earlier run.
        val resumed = recipe.data.move && record != null &&
            record.fingerprint == (s.files.placing(target) ?: s.files.placedBuild(target)?.fingerprint)
        val found = s.placer.plan(s.files.dir(game), recipe.data).let { if (resumed) it.copy(missing = emptyList()) else it }
        val dlc = dlcList(game, recipe)
        val plan = if (dlc?.file == null) found else found.copy(files = found.files + (dlc.file to recipe.data.ownedDlc!!.file))
        if (resumed && plan.files.isEmpty()) {
            s.files.markPlacedBuild(target, record!!)
            return "The game files are already in place"
        }
        // Some missing files may only be another edition's; none of them at all is another game or build.
        val required = recipe.data.requiredFiles
        if (required.isNotEmpty() && plan.missing.size == required.size) throw WrongBuildException(
            "This copy of ${game.name} has none of the files ${recipe.name} needs (${required.joinToString()}). Your download was kept.",
        )
        check(plan.files.isNotEmpty()) { "No files matched ${recipe.data.include}. Is the download complete?" }

        if (recipe.data.mode == "saf") {
            val hint = recipe.data.safHint?.let(Uri::parse)
            val tree = keptTree(hint) ?: run {
                s.jobs.update(key) { it.copy(progress = null, message = "Choose 'Use this folder' in the picker…") }
                val request = TreeRequest(initialUri = hint, title = recipe.name, result = CompletableDeferred())
                _treeRequest.value = request
                request.result.await() ?: error("No folder chosen")
            }
            check(hint == null || tree.authority == hint.authority) {
                "That isn't ${recipe.name}'s own folder. Try again, and tap 'Use this folder' right when the picker opens."
            }
            runCatching {
                ctx.contentResolver.takePersistableUriPermission(
                    tree, Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
                )
            }
            s.placer.copyToTree(plan, recipe.data, tree) { p, f -> s.jobs.update(key) { it.copy(progress = p, message = f) } }
            return warn(plan.missing) + "Copied ${plan.files.size} files" + afterPlaced(game)
        }

        val directX = directXFiles(game, recipe, key)
        val before = s.files.placedBuild(target)
        record?.let { s.files.markPlacing(target, it) }
        val dest = s.placer.copyToShared(plan, recipe.data, unchangedSince(game, target, record)) { p, f ->
            s.jobs.update(key) { it.copy(progress = p, message = f) }
        }
        directX.forEach { (file, name) -> withContext(Dispatchers.IO) { file.copyTo(java.io.File(dest, name), overwrite = true) } }
        // Saving the record below waits until Android has written the whole copy out, which can take a minute or more.
        s.jobs.update(key) { it.copy(progress = null, message = "Writing the files to storage…") }
        // Switching versions mustn't leave the other one's own files among these.
        if (recipe.steam.versions.isNotEmpty() && recipe.data.rootMarker == null && record != null && before != null) {
            withContext(Dispatchers.IO) { BuildCheck.leftBehind(dest, before.build.files, record.build.files).forEach { it.delete() } }
        }
        record?.let { s.files.markPlacedBuild(target, it) }
        val extras = s.installer.resolveExtras(recipe.apk)
        for (extra in extras) {
            s.jobs.update(key) { it.copy(progress = null, message = "Downloading ${extra.fileName}") }
            s.installer.download(extra, destDir = dest) { p -> s.jobs.update(key) { it.copy(progress = p) } }
        }
        val extraNote = if (extras.isEmpty()) "" else " plus ${extras.joinToString { it.fileName }}"
        return warn(plan.missing) + "Copied ${plan.files.size} files$extraNote to ${dest.path}" + dlc?.problem.orEmpty() + afterPlaced(game)
    }

    /**
     * The recipe's [DirectXFile]s, unpacked from the DirectX package in the game's download, else from Steam's copy of it,
     * and kept for the next Set up.
     */
    private suspend fun directXFiles(game: LibraryGame, recipe: Recipe, key: String): List<Pair<java.io.File, String>> = withContext(Dispatchers.IO) {
        val wanted = recipe.data.directX
        val kept = java.io.File(ctx.filesDir, "directx").apply { mkdirs() }
        fun unpackFrom(dir: java.io.File, files: List<DirectXFile>) {
            val cabs = dir.walkTopDown().filter { it.isFile && it.extension.equals("cab", ignoreCase = true) }.associateBy { it.name.lowercase() }
            for (f in files) {
                val cab = cabs[f.archive.lowercase()] ?: continue
                val part = java.io.File(kept, "${f.file}.part").apply { writeBytes(Cabinet.read(cab, f.file)) }
                check(part.renameTo(java.io.File(kept, f.file))) { "Couldn't save ${f.file}" }
            }
        }
        fun missing() = wanted.filterNot { java.io.File(kept, it.file).isFile }
        if (missing().isNotEmpty()) unpackFrom(s.files.dir(game), missing())
        val missing = missing()
        if (missing.isNotEmpty()) {
            check(s.steam.steamId64() != null) {
                "${recipe.name} needs ${missing.joinToString { it.file }} from Microsoft's DirectX package, which PortHub gets from Steam. " +
                    "Sign in to Steam (any account) and set up again."
            }
            val dir = java.io.File(ctx.cacheDir, "directx")
            try {
                s.steamDownloads.download(
                    DIRECTX_APP, dir, os = "windows", branch = "public", osArch = null, depots = listOf(DIRECTX_DEPOT),
                    files = missing.map { "**${it.archive}" }, onReady = {},
                    onProgress = { p, _ -> s.jobs.update(key) { it.copy(progress = p, message = "Getting Microsoft's DirectX files…") } },
                )
                unpackFrom(dir, missing)
                check(missing().isEmpty()) { "Steam's DirectX package has no ${missing().joinToString { it.archive }}" }
            } finally {
                dir.deleteRecursively()
            }
        }
        wanted.map { java.io.File(kept, it.file) to it.file }
    }

    private class DlcList(val file: java.io.File?, val problem: String)

    /** Writes the recipe's [OwnedDlcSpec] for a Steam copy. The game itself works without it, so no answer from Steam isn't an error. */
    private suspend fun dlcList(game: LibraryGame, recipe: Recipe): DlcList? {
        val spec = recipe.data.ownedDlc ?: return null
        if (game.store != Store.STEAM) return null
        val owned = runCatching { s.steam.confirmedOwned(spec.packs.keys) }.getOrElse {
            if (it is kotlinx.coroutines.CancellationException && !it.isSteamTimeout()) throw it
            dev.porthub.diagnostics.Log.w("PortHub", "couldn't ask Steam which DLC is owned", it)
            return DlcList(null, ". Steam didn't say which DLC you own, so it stays locked: set up again later to add it")
        }
        val text = spec.text(owned) ?: return DlcList(null, "")
        return DlcList(java.io.File(ctx.cacheDir, "owned-dlc.txt").apply { writeText(text) }, "")
    }

    /** The folder [hint] points at, if the player already let PortHub use it: then there's no need to ask again. */
    private fun keptTree(hint: Uri?): Uri? {
        val id = hint?.let { runCatching { DocumentsContract.getDocumentId(it) }.getOrNull() } ?: return null
        return ctx.contentResolver.persistedUriPermissions.firstOrNull {
            it.isWritePermission && it.uri.authority == hint.authority &&
                runCatching { DocumentsContract.getTreeDocumentId(it.uri) }.getOrNull() == id
        }?.uri
    }

    /**
     * The port now has its own copy, so PortHub's download is only needed to set up again: remember that,
     * and delete it at once when the player asked for that (Accounts screen).
     */
    private fun afterPlaced(game: LibraryGame): String {
        s.files.markPlaced(game)
        // The player still has their own folder, so PortHub's copy of it has nothing left to do.
        if (s.files.record(game)?.request?.local == true) { s.files.delete(game); return "" }
        if (!s.files.deleteAfterSetup) return ""
        s.files.delete(game)
        return ". Deleted PortHub's download to free space"
    }

    private fun warn(missing: List<String>) =
        if (missing.isEmpty()) "" else "Missing ${missing.joinToString()}. "

    // ------------------------------------------------------------------ plumbing

    /** Runs [block] as a tracked job in the app scope (survives leaving the screen). */
    private fun launchJob(key: String, label: String, block: suspend (String) -> String) {
        if (s.jobs.isRunning(key)) return
        s.jobs.set(key, JobState(label, cancellable = true))
        WorkService.start(ctx)
        val job = s.appScope.launch(dev.porthub.diagnostics.Log.during(key)) {
            try {
                track(key, label, block)
            } catch (_: Throwable) {
                // already recorded on the job by track()
            }
        }
        s.jobs.attach(key, job)
    }

    /**
     * Stops whatever is running for [recipe]: Set up, or a single download or build. What was downloaded so far
     * stays, so setting up again carries on from there, or the player can delete it to free the space.
     */
    fun cancel(game: LibraryGame, recipe: Recipe) {
        listOf(setupKey(recipe), downloadKey(game), apkKey(recipe), dataKey(recipe)).forEach(s.jobs::cancel)
    }

    /** Runs [block] inline, recording progress/result/error on [key]. Rethrows so chains stop. */
    private suspend fun track(key: String, label: String, block: suspend (String) -> String) {
        if (s.jobs.state.value[key]?.running != true) s.jobs.set(key, JobState(label))
        dev.porthub.diagnostics.Log.i("Jobs", "$label: started")
        try {
            val msg = block(key)
            dev.porthub.diagnostics.Log.i("Jobs", "$label: done. $msg")
            s.jobs.set(key, JobState(label, 1f, msg, running = false))
        } catch (t: Throwable) {
            // Steam timeouts are CancellationExceptions too, but those are retried below this and reach here
            // as other errors; a cancellation that gets this far is the player pressing Cancel.
            val cancelled = t is kotlinx.coroutines.CancellationException
            if (cancelled) dev.porthub.diagnostics.Log.i("Jobs", "$label: cancelled") else dev.porthub.diagnostics.Log.e("Jobs", "$label: failed", t)
            s.jobs.set(key, JobState(label, null, if (cancelled) CANCELLED else "", running = false,
                error = if (cancelled) null else t.rootMessage()))
            throw t
        }
    }

    companion object {
        const val CANCELLED = "Cancelled"
        /** Long enough for a big library to load after a restart without a connection. */
        private const val LIBRARY_MS = 120_000L
        private const val IN_LINE_MS = 15_000L
        // "Steamworks Common Redistributables" and its June 2010 DirectX package.
        private const val DIRECTX_APP = 228980
        private const val DIRECTX_DEPOT = 228990

        /**
         * A best-effort recipe for a catalog port we have no hand-written recipe for:
         * install its APK and stage the full game folder for the port's own importer.
         */
        fun genericRecipe(port: CatalogPort, game: LibraryGame): Recipe? {
            // The catalog's own APK link, or else the latest release of the port's GitHub repo.
            val apk = port.apkUrl?.let { ApkSource(directUrl = it) }
                // "newest": many ports only publish pre-releases, which GitHub's "latest" skips.
                ?: port.githubRepo?.let { ApkSource(repo = it, tag = "newest", assetPattern = port.apkPattern ?: DEFAULT_APK_PATTERN) }
                ?: return null
            val folder = game.name.replace(Regex("[^A-Za-z0-9 ._-]"), "").trim().ifEmpty { "Game${game.id}" }
            val backup = game.store == Store.BACKUP
            // Switch dumps and disc images (often many GB) are used where they are.
            val inPlace = backup && (game.meta["kind"]?.startsWith("switch") == true || game.meta["kind"] == "dir" ||
                (game.meta["kind"] != "n64" && dev.porthub.store.Systems.isDisc(game.meta["system"])))
            return Recipe(
                id = "catalog-${port.id}",
                catalogId = port.id,
                name = port.title,
                game = game.name,
                steamAppIds = listOfNotNull(game.steamAppId),
                apk = apk,
                data = if (inPlace) DataSpec(mode = "source") else DataSpec(mode = "stage", target = "PortHub/$folder"),
                notes = when {
                    inPlace -> "Installs the port. Your dump stays " +
                        (game.meta["path"]?.let { "at $it" } ?: "where it is") + "; pick it when the port asks."
                    backup -> "Installs the port and copies your dump to Internal storage/PortHub/$folder. Pick it when the port asks."
                    else -> "Downloads the Windows version, installs the port and copies the game to " +
                        "Internal storage/PortHub/$folder. See the port's README for where it wants the files."
                },
            )
        }
    }
}
