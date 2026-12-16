package dev.porthub.ui

import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.ExpandLess
import androidx.compose.material.icons.filled.ExpandMore
import androidx.compose.material.icons.outlined.Download
import androidx.compose.material.icons.outlined.ErrorOutline
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material.icons.outlined.Monitor
import androidx.compose.material.icons.outlined.Person
import androidx.compose.material.icons.outlined.Shield
import androidx.compose.material.icons.outlined.VerifiedUser
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.LocalTextStyle
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Text
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.LineBreak
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.StepOverlay
import dev.porthub.device.Fit
import dev.porthub.ports.Recipe
import dev.porthub.ports.SetupLevel
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store

/**
 * The Installers tab, one card per question: which installer, does it fit, what must be allowed, what setting up does,
 * who made it. Held sideways they sit in two columns.
 */
@Composable
internal fun InstallersLayout(
    choose: @Composable () -> Unit, compatibility: @Composable () -> Unit, permissions: @Composable () -> Unit,
    steps: @Composable () -> Unit, author: @Composable () -> Unit, details: @Composable () -> Unit,
) = BoxWithConstraints(Modifier.fillMaxWidth()) {
    val gap = Arrangement.spacedBy(Dim.gap)
    if (maxWidth >= 600.dp) Row(horizontalArrangement = gap) {
        Column(Modifier.weight(0.56f), gap) { choose(); steps() }
        Column(Modifier.weight(0.44f), gap) { compatibility(); permissions(); author(); details() }
    } else Column(verticalArrangement = gap) { choose(); compatibility(); permissions(); steps(); author(); details() }
}

@Composable
internal fun SectionCard(
    title: String, icon: ImageVector? = null, under: String? = null,
    background: Color = PanelColors.panel, line: Color = PanelColors.line, ink: Color = Color.White,
    trailing: @Composable () -> Unit = {}, content: @Composable ColumnScope.() -> Unit,
) = Column(
    Modifier.fillMaxWidth().clip(Corner).background(background).border(1.dp, line, Corner).padding(14.dp), Arrangement.spacedBy(10.dp),
) {
    Row(Modifier.fillMaxWidth(), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
        if (icon != null) Icon(icon, null, Modifier.size(22.dp), tint = ink)
        Column(Modifier.weight(1f)) {
            Text(title, Modifier.semantics { heading() }, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
            under?.let { FitText(it, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle) }
        }
        trailing()
    }
    content()
}

/** Every installer of the game; the marked one is what the rest of the tab is about. [notes] are the marked one's. */
@Composable
internal fun ChooseInstaller(
    game: LibraryGame, recipes: List<Recipe>, viewed: Recipe, best: Recipe?, installed: List<Recipe>, notes: String, onView: (Recipe) -> Unit,
) = SectionCard(if (recipes.size > 1) "Choose an installer" else "Installer") {
    val several = recipes.size > 1
    var open by rememberSaveable(game.key) { mutableStateOf(false) }
    Column(Modifier.selectableGroup(), Arrangement.spacedBy(8.dp)) {
        for (r in recipes) {
            val on = r == viewed
            val facts = listOfNotNull(
                "Recommended".takeIf { several && r == best }, "Installed".takeIf { r in installed }, "Can't be installed".takeIf { r.unavailable != null }, runsOn(r),
            )
            Row(
                Modifier.fillMaxWidth().focusRing(Corner).clip(Corner)
                    .background(if (on) PanelColors.selected.copy(alpha = 0.55f) else Color.Transparent)
                    .border(if (on) 2.dp else 1.dp, if (on) MaterialTheme.colorScheme.primary else PanelColors.line, Corner)
                    .then(
                        if (several) Modifier.selectable(on, role = Role.RadioButton) {
                            open = !on || !open
                            onView(r)
                        } else if (notes.isNotBlank()) Modifier.clickable(role = Role.Button) { open = !open } else Modifier
                    )
                    .heightIn(min = Dim.row).padding(horizontal = 12.dp, vertical = 10.dp),
                Arrangement.spacedBy(12.dp), Alignment.CenterVertically,
            ) {
                if (several) RadioButton(on, null)
                InstallerName(game, r, facts, if (on && open) notes else "", Modifier.weight(1f))
                if (on && notes.isNotBlank()) Chevron(open)
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun InstallerName(game: LibraryGame, r: Recipe, facts: List<String>, notes: String, modifier: Modifier) =
    Column(modifier, Arrangement.spacedBy(3.dp)) {
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp),
            itemVerticalAlignment = Alignment.CenterVertically,
        ) {
            FitText(r.name, fontWeight = FontWeight.SemiBold)
            levelOf(game, r)?.let { LevelPill(it) }
            if (r.verified) VerifiedPill() else UnverifiedPill()
        }
        FitText(facts.joinToString("\u00a0· "), style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        if (notes.isNotBlank()) FitText(notes, Modifier.padding(top = 4.dp), style = MaterialTheme.typography.bodyMedium)
    }

private fun levelOf(game: LibraryGame, r: Recipe): SetupLevel? =
    SetupLevel.of(r, if (game.store == Store.BACKUP) PortHubApp.services.backups.inputFor(r) else null)

/** PortHub has set this port up and played it. */
@Composable
private fun VerifiedPill() = Row(
    Modifier.background(Color(0xFF12351F), CircleShape).padding(horizontal = 8.dp, vertical = 3.dp), Arrangement.spacedBy(4.dp), Alignment.CenterVertically,
) {
    Icon(Icons.Outlined.VerifiedUser, null, Modifier.size(14.dp), tint = Color(0xFF7FE0A0))
    Text("Verified", style = MaterialTheme.typography.labelMedium, fontWeight = FontWeight.SemiBold, color = Color(0xFFBFF0CF))
}

@Composable
internal fun CompatibilityCard(game: LibraryGame, recipe: Recipe) {
    val device = PortHubApp.services.device
    val profile by device.profile.collectAsStateWithLifecycle()
    val fit = remember(recipe, profile) { device.check(recipe) }
    val fits = fit.fit == Fit.TESTED || fit.fit == Fit.MEETS
    val (word, color) = when (fit.fit) {
        Fit.TESTED -> "Tested" to PanelColors.good
        Fit.MEETS -> "Compatible" to PanelColors.good
        Fit.LIMITED -> "May not work" to MaterialTheme.colorScheme.tertiary
        Fit.UNKNOWN -> "Not known" to PanelColors.subtle
        Fit.BLOCKED -> "Can't run it" to MaterialTheme.colorScheme.error
    }
    SectionCard("Compatibility", Icons.Outlined.Monitor) {
        HorizontalDivider(color = PanelColors.line)
        Row(Modifier.fillMaxWidth().height(IntrinsicSize.Min), Arrangement.spacedBy(10.dp)) {
            Cell("Runs on", runsOn(recipe))
            VerticalDivider(color = PanelColors.line)
            Cell(
                "Game files",
                if (game.store == Store.BACKUP) game.badge else if (!recipe.needsGameFiles) "Fetched by the port" else "${game.store.label} (${recipe.platform.label})",
            )
            VerticalDivider(color = PanelColors.line)
            Cell("This device", word, if (fits) Icons.Filled.CheckCircle else Icons.Outlined.ErrorOutline, color)
        }
        // Why it can't run stays in view; tips open on a press.
        if (fit.blocks.isNotEmpty()) FitText(fit.blocks.joinToString(" "), style = MaterialTheme.typography.bodyMedium, color = color)
        if (fit.advice.isNotEmpty()) FoldedText(fit.advice.joinToString(" "))
    }
}

@Composable
private fun RowScope.Cell(label: String, value: String, icon: ImageVector? = null, tint: Color = Color.White) =
    Column(Modifier.weight(if (icon != null) 1.35f else 1f).semantics(mergeDescendants = true) {}, Arrangement.spacedBy(4.dp)) {
        FitText(label, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            if (icon != null) Icon(icon, null, Modifier.padding(top = 1.dp).size(18.dp), tint = tint)
            FitText(value, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        }
    }

/** Only there while something still has to be allowed. Blue, like nothing else on the page. */
@Composable
internal fun PermissionsCard(needsFileAccess: Boolean) {
    val ctx = LocalContext.current
    val s = PortHubApp.services
    val files = !needsFileAccess || s.placer.hasAllFilesAccess()
    val install = s.installer.canInstall()
    if (files && install) return
    SectionCard(
        "Permissions needed", Icons.Outlined.Shield, "Required to install this port.",
        PanelColors.notice, PanelColors.noticeLine, PanelColors.noticeInk,
    ) {
        if (!install) Permission(Icons.Outlined.Download, "Install apps") {
            ctx.startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${ctx.packageName}")))
        }
        if (!files) Permission(Icons.Outlined.Folder, "File access") { ctx.startActivity(dev.porthub.ports.FileAccess.settingsIntent(ctx)) }
    }
}

@Composable
private fun Permission(icon: ImageVector, label: String, onAllow: () -> Unit) {
    HorizontalDivider(color = PanelColors.noticeLine.copy(alpha = 0.35f))
    Row(Modifier.fillMaxWidth(), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
        Icon(icon, null, Modifier.size(22.dp), tint = PanelColors.noticeInk)
        Text(label, Modifier.weight(1f), fontWeight = FontWeight.SemiBold)
        OutlinedButton(
            onAllow, Modifier.focusRing(CircleShape), border = BorderStroke(1.dp, PanelColors.noticeLine),
            colors = ButtonDefaults.outlinedButtonColors(contentColor = Color.White),
        ) { Text("Allow") }
    }
}

/** The port's GitHub page, as "owner/name". */
internal fun repoOf(recipe: Recipe): String? =
    recipe.apk.repo ?: recipe.catalogId?.let { id -> PortHubApp.services.catalog.ports.value.firstOrNull { it.id == id }?.githubRepo }

/** Who made the port, always in view, with their own donation links and the source (assets/credits.json). */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun AuthorCard(recipe: Recipe) {
    val ctx = LocalContext.current
    val open = { url: String -> ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url))) }
    val credit = repoOf(recipe)?.let { PortHubApp.services.credits.forRepo(it) }
    if (credit == null && recipe.unity == null && recipe.macos == null && recipe.hadesAudio == null) return
    SectionCard("Port author", Icons.Outlined.Person) {
        Column {
            Text(credit?.author ?: "PortHub", fontWeight = FontWeight.SemiBold)
            FoldedText(
                when {
                    credit == null -> "PortHub's own port of this game."
                    credit.porthubBuild -> "Made the original port. PortHub installs its own build of it, without the folder picker."
                    else -> "Made this port."
                },
            )
        }
        if (recipe.noSource) FitText(
            "This port's code isn't public, so PortHub can't check what's in the app.",
            style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.error,
        )
        if (credit != null) FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            // Patreon has two addresses for one page: /name and /c/name.
            val links = credit.donate.distinctBy { it.url.lowercase().trimEnd('/').replace("patreon.com/c/", "patreon.com/") }
            links.forEach { link ->
                // Two people on one project can have the same kind of page.
                val whose = if (links.count { it.label == link.label } > 1) " (${link.url.trimEnd('/').substringAfterLast('/')})" else ""
                AuthorButton("Support: ${link.label}$whose") { open(link.url) }
            }
            AuthorButton(if (recipe.noSource) "Port's page" else "Source code") { open(credit.sourceUrl) }
        }
    }
}

@Composable
private fun AuthorButton(label: String, onClick: () -> Unit) = OutlinedButton(onClick, Modifier.focusRing(CircleShape)) { Text(label) }

/** The finer facts, folded away. */
@Composable
internal fun InstallerDetails(game: LibraryGame, recipe: Recipe, installed: Boolean) {
    var open by rememberSaveable(game.key) { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth().clip(Corner).background(PanelColors.panel).border(1.dp, PanelColors.line, Corner)) {
        Row(
            Modifier.fillMaxWidth().focusRing(Corner).clip(Corner).clickable(role = Role.Button) { open = !open }
                .heightIn(min = Dim.row).padding(horizontal = 14.dp),
            Arrangement.spacedBy(12.dp), Alignment.CenterVertically,
        ) {
            Icon(Icons.Outlined.Info, null, Modifier.size(22.dp))
            Text("Installer details", Modifier.weight(1f), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
            Chevron(open)
        }
        if (open) Column(Modifier.padding(start = 14.dp, end = 14.dp, bottom = 14.dp), Arrangement.spacedBy(12.dp)) {
            val level = levelOf(game, recipe)
            FactTable(remember(game.key, recipe, level, installed) { portFacts(game, recipe, level) })
        }
    }
}

/** A step's number, or a tick once it's done, joined to the step above. */
@Composable
internal fun StepNumber(number: String, done: Boolean) = Column(horizontalAlignment = Alignment.CenterHorizontally) {
    Box(Modifier.width(2.dp).height(10.dp).background(if (number == "1") Color.Transparent else PanelColors.subtle.copy(alpha = 0.5f)))
    Box(Modifier.size(28.dp).background(if (done) PanelColors.good else Color(0xFF9D8FB5), CircleShape), Alignment.Center) {
        if (done) Icon(Icons.Filled.Check, "Done", Modifier.size(18.dp), tint = PanelColors.panel)
        else Text(number, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.Bold, color = PanelColors.panel)
    }
}

@Composable
private fun Chevron(open: Boolean, modifier: Modifier = Modifier) =
    Icon(if (open) Icons.Filled.ExpandLess else Icons.Filled.ExpandMore, if (open) "Show less" else "Show more", modifier, tint = PanelColors.subtle)

/** Text with even lines, set smaller when a word wouldn't fit its line, so no letters spill onto the next. */
@Composable
internal fun FitText(
    text: String, modifier: Modifier = Modifier, style: TextStyle = LocalTextStyle.current, color: Color = Color.Unspecified, fontWeight: FontWeight? = null,
) {
    var scale by remember(text, style, LocalConfiguration.current) { mutableFloatStateOf(1f) }
    Text(
        text, modifier, color = color, fontWeight = fontWeight,
        style = style.copy(fontSize = style.fontSize * scale, lineHeight = style.lineHeight * scale, lineBreak = LineBreak.Heading),
        onTextLayout = { if (scale > SMALLEST && splitsWord(text, it)) scale -= 0.05f },
    )
}

private const val SMALLEST = 0.7f

private fun splitsWord(text: String, layout: TextLayoutResult) = (0 until layout.lineCount - 1).any {
    val end = layout.getLineEnd(it)
    end in 1 until text.length && text[end - 1].isLetterOrDigit() && text[end].isLetterOrDigit()
}

/** One line of [text]; when there's more, a press shows all of it. [above]: a title that belongs to it. */
@Composable
internal fun FoldedText(
    text: String, modifier: Modifier = Modifier, style: TextStyle = MaterialTheme.typography.bodyMedium, above: @Composable () -> Unit = {},
) {
    var open by rememberSaveable(text) { mutableStateOf(false) }
    var longer by remember(text) { mutableStateOf(false) }
    Column(modifier.then(if (longer || open) Modifier.focusRing(Corner).clip(Corner).clickable(role = Role.Button) { open = !open } else Modifier)) {
        above()
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            val size = Modifier.weight(1f, fill = false)
            if (open) FitText(text, size, style = style, color = PanelColors.subtle)
            else Text(
                text, size, style = style, color = PanelColors.subtle, maxLines = 1, overflow = TextOverflow.Ellipsis,
                onTextLayout = { if (it.isLineEllipsized(0)) longer = true },
            )
            if (longer || open) Chevron(open, Modifier.size(20.dp))
        }
    }
}

/** What's left to do inside a semi-automatic port, folded away, with a button to have it float over the port meanwhile. */
@Composable
internal fun PortSteps(steps: List<String>) {
    val ctx = LocalContext.current
    var open by rememberSaveable { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth().clip(Corner).background(PanelColors.item)) {
        Row(
            Modifier.fillMaxWidth().focusRing(Corner).clip(Corner).clickable(role = Role.Button) { open = !open }
                .heightIn(min = Dim.row).padding(horizontal = 12.dp, vertical = 8.dp),
            Arrangement.spacedBy(8.dp), Alignment.CenterVertically,
        ) {
            Column(Modifier.weight(1f)) {
                FitText(if (open) "Hide steps" else "Show steps", fontWeight = FontWeight.SemiBold)
                FitText("To finish in the port, after setup", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
            }
            Chevron(open)
        }
        if (open) Column(Modifier.padding(start = 12.dp, end = 12.dp, bottom = 12.dp), Arrangement.spacedBy(8.dp)) {
            steps.forEachIndexed { i, step ->
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("${i + 1}.", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                    // The port's own button is called Play here; StepOverlay goes by the recipes' wording.
                    FitText(step.replace("with Launch below", "with Play above"), style = MaterialTheme.typography.bodyMedium)
                }
            }
            val allowed = StepOverlay.canShow(ctx)
            var on by remember { mutableStateOf(StepOverlay.enabled(ctx)) }
            OutlinedButton({
                on = !allowed || !on
                StepOverlay.setEnabled(ctx, on)
                if (!allowed) ctx.startActivity(
                    Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:${ctx.packageName}")).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                )
            }, Modifier.fillMaxWidth().focusRing(CircleShape)) {
                FitText(if (allowed && on) "Don't show over the port" else "Show these steps over the port")
            }
        }
    }
}
