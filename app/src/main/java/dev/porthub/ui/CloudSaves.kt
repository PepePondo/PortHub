package dev.porthub.ui

import android.text.format.DateUtils
import android.text.format.Formatter
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Cloud
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.Actions
import dev.porthub.JobState
import dev.porthub.PortHubApp
import dev.porthub.ports.Recipe
import dev.porthub.saves.SavePlan
import dev.porthub.saves.Side
import dev.porthub.store.LibraryGame
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext

private val pill = RoundedCornerShape(24.dp)

/** SYNC, at the top of a Steam game's page. Opens the saves panel; nothing syncs until the player asks there. */
@Composable
internal fun CloudSavesButton(game: LibraryGame, recipes: List<Recipe>) {
    val s = PortHubApp.services
    var open by remember { mutableStateOf(false) }
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    SyncLabel(busy = jobs[s.actions.cloudKey(game)]?.running == true) { open = true }
    if (open) CloudSavesPanel(game, recipes) { open = false }
}

@Composable
internal fun SyncLabel(busy: Boolean, onClick: () -> Unit) = TextButton(onClick, Modifier.focusRing(pill)) {
    Icon(Icons.Filled.Cloud, null, Modifier.size(20.dp))
    Spacer(Modifier.width(8.dp))
    Text(if (busy) "SYNCING" else "SYNC", fontWeight = FontWeight.Bold)
}

/** "Yesterday, 10:21 PM" */
@Composable
private fun whenText(ms: Long): String = DateUtils.getRelativeDateTimeString(
    LocalContext.current, ms, DateUtils.DAY_IN_MILLIS, 2 * DateUtils.DAY_IN_MILLIS, 0,
).toString()

/** When [recipe]'s saves were last synced (see [Actions.lastSynced]). Waits a little for Steam's sign-in after PortHub starts. */
@Composable
private fun lastSynced(game: LibraryGame, recipe: Recipe, busy: Boolean): Long? {
    val actions = PortHubApp.services.actions
    val at by produceState<Long?>(null, game.key, recipe.id, busy) {
        for (i in 1..15) {
            value = withContext(Dispatchers.IO) { actions.lastSynced(game, recipe) }
            if (value != null) break
            delay(2000)
        }
    }
    return at
}

/** Game page: when the saves were last synced, once they have been. */
@Composable
internal fun LastSyncedLine(game: LibraryGame, recipe: Recipe) {
    if (game.steamAppId == null || recipe.saves == null) return
    val s = PortHubApp.services
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    val at = lastSynced(game, recipe, jobs[s.actions.cloudKey(game)]?.running == true) ?: return
    if (at > 0) Text(
        "Steam Cloud: last synced ${whenText(at).replaceFirstChar { it.lowercase() }}",
        style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle,
    )
}

private enum class Page { MAIN, BACKUPS, LOCAL }

@Composable
private fun CloudSavesPanel(game: LibraryGame, recipes: List<Recipe>, onClose: () -> Unit) {
    val s = PortHubApp.services
    val actions = s.actions
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    val job = jobs[actions.cloudKey(game)]
    val installed = remember(recipes) { recipes.filter { s.installer.isInstalled(s.installer.knownPackage(it)) }.distinctBy { it.id } }
    val able = installed.filter { it.saves != null || it.hadesAudio != null }
    var picked by remember { mutableStateOf(able.singleOrNull()) }
    var page by remember { mutableStateOf(Page.MAIN) }
    PanelDialog(onDismiss = { if (page == Page.MAIN) onClose() else page = Page.MAIN }) {
        val r = picked
        val busy = job?.running == true || (r != null && jobs[actions.setupKey(r)]?.running == true)
        when {
            r == null -> {
                PanelTitle("Steam Cloud", game.name)
                if (able.isNotEmpty()) {
                    Text("Which port's saves?")
                    for (a in able) PanelButton(a.name, { picked = a })
                } else {
                    Text(if (installed.isEmpty()) "Set up the game first to sync its saves." else "PortHub can't reach this port's saves, so it can't sync them.")
                    if (s.placer.hasAllFilesAccess()) PanelButton("Keep a copy of the cloud saves in PortHub", { actions.copyCloudSaves(game) }, enabled = !busy)
                }
                PanelStatus(job)
                PanelButton("Close", onClose)
            }
            page == Page.BACKUPS -> {
                val backups by produceState<List<File>?>(null, r.id, busy) { value = withContext(Dispatchers.IO) { actions.listSaveBackups(game, r) } }
                BackupsContent(r.name, backups, !busy, onRestore = { page = Page.MAIN; actions.restoreSaves(game, r, it) }, onBack = { page = Page.MAIN })
            }
            page == Page.LOCAL -> {
                PanelTitle("Import / export local save", r.name)
                Text("Export makes a zip in the game's PortHub folder. Neither button touches Steam Cloud.", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
                PanelButton("Export saves", { page = Page.MAIN; actions.exportSaves(game, r) }, enabled = !busy)
                PanelButton("Import saves from a zip", { page = Page.MAIN; actions.importSaves(game, r) }, enabled = !busy)
                PanelButton("Back", { page = Page.MAIN })
            }
            r.hadesAudio != null -> {
                PanelTitle("Steam Cloud", "${r.name} / Steam account")
                PanelButton("Download from Steam", { actions.transferHades(game, Actions.SaveAction.IMPORT) }, primary = true, enabled = !busy)
                PanelButton("Export local save", { actions.transferHades(game, Actions.SaveAction.EXPORT) }, enabled = !busy)
                PanelButton("Import a .sav file", { actions.transferHades(game, Actions.SaveAction.RESTORE) }, enabled = !busy)
                PanelStatus(job)
                Text("Quit the game first. Backups and exports are in Files → PortHub Saves.", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
                PanelButton("Close", onClose)
            }
            else -> SyncContent(
                port = r.name, synced = lastSynced(game, r, job?.running == true), canUpload = r.saves!!.upload, busy = busy, job = job,
                onSync = { actions.syncSaves(game, r, it) }, onBackups = { page = Page.BACKUPS }, onLocal = { page = Page.LOCAL }, onClose = onClose,
            )
        }
    }
}

@Composable
private fun PanelTitle(title: String, under: String) = Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
    Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
    Text(under, style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
}

@Composable
private fun PanelStatus(job: JobState?) {
    if (job?.running == true) LinearProgressIndicator(Modifier.fillMaxWidth())
    (job?.error ?: job?.message)?.takeIf { it.isNotBlank() }?.let {
        Text(it, style = MaterialTheme.typography.bodyMedium, color = when {
            job?.error != null -> MaterialTheme.colorScheme.error
            job?.running == true -> PanelColors.subtle
            else -> PanelColors.good
        })
    }
}

@Composable
internal fun SyncContent(
    port: String, synced: Long?, canUpload: Boolean, busy: Boolean, job: JobState?,
    onSync: (Side?) -> Unit, onBackups: () -> Unit, onLocal: () -> Unit, onClose: () -> Unit,
) {
    PanelTitle("Steam Cloud", "$port / Steam account")
    Text(when (synced) { null -> "Last synced: not known until Steam is signed in"; 0L -> "Not synced yet"; else -> "Last synced: ${whenText(synced)}" })
    PanelStatus(job)
    PanelButton("Sync now  (compare both copies)", { onSync(null) }, primary = true, enabled = !busy)
    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        PanelButton("Download from Steam", { onSync(Side.CLOUD) }, Modifier.weight(1f), enabled = !busy)
        PanelButton("Upload to Steam", { onSync(Side.DEVICE) }, Modifier.weight(1f), enabled = !busy && canUpload)
    }
    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        PanelButton("Backup history", onBackups, Modifier.weight(1f), enabled = !busy)
        PanelButton("Import / export", onLocal, Modifier.weight(1f), enabled = !busy)
    }
    Text(
        "Manual only. Quit the game before syncing." + if (canUpload) "" else " Upload isn't available for this game yet.",
        style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle,
    )
    PanelButton("Close", onClose)
}

@Composable
internal fun BackupsContent(port: String, backups: List<File>?, enabled: Boolean, onRestore: (File) -> Unit, onBack: () -> Unit) {
    var asking by remember { mutableStateOf<File?>(null) }
    val b = asking
    if (b != null) {
        PanelTitle("Restore these saves?", b.name)
        Text("They replace the ones on this device, which are backed up first. Steam Cloud stays as it is.")
        PanelButton("Restore", { onRestore(b) }, primary = true, enabled = enabled)
        PanelButton("Cancel", { asking = null })
        return
    }
    PanelTitle("Backup history", port)
    if (backups?.isEmpty() == true) Text("No backups yet. PortHub makes one whenever a sync replaces saves.")
    for (f in backups.orEmpty().take(20)) PanelButton(f.name, { asking = f }, enabled = enabled)
    PanelButton("Back", onBack)
}

/** Asks which saves to keep. Shown over whatever screen is open. */
@Composable
fun SaveChoiceDialog() {
    val actions = PortHubApp.services.actions
    val choice by actions.saveChoice.collectAsStateWithLifecycle()
    val c = choice ?: return
    PanelDialog(onDismiss = { actions.completeSaveChoice(null) }) { ConflictContent(c.plan, c.canUpload, actions::completeSaveChoice) }
}

@Composable
internal fun ConflictContent(plan: SavePlan, canUpload: Boolean, onChoose: (Side?) -> Unit) {
    // Nothing is chosen at first: the player has to say which copy stays.
    var side by remember(plan) { mutableStateOf<Side?>(null) }
    PanelTitle("Steam Cloud conflict", when {
        plan.ask && plan.neverSynced -> "These copies differ, and were never synced here before."
        plan.ask -> "Both copies changed since your last sync."
        plan.from == Side.DEVICE -> "Only the save on this device changed since your last sync."
        else -> "Only the Steam Cloud save changed since your last sync."
    })
    SaveCard("Local save", "This device", plan.newestDevice, plan.deviceFiles, plan.deviceBytes, side == Side.DEVICE, canUpload) { side = Side.DEVICE }
    SaveCard("Steam Cloud save", "Remote", plan.newestCloud, plan.cloudFiles, plan.cloudBytes, side == Side.CLOUD, true) { side = Side.CLOUD }
    if (!canUpload) Text("Upload isn't available for this game yet. To keep the local save, cancel.", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
    Text("The save that gets replaced is backed up.", style = MaterialTheme.typography.bodySmall, color = PanelColors.good)
    // Side by side, so Cancel stays in view on a handheld's low screen.
    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        PanelButton(
            when (side) { Side.DEVICE -> "Keep local and upload"; Side.CLOUD -> "Keep Steam Cloud and download"; null -> "Choose a save above" },
            { onChoose(side) }, Modifier.weight(1f), primary = true, enabled = side != null,
        )
        PanelButton("Cancel / decide later", { onChoose(null) }, Modifier.weight(1f))
    }
}

@Composable
private fun SaveCard(title: String, where: String, time: Long, files: Int, bytes: Long, selected: Boolean, enabled: Boolean, onClick: () -> Unit) = Row(
    Modifier.fillMaxWidth().focusRing(PanelItemShape).clip(PanelItemShape)
        .background(if (selected) PanelColors.selected else PanelColors.item.copy(alpha = 0.6f))
        .selectable(selected = selected, enabled = enabled, role = Role.RadioButton, onClick = onClick).alpha(if (enabled) 1f else 0.5f)
        .heightIn(min = 48.dp).padding(horizontal = 14.dp, vertical = 10.dp),
    verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp),
) {
    RadioButton(selected, onClick = null, enabled = enabled)
    Column {
        Text(title, fontWeight = FontWeight.Bold)
        Text(if (time > 0) "$where / ${whenText(time)}" else where, style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
        Text("$files ${if (files == 1) "file" else "files"} / ${Formatter.formatShortFileSize(LocalContext.current, bytes)}",
            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.primary)
    }
}
