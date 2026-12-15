package dev.porthub.ui

import android.text.format.DateUtils
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Cloud
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.Actions
import dev.porthub.PortHubApp
import dev.porthub.store.LibraryGame
import dev.porthub.ports.Recipe
import dev.porthub.saves.Side
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private val pill = RoundedCornerShape(24.dp)

/** The cloud icon of a Steam game's page. Opens the saves panel; nothing syncs until the player asks there. */
@Composable
internal fun CloudSavesButton(game: LibraryGame, recipes: List<Recipe>) {
    var open by remember { mutableStateOf(false) }
    IconButton(onClick = { open = true }, modifier = Modifier.focusRing(CircleShape)) { Icon(Icons.Filled.Cloud, "Steam Cloud saves") }
    if (open) CloudSavesPanel(game, recipes) { open = false }
}

@Composable
private fun CloudSavesPanel(game: LibraryGame, recipes: List<Recipe>, onClose: () -> Unit) {
    val s = PortHubApp.services
    val actions = s.actions
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    val job = jobs[actions.cloudKey(game)]
    val busy = job?.running == true
    val installed = remember(recipes) { recipes.filter { s.installer.isInstalled(s.installer.knownPackage(it)) }.distinctBy { it.id } }
    var restoring by remember { mutableStateOf<Pair<Recipe, File>?>(null) }
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text("Steam Cloud saves") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                if (installed.isEmpty()) Text("Set up the game first to sync its saves.")
                for (r in installed) {
                    Text(r.name, style = MaterialTheme.typography.titleSmall)
                    when {
                        r.hadesAudio != null -> HadesSaveButtons(game, !busy && jobs[actions.setupKey(r)]?.running != true)
                        r.saves != null -> {
                            Text(
                                if (r.saves.upload) "Quit the game first. If both copies changed, PortHub asks which one to keep."
                                else "Quit the game first. PortHub copies saves from Steam Cloud to this device. Sending them back isn't available for this game yet.",
                                style = MaterialTheme.typography.bodySmall,
                            )
                            Button(onClick = { actions.syncSaves(game, r) }, enabled = !busy, modifier = Modifier.focusRing(pill)) { Text("Sync now") }
                            val backups by produceState(emptyList<File>(), r.id, busy) {
                                value = withContext(Dispatchers.IO) { actions.listSaveBackups(game, r) }
                            }
                            if (backups.isNotEmpty()) {
                                Text("Restore a backup", style = MaterialTheme.typography.labelLarge)
                                for (b in backups.take(10)) TextButton(
                                    onClick = { restoring = r to b }, enabled = !busy, modifier = Modifier.focusRing(pill),
                                ) { Text(b.name) }
                            }
                        }
                        else -> Text("PortHub can't reach this port's saves.", style = MaterialTheme.typography.bodySmall)
                    }
                }
                if (s.placer.hasAllFilesAccess()) OutlinedButton(
                    onClick = { actions.copyCloudSaves(game) }, enabled = !busy, modifier = Modifier.focusRing(pill),
                ) { Text("Only keep a copy in PortHub") }
                if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                (job?.error ?: job?.message)?.takeIf { it.isNotBlank() }?.let {
                    Text(it, color = if (job?.error != null) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.secondary)
                }
            }
        },
        confirmButton = { TextButton(onClick = onClose, modifier = Modifier.focusRing(pill)) { Text("Close") } },
    )
    restoring?.let { (r, backup) ->
        AlertDialog(
            onDismissRequest = { restoring = null },
            title = { Text("Restore these saves?") },
            text = { Text("The saves in \"${backup.name}\" replace the ones on this device. The current ones are backed up first. Steam Cloud stays as it is.") },
            confirmButton = { TextButton(onClick = { restoring = null; actions.restoreSaves(game, r, backup) }, modifier = Modifier.focusRing(pill)) { Text("Restore") } },
            dismissButton = { TextButton(onClick = { restoring = null }, modifier = Modifier.focusRing(pill)) { Text("Cancel") } },
        )
    }
}

@Composable
private fun HadesSaveButtons(game: LibraryGame, enabled: Boolean) {
    val actions = PortHubApp.services.actions
    for ((label, action) in listOf(
        "Copy from Steam Cloud" to Actions.SaveAction.IMPORT,
        "Export to PortHub Saves" to Actions.SaveAction.EXPORT,
        "Restore a .sav file" to Actions.SaveAction.RESTORE,
    )) OutlinedButton(onClick = { actions.transferHades(game, action) }, enabled = enabled, modifier = Modifier.focusRing(pill)) { Text(label) }
}

/** Asks which saves to keep when both copies changed. Shown over whatever screen is open. */
@Composable
fun SaveChoiceDialog() {
    val actions = PortHubApp.services.actions
    val choice by actions.saveChoice.collectAsStateWithLifecycle()
    val c = choice ?: return
    val context = androidx.compose.ui.platform.LocalContext.current
    fun time(ms: Long) = if (ms <= 0) "unknown" else DateUtils.formatDateTime(
        context, ms, DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_ABBREV_ALL,
    )
    AlertDialog(
        onDismissRequest = { actions.completeSaveChoice(null) },
        title = { Text("Which saves do you want to keep?") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("${c.game} has different saves on this device and in Steam Cloud.")
                Text("This device: last saved ${time(c.plan.newestDevice)}")
                Text("Steam Cloud: last saved ${time(c.plan.newestCloud)}")
                Text("${c.plan.download.size} file(s) differ. The copy you don't pick is backed up before it's replaced.")
                if (!c.canUpload) Text("Sending this device's saves to Steam isn't available for this game yet. Cancel leaves both as they are.")
            }
        },
        confirmButton = {
            TextButton(onClick = { actions.completeSaveChoice(Side.CLOUD) }, modifier = Modifier.focusRing(pill)) { Text("Use Steam Cloud's") }
            if (c.canUpload) TextButton(onClick = { actions.completeSaveChoice(Side.DEVICE) }, modifier = Modifier.focusRing(pill)) { Text("Keep this device's") }
        },
        dismissButton = { TextButton(onClick = { actions.completeSaveChoice(null) }, modifier = Modifier.focusRing(pill)) { Text("Cancel") } },
    )
}
