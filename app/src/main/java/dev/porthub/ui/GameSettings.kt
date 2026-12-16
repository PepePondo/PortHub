package dev.porthub.ui

import android.text.format.Formatter
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.JobState
import dev.porthub.PortHubApp
import dev.porthub.ports.GameSettings
import dev.porthub.ports.OptionSpec
import dev.porthub.ports.OptionTab
import dev.porthub.ports.PortStatus
import dev.porthub.ports.Recipe
import dev.porthub.store.LibraryGame
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.withContext

/** The tabs of a game's settings, after the plan's UI references (V7 pages 32 and 34). A tab with nothing to offer isn't shown. */
internal enum class SettingsTab(val label: String) { GRAPHICS("Graphics"), CONTROLS("Controls"), MODS("Mods"), SAVES("Saves"), ADVANCED("Advanced") }

@Composable
internal fun SettingsCog(open: Boolean, onClick: () -> Unit) = IconButton(onClick, Modifier.focusRing(CircleShape)) {
    Icon(Icons.Filled.Settings, if (open) "Close game settings" else "Game settings", tint = MaterialTheme.colorScheme.primary)
}

/**
 * A game's settings, in place of its page below the title bar. [recipes]: its installed ports, or the one Set up would
 * install. [entry] goes to the selected tab, for the first D-pad press; [steps] moves -1 or 1 tab (L1 and R1).
 */
@Composable
internal fun GameSettingsPage(
    game: LibraryGame, recipes: List<Recipe>, installed: List<Recipe>, entry: FocusRequester, steps: Flow<Int>, onSetUp: (Recipe) -> Unit, onDone: () -> Unit,
) {
    val s = PortHubApp.services
    val actions = s.actions
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    var recipeId by rememberSaveable(game.key) { mutableStateOf(recipes.first().id) }
    val r = recipes.firstOrNull { it.id == recipeId } ?: recipes.first()
    val here = r in installed
    var changed by remember { mutableIntStateOf(0) }
    val values = remember(r, changed) { s.gameSettings.values(r) }
    // Sent on every visit too: an app that was uninstalled in between has forgotten them.
    // Null until the app has answered; then the settings it follows, or null inside when it's too old to say.
    val follows by produceState<Result<Set<String>?>?>(null, r.id, changed, here) { if (here) value = Result.success(actions.sendSettings(r)) }
    val old = follows?.let { it.getOrNull() == null } ?: false
    // An option the game's app wouldn't follow isn't shown. One that isn't known yet is.
    val options = r.settings?.usable(r).orEmpty().filter { o -> follows?.getOrNull()?.containsAll(o.runner) ?: true }
    val ownDriver = r.drivers && s.drivers.supported()
    var driversChanged by remember { mutableIntStateOf(0) }
    // Null until the app has answered. Sent on every visit, like the settings.
    val status by produceState<Result<PortStatus?>?>(null, r.id, driversChanged, here) {
        if (here) value = Result.success((if (ownDriver) actions.sendDriver(r) else null) ?: actions.portStatus(r))
    }
    val mods by produceState(emptyList<String>(), r.id, here) { value = withContext(Dispatchers.IO) { if (here) actions.installedMods(game, r) else emptyList() } }
    val tabs = SettingsTab.entries.filter {
        when (it) {
            SettingsTab.GRAPHICS -> ownDriver || options.any { o -> o.tab == OptionTab.GRAPHICS }
            SettingsTab.CONTROLS -> r.touch || r.needsController || options.any { o -> o.tab == OptionTab.CONTROLS }
            SettingsTab.MODS -> mods.isNotEmpty()
            SettingsTab.SAVES -> here && game.steamAppId != null && (r.saves != null || r.hadesAudio != null)
            SettingsTab.ADVANCED -> true
        }
    }
    var wanted by rememberSaveable(game.key) { mutableStateOf<SettingsTab?>(null) }
    val tab = wanted?.takeIf { it in tabs } ?: tabs.first()
    val step by rememberUpdatedState { by: Int -> tabs.getOrNull(tabs.indexOf(tab) + by)?.let { wanted = it } }
    LaunchedEffect(steps) { steps.collect { step(it) } }
    var saves by remember { mutableStateOf<SavesPage?>(null) }
    saves?.let { CloudSavesPanel(game, listOf(r), start = it) { saves = null } }

    SettingsFrame(r.name, recipes.map { it.name }, { recipeId = recipes[it].id }, tabs, tab, { wanted = it }, entry, onDone,
        onReset = { s.gameSettings.reset(r); changed += 1; if (ownDriver) { s.drivers.setForGame(r, null); driversChanged += 1 } }
            .takeIf { tab == SettingsTab.GRAPHICS || tab == SettingsTab.CONTROLS && options.any { o -> o.tab == OptionTab.CONTROLS } },
    ) {
        when (tab) {
            SettingsTab.GRAPHICS, SettingsTab.CONTROLS -> {
                if (tab == SettingsTab.GRAPHICS && ownDriver) DriverSetting(
                    r, here, status, driversChanged, onSetUp = { onSetUp(r); onDone() }, onChanged = { driversChanged += 1 },
                )
                if (tab == SettingsTab.CONTROLS && (r.touch || r.needsController)) TouchSetting(r, here, status, onSetUp = { onSetUp(r); onDone() })
                OptionsTab(
                    options.filter { (it.tab == OptionTab.GRAPHICS) == (tab == SettingsTab.GRAPHICS) }, values,
                    waiting = remember(r, changed) { s.gameSettings.waiting(r, GameSettings.LAUNCH) },
                    homeApp = remember(r, changed) { actions.hasHomeApp(r) && s.gameSettings.waiting(r, GameSettings.HOME) },
                    onHomeApp = { actions.addToHomeScreen(game, r); onDone() },
                    old = old && tab == SettingsTab.GRAPHICS, onSetUp = { onSetUp(r); onDone() },
                ) { o, v -> s.gameSettings.set(r, o, v); changed += 1 }
            }
            SettingsTab.MODS -> ModsTab(mods) { actions.launchPort(r, game) }
            SettingsTab.SAVES -> SavesTab(
                hades = r.hadesAudio != null,
                onSync = { saves = SavesPage.MAIN }, onBackups = { saves = SavesPage.BACKUPS }, onLocal = { saves = SavesPage.LOCAL },
            )
            SettingsTab.ADVANCED -> {
                val cleared = jobs[actions.cacheKey(r)]
                val cache by produceState(0L, r.id, cleared?.running) { value = withContext(Dispatchers.IO) { actions.buildCacheBytes(r) } }
                val safeStart = rememberSafeStart(r, game)
                AdvancedTab(
                    builds = r.unity != null || r.macos != null || r.embed != null, installed = here, cache = cache,
                    jobs = listOfNotNull(jobs[actions.setupKey(r)], jobs[actions.reportKey(r)], cleared),
                    onSetUp = { onSetUp(r) }.takeIf { r.unavailable == null && !game.isUnowned },
                    onClear = { actions.clearBuildCache(r) }, onReport = { actions.exportReport(game, r) },
                    onSafe = safeStart.takeIf { here && actions.canStartSafe(r, status?.getOrNull()) },
                )
            }
        }
    }
}

/** Title, tab strip and bottom buttons around a tab's [content]. */
@Composable
internal fun SettingsFrame(
    port: String, ports: List<String>, onPort: (Int) -> Unit, tabs: List<SettingsTab>, tab: SettingsTab, onTab: (SettingsTab) -> Unit,
    entry: FocusRequester, onDone: () -> Unit, onReset: (() -> Unit)?, content: @Composable () -> Unit,
) = BoxWithConstraints(Modifier.fillMaxSize(), Alignment.TopCenter) {
    val low = maxHeight < 480.dp
    // All of them in view on a phone held upright; on a smaller screen the strip scrolls.
    val tabWidth = ((minOf(maxWidth, 840.dp) - 40.dp) / tabs.size).coerceIn(72.dp, 104.dp)
    CompositionLocalProvider(LocalContentColor provides Color.White) { Column(
        Modifier.widthIn(max = 840.dp).fillMaxSize().padding(horizontal = 20.dp).padding(bottom = 10.dp),
    ) {
        val under: @Composable () -> Unit = {
            if (ports.size > 1) Picker("$port / Profile", ports, ports.indexOf(port), onPort) { open ->
                Row(Modifier.focusRing(PanelItemShape).clip(PanelItemShape).clickable(onClick = open).padding(vertical = 6.dp, horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text("$port / Profile", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                    Icon(Icons.Filled.KeyboardArrowDown, "Choose the port", tint = MaterialTheme.colorScheme.primary)
                }
            } else Text("$port / Profile", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        }
        val title: @Composable () -> Unit = { Text("Game settings", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold) }
        if (low) Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) { title(); under() }
        else { title(); under(); Spacer(Modifier.height(8.dp)) }
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).selectableGroup()) {
            for (t in tabs) TabLabel(t.label, t == tab, tabWidth, if (t == tab) Modifier.focusRequester(entry) else Modifier) { onTab(t) }
        }
        HorizontalDivider(color = PanelColors.item)
        Column(
            Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()).padding(vertical = 14.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) { content() }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            if (onReset != null) PanelButton("Reset profile", onReset, Modifier.weight(1f))
            PanelButton("Done", onDone, Modifier.weight(1f))
        }
    } }
}

@Composable
private fun TabLabel(label: String, selected: Boolean, width: Dp, modifier: Modifier, onClick: () -> Unit) {
    val view = remember { BringIntoViewRequester() }
    LaunchedEffect(selected) { if (selected) view.bringIntoView() }
    val ink = MaterialTheme.colorScheme.primary
    Box(
        modifier.bringIntoViewRequester(view).focusRing(RoundedCornerShape(8.dp)).selectable(selected, role = Role.Tab, onClick = onClick).heightIn(min = 48.dp).width(width),
        Alignment.Center,
    ) {
        Text(label, maxLines = 1, style = MaterialTheme.typography.titleSmall.copy(letterSpacing = 0.sp), fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal, color = if (selected) ink else PanelColors.subtle)
        if (selected) Box(Modifier.align(Alignment.BottomCenter).fillMaxWidth().height(3.dp).background(ink, CircleShape))
    }
}

/** Puts settings side by side when there's room, one below the other when there isn't. */
@Composable
internal fun Rows(items: List<@Composable () -> Unit>) = BoxWithConstraints(Modifier.fillMaxWidth()) {
    val columns = if (maxWidth >= 560.dp) 2 else 1
    Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
        for (line in items.chunked(columns)) Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
            for (item in line) Box(Modifier.weight(1f)) { item() }
            repeat(columns - line.size) { Spacer(Modifier.weight(1f)) }
        }
    }
}

/** A setting: its name above a full-width row with its value. Without [onClick] it's only told, and has no arrow. */
@Composable
internal fun SettingRow(label: String, value: String, enabled: Boolean = true, onClick: (() -> Unit)?) = Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
    Text(label, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
    Row(
        Modifier.fillMaxWidth().then(
            if (onClick == null) Modifier.clip(PanelItemShape).background(PanelColors.item.copy(alpha = 0.45f))
            else Modifier.focusRing(PanelItemShape).clip(PanelItemShape).background(PanelColors.item).clickable(enabled, onClickLabel = label, onClick = onClick)
        ).heightIn(min = 48.dp).padding(horizontal = 16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(value, Modifier.weight(1f), color = if (enabled) Color.White else Color.White.copy(alpha = 0.4f), fontWeight = FontWeight.Medium)
        if (onClick != null) Icon(Icons.Filled.KeyboardArrowDown, null, tint = MaterialTheme.colorScheme.primary)
    }
}

/** [button] with a menu of [choices] under it. */
@Composable
internal fun Picker(label: String, choices: List<String>, selected: Int, onPick: (Int) -> Unit, button: @Composable (open: () -> Unit) -> Unit) = Box {
    var open by remember(label) { mutableStateOf(false) }
    button { open = true }
    DropdownMenu(open, { open = false }, containerColor = PanelColors.panel) {
        choices.forEachIndexed { i, c ->
            DropdownMenuItem(
                { Text(c, color = if (i == selected) MaterialTheme.colorScheme.primary else Color.White, fontWeight = if (i == selected) FontWeight.Bold else null) },
                { open = false; onPick(i) }, Modifier.widthIn(min = 220.dp).focusRing(RoundedCornerShape(6.dp)),
            )
        }
    }
}

@Composable
internal fun OptionsTab(
    options: List<OptionSpec>, values: Map<String, String>, waiting: Boolean, homeApp: Boolean, onHomeApp: () -> Unit,
    old: Boolean = false, onSetUp: () -> Unit = {}, onSet: (OptionSpec, String) -> Unit,
) {
    if (old) {
        Text("This game was set up before PortHub could change these. Set it up again to use them; your saves stay.", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        PanelButton("Set up again", onSetUp, primary = true)
        return
    }
    Rows(options.map { o ->
        {
            val now = o.choice(values[o.id])
            Picker(o.name, o.choices.map { it.label }, o.choices.indexOf(now), { onSet(o, o.choices[it].value) }) { open -> SettingRow(o.name, now.label, onClick = open) }
        }
    })
    if (waiting) Text("Applies on next launch", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.primary)
    if (homeApp) {
        Text("The home-screen app still starts the game with the old settings.", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        PanelButton("Update the home-screen app", onHomeApp)
    }
}

@Composable
internal fun ModsTab(mods: List<String>, onOpen: () -> Unit) {
    Text("Installed mods", fontWeight = FontWeight.Bold)
    Rows(mods.map { m ->
        {
            Column(Modifier.fillMaxWidth().background(PanelColors.item, PanelItemShape).padding(horizontal = 14.dp, vertical = 10.dp)) {
                Text(m, fontWeight = FontWeight.Bold)
                Text("In the game's Mods folder", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.primary)
            }
        }
    })
    PanelButton("Open the game's own mod manager", onOpen, primary = true)
    Text("Starts the game: mods are switched on and off in its Mods menu. Mods run code by their makers, so only add ones you trust.",
        style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
}

@Composable
internal fun SavesTab(hades: Boolean, onSync: () -> Unit, onBackups: () -> Unit, onLocal: () -> Unit) {
    if (hades) Rows(listOf({ SettingRow("Sync mode", "Manual only", onClick = null) }, { SettingRow("Steam Cloud", "Open saves", onClick = onSync) }))
    else Rows(listOf(
        { SettingRow("Sync mode", "Manual only", onClick = null) },
        { SettingRow("Conflict handling", "Always ask", onClick = null) },
        { SettingRow("Backup history", "Open backups", onClick = onBackups) },
        { SettingRow("Local save", "Import / export", onClick = onLocal) },
    ))
    Text("PortHub never syncs by itself. Use SYNC at the top.", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
}

@Composable
internal fun AdvancedTab(
    builds: Boolean, installed: Boolean, cache: Long, jobs: List<JobState>, onSetUp: (() -> Unit)?, onClear: () -> Unit, onReport: () -> Unit, onSafe: (() -> Unit)? = null,
) {
    val busy = jobs.any { it.running }
    var asking by remember { mutableStateOf(false) }
    if (asking) PanelDialog({ asking = false }) {
        Text(if (builds) "Rebuild the game?" else "Set up again?", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
        Text("PortHub checks the game's files, downloads what's missing and installs the app again. Saves stay. It can take a while.")
        PanelButton(if (builds) "Rebuild" else "Set up again", { asking = false; onSetUp?.invoke() }, primary = true)
        PanelButton("Cancel", { asking = false })
    }
    Rows(buildList {
        if (installed && onSetUp != null) add { SettingRow(if (builds) "Rebuild game" else "Reinstall", "Set up again", !busy) { asking = true } }
        if (cache > 0) add { SettingRow("Clear build cache", "Free ${Formatter.formatShortFileSize(LocalContext.current, cache)}, keep saves", !busy, onClear) }
        if (onSafe != null) add { SettingRow("Safe mode", "Launch once with default settings", !busy, onSafe) }
        add { SettingRow("Diagnostics", "Export report", !busy, onReport) }
    })
    for (j in jobs) {
        if (j.running) if (j.progress != null) LinearProgressIndicator({ j.progress }, Modifier.fillMaxWidth()) else LinearProgressIndicator(Modifier.fillMaxWidth())
        (j.error ?: j.message).takeIf { it.isNotBlank() }?.let {
            Text(it, style = MaterialTheme.typography.bodyMedium, color = if (j.error != null) MaterialTheme.colorScheme.error else PanelColors.subtle)
        }
    }
}
