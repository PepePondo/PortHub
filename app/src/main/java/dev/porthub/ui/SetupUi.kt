package dev.porthub.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.JobState
import dev.porthub.PortHubApp
import dev.porthub.ports.PortStatus
import dev.porthub.ports.Recipe
import dev.porthub.setup.Readiness
import dev.porthub.setup.SetupStatus
import dev.porthub.setup.SetupStep
import dev.porthub.store.LibraryGame

/**
 * Game page: what's wrong with [recipe]'s setup, if anything, and for a game PortHub built, whether it has run here.
 * Play stays available, since an older install may still work when setting it up again stopped half-way.
 */
@Composable
internal fun SetupNotice(game: LibraryGame, recipe: Recipe, installed: Boolean, tick: Int, setup: JobState?, onContinue: () -> Unit) {
    if (setup?.running == true) return
    val s = PortHubApp.services
    val records by s.journal.records.collectAsStateWithLifecycle()
    val record = records[recipe.id]
    val ready = remember(record, tick, installed, setup) { s.actions.readiness(game, recipe) }
    val status by produceState<PortStatus?>(null, recipe.id, installed, tick) { value = if (installed) s.actions.portStatus(recipe) else null }
    val text = when (ready) {
        Readiness.UNFINISHED -> {
            val doing = record?.takeIf { it.status != SetupStatus.DONE && it.step != SetupStep.PREFLIGHT }?.step?.doing ?: "putting the game files in place"
            val why = record?.error?.let { ": ${it.trimEnd('.')}." } ?: "."
            // The page already shows the error of a setup that stopped since PortHub was opened.
            if (!installed && setup != null) null
            else "Setup stopped while $doing$why" + if (installed) " The game may not work until it's finished." else " Files that are right are kept."
        }
        Readiness.REPLACED -> "The installed app isn't the one PortHub set up: it's signed by someone else."
        else -> null
    }
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        if (text != null) Text(text, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.tertiary)
        if (text != null && installed && ready == Readiness.UNFINISHED) OutlinedButton(
            onClick = onContinue, modifier = Modifier.fillMaxWidth().focusRing(RoundedCornerShape(26.dp), scale = 1.02f),
        ) { Text("Continue setup") }
        val says = when {
            status?.running == true -> "The game is open now."
            status?.storage == false -> "Allow storage access when the game asks: its files are in Internal storage."
            status?.ran == true && ready == Readiness.READY -> "Ready. It has run on this device."
            else -> null
        }
        if (says != null) Text(says, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/** Home: a setup that was running when PortHub went away. Setups the player cancelled, or that hadn't begun, aren't brought up. */
@Composable
internal fun InterruptedSetupBanner(games: List<Shown>, open: (String) -> Unit) {
    val s = PortHubApp.services
    val records by s.journal.records.collectAsStateWithLifecycle()
    var hidden by rememberSaveable { mutableStateOf(false) }
    val record = records.values.filter { it.status == SetupStatus.INTERRUPTED && it.step != SetupStep.PREFLIGHT && games.any { g -> g.game.key == it.game } }.maxByOrNull { it.updatedAt }
    if (hidden || record == null) return
    Card(Modifier.fillMaxWidth().padding(vertical = 8.dp)) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("${record.name} isn't set up yet", fontWeight = FontWeight.SemiBold)
                Text(
                    "PortHub closed while ${record.step.doing}. It can carry on from there.",
                    style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            TextButton(onClick = { hidden = true }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Later") }
            TextButton(onClick = { open(record.game) }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Open") }
        }
    }
}
