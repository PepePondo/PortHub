package dev.porthub.ui

import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.ui.input.pointer.pointerInput
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.steam.SteamState
import androidx.compose.ui.platform.LocalInputModeManager
import androidx.compose.ui.input.InputMode
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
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
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.activity.compose.BackHandler
import androidx.activity.compose.LocalOnBackPressedDispatcherOwner
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import dev.porthub.store.Store
import kotlin.math.*

private val navItems = listOf(
    "Home" to Icons.Outlined.Home, "Library" to Icons.Outlined.GridView,
    "Discover" to Icons.Outlined.Explore,
    "Activity" to Icons.Outlined.Downloading, "Settings" to Icons.Outlined.Settings,
)
private val tile = RoundedCornerShape(12.dp)
private val line = Color(0xFF494752)

@Composable
internal fun HubLayout(
    rail: Boolean, menu: Boolean, active: String, busy: Int, focus: FocusRequester,
    openMenu: () -> Unit, dismiss: () -> Unit, navigate: (String) -> Unit,
    content: @Composable () -> Unit,
) {
    val input = LocalInputModeManager.current
    val back = LocalOnBackPressedDispatcherOwner.current?.onBackPressedDispatcher
    // Compose maps B to leaving a focus group. Handle it before a parent can silently take focus.
    fun handleButton(event: KeyEvent): Boolean {
        if (event.key == Key.ButtonB && back != null) {
            if (event.type == KeyEventType.KeyUp) back.onBackPressed()
            return true
        }
        if (Gamepad.button(event) != Gamepad.Button.START) return false
        if (menu) dismiss() else {
            input.requestInputMode(InputMode.Keyboard)
            openMenu()
        }
        return true
    }
    val state = rememberSaveableStateHolder()
    if (menu && !rail) {
        BackHandler(onBack = dismiss)
        Surface(color = MaterialTheme.colorScheme.background) {
            // Tapping beside the menu closes it; taps on the card itself stay there.
            Box(
                Modifier.fillMaxSize().pointerInput(dismiss) { detectTapGestures { dismiss() } }.safeDrawingPadding().onPreviewKeyEvent(::handleButton),
                contentAlignment = Alignment.Center,
            ) {
                Surface(shape = RoundedCornerShape(24.dp), modifier = Modifier.pointerInput(Unit) { detectTapGestures {} }.border(1.dp, line, RoundedCornerShape(24.dp))) {
                    Navigation(active, busy, focus, navigate, Modifier.width(284.dp))
                }
            }
        }
        LaunchedEffect(active, input.inputMode) { focus.requestFocus() }
        return
    }
    val entry = remember { FocusRequester() }
    val mode = input.inputMode
    LaunchedEffect(mode) { if (mode == InputMode.Touch) entry.requestFocus() }
    Surface(color = MaterialTheme.colorScheme.background) {
        Row(Modifier.fillMaxSize().safeDrawingPadding().onPreviewKeyEvent(::handleButton).focusRequester(entry).focusable()) {
            if (rail) {
                Navigation(active, busy, focus, navigate, Modifier.width(if (androidx.compose.ui.platform.LocalDensity.current.fontScale > 1.5f) 204.dp else 178.dp).fillMaxHeight())
                VerticalDivider(color = line)
            }
            Box(Modifier.weight(1f)) { state.SaveableStateProvider("page") { content() } }
        }
    }
}

@Composable
private fun Navigation(active: String, busy: Int, focus: FocusRequester, navigate: (String) -> Unit, modifier: Modifier) {
    val context = LocalContext.current
    val disk = remember { context.filesDir }
    // Downloads and builds change it by gigabytes while this is on screen.
    val free by androidx.compose.runtime.produceState(remember { disk.usableSpace }) { while (true) { kotlinx.coroutines.delay(5_000); value = disk.usableSpace } }
    val colors = MaterialTheme.colorScheme
    val compact = androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp < 540
    Column(modifier.verticalScroll(rememberScrollState()).padding(if (compact) 6.dp else 12.dp)) {
        Row(Modifier.height(if (compact) 38.dp else 58.dp).align(Alignment.CenterHorizontally), verticalAlignment = Alignment.CenterVertically) {
            androidx.compose.foundation.Image(androidx.compose.ui.res.painterResource(dev.porthub.R.drawable.porthub_mark), null, Modifier.width(40.dp))
            Spacer(Modifier.width(8.dp))
            Column {
                Wordmark(94)
                PreviewMark()
            }
        }
        navItems.forEach { (label, icon) ->
            val current = active == label
            val ink = if (current) colors.onPrimary else colors.onSurface
            Row(Modifier.fillMaxWidth().heightIn(min = 54.dp)
                .then(if (current) Modifier.focusRequester(focus) else Modifier)
                .semantics { selected = current }.focusRing(tile, 2.dp).padding(4.dp).clip(tile)
                .background(if (current) colors.primary else PanelColors.panel)
                .clickable { navigate(label) }.padding(horizontal = 12.dp, vertical = 9.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(13.dp)) {
                Icon(icon, null, Modifier.size(21.dp), tint = ink)
                Text(label, Modifier.weight(1f), color = ink, fontWeight = FontWeight.Medium, fontSize = 15.sp)
                if (label == "Activity" && busy > 0) Text("$busy", color = ink, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.Bold)
            }
        }
        Spacer(Modifier.weight(1f))
        // Opens Settings, Storage.
        Column(
            Modifier.fillMaxWidth().focusRing(tile, 2.dp).clip(tile).clickable(onClickLabel = "Manage storage") { HubGo.next.value = HubGo.To.STORAGE; navigate("Settings") }.padding(horizontal = 8.dp, vertical = 10.dp),
            Arrangement.spacedBy(6.dp),
        ) {
            val low = free < 3_000_000_000
            Text(
                android.text.format.Formatter.formatShortFileSize(context, free) + if (low) " free, make room" else " free",
                style = MaterialTheme.typography.bodyMedium, color = if (low) colors.tertiary else colors.onSurfaceVariant,
            )
            val total = remember { disk.totalSpace }
            if (total > 0) ThinBar(1f - free.toFloat() / total, Modifier.height(4.dp))
        }
    }
}

@Composable
internal fun HomeScreen(
    games: List<Shown>, loading: Boolean, rail: Boolean, menu: () -> Unit,
    tasks: Tasks, activity: () -> Unit, open: (String) -> Unit, browse: (Store?) -> Unit, installed: () -> Unit, accounts: () -> Unit,
    add: () -> Unit, discover: () -> Unit,
) {
    val owned = remember(games) { games.filter { !it.game.isPlaceholder && it.game.isMine } }
    val ports = remember(owned) { owned.filter { it.row.ports > 0 && !it.spare } }
    // Played from here last, or else the one installed last: what the page opens on.
    val ready = remember(ports) { ports.filter { it.installed }.sortedWith(compareByDescending<Shown> { it.played }.thenByDescending { it.added }.thenBy { it.game.name.lowercase() }) }
    val featured = ready.take(5)
    // Follow play history by default. Keep a manual choice across rotation and Details.
    var chosen by rememberSaveable { mutableStateOf<String?>(null) }
    val position = featured.indexOfFirst { it.game.key == chosen }.coerceAtLeast(0)
    val hero = featured.getOrNull(position)
    fun move(step: Int) {
        if (featured.size > 1) chosen = featured[(position + step + featured.size) % featured.size].game.key
    }
    val favourites by PortHubApp.services.shelf.favourites.collectAsStateWithLifecycle()
    val fresh = remember(ports) { ports.filter { !it.installed && it.played == 0L }.sortedByDescending { it.added } }
    val newPorts = fresh.filter { System.currentTimeMillis() - it.added < 30L * 86_400_000 }
    val shelves = buildList {
        val remaining = ready.filterNot { it.game.key == hero?.game?.key }
        val recent = remaining.filter { it.played > 0 }
        val unplayed = remaining.filter { it.played == 0L }
        if (recent.isNotEmpty()) add(Triple("Recently played", recent, installed))
        if (unplayed.isNotEmpty()) add(Triple("Installed games", unplayed, installed))
        ports.filter { it.isFavourite(favourites) }.takeIf { it.isNotEmpty() }?.let { add(Triple("Favourites", it, null)) }
        if (newPorts.isNotEmpty() && hero != null) add(Triple("Recently added", newPorts, null))
        if (hero == null && fresh.isNotEmpty()) add(Triple("Games you can set up", fresh, { browse(null) }))
    }
    /** L1 and R1 turn the featured games only from there. */
    var onHero by remember { mutableStateOf(false) }
    val first = remember { FocusRequester() }
    val back = remember { FocusRequester() }
    /** "<shelf>|<game>" of the tile that was opened, so coming back lands on it. */
    var last by rememberSaveable { mutableStateOf<String?>(null) }
    val target = last?.takeIf { l -> shelves.any { (name, list, _) -> list.take(12).any { "$name|${it.game.key}" == l } } }
    val inputMode = LocalInputModeManager.current.inputMode
    val homeEntry = remember { FocusRequester() }
    LaunchedEffect(Unit) {
        runCatching { if (inputMode == InputMode.Keyboard) (if (target != null) back else first).requestFocus() else homeEntry.requestFocus() }
    }
    val services = PortHubApp.services
    val steam by services.steam.state.collectAsStateWithLifecycle()
    val gog by services.gog.signedIn.collectAsStateWithLifecycle()
    val epic by services.epic.signedIn.collectAsStateWithLifecycle()
    val connected by services.storeConnected.collectAsStateWithLifecycle()
    val colors = MaterialTheme.colorScheme
    // Nothing here yet, upright: the page fills the screen, with its buttons in thumb reach.
    if (!rail && hero == null && shelves.isEmpty() && !connected && owned.isEmpty() && tasks.count == 0 && tasks.paused.isEmpty()) return Column(Modifier.fillMaxSize().dpadEntry(homeEntry) { first.requestFocus() }.padding(horizontal = 14.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = menu, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.Menu, "Navigation") }
            Text("Home", Modifier.weight(1f), style = MaterialTheme.typography.titleLarge)
        }
        Reach(false, top = {
            Emblem(Modifier.fillMaxWidth().height(340.dp)) { Wordmark(200); PreviewMark() }
            if (loading) LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp))
            UpdateBanner()
            DeviceBanner()
        }) {
            Column(Modifier.padding(horizontal = 4.dp), Arrangement.spacedBy(4.dp)) {
                Text("PC and console ports on Android", style = MaterialTheme.typography.titleLarge)
                Text("Use games from your stores, or PC and console files you already have. Your own files need no account.", color = PanelColors.subtle)
            }
            StartButtons(Modifier.fillMaxWidth(), add, discover, first = Modifier.focusRequester(first))
        }
        HintBar(listOf("Start" to "Menu", "A" to "Select"))
    }
    Column(Modifier.fillMaxSize().dpadEntry(homeEntry) { first.requestFocus() }) {
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(horizontal = if (rail) 24.dp else 14.dp)) {
            if (!rail) Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(onClick = menu, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.Menu, "Navigation") }
                Text("Home", Modifier.weight(1f), style = MaterialTheme.typography.titleLarge)
                if (hero != null || shelves.isNotEmpty()) AddGamesButton(onClick = add)
            }
            if (hero == null) Box(Modifier.fillMaxWidth().heightIn(min = if (rail) 138.dp else 176.dp)) {
                Orbit(Modifier.matchParentSize())
                Column(Modifier.align(Alignment.CenterStart).padding(start = 5.dp, top = 14.dp, bottom = 12.dp)) {
                    Text("Welcome to", fontFamily = FontFamily.Monospace, fontSize = 16.sp)
                    Spacer(Modifier.height(9.dp))
                    Wordmark(if (rail) 196 else 172)
                    if (!rail) PreviewMark()
                    Spacer(Modifier.height(12.dp))
                    Text(if (rail) "PC and console ports on Android" else "PC and console ports\non Android", style = MaterialTheme.typography.bodyMedium)
                    Text(if (rail) "Play games from your stores, or from PC and console files you already have." else "Use games from your stores, or\nfiles you already have.", if (rail) Modifier.fillMaxWidth(0.5f) else Modifier, style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle)
                }
            }
            if (loading) LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp))
            UpdateBanner()
            DeviceBanner()
            // Nothing of the player's yet: the two ways to start. With games here, the button moves to the top.
            if (hero == null && shelves.isEmpty()) StartButtons(Modifier.widthIn(max = 520.dp).fillMaxWidth().padding(vertical = 8.dp), add, discover, first = Modifier.focusRequester(first))
            else if (hero == null && rail) AddGamesButton(onClick = add)
            if (hero != null) Column(Modifier.onFocusChanged { onHero = it.hasFocus }.onPreviewKeyEvent { event ->
                if (featured.size < 2) return@onPreviewKeyEvent false
                when (Gamepad.button(event)) {
                    Gamepad.Button.L1 -> { move(-1); true }
                    Gamepad.Button.R1 -> { move(1); true }
                    else -> false
                }
            }) {
                Hero(hero, rail, Modifier.focusRequester(first), open) {
                    if (featured.size > 1) FeaturedPager(position, featured.size, ::move)
                    if (rail) AddGamesButton(onClick = add)
                }
            }
            val task = tasks.attention.firstOrNull() ?: tasks.active.firstOrNull()
                ?: tasks.paused.firstOrNull() ?: tasks.queued.firstOrNull()
            if (task != null) {
                val state = when {
                    tasks.attention.isNotEmpty() -> "Needs attention"
                    tasks.active.isNotEmpty() -> "In progress"
                    tasks.paused.isNotEmpty() -> "Paused"
                    else -> "Queued"
                }
                LinkCard("$state · ${task.title}", tasks.summary, Modifier.padding(top = 12.dp), onClick = activity)
            }
            shelves.forEachIndexed { at, (name, list, all) ->
                Spacer(Modifier.height(12.dp))
                Heading(name, all)
                Row(Modifier.sideScroll(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    list.take(12).forEachIndexed { i, r ->
                        val id = "$name|${r.game.key}"
                        val focus = if (id == target) Modifier.focusRequester(back) else if (hero == null && at == 0 && i == 0) Modifier.focusRequester(first) else Modifier
                        ShelfTile(r, focus, rail) { last = id; open(r.game.key) }
                    }
                }
            }
            // Without any, there's nothing to list: Add games is where stores are connected.
            val stores = if (!connected && owned.all { it.game.isFromFiles }) emptyList() else Store.entries.filter { it != Store.BACKUP || owned.any { g -> g.game.store == it } }
            if (stores.isNotEmpty()) {
                Spacer(Modifier.height(12.dp))
                Heading("From your libraries") { browse(null) }
            }
            @Composable fun StoreTile(store: Store, modifier: Modifier) {
                val count = owned.count { it.game.store == store && !it.game.isUnowned }
                val connect = count == 0 && when (store) {
                    Store.STEAM -> steam !is SteamState.SignedIn && !services.steam.hasSavedLogin
                    Store.GOG -> !gog
                    Store.EPIC -> !epic
                    Store.BACKUP -> false
                }
                Row(modifier
                    .heightIn(min = 68.dp).panel { if (connect) accounts() else browse(store) }
                    .padding(horizontal = 12.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                    Icon(when (store) {
                        Store.STEAM -> Icons.Outlined.Hub
                        Store.GOG -> Icons.Outlined.VideogameAsset
                        Store.EPIC -> Icons.Outlined.Shield
                        Store.BACKUP -> Icons.Outlined.SportsEsports
                    }, null, Modifier.size(25.dp))
                    Column(Modifier.weight(1f).padding(start = 10.dp)) {
                        Text(store.label, fontWeight = FontWeight.Medium)
                        Text(when {
                            connect -> "Connect"
                            count == 0 && loading -> "Syncing…"
                            count == 1 -> "1 game"
                            else -> "%,d games".format(count)
                        }, style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                    }
                    Icon(Icons.Outlined.ChevronRight, null, Modifier.size(18.dp))
                }
            }
            if (rail && stores.isNotEmpty()) BoxWithConstraints(Modifier.fillMaxWidth()) {
                val width = (maxWidth / min(3, stores.size)).coerceAtLeast(170.dp)
                Row(Modifier.sideScroll()) {
                    stores.forEach { StoreTile(it, Modifier.width(width)) }
                }
            } else stores.forEach { StoreTile(it, Modifier.fillMaxWidth()) }
            Spacer(Modifier.height(14.dp))
        }
        HintBar(listOfNotNull(("L1/R1" to "Featured").takeIf { featured.size > 1 && onHero }, "A" to "Select", "B" to "Back", "Start" to "Menu"))
    }
}

private fun Modifier.panel(click: () -> Unit) = focusRing(tile).padding(3.dp).clip(tile)
    .background(Color(0xFF17171D)).border(1.dp, line, tile).clickable(onClick = click)

/** The game played last, ready to go again (V4 design, page 12). */
@Composable
private fun Hero(r: Shown, rail: Boolean, modifier: Modifier, open: (String) -> Unit, corner: @Composable () -> Unit) {
    val s = PortHubApp.services
    val jobs by s.jobs.state.collectAsStateWithLifecycle()
    val recipe = remember(r) {
        val here = (r.row.installable + r.row.selfBuilt).filter(s::isInstalled)
        here.firstOrNull { it.id == r.copies.firstNotNullOfOrNull(s.shelf::port) } ?: here.firstOrNull()
    } ?: return
    val records by s.journal.records.collectAsStateWithLifecycle()
    fun busy(all: Map<String, dev.porthub.JobState>) =
        s.actions.launchBusy(r.game, listOf(recipe), all)
    val working = busy(jobs)
    var resumed by remember { mutableIntStateOf(0) }
    androidx.lifecycle.compose.LifecycleResumeEffect(Unit) { resumed++; onPauseOrDispose {} }
    val action = remember(r, recipe, working, records[recipe.id], resumed) {
        if (working) HeroAction.PROGRESS else heroAction(s.actions.readiness(r.game, recipe), r.played)
    }
    HeroContent(r.game, r.played, action, rail, modifier, { open(r.game.key) }, corner) {
        // The package or a job may have changed since the button was drawn.
        if (action.launch && !busy(s.jobs.state.value) && heroAction(s.actions.readiness(r.game, recipe), r.played).launch) {
            s.actions.launchPort(recipe, r.game)
        } else open(r.game.key)
    }
}

/** Turns the featured games, on the heading's own line so the games below keep their room. L1 and R1 do the same. */
@Composable
internal fun FeaturedPager(position: Int, count: Int, move: (Int) -> Unit) = Row(verticalAlignment = Alignment.CenterVertically) {
    IconButton(onClick = { move(-1) }, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.ChevronLeft, "Previous game, L1") }
    Row(Modifier.clearAndSetSemantics { contentDescription = "Game ${position + 1} of $count" }, Arrangement.spacedBy(6.dp), Alignment.CenterVertically) {
        repeat(count) {
            val color = MaterialTheme.colorScheme
            Box(Modifier.size(if (it == position) 16.dp else 6.dp, 6.dp).background(if (it == position) color.primary else color.outline, tile))
        }
    }
    IconButton(onClick = { move(1) }, modifier = Modifier.focusRing()) { Icon(Icons.Outlined.ChevronRight, "Next game, R1") }
}

@Composable
internal fun HeroContent(game: dev.porthub.store.LibraryGame, played: Long, action: HeroAction, rail: Boolean, modifier: Modifier, open: () -> Unit, corner: (@Composable () -> Unit)? = null, act: () -> Unit) {
    val high = androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp.dp
    Column(Modifier.padding(top = if (rail) 14.dp else 4.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            GroupLabel(action.heading, Modifier.weight(1f).padding(horizontal = 4.dp))
            corner?.invoke()
        }
        BoxWithConstraints(Modifier.fillMaxWidth()) {
            val size = if (rail) Modifier.heightIn(min = minOf(maxWidth / 3.1f, high * 0.45f).coerceAtLeast(144.dp)) else Modifier.aspectRatio(616f / 353f)
            Box(Modifier.fillMaxWidth().then(size).focusRing(tile).clip(tile)
                .background(Color(0xFF17171D)).clickable(onClickLabel = "View game details", onClick = open)) {
                if (rail) WideCover(game, Modifier.matchParentSize()) else StoreArt(game, Modifier.matchParentSize())
                // Upright, the art has the game's logo on it and there's room for the name below.
                if (rail) Row(Modifier.align(Alignment.BottomStart).fillMaxWidth()
                    .background(Brush.verticalGradient(listOf(Color.Transparent, Color.Black.copy(alpha = 0.84f), Color.Black.copy(alpha = 0.94f))))
                    .padding(start = 16.dp, end = 12.dp, top = 44.dp, bottom = 14.dp),
                    verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Column(Modifier.weight(1f)) {
                        Text(game.name, color = Color.White, fontSize = 24.sp, lineHeight = 29.sp, fontWeight = FontWeight.Bold)
                        if (played > 0) Text(playedAgo(played).replaceFirst("Played", "Last played"), color = Color.White.copy(alpha = 0.85f), style = MaterialTheme.typography.bodyMedium)
                    }
                    Icon(Icons.Outlined.ChevronRight, null, tint = Color.White)
                }
            }
        }
        if (!rail) Column(Modifier.padding(horizontal = 4.dp)) {
            Text(game.name, color = Color.White, fontSize = 24.sp, lineHeight = 29.sp, fontWeight = FontWeight.Bold)
            if (played > 0) Text(playedAgo(played).replaceFirst("Played", "Last played"), color = PanelColors.subtle, style = MaterialTheme.typography.bodyMedium)
        }
        Row(Modifier.fillMaxWidth().height(IntrinsicSize.Min), Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
            PrimaryButton(action.label, modifier.weight(1f), icon = if (action.launch) Icons.Outlined.PlayCircle else null, onClick = act)
            OutlinedButton(onClick = open, modifier = Modifier.fillMaxHeight().focusRing(tile).padding(4.dp).heightIn(min = 48.dp), shape = tile) {
                Text("Details")
            }
        }
    }
}

/** Box art for a shelf. Held upright, three fill the width. */
@Composable
internal fun coverWidth(rail: Boolean) = if (rail) 136.dp else ((androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp.dp - 44.dp) / 3).coerceIn(100.dp, 160.dp)

@Composable
internal fun ShelfCover(game: dev.porthub.store.LibraryGame, width: androidx.compose.ui.unit.Dp, name: Boolean, modifier: Modifier, open: () -> Unit) =
    Column(modifier.width(width).focusRing(tile).padding(2.dp).clip(tile).clickable(onClickLabel = "Open", onClick = open).semantics(mergeDescendants = true) { if (!name) contentDescription = game.name }) {
        PortraitCover(game, Modifier.fillMaxWidth().aspectRatio(2f / 3f).clip(tile))
        if (name) Text(game.name, Modifier.padding(horizontal = 2.dp, vertical = 6.dp), maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyMedium)
    }

@Composable
private fun ShelfTile(r: Shown, modifier: Modifier, rail: Boolean, open: () -> Unit) = ShelfCover(r.game, coverWidth(rail), false, modifier, open)

@Composable
private fun Heading(title: String, action: (() -> Unit)?) = Row(
    (if (action != null) Modifier.focusRing().clip(tile).clickable(onClick = action) else Modifier).heightIn(min = 40.dp).padding(6.dp),
    verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
) {
    Text(title, style = SectionStyle)
    if (action != null) Icon(Icons.Outlined.ChevronRight, null, Modifier.size(18.dp))
}

/** Says that this PortHub is an early build. */
@Composable
private fun PreviewMark() {
    if (PortHubApp.services.updater.preview) Text("PREVIEW", Modifier.padding(top = 2.dp), color = MaterialTheme.colorScheme.primary, fontSize = 10.sp, fontWeight = FontWeight.Bold, lineHeight = 11.sp)
}

@Composable
internal fun Wordmark(width: Int) {
    val accent = MaterialTheme.colorScheme.primary
    Canvas(Modifier.width(width.dp).aspectRatio(41f / 7).semantics { contentDescription = "PortHub" }) {
        val unit = size.width / 41
        listOf(
            listOf(30,17,17,30,16,16,16), listOf(0,0,14,17,17,17,14),
            listOf(0,0,22,25,16,16,16), listOf(8,8,30,8,8,9,6),
            listOf(17,17,17,31,17,17,17), listOf(0,0,17,17,17,19,13),
            listOf(16,16,30,17,17,17,30),
        ).forEachIndexed { i, glyph ->
            glyph.forEachIndexed { y, row ->
                for (x in 0..4) if (row and (16 shr x) != 0) {
                    drawRect(if (i < 4) Color.White else accent,
                        Offset((6 * i + x) * unit, y * unit), Size(unit + .5f, unit + .5f))
                }
            }
        }
    }
}

@Composable
internal fun Orbit(modifier: Modifier) {
    Canvas(modifier.clip(RoundedCornerShape(16.dp))) {
        val radius = min(size.width * .31f, size.height * 1.18f)
        val center = Offset(size.width * .81f, size.height + radius * .35f)
        drawCircle(Brush.radialGradient(listOf(Color(0xFF7333D2), Color.Transparent), center, radius * 1.36f),
            radius * 1.36f, center)
        for (ring in 0..34) {
            val distance = radius * (1 - ring * .018f)
            for (j in 0..160) {
                val t = (j + ring * .25f) * PI / 160
                val p = center - Offset(cos(t).toFloat(), sin(t).toFloat()) * distance
                if (p.y > size.height) continue
                drawCircle(Color(0xFFD4ABFF).copy(alpha = .9f - ring * .025f), radius * .006f, p)
            }
        }
        for (j in 0..52) {
            val t = j * PI / 52
            drawCircle(Color.White, 1.dp.toPx(), center - Offset(cos(t).toFloat(), sin(t).toFloat()) * radius * 1.22f)
        }
    }
}
