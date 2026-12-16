package dev.porthub.ui

import androidx.compose.material.icons.outlined.VerifiedUser
import androidx.compose.material.icons.Icons
import android.content.Intent
import android.net.Uri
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
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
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
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.device.CompatibilityResolver
import dev.porthub.device.DeviceProfile
import dev.porthub.device.Fit
import dev.porthub.ports.FileAccess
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

/** Game page: whether this device meets what the installer needs. */
@Composable
internal fun DeviceFit(recipe: Recipe) {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    val fit = remember(recipe, profile) { device.check(recipe) }
    Text(
        when (fit.fit) {
            Fit.LIMITED -> "${fit.fit.label}: ${fit.advice.joinToString(" ")}"
            Fit.BLOCKED -> fit.blocks.joinToString(" ")
            else -> fit.fit.label
        },
        style = MaterialTheme.typography.bodySmall,
        color = when (fit.fit) {
            Fit.BLOCKED -> MaterialTheme.colorScheme.error
            Fit.LIMITED -> MaterialTheme.colorScheme.tertiary
            else -> MaterialTheme.colorScheme.onSurfaceVariant
        },
    )
}

/** The Overview's first row: the verdict, opening what's known about the device behind it. */
@Composable
internal fun CompatibilityRow(recipe: Recipe) {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    val fit = remember(recipe, profile) { device.check(recipe) }
    var open by remember { mutableStateOf(false) }
    IconRow(
        Icons.Outlined.VerifiedUser, "Compatibility", fit.fit.label,
        tint = when (fit.fit) {
            Fit.TESTED, Fit.MEETS -> PanelColors.good
            Fit.LIMITED -> MaterialTheme.colorScheme.tertiary
            Fit.BLOCKED -> MaterialTheme.colorScheme.error
            Fit.UNKNOWN -> PanelColors.subtle
        },
    ) { open = true }
    if (open) PanelDialog({ open = false }) {
        Text("Compatibility", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
        DeviceFit(recipe)
        DeviceRows(profile)
        PanelButton("Close", { open = false })
    }
}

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
internal fun DeviceSetupScreen(onDone: () -> Unit) {
    val s = PortHubApp.services
    val device = s.device
    val ctx = LocalContext.current
    val profile by device.profile.collectAsStateWithLifecycle()
    var page by remember { mutableIntStateOf(device.setupPage.coerceIn(0, LAST_PAGE)) }
    val next = remember { FocusRequester() }
    // Permissions are granted on Android's own screens: look again when the player comes back.
    var tick by remember { mutableIntStateOf(0) }
    LifecycleResumeEffect(Unit) { tick++; onPauseOrDispose {} }

    val again = remember { device.setupDone }
    fun go(to: Int) { page = to; device.setupPage = to }
    fun finish() { device.setupDone = true; device.setupPage = 0; onDone() }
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
                    listOf("Welcome to PortHub", "Your device", "Recommended settings", "Ready to play")[page],
                    style = MaterialTheme.typography.headlineMedium,
                )
                when (page) {
                    0 -> Text(
                        "PortHub sets up Android ports of games you own. First it checks what this device can run, so it can tell " +
                            "you before you download a game that won't work. The results stay on this device.",
                    )
                    1 -> {
                        DeviceRows(profile)
                        Text(
                            "You can see this again in Settings. PortHub checks again after a system update.",
                            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                    2 -> {
                        Text("Graphics driver: Android's own. It's the safe choice, and the one ports are tested with.")
                        WarningsSwitch()
                        val storage = remember(tick) { FileAccess.granted(ctx) }
                        val installs = remember(tick) { s.installer.canInstall() }
                        Permission("Copy game files where ports read them", storage) {
                            ctx.startActivity(FileAccess.settingsIntent(ctx))
                        }
                        Permission("Install ports", installs) {
                            ctx.startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${ctx.packageName}")))
                        }
                    }
                    else -> Text(if (again) "Nothing about your games or accounts has changed." else "Next, sign in to a store or add your own console backups, and PortHub lists the games that have a port.")
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                    Button(
                        onClick = { if (page < LAST_PAGE) go(page + 1) else finish() },
                        modifier = Modifier.focusRequester(next).focusRing(RoundedCornerShape(24.dp)),
                    ) { Text(listOf("Get started", "Continue", "Continue", if (again) "Done" else "Add my games")[page]) }
                    if (page > 0) TextButton(onClick = { go(page - 1) }, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Back") }
                    if (page < LAST_PAGE) TextButton(onClick = ::finish, modifier = Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Skip") }
                }
            }
        }
    }
}

private const val LAST_PAGE = 3

@Composable
private fun Permission(what: String, granted: Boolean, ask: () -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f)) {
            Text(what, style = MaterialTheme.typography.bodyMedium)
            Text(
                if (granted) "Allowed" else "Not allowed yet. PortHub asks again when a game needs it.",
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        if (!granted) OutlinedButton(onClick = ask, modifier = Modifier.focusRing(RoundedCornerShape(24.dp))) { Text("Allow") }
    }
}
