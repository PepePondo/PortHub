package dev.porthub.ui

import androidx.compose.ui.text.font.FontWeight
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.StepOverlay
import dev.porthub.ports.SetupLevel
import dev.porthub.vault.LocalCheck
import kotlinx.coroutines.launch

@Composable
internal fun PageTitle(title: String, rail: Boolean, menu: () -> Unit, back: (() -> Unit)? = null, actions: @Composable RowScope.() -> Unit = {}) {
    Row(Modifier.fillMaxWidth().heightIn(min = 56.dp), verticalAlignment = Alignment.CenterVertically) {
        if (back != null) IconButton(onClick = back, modifier = Modifier.focusRing()) { Icon(Icons.AutoMirrored.Outlined.ArrowBack, "Back") }
        else if (!rail) IconButton(onClick = menu, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.Menu, "Navigation") }
        Text(title, Modifier.weight(1f).padding(start = 4.dp), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
        actions()
    }
}

private enum class Shelf(val label: String) {
    ALL("All ports"), EASY("1-Click"), TESTED("Tested by PortHub"), UNTESTED("Not tested yet"), NEW("New"), PAD("Handheld friendly"), NATIVE("Native games"), TOUCH("Touch friendly"),
    OWNED("In library"), MORE("Not owned"), LATER("Can't be set up")
}

/** Ports known to work with a controller, or with touch. Most ports don't say, and aren't listed under either. */
private fun dev.porthub.ports.Recipe.padReady() = unity != null || macos != null || hadesAudio != null
private fun dev.porthub.ports.Recipe.touchReady() = touch || ownTouch

@Composable
internal fun DiscoverScreen(games: List<Shown>, rail: Boolean, menu: () -> Unit, open: (String) -> Unit) {
    var shelf by rememberSaveable { mutableStateOf(Shelf.ALL) }
    // The front page first; a collection, See all or a search opens the list.
    var listing by rememberSaveable { mutableStateOf(false) }
    var query by rememberSaveable { mutableStateOf("") }
    var searching by rememberSaveable { mutableStateOf(false) }
    var last by rememberSaveable { mutableStateOf<String?>(null) }
    var guide by rememberSaveable { mutableStateOf(false) }
    val grid = rememberLazyGridState()
    val scope = rememberCoroutineScope()
    val search = remember { FocusRequester() }
    val current = remember { FocusRequester() }
    val card = remember { FocusRequester() }
    val results = remember(games, shelf, query) {
        games.filter {
            (if (shelf == Shelf.LATER) it.row.unavailable != null else it.row.ports > 0) && !it.game.isPlaceholder && it.row.matches(query) &&
                when (shelf) {
                    Shelf.ALL -> true
                    Shelf.EASY -> it.row.level == SetupLevel.ONE_CLICK
                    Shelf.TESTED -> it.row.installable.any { r -> r.verified }
                    Shelf.UNTESTED -> it.row.installable.none { r -> r.verified }
                    Shelf.LATER -> true
                    // When PortHub first saw a port for a game in the library. It doesn't know this for other games.
                    Shelf.NEW -> !it.game.isUnowned && System.currentTimeMillis() - it.added < 30L * 86_400_000
                    Shelf.PAD -> it.row.installable.any { r -> r.padReady() }
                    Shelf.NATIVE -> it.row.installable.any { r -> runsOn(r) == "Android port" }
                    Shelf.TOUCH -> it.row.installable.any { r -> r.touchReady() }
                    Shelf.OWNED -> !it.game.isUnowned
                    Shelf.MORE -> it.game.isUnowned
                }
        }.sortedWith(compareBy<Shown> { it.game.isUnowned }.thenBy { it.game.name.lowercase() })
    }
    fun select(next: Shelf) {
        shelf = next
        last = null
        scope.launch { grid.scrollToItem(0) }
    }
    fun close() { searching = false; query = ""; select(shelf) }
    if (guide) return OwnFilesGuide(games, rail, menu, { guide = false }, open)
    if (!listing) return DiscoverFront(games, rail, menu, open, search = { listing = true; searching = true }, guide = { guide = true }) { shelf = it; listing = true }
    BackHandler { if (searching) close() else listing = false }
    LaunchedEffect(searching, shelf) {
        if (searching) search.requestFocus() else current.requestFocus()
    }
    LaunchedEffect(last, results) {
        val index = results.indexOfFirst { it.game.key == last }
        if (index >= 0) {
            if (grid.layoutInfo.visibleItemsInfo.none { it.index == index }) grid.scrollToItem(index)
            withFrameNanos { }
            runCatching { card.requestFocus() }
            last = null
        }
    }
    Column(Modifier.fillMaxSize().onPreviewKeyEvent {
        when (Gamepad.button(it)) {
            Gamepad.Button.Y -> { searching = true; true }
            Gamepad.Button.L1 -> { select(Shelf.entries[(shelf.ordinal + Shelf.entries.size - 1) % Shelf.entries.size]); true }
            Gamepad.Button.R1 -> { select(Shelf.entries[(shelf.ordinal + 1) % Shelf.entries.size]); true }
            else -> false
        }
    }) {
        Column(Modifier.weight(1f).padding(horizontal = 14.dp)) {
            PageTitle("Discover", rail, menu, { listing = false }) {
                Text("${results.size} games", color = MaterialTheme.colorScheme.onSurfaceVariant)
                IconButton(onClick = { searching = true }, modifier = Modifier.focusRing()) {
                    Icon(Icons.Outlined.Search, "Search ports")
                }
            }
            if (searching) SearchField(query, { query = it; scope.launch { grid.scrollToItem(0) } },
                search, ::close, Modifier.fillMaxWidth())
            Row(Modifier.sideScroll()) {
                Shelf.entries.forEach { item ->
                    FilterChip(selected = shelf == item, onClick = { select(item) }, label = { Text(item.label) },
                        colors = FilterChipDefaults.filterChipColors(selectedContainerColor = MaterialTheme.colorScheme.primary,
                            selectedLabelColor = MaterialTheme.colorScheme.onPrimary),
                        modifier = Modifier.then(if (shelf == item) Modifier.focusRequester(current) else Modifier)
                            .focusRing().padding(horizontal = 4.dp))
                }
            }
            if (results.isEmpty()) Text("No matching ports. Try another filter or search.", Modifier.padding(12.dp))
            LazyVerticalGrid(GridCells.Adaptive(if (rail) 162.dp else 128.dp), state = grid,
                horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(8.dp),
                contentPadding = PaddingValues(vertical = 6.dp)) {
                items(results, key = { it.game.key }) { item ->
                    val game = item.game
                    Column(Modifier.then(if (last == game.key) Modifier.focusRequester(card) else Modifier)
                        .focusRing().padding(3.dp).clip(RoundedCornerShape(12.dp))
                        .background(MaterialTheme.colorScheme.surface).clickable { last = game.key; open(game.key) }) {
                        Cover(game, Modifier.fillMaxWidth().aspectRatio(2.14f))
                        Column(Modifier.padding(9.dp)) {
                            Text(game.name, maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.titleSmall)
                            Text(if (game.isUnowned) "Not owned" else game.store.label,
                                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            Text(if (item.row.unavailable != null) "See why" else item.row.level?.label ?: "View details", style = MaterialTheme.typography.labelMedium,
                                color = MaterialTheme.colorScheme.primary)
                        }
                    }
                }
            }
        }
        HintBar(listOf("Start" to "Menu", "L1/R1" to "Filter", "Y" to "Search", "A" to "Open"))
    }
}

/** Discover's front page: something new, easy ports and ways to browse. */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun DiscoverFront(games: List<Shown>, rail: Boolean, menu: () -> Unit, open: (String) -> Unit, search: () -> Unit, guide: () -> Unit, browse: (Shelf) -> Unit) {
    val month = System.currentTimeMillis() - 30L * 86_400_000
    val ports = remember(games) { games.filter { it.row.ports > 0 && !it.game.isPlaceholder } }
    // Newest first, where PortHub knows; then the ones it has tested.
    val easy = remember(ports) {
        ports.filter { it.row.level == SetupLevel.ONE_CLICK && !it.installed }
            .sortedWith(compareBy<Shown> { it.game.isUnowned }.thenByDescending { g -> g.row.installable.any { it.verified } }.thenByDescending { it.added }.thenBy { it.game.name.lowercase() })
    }
    val fresh = remember(ports) { ports.filter { !it.game.isUnowned && !it.installed && it.added > month }.sortedWith(compareBy<Shown> { it.row.level?.ordinal ?: 9 }.thenByDescending { it.added }) }
    val hero = fresh.firstOrNull() ?: easy.firstOrNull() ?: ports.firstOrNull()
    val first = remember { FocusRequester() }
    LaunchedEffect(hero == null) { runCatching { first.requestFocus() } }
    Column(Modifier.fillMaxSize().onPreviewKeyEvent { if (Gamepad.button(it) == Gamepad.Button.Y) { search(); true } else false }) {
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(horizontal = if (rail) Dim.gutter else 16.dp).padding(bottom = 16.dp), Arrangement.spacedBy(8.dp)) {
            PageTitle("Discover", rail, menu) { IconButton(onClick = search, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.Search, "Search ports") } }
            if (hero == null) Text("No ports to show yet. Sign in to a store, or check your connection.")
            if (hero != null) {
                GroupLabel(if (hero in fresh) "New to PortHub" else "Worth a look", Modifier.padding(horizontal = 4.dp))
                val recipe = hero.row.installable.firstOrNull()
                val about = listOfNotNull(recipe?.let(::runsOn), hero.row.level?.label, "Not owned".takeIf { hero.game.isUnowned }).joinToString(" · ")
                val words: @Composable (Modifier) -> Unit = { m ->
                    Column(m, Arrangement.spacedBy(6.dp)) {
                        Text(hero.game.name, Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
                        Text(about, Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                        PrimaryButton("Explore port", Modifier.focusRequester(first)) { open(hero.game.key) }
                    }
                }
                if (rail) Row(horizontalArrangement = Arrangement.spacedBy(20.dp), verticalAlignment = Alignment.CenterVertically) {
                    StoreArt(hero.game, Modifier.weight(0.5f).aspectRatio(616f / 353f).clip(Corner))
                    words(Modifier.weight(0.5f))
                } else {
                    StoreArt(hero.game, Modifier.fillMaxWidth().aspectRatio(616f / 353f).clip(Corner))
                    words(Modifier.fillMaxWidth())
                }
            }
            val more = remember(ports) {
                ports.filter { it.row.level != SetupLevel.ONE_CLICK && !it.installed }
                    .sortedWith(compareBy<Shown> { it.game.isUnowned }.thenBy { it.row.level?.ordinal ?: 9 }.thenBy { it.game.name.lowercase() })
            }
            for ((title, list, all) in listOf(Triple("One-click ports", easy, Shelf.EASY), Triple("More ports you can set up", more, Shelf.ALL))) {
                val row = list.filter { it != hero }.take(12)
                if (row.isEmpty()) continue
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(title, Modifier.weight(1f).padding(horizontal = 4.dp), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    LinkText(if (all == Shelf.ALL) "All ${ports.size} ports" else "See all", arrow = false, color = PanelColors.subtle) { browse(all) }
                }
                val width = coverWidth(rail)
                Row(Modifier.sideScroll(), Arrangement.spacedBy(8.dp)) { row.forEach { r -> ShelfCover(r.game, width, true, Modifier) { open(r.game.key) } } }
            }
            RowCard(listOf({ IconRow(Icons.Outlined.FolderOpen, "Add your own game files", "Step by step, with the files each port needs", tint = MaterialTheme.colorScheme.primary, onClick = guide) }))
            Text("Browse collections", Modifier.padding(start = 4.dp, top = 8.dp), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            val tiles = listOf<@Composable (Modifier) -> Unit>(
                { Collection(Icons.Outlined.SportsEsports, "Handheld friendly", it) { browse(Shelf.PAD) } },
                { Collection(Icons.Outlined.Memory, "Lightweight ports", it, later = "Not ready yet") {} },
                { Collection(Icons.Outlined.Bolt, "Native games", it) { browse(Shelf.NATIVE) } },
                { Collection(Icons.Outlined.PhoneAndroid, "Touch friendly", it) { browse(Shelf.TOUCH) } },
            )
            tiles.chunked(if (rail) 4 else 2).forEach { line -> Row(Modifier.height(IntrinsicSize.Max), Arrangement.spacedBy(8.dp)) { line.forEach { it(Modifier.weight(1f).fillMaxHeight()) } } }
            // How sure PortHub is about them.
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                LinkText("${ports.count { g -> g.row.installable.any { it.verified } }} tested by PortHub") { browse(Shelf.TESTED) }
                LinkText("${ports.count { g -> g.row.installable.none { it.verified } }} not tested yet") { browse(Shelf.UNTESTED) }
                val later = games.count { it.row.unavailable != null && !it.game.isPlaceholder }
                if (later > 0) LinkText("$later can't be set up") { browse(Shelf.LATER) }
            }
        }
        HintBar(listOf("Start" to "Menu", "Y" to "Search", "A" to "Open"))
    }
}

/** How to set a game up from files the player already has, and which ones each port looks for. */
@Composable
private fun OwnFilesGuide(games: List<Shown>, rail: Boolean, menu: () -> Unit, back: () -> Unit, open: (String) -> Unit) {
    BackHandler(onBack = back)
    val ports = remember(games) {
        games.filter { !it.game.isPlaceholder }.mapNotNull { g -> g.row.installable.firstNotNullOfOrNull(LocalCheck::files)?.let { g to it } }
            .distinctBy { it.first.game.name }.sortedBy { it.first.game.name.lowercase() }
    }
    val first = remember { FocusRequester() }
    LaunchedEffect(ports.isEmpty()) { runCatching { first.requestFocus() } }
    Column(Modifier.fillMaxSize()) {
        Column(Modifier.weight(1f).padding(horizontal = if (rail) Dim.gutter else 16.dp)) {
            PageTitle("Add your own game files", rail, menu, back)
            androidx.compose.foundation.lazy.LazyColumn(Modifier.widthIn(max = Dim.column).fillMaxWidth(), contentPadding = PaddingValues(bottom = 16.dp)) {
                item {
                    Column(Modifier.focusRequester(first).focusRing(Corner).focusable().background(PanelColors.panel, Corner).padding(14.dp), Arrangement.spacedBy(12.dp)) {
                        GUIDE.forEachIndexed { i, (title, text) ->
                            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Text("${i + 1}", Modifier.width(18.dp), color = MaterialTheme.colorScheme.primary, fontWeight = FontWeight.Bold)
                                Column {
                                    Text(title, fontWeight = FontWeight.SemiBold)
                                    Text(text, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                                }
                            }
                        }
                    }
                }
                item {
                    Text("Own the game on Steam, GOG or Epic? Sign in instead, and PortHub downloads the right files. Console games are added under Settings, Connected accounts.",
                        Modifier.padding(horizontal = 8.dp, vertical = 12.dp), style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                }
                item { GroupLabel("What each port looks for", Modifier.padding(start = 8.dp, top = 4.dp, bottom = 4.dp)) }
                items(ports.size, key = { ports[it].first.game.key }) { i ->
                    val (g, files) = ports[i]
                    FlatRow(g.game.name, files) { open(g.game.key) }
                }
            }
        }
        HintBar(listOf("Start" to "Menu", "A" to "Open", "B" to "Back"))
    }
}

private val GUIDE = listOf(
    "Find the game's folder on your computer" to "It's the folder the game is installed in. In Steam: right-click the game, Manage, Browse local files. Check below that you have the right system's version.",
    "Copy it to this device" to "Copy the whole folder, or a zip of it, over USB or on an SD card. Any place on the device will do.",
    "Open the game here in Discover" to "Press Choose your files on its page, then pick the folder or the zip.",
    "Let PortHub check and set it up" to "It checks that it's the right game and copies what it needs. Your own files are only read, and nothing is uploaded.",
)

@Composable
private fun Collection(icon: ImageVector, label: String, modifier: Modifier, later: String? = null, onClick: () -> Unit) = Column(
    modifier.focusRing(Corner).clip(Corner).background(PanelColors.panel).then(if (later == null) Modifier.clickable(onClick = onClick) else Modifier.focusable())
        .heightIn(min = 76.dp).padding(12.dp), Arrangement.spacedBy(8.dp),
) {
    val faded = if (later == null) 1f else 0.4f
    Icon(icon, null, Modifier.size(22.dp), tint = MaterialTheme.colorScheme.primary.copy(alpha = faded))
    Text(label, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium, color = androidx.compose.ui.graphics.Color.White.copy(alpha = faded))
    later?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle.copy(alpha = 0.6f)) }
}

/** The Ko-fi page's address. Empty until there is one. */
private val support get() = dev.porthub.BuildConfig.SUPPORT_URL

internal enum class SettingsPage(val title: String) {
    MAIN("Settings"), DEVICE("Your device"), LIBRARY("Appearance & library"), COMPATIBILITY("Device compatibility"), STORAGE("Storage & downloads"),
    UPDATES("Updates & release channel"), SUPPORT("Support PortHub"), ABOUT("About & diagnostics")
}

@Composable
internal fun SettingsScreen(rail: Boolean, menu: () -> Unit, back: () -> Unit, accounts: () -> Unit, start: SettingsPage = SettingsPage.MAIN, open: (String) -> Unit = {}) {
    var page by rememberSaveable { mutableStateOf(start) }
    var last by rememberSaveable { mutableStateOf(SettingsPage.DEVICE) }
    val entry = remember { FocusRequester() }
    val scroll = rememberScrollState()
    val sub = rememberScrollState()
    fun leave() { if (page == SettingsPage.MAIN) back() else page = SettingsPage.MAIN }
    BackHandler(page != SettingsPage.MAIN) { page = SettingsPage.MAIN }
    LaunchedEffect(page) { if (page == SettingsPage.MAIN) runCatching { entry.requestFocus() } else sub.scrollTo(0) }
    Column(Modifier.fillMaxSize()) {
        Column(Modifier.weight(1f).padding(horizontal = if (rail) Dim.gutter else 16.dp)) {
            PageTitle(page.title, rail, menu, ::leave)
            Column(
                Modifier.widthIn(max = Dim.column).fillMaxWidth().verticalScroll(if (page == SettingsPage.MAIN) scroll else sub).padding(bottom = 16.dp),
                Arrangement.spacedBy(if (page == SettingsPage.MAIN) 4.dp else 10.dp),
            ) {
                when (page) {
                    SettingsPage.MAIN -> SettingsList(accounts, { if (it == last) Modifier.focusRequester(entry) else Modifier }) { last = it; page = it }
                    SettingsPage.DEVICE -> DevicePage()
                    SettingsPage.LIBRARY -> LibrarySettings()
                    SettingsPage.COMPATIBILITY -> { CompatibilityPage(); StepsSwitch() }
                    SettingsPage.STORAGE -> {
                        DownloadRules()
                        StorageCard()
                        StorageList(open)
                    }
                    SettingsPage.UPDATES -> {
                        UpdatesCard()
                        val channel = if (PortHubApp.services.updater.preview) "Supporter Preview" else "Stable"
                        if (support.isEmpty()) FlatRow("Release channel", later = if (channel == "Stable") "Stable. Preview versions aren't ready yet" else channel)
                        else FlatRow("Release channel", channel) { page = SettingsPage.SUPPORT }
                    }
                    SettingsPage.SUPPORT -> SupportPage(support) { page = SettingsPage.UPDATES }
                    SettingsPage.ABOUT -> {
                        val uri = androidx.compose.ui.platform.LocalUriHandler.current
                        FlatRow("PortHub ${PortHubApp.services.updater.currentVersion}", "Free and open source, GPL-3.0")
                        FlatRow("Source code and credits", "On GitHub") { uri.openUri("https://github.com/PepePondo/PortHub") }
                        ReportRows()
                        LogRow()
                        LastCrashReportCard()
                    }
                }
            }
        }
        HintBar(listOf("Start" to "Menu", "A" to "Select", "B" to "Back"))
    }
}

@Composable
private fun SettingsList(accounts: () -> Unit, focus: (SettingsPage) -> Modifier, go: (SettingsPage) -> Unit) {
    val purple = MaterialTheme.colorScheme.primary
    var drivers by remember { mutableStateOf(false) }
    if (drivers) DriverLibrary { drivers = false }
    Column(
        focus(SettingsPage.DEVICE).fillMaxWidth().focusRing(Corner).clip(Corner).background(PanelColors.panel).clickable { go(SettingsPage.DEVICE) }.padding(14.dp),
        Arrangement.spacedBy(8.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Icon(Icons.Outlined.PhoneAndroid, null, Modifier.size(26.dp), tint = purple)
            Column(Modifier.weight(1f)) {
                Text("Your device", fontWeight = FontWeight.Bold)
                Text(deviceLine(), style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
            }
            Icon(Icons.Outlined.ChevronRight, null)
        }
        Text("View hardware and compatibility report", style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
    }
    @Composable fun line() = HorizontalDivider(Modifier.padding(vertical = 6.dp), color = PanelColors.item)
    @Composable fun label(text: String) = GroupLabel(text, Modifier.padding(start = 4.dp, top = 8.dp, bottom = 2.dp))
    label("Personalisation")
    IconRow(Icons.Outlined.GridView, "Appearance & library", "Layout, sorting and which games show", focus(SettingsPage.LIBRARY), purple) { go(SettingsPage.LIBRARY) }
    IconRow(Icons.Outlined.SportsEsports, "Controller & touch", "", tint = purple, later = "Default profiles aren't ready yet. Each game's settings has its own") {}
    line()
    label("Game management")
    IconRow(Icons.Outlined.Memory, "Device compatibility", "Warnings and help during setup", focus(SettingsPage.COMPATIBILITY), purple) { go(SettingsPage.COMPATIBILITY) }
    IconRow(Icons.Outlined.Layers, "Graphics drivers", driverLine(drivers), tint = purple) { drivers = true }
    IconRow(Icons.Outlined.Storage, "Storage & downloads", "What takes space, and where downloads go", focus(SettingsPage.STORAGE), purple) { go(SettingsPage.STORAGE) }
    IconRow(Icons.Outlined.Cloud, "Save management", "", tint = purple, later = "One place for every game isn't ready yet. Use the cloud on a game's page") {}
    line()
    label("PortHub")
    IconRow(Icons.Outlined.People, "Connected accounts", "Steam, GOG, Epic and console files", tint = purple, onClick = accounts)
    if (support.isEmpty()) IconRow(Icons.Outlined.FavoriteBorder, "Support PortHub", "", tint = purple, later = "Not ready yet") {}
    else IconRow(Icons.Outlined.FavoriteBorder, "Support PortHub", "Help fund it, and get early builds", focus(SettingsPage.SUPPORT), purple) { go(SettingsPage.SUPPORT) }
    IconRow(Icons.Outlined.Inventory2, "Updates & release channel", "Version ${PortHubApp.services.updater.currentVersion}", focus(SettingsPage.UPDATES), purple) { go(SettingsPage.UPDATES) }
    IconRow(Icons.Outlined.Info, "About & diagnostics", "Version, reports and credits", focus(SettingsPage.ABOUT), purple) { go(SettingsPage.ABOUT) }
}

@Composable
private fun LibrarySettings() {
    val s = PortHubApp.services
    val context = LocalContext.current
    var view by LibraryFilters.view
    var sort by LibraryFilters.sort
    val unowned by s.showUnowned.collectAsStateWithLifecycle()
    val loading by s.libraryLoading.collectAsStateWithLifecycle()
    FlatRow("Theme", later = "Dark. Other themes aren't ready yet")
    Choice(Icons.Outlined.GridView, "Layout", view, LibView.entries, { it.label }) { view = it; LibraryFilters.save(context) }
    Choice(Icons.Outlined.Sort, "Sort by", sort, LibSort.entries, { it.label }) { sort = it; LibraryFilters.save(context) }
    Setting(Icons.Outlined.Explore, "Include games you don’t own", { s.setShowUnowned(!unowned) }) { Switch(unowned, onCheckedChange = null) }
    Setting(Icons.Outlined.Refresh, if (loading) "Refreshing libraries…" else "Refresh libraries", { if (!loading) s.refreshAll() }) {
        if (loading) CircularProgressIndicator(Modifier.size(22.dp))
    }
}

@Composable
private fun StepsSwitch() {
    val context = LocalContext.current
    var guidance by remember { mutableStateOf(StepOverlay.enabled(context)) }
    Setting(Icons.Outlined.TipsAndUpdates, "Show steps over other apps", { guidance = !guidance; StepOverlay.setEnabled(context, guidance) }) { Switch(guidance, onCheckedChange = null) }
    if (guidance && !StepOverlay.canShow(context)) Text(
        "Android requires permission to display setup steps over a game. Grant it during setup.",
        Modifier.padding(horizontal = 12.dp), style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle,
    )
}

@Composable
private fun Setting(icon: ImageVector, label: String, click: () -> Unit, modifier: Modifier = Modifier, end: @Composable () -> Unit) {
    Row(modifier.fillMaxWidth().focusRing().padding(3.dp).clip(RoundedCornerShape(12.dp))
        .background(MaterialTheme.colorScheme.surface).clickable(onClick = click)
        .heightIn(min = 52.dp).padding(horizontal = 14.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Icon(icon, null, Modifier.size(22.dp))
        Text(label, Modifier.weight(1f))
        end()
    }
}

@Composable
internal fun <T> Choice(icon: ImageVector, label: String, current: T, values: List<T>, title: (T) -> String,
    modifier: Modifier = Modifier, select: (T) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        Setting(icon, label, { expanded = true }, modifier) {
            Text(title(current), color = MaterialTheme.colorScheme.primary)
            Icon(Icons.Outlined.ExpandMore, null)
        }
        DropdownMenu(expanded, { expanded = false }) {
            values.forEach { item ->
                DropdownMenuItem(text = { Text(title(item)) }, onClick = { select(item); expanded = false },
                    trailingIcon = { if (item == current) Icon(Icons.Outlined.Check, null) })
            }
        }
    }
}
