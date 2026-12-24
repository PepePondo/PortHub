package dev.porthub.ui

import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowForward
import androidx.compose.material.icons.outlined.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.ports.Recipe
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import dev.porthub.vault.LocalCheck
import dev.porthub.vault.LocalMatch
import dev.porthub.vault.LocalSource
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch

/** Where another page sends the hub next; it takes this once. */
internal object HubGo {
    enum class To { DISCOVER, SYSTEM_FILES, STORAGE }

    val next = mutableStateOf<To?>(null)
}

private val RouteShape = RoundedCornerShape(16.dp)

/**
 * One way in: an icon, its name, a line below and an arrow. [tags]: what it covers, as small labels. [link]: a second way in,
 * under a line. [tall]: the icon goes on top, for cards side by side.
 */
@Composable
internal fun RouteCard(
    icon: ImageVector, title: String, text: String, modifier: Modifier = Modifier, focus: Modifier = Modifier, tall: Boolean = false, color: Color = PanelColors.panel,
    tags: List<Pair<String, Color>> = emptyList(), link: Pair<String, () -> Unit>? = null, onClick: () -> Unit,
) = Column(modifier.background(color, RouteShape)) {
    val purple = MaterialTheme.colorScheme.primary
    val main = focus.fillMaxWidth().focusRing(RouteShape).clip(RouteShape).clickable(role = Role.Button, onClick = onClick).padding(14.dp)
    val words: @Composable (Modifier) -> Unit = { m ->
        Column(m, Arrangement.spacedBy(4.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold, color = Color.White)
            Text(text, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        }
    }
    Column(main.then(if (tall && link == null) Modifier.weight(1f) else Modifier), Arrangement.spacedBy(12.dp)) {
        if (tall) {
            Icon(icon, null, Modifier.size(26.dp), tint = purple)
            words(Modifier.fillMaxWidth())
        } else Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Icon(icon, null, Modifier.size(26.dp), tint = purple)
            words(Modifier.weight(1f))
            Icon(Icons.Outlined.ChevronRight, null, tint = Color.White)
        }
        if (tags.isNotEmpty()) Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for ((name, color) in tags) Text(name, Modifier.background(color, RoundedCornerShape(8.dp)).padding(horizontal = 8.dp, vertical = 5.dp), style = MaterialTheme.typography.labelLarge, color = Color.White, maxLines = 1)
        }
    }
    link?.let { (label, go) ->
        if (tall) Spacer(Modifier.weight(1f))
        HorizontalDivider(Modifier.padding(horizontal = 14.dp), color = PanelColors.line)
        Row(
            Modifier.fillMaxWidth().focusRing(RouteShape).clip(RouteShape).clickable(role = Role.Button, onClick = go).heightIn(min = Dim.touch).padding(horizontal = 14.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(label, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium, color = purple)
            Icon(Icons.AutoMirrored.Outlined.ArrowForward, null, Modifier.size(18.dp), tint = purple)
        }
    }
}

/** Something good to know, in blue: never a warning. [action]: what the player can do about it. */
@Composable
internal fun InfoPanel(title: String, text: String?, modifier: Modifier = Modifier, icon: ImageVector = Icons.Outlined.VerifiedUser, action: Pair<String, () -> Unit>? = null) = Row(
    modifier.fillMaxWidth().background(PanelColors.notice, Corner).padding(14.dp), Arrangement.spacedBy(12.dp),
) {
    Icon(icon, null, Modifier.size(22.dp), tint = PanelColors.noticeLine)
    Column(Modifier.weight(1f), Arrangement.spacedBy(4.dp)) {
        Text(title, fontWeight = FontWeight.SemiBold, color = PanelColors.noticeInk)
        text?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = Color.White.copy(alpha = 0.75f)) }
        action?.let { (label, go) -> OutlinedButton(go, Modifier.focusRing(RoundedCornerShape(24.dp))) { Text(label, color = Color.White) } }
    }
}

/** The button that leads to [AddGamesScreen], the same on every page. */
@Composable
internal fun AddGamesButton(modifier: Modifier = Modifier, onClick: () -> Unit) = Button(
    onClick, modifier.focusRing(RoundedCornerShape(12.dp)).padding(2.dp), shape = RoundedCornerShape(10.dp), contentPadding = PaddingValues(start = 10.dp, end = 14.dp),
) {
    Icon(Icons.Outlined.Add, null, Modifier.size(18.dp))
    Text("Add games", Modifier.padding(start = 6.dp), maxLines = 1, fontWeight = FontWeight.SemiBold)
}

/** The two things to do when there's nothing here yet. */
@Composable
internal fun StartButtons(modifier: Modifier, add: () -> Unit, browse: () -> Unit, addLabel: String = "Add games", browseLabel: String = "Browse ports", first: Modifier = Modifier) = Row(modifier, Arrangement.spacedBy(8.dp)) {
    PrimaryButton(addLabel, first.weight(1f), icon = Icons.Outlined.Add, onClick = add)
    OutlinedButton(
        browse, Modifier.weight(1f).heightIn(min = Dim.primary).focusRing(RoundedCornerShape(14.dp)).padding(4.dp), shape = RoundedCornerShape(10.dp),
        contentPadding = PaddingValues(horizontal = 10.dp),
    ) { Text(browseLabel, textAlign = androidx.compose.ui.text.style.TextAlign.Center, fontWeight = FontWeight.SemiBold) }
}

/** A page of its own, beside the hub. */
@Composable
private fun AddPage(title: String, back: () -> Unit, content: @Composable ColumnScope.(wide: Boolean, first: FocusRequester) -> Unit) = Surface(color = MaterialTheme.colorScheme.background) {
    BoxWithConstraints(Modifier.fillMaxSize().safeDrawingPadding(), Alignment.TopCenter) {
        val wide = maxWidth >= 600.dp && maxWidth > maxHeight
        val first = remember { FocusRequester() }
        Column(Modifier.fillMaxSize().then(rememberPageEntry { first })) {
            Column(Modifier.widthIn(max = 1100.dp).fillMaxWidth().weight(1f).align(Alignment.CenterHorizontally).padding(horizontal = if (wide) Dim.gutter else 16.dp)) {
                PageTitle(title, false, {}, back)
                content(wide, first)
            }
            HintBar(listOf("A" to "Select", "B" to "Back"))
        }
    }
}

/** Where are your games? Three ways in, none better than the others, and none needs an account but the first. */
@Composable
internal fun AddGamesScreen(back: () -> Unit, stores: () -> Unit, files: () -> Unit, list: () -> Unit, console: () -> Unit, browse: () -> Unit) = AddPage("Add games", back) { wide, first ->
    LaunchedEffect(Unit) { runCatching { first.requestFocus() } }
    val tags = listOf("Steam" to Color(0xFF1B3246), "GOG" to Color(0xFF6A1FCB), "Epic" to Color(0xFF38363F))
    Column(Modifier.verticalScroll(rememberScrollState()).padding(top = 4.dp, bottom = 16.dp), Arrangement.spacedBy(12.dp)) {
        Column(Modifier.padding(horizontal = 4.dp), Arrangement.spacedBy(6.dp)) {
            Text("Where are your games?", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
            Text("No account is needed to use your own files.", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        }
        val routes = listOf<@Composable (Modifier) -> Unit>(
            { RouteCard(Icons.Outlined.Storefront, "Connect a storefront", "Find ports for games in your library.", it, Modifier.focusRequester(first), wide, tags = tags, onClick = stores) },
            { RouteCard(Icons.Outlined.FolderOpen, "Import PC game files", "Use a game's folder or a ZIP of it.", it, tall = wide, link = "Browse supported PC games" to list, onClick = files) },
            { RouteCard(Icons.Outlined.SportsEsports, "Import console files", "Use your own console game backups.", it, tall = wide, onClick = console) },
        )
        if (wide) Row(Modifier.height(IntrinsicSize.Max), Arrangement.spacedBy(12.dp)) { routes.forEach { it(Modifier.weight(1f).fillMaxHeight()) } }
        else routes.forEach { it(Modifier.fillMaxWidth()) }
        InfoPanel("Your files stay on your device", "PortHub only reads them. Nothing is uploaded, and importing needs no store account.")
        LinkText("Browse ports instead", onClick = browse)
    }
}

/** What each game needs, for the list and for the search in files. */
private class Importable(val game: LibraryGame, val recipe: Recipe)

@Composable
private fun importable(): List<Importable> {
    val s = PortHubApp.services
    val library by s.library.collectAsStateWithLifecycle()
    val copies by s.copies.collectAsStateWithLifecycle()
    val others by s.discover.collectAsStateWithLifecycle()
    return remember(library, copies, others) {
        val spare = copies.values.distinct().flatMap { keys -> keys - s.pickCopy(keys) { true } }.toSet()
        (library.filter { it.store != Store.BACKUP && it.key !in spare } + others).mapNotNull { g ->
            s.recipes.forGame(g).filter(LocalCheck::supports).let { all -> all.firstOrNull { it.verified } ?: all.firstOrNull() }?.let { Importable(g, it) }
        }.sortedBy { it.game.name.lowercase() }
    }
}

/**
 * PC games from the player's own files: pick a folder or zip and PortHub says which game it is, or pick the game first from the list.
 * Both end on the game's page with its files chosen. [atList]: open at the list.
 */
@Composable
internal fun ImportFilesScreen(atList: Boolean, back: () -> Unit, open: (String) -> Unit, chosen: (String) -> Unit) = AddPage("Import PC game files", back) { wide, first ->
    val s = PortHubApp.services
    val scope = rememberCoroutineScope()
    val games = importable()
    var query by rememberSaveable { mutableStateOf("") }
    var steps by rememberSaveable { mutableStateOf(false) }
    var source by remember { mutableStateOf<LocalSource?>(null) }
    var looking by remember { mutableStateOf<Job?>(null) }
    var count by remember { mutableIntStateOf(0) }
    var matches by remember { mutableStateOf<List<LocalMatch>?>(null) }
    var problem by remember { mutableStateOf<String?>(null) }
    val search = remember { FocusRequester() }
    val result = remember { FocusRequester() }
    val state = rememberLazyListState()

    fun look(zip: Boolean) {
        scope.launch {
            val uri = (if (zip) s.actions.pickFile() else s.actions.pickFolder("Your game's folder")) ?: return@launch
            matches = null
            problem = null
            count = 0
            looking = scope.launch {
                try {
                    val picked = if (zip) s.vault.zip(uri) else s.vault.folder(uri)
                    source = picked
                    matches = s.actions.identify(picked, games.map { it.game }) { count = it }
                } catch (e: CancellationException) {
                    source = null
                    throw e
                } catch (e: Exception) {
                    dev.porthub.diagnostics.Log.w("PortHub", "a chosen folder or zip can't be looked through", e)
                    source = null
                    problem = e.message ?: "PortHub couldn't read it."
                } finally {
                    looking = null
                }
            }
        }
    }
    /** Uses the picked files for [game]. The setup checks them again, whoever chose the game. */
    fun use(game: LibraryGame, recipe: Recipe) {
        val picked = source ?: return open(game.key)
        s.vault.choose(game, picked)
        s.shelf.setPort(game.key, recipe.id)
        chosen(game.key)
    }

    LaunchedEffect(Unit) { if (atList) state.scrollToItem(1) else runCatching { first.requestFocus() } }
    LaunchedEffect(matches, problem) { if (matches != null || problem != null) { state.scrollToItem(0); withFrameNanos { }; runCatching { result.requestFocus() } } }
    val found = matches
    val unknown = found != null && found.isEmpty()
    val shown = remember(games, query) { games.filter { it.game.name.contains(query.trim(), ignoreCase = true) } }
    LazyColumn(state = state, contentPadding = PaddingValues(top = 4.dp, bottom = 16.dp)) {
        item {
            Column(Modifier.padding(bottom = 16.dp), Arrangement.spacedBy(12.dp)) {
                when {
                    looking != null -> Column(Modifier.fillMaxWidth().background(PanelColors.panel, RouteShape).padding(16.dp), Arrangement.spacedBy(10.dp)) {
                        Text(
                            "Looking for games" + (source?.let { " in \"${it.name}\"" } ?: "") + if (count > 0) ": $count files" else "",
                            Modifier.semantics { liveRegion = LiveRegionMode.Polite }, fontWeight = FontWeight.SemiBold,
                        )
                        LinearProgressIndicator(Modifier.fillMaxWidth())
                        TextButton({ looking?.cancel() }, Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Cancel") }
                    }
                    !found.isNullOrEmpty() -> {
                        Text(if (found.size == 1) "Is this your game?" else "PortHub found ${found.size} games", Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                        found.forEachIndexed { i, m -> MatchCard(m, if (i == 0) Modifier.focusRequester(result).focusRequester(first) else Modifier) { use(m.game, m.recipe) } }
                        LinkText("It's another game", arrow = false) { matches = emptyList() }
                        LinkText("Choose other files", arrow = false) { matches = null; source = null }
                    }
                    else -> {
                        problem?.let { Note("PortHub couldn't look through those files", it, MaterialTheme.colorScheme.error) }
                        if (unknown) Note(
                            "Which game is it?",
                            "PortHub can't tell from \"${source?.name.orEmpty()}\" which game it is. Pick it from the list below. If it isn't there, choose the game's own folder, the one with its program in it.",
                            MaterialTheme.colorScheme.tertiary,
                        )
                        val cards = listOf<@Composable (Modifier) -> Unit>(
                            { RouteCard(Icons.Outlined.FolderOpen, "Game folder", "Select the installed game's folder.", it, Modifier.focusRequester(first).then(if (problem != null || unknown) Modifier.focusRequester(result) else Modifier)) { look(zip = false) } },
                            { RouteCard(Icons.Outlined.FolderZip, "ZIP archive", "Select a compressed copy.", it) { look(zip = true) } },
                        )
                        if (wide) Row(Modifier.height(IntrinsicSize.Max), Arrangement.spacedBy(12.dp)) { cards.forEach { it(Modifier.weight(1f).fillMaxHeight()) } }
                        else cards.forEach { it(Modifier.fillMaxWidth()) }
                        if (!unknown) {
                            RowCard(listOf({ IconRow(Icons.Outlined.HelpOutline, "How to copy a game to this device", if (steps) "Hide the steps" else "Where to find its folder on your computer", tint = MaterialTheme.colorScheme.primary) { steps = !steps } }))
                            if (steps) Steps()
                            InfoPanel("Your original files are not modified or uploaded", null)
                        }
                    }
                }
            }
        }
        if (looking == null && found.isNullOrEmpty()) {
            item {
                Column(Modifier.padding(bottom = 4.dp), Arrangement.spacedBy(8.dp)) {
                    Text(if (unknown) "Pick your game" else "Supported PC games", Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    SearchField(query, { query = it }, search, { query = "" }, Modifier.fillMaxWidth(), stays = true)
                    Text(
                        if (query.isBlank()) "${games.size} games can be set up from your own files. The version is the one to copy, whatever your computer runs." else "${shown.size} of ${games.size} games",
                        Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle,
                    )
                }
            }
            items(shown, key = { it.game.key }) { g -> FlatRow(g.game.name, "${g.recipe.platform.label} version") { use(g.game, g.recipe) } }
        }
    }
}

@Composable
private fun Note(title: String, text: String, color: Color) = Column(Modifier.padding(horizontal = 4.dp).semantics { liveRegion = LiveRegionMode.Polite }, Arrangement.spacedBy(4.dp)) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Icon(Icons.Outlined.ErrorOutline, null, Modifier.size(20.dp), tint = color)
        Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold, color = color)
    }
    Text(text, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
}

/** A game found in the picked files. */
@Composable
private fun MatchCard(m: LocalMatch, modifier: Modifier, onClick: () -> Unit) = Row(
    modifier.fillMaxWidth().focusRing(RouteShape).clip(RouteShape).background(PanelColors.panel).clickable(role = Role.Button, onClick = onClick).padding(12.dp),
    Arrangement.spacedBy(12.dp), Alignment.CenterVertically,
) {
    PortraitCover(m.game, Modifier.width(56.dp).aspectRatio(2f / 3f).clip(RoundedCornerShape(8.dp)))
    Column(Modifier.weight(1f), Arrangement.spacedBy(4.dp)) {
        Text(m.game.name, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
        if (m.usable) Text("${m.recipe.platform.label} version · ${formatSize(m.bytes)}", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
        m.problem?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.tertiary) }
        val fit = PortHubApp.services.device.check(m.recipe).fit
        Text(fit.label, style = MaterialTheme.typography.bodyMedium, color = fit.color())
    }
    Icon(Icons.Outlined.ChevronRight, null)
}

private val STEPS = listOf(
    "Find the game's folder on your computer" to "It's the folder the game is installed in. In Steam: right-click the game, Manage, Browse local files.",
    "Copy it to this device" to "The whole folder, or a ZIP of it, over USB or on an SD card. Any place on the device will do.",
    "Choose it here" to "PortHub finds out which game it is, checks that its port can use it, and copies what it needs when you set it up.",
)

@Composable
private fun Steps() = Column(Modifier.background(PanelColors.panel, Corner).padding(14.dp), Arrangement.spacedBy(12.dp)) {
    STEPS.forEachIndexed { i, (title, text) ->
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Text("${i + 1}", Modifier.width(18.dp), color = MaterialTheme.colorScheme.primary, fontWeight = FontWeight.Bold)
            Column {
                Text(title, fontWeight = FontWeight.SemiBold)
                Text(text, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
            }
        }
    }
}

/** The player's own console backups. Keys and firmware are only mentioned: few ports need them. */
@Composable
internal fun ImportConsoleScreen(back: () -> Unit, system: () -> Unit) = AddPage("Import console files", back) { _, first ->
    Column(Modifier.widthIn(max = Dim.column).verticalScroll(rememberScrollState()).padding(top = 4.dp, bottom = 16.dp), Arrangement.spacedBy(12.dp)) {
        LaunchedEffect(Unit) { runCatching { first.requestFocus() } }
        Box(Modifier.focusRequester(first).focusGroup()) { BackupsCard() }
        InfoPanel("Your files stay on your device", "PortHub never downloads games or ROMs, and doesn't upload yours.")
        LinkText("Some ports also need keys or firmware", onClick = system)
    }
}

/** Settings, Game sources: everything that's set up from the player's own files. */
@Composable
internal fun GameSources(add: () -> Unit) {
    val s = PortHubApp.services
    val sources by s.vault.sources.collectAsStateWithLifecycle()
    val library by s.library.collectAsStateWithLifecycle()
    val others by s.discover.collectAsStateWithLifecycle()
    val names = remember(library, others) { (library + others).associate { it.key to it } }
    GroupLabel("PC game files", Modifier.padding(start = 4.dp, top = 4.dp))
    if (sources.isEmpty()) Text("No PC game files chosen yet.", Modifier.padding(horizontal = 8.dp), color = PanelColors.subtle)
    sources.forEach { (key, source) ->
        val game = names[key]
        Row(Modifier.fillMaxWidth().heightIn(min = Dim.row).padding(horizontal = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(game?.name ?: "A game PortHub no longer lists", fontWeight = FontWeight.SemiBold)
                Text((if (source.zip) "ZIP: " else "Folder: ") + source.name, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
            }
            TextButton({ s.vault.clear(key) }, Modifier.focusRing(RoundedCornerShape(20.dp))) { Text("Forget") }
        }
    }
    if (sources.isNotEmpty()) Text("Forgetting one leaves the files where they are, and installed games keep working.", Modifier.padding(horizontal = 8.dp), style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
    GroupLabel("Console files", Modifier.padding(start = 4.dp, top = 8.dp))
    BackupsCard()
    LinkText("Add games", onClick = add)
}
