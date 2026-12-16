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
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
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
import kotlinx.coroutines.launch

/**
 * Game page: what's wrong with [recipe]'s setup, if anything, and for a game PortHub built, whether it has run here.
 * Play stays available, since an older install may still work when setting it up again stopped half-way.
 */
@Composable
internal fun SetupNotice(game: LibraryGame, recipe: Recipe, installed: Boolean, tick: Int, setup: JobState?, onContinue: () -> Unit) {
    var dismissed by remember { mutableStateOf(false) }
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
        status?.failedAt?.takeIf { !dismissed && !s.gameSettings.failureDismissed(recipe, it) }?.let { at ->
            FailedStart(recipe, game, status?.driver.takeIf { status?.driverFailed == true }, s.actions.canStartSafe(recipe, status)) {
                s.gameSettings.dismissFailure(recipe, at)
                dismissed = true
            }
        }
        if (says != null) Text(says, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/** The game crashed while starting (V7 page 14). Shown once for each such start. [driver]: the graphics driver it crashed with. */
@Composable
internal fun FailedStart(recipe: Recipe, game: LibraryGame, driver: String?, safe: Boolean, onDismiss: () -> Unit) {
    val s = PortHubApp.services
    Card(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("The last start failed", fontWeight = FontWeight.SemiBold)
            Text(
                (if (driver != null) "The game crashed while starting with ${s.drivers.find(driver)?.name ?: "another graphics driver"}. It uses Android's own driver from now on."
                else "The game crashed before it got going.") +
                    if (safe) " Safe mode starts it once with the default settings. Your game files and saves stay as they are." else "",
                style = MaterialTheme.typography.bodySmall,
            )
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (safe) SafeStartButton(recipe, game, onDismiss)
                TextButton(onClick = onDismiss, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("OK") }
            }
        }
    }
}

@Composable
private fun SafeStartButton(recipe: Recipe, game: LibraryGame, onStarted: () -> Unit) {
    val start = rememberSafeStart(recipe, game, onStarted)
    OutlinedButton(onClick = start, modifier = Modifier.focusRing(RoundedCornerShape(24.dp))) { Text("Launch in safe mode") }
}

/** Starts the game in safe mode, or says why it can't. */
@Composable
internal fun rememberSafeStart(recipe: Recipe, game: LibraryGame, onStarted: () -> Unit = {}): () -> Unit {
    val scope = rememberCoroutineScope()
    val ctx = LocalContext.current
    return {
        scope.launch {
            try {
                PortHubApp.services.actions.startSafe(recipe, game)
                onStarted()
            } catch (e: IllegalStateException) {
                android.widget.Toast.makeText(ctx, e.message, android.widget.Toast.LENGTH_LONG).show()
            }
        }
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
