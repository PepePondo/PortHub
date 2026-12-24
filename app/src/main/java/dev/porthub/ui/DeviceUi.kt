package dev.porthub.ui

import androidx.compose.material.icons.outlined.ErrorOutline
import androidx.compose.material.icons.outlined.VerifiedUser
import androidx.compose.material.icons.Icons
import android.provider.Settings
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.Icon
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.StartScreen
import dev.porthub.device.CompatibilityResolver
import dev.porthub.device.DeviceProfile
import dev.porthub.device.Fit
import dev.porthub.ports.Recipe
import kotlinx.coroutines.launch

/** What's known about the device, as label and value. */
@Composable
private fun DeviceRows(p: DeviceProfile) {
    val unknown = if (p.probed) "Not known" else "Checking…"
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        listOf(
            "Device" to listOf(p.manufacturer, p.model).filter { it != "unknown" }.joinToString(" "),
            "Android" to CompatibilityResolver.androidName(p.sdk),
            "Processor" to listOfNotNull(CompatibilityResolver.cpuName(p.abis.firstOrNull().orEmpty()), p.soc).joinToString(", "),
            "Graphics" to (p.gpu ?: unknown),
            "Vulkan" to (if (p.vulkan == DeviceProfile.NONE) "Not available" else p.vulkan ?: unknown),
            "OpenGL ES" to (p.gles ?: unknown),
            "Memory" to (p.ramMb?.let { "%.1f GB".format(it / 1024f) } ?: unknown),
            "Screen" to (p.screen ?: unknown),
        ).forEach { (label, value) ->
            Row {
                Text(label, Modifier.widthIn(min = 110.dp), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
                Text(value, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
            }
        }
    }
}

/** Settings, Your device: what PortHub found, to look at or to copy into a report. */
@Composable
internal fun DevicePage() {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    val scope = rememberCoroutineScope()
    val clipboard = LocalClipboardManager.current
    var scanning by remember { mutableStateOf(false) }
    var copied by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth().background(PanelColors.panel, Corner).padding(16.dp)) { DeviceRows(profile) }
    FlatRow("Copy the hardware report", if (copied) "Copied" else "For a bug report. It stays on this device until you paste it") { clipboard.setText(AnnotatedString(device.report())); copied = true }
    FlatRow(if (scanning) "Checking" else "Check the hardware again", enabled = !scanning) {
        scanning = true
        scope.launch { try { device.rescan() } finally { scanning = false } }
    }
}

/** Settings, Device compatibility. */
@Composable
internal fun CompatibilityPage() {
    val device = PortHubApp.services.device
    WarningsSwitch()
    FlatRow("Run the first setup again", "Your games and accounts stay") { device.setupPage = 0; device.guideRequested.value = true }
}

/** "Snapdragon / Adreno 650 / Android 13" for the card at the top of Settings. */
@Composable
internal fun deviceLine(): String {
    val profile by PortHubApp.services.device.profile.collectAsStateWithLifecycle()
    return listOfNotNull(
        profile.model.takeIf { it != "unknown" }, "Android " + CompatibilityResolver.androidName(profile.sdk), CompatibilityResolver.cpuName(profile.abis.firstOrNull().orEmpty()),
    ).joinToString(" · ")
}

/** "Android's own", or the driver chosen for every game that can use one. */
@Composable
internal fun driverLine(again: Any?): String {
    val registry = PortHubApp.services.drivers
    val drivers by registry.installed.collectAsStateWithLifecycle()
    return remember(drivers, again) { registry.find(registry.global)?.name ?: "Android's own driver" }
}

@Composable
private fun WarningsSwitch() {
    val device = PortHubApp.services.device
    var on by remember { mutableStateOf(device.warnings) }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f)) {
            Text("Warn me about games that may not work here", style = MaterialTheme.typography.bodyMedium)
            Text(
                "Asked once, before anything is downloaded. Games that can't work are always stopped.",
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        Switch(on, { on = it; device.warnings = it }, Modifier.focusRing())
    }
}

/** The Overview's first row: the verdict, opening what's known about the device behind it. */
@Composable
internal fun CompatibilityRow(recipe: Recipe, onTell: (() -> Unit)? = null) {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    val fit = remember(recipe, profile) { device.check(recipe) }
    var open by remember { mutableStateOf(false) }
    IconRow(
        if (fit.fit == Fit.LIMITED || fit.fit == Fit.BLOCKED) Icons.Outlined.ErrorOutline else Icons.Outlined.VerifiedUser, fit.fit.label,
        // Meeting the requirements isn't the same as somebody having played it.
        when (fit.fit) {
            Fit.TESTED -> "PortHub set it up and played it"
            Fit.MEETS -> "Not played on this model yet"
            Fit.LIMITED, Fit.BLOCKED -> "See why"
            Fit.UNKNOWN -> "Its port doesn't say what it needs"
        },
        tint = fit.fit.color(),
    ) { open = true }
    if (open) PanelDialog({ open = false }) {
        Text("Compatibility", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
        Text(fit.fit.label)
        (fit.blocks + fit.advice).forEach { Text(it, color = if (fit.fit == Fit.BLOCKED) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.tertiary) }
        dev.porthub.device.RuntimeResolver.engine(recipe)?.let { Text("Runs on $it", color = PanelColors.subtle) }
        PlayerWords(recipe, onTell?.let { tell -> { open = false; tell() } })
        DeviceRows(profile)
        PanelButton("Close", { open = false })
    }
}

@Composable
internal fun Fit.color() = when (this) {
    Fit.TESTED, Fit.MEETS -> PanelColors.good
    Fit.LIMITED -> MaterialTheme.colorScheme.tertiary
    Fit.BLOCKED -> MaterialTheme.colorScheme.error
    Fit.UNKNOWN -> PanelColors.subtle
}

/** The first-run guide's answer in plain words, with the hardware behind it folded away. */
@Composable
private fun Assessment(profile: DeviceProfile) {
    val s = PortHubApp.services
    val verdict = remember(profile) {
        s.recipes.all.filter { it.unavailable == null && it.backup == null && it.steamAppIds.isNotEmpty() }.groupBy { it.steamAppIds.first() }.values
            // The games Discover lists. One with several ports counts once, with the port that fits best.
            .map { ports -> ports.map { s.device.check(it).fit }.minBy { BEST.indexOf(it) } }.let(dev.porthub.device.DeviceVerdict::of)
    }
    var details by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxWidth().background(PanelColors.panel, Corner).padding(16.dp), Arrangement.spacedBy(12.dp)) {
        Icon(if (verdict.good) Icons.Outlined.VerifiedUser else Icons.Outlined.ErrorOutline, null, tint = if (verdict.good) PanelColors.good else MaterialTheme.colorScheme.tertiary)
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(if (profile.probed) verdict.title else "Checking your device", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            Text(verdict.text, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        }
    }
    LinkText(if (details) "Hide technical details" else "Show technical details", arrow = false) { details = !details }
    if (details) DeviceRows(profile)
}

private val BEST = listOf(Fit.TESTED, Fit.MEETS, Fit.UNKNOWN, Fit.LIMITED, Fit.BLOCKED)

/** Home, once, for players who used PortHub before it had the first-run guide. */
@Composable
internal fun DeviceBanner() {
    val device = PortHubApp.services.device
    var show by remember { mutableStateOf(!device.setupDone) }
    if (!show) return
    val profile by device.profile.collectAsStateWithLifecycle()
    Card(Modifier.fillMaxWidth().padding(vertical = 8.dp)) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("PortHub now checks what your device can run", fontWeight = FontWeight.SemiBold)
                Text(
                    "${profile.model}${profile.gpu?.let { ", $it" } ?: ""}. Each game page says if it fits. Details are in Settings.",
                    style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            TextButton(onClick = { device.setupDone = true; show = false }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("OK") }
        }
    }
}

/** The first-run guide: four pages, each skippable. Closing PortHub part-way carries on from the same page next time. */
@Composable
internal fun DeviceSetupScreen(onDone: (StartScreen.After) -> Unit) {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    var page by remember { mutableIntStateOf(device.setupPage.coerceIn(0, LAST_PAGE)) }
    val next = remember { FocusRequester() }
    val again = remember { device.setupDone }
    fun go(to: Int) { page = to; device.setupPage = to }
    fun finish(how: StartScreen.After = StartScreen.After.SKIP) { device.setupDone = true; device.setupPage = 0; onDone(how) }
    BackHandler(enabled = page > 0) { go(page - 1) }
    LaunchedEffect(page) { runCatching { next.requestFocus() } }

    Surface(color = MaterialTheme.colorScheme.background) {
        Box(Modifier.fillMaxSize().safeDrawingPadding(), contentAlignment = Alignment.Center) {
            Column(
                Modifier.widthIn(max = 620.dp).verticalScroll(rememberScrollState()).padding(24.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp),
            ) {
                ThinBar((page + 1f) / (LAST_PAGE + 1))
                Text("Step ${page + 1} of ${LAST_PAGE + 1}", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
                Text(
                    listOf("Welcome to PortHub", "Your device", "Recommended settings", if (again) "All done" else "Where to start?")[page],
                    style = MaterialTheme.typography.headlineMedium,
                )
                when (page) {
                    0 -> Text(
                        "PortHub sets up Android ports of games you own. First it checks what this device can run, so it can tell " +
                            "you before you download a game that won't work. The results stay on this device.",
                    )
                    1 -> {
                        Assessment(profile)
                        Text(
                            "You can see this again in Settings. PortHub checks again after a system update.",
                            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                    2 -> {
                        Text("Graphics driver: Android's own. It's the safe choice, and the one ports are tested with.")
                        WarningsSwitch()
                        InfoPanel("Nothing to allow yet", "Android asks before PortHub may install a port or reach a game's folder. PortHub only asks for that when a game you set up needs it.")
                    }
                    else -> Text(if (again) "Nothing about your games or accounts has changed." else "Add games from a store, or from PC and console files you already have. Or look at the ports first: no account is needed.")
                }
                if (page == LAST_PAGE && !again) {
                    StartButtons(Modifier.fillMaxWidth(), { finish(StartScreen.After.ADD) }, { finish(StartScreen.After.BROWSE) }, first = Modifier.focusRequester(next))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        TextButton(onClick = { go(page - 1) }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Back") }
                        TextButton(onClick = { finish() }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Skip for now") }
                    }
                } else Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                    Button(
                        onClick = { if (page < LAST_PAGE) go(page + 1) else finish() },
                        modifier = Modifier.focusRequester(next).focusRing(RoundedCornerShape(24.dp)),
                    ) { Text(listOf("Get started", "Continue", "Continue", "Done")[page]) }
                    if (page > 0) TextButton(onClick = { go(page - 1) }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Back") }
                    if (page < LAST_PAGE) TextButton(onClick = { finish() }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Skip") }
                }
            }
        }
    }
}

private const val LAST_PAGE = 3
