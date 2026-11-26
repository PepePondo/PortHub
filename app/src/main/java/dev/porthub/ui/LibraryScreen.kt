package dev.porthub.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AccountCircle
import androidx.compose.material.icons.filled.Add
import android.widget.Toast
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.launch
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.AssistChip
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.FilterList
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Card
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import coil.compose.AsyncImage
import dev.porthub.PortHubApp
import dev.porthub.ports.Offers
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import dev.porthub.store.Systems

/**
 * [ports]: installers PortHub can set up for this copy, as its game page offers them (hand-written recipes that
 * aren't "unavailable", plus catalog ports with an APK). A store game doesn't count ports of a console release,
 * which need the console copy. [recipes]: how many of them are hand-written. [automatic]: one sets it up all the way.
 */
private data class LibRow(val game: LibraryGame, val ports: Int, val recipes: Int, val automatic: Boolean = false)

/** Kept outside the screen so the tab, search and filter survive opening a game and coming back. */
private object LibraryFilters {
    val onlyPorts = mutableStateOf(true)
    val store = mutableStateOf<Store?>(null)
    val query = mutableStateOf("")
    /** Console filter inside the Consoles tab ("n64", "switch"), or null for all. */
    val system = mutableStateOf<String?>(null)
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LibraryScreen(onOpen: (String) -> Unit, onAccounts: () -> Unit) {
    val s = PortHubApp.services
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    val library by s.library.collectAsStateWithLifecycle()
    val loading by s.libraryLoading.collectAsStateWithLifecycle()
    val catalogPorts by s.catalog.ports.collectAsStateWithLifecycle()
    var onlyPorts by LibraryFilters.onlyPorts
    var storeFilter by LibraryFilters.store
    var query by LibraryFilters.query
    var systemFilter by LibraryFilters.system
    var systemMenu by remember { mutableStateOf(false) }

    val rows = remember(library, catalogPorts) {
        library.map { g ->
            val offers = Offers.forGame(g, s.recipes, s.catalog.matchesFor(g.name))
            val handWritten = offers.recipes.filter { it.unavailable == null }
            val installable = handWritten + offers.generic.mapNotNull { dev.porthub.Actions.genericRecipe(it, g) }
            LibRow(g, installable.size, handWritten.size, automatic = installable.any { it.automatic })
        }
    }
    val stores = remember(library) { library.map { it.store }.distinct().sorted() }
    val systems = remember(library) {
        val present = library.filter { it.store == Store.BACKUP }.mapNotNull { it.meta["system"] }.toSet()
        Systems.all.map { it.code }.filter { it in present }
    }
    val shown = rows
        .filter { storeFilter == null || it.game.store == storeFilter }
        // Ports without a backup yet only show in the Consoles tab.
        .filter { !it.game.isPlaceholder || storeFilter == Store.BACKUP }
        .filter { storeFilter != Store.BACKUP || systemFilter == null || it.game.meta["system"] == systemFilter }
        .filter { !onlyPorts || it.ports > 0 }
        .filter { query.isBlank() || it.game.name.contains(query, ignoreCase = true) }
        .sortedWith(compareByDescending<LibRow> { it.automatic }.thenByDescending { it.recipes }.thenByDescending { it.ports })

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Your library") },
                actions = {
                    IconButton(onClick = s::refreshAll) { Icon(Icons.Default.Refresh, "Refresh") }
                    IconButton(onClick = onAccounts) { Icon(Icons.Default.AccountCircle, "Accounts") }
                },
            )
        },
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize()) {
            OutlinedTextField(
                query, { query = it }, singleLine = true, placeholder = { Text("Search") },
                modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp),
            )
            Row(
                Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 16.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                FilterChip(selected = onlyPorts, onClick = { onlyPorts = !onlyPorts }, label = { Text("Has a port") })
                if (stores.size > 1) {
                    FilterChip(selected = storeFilter == null, onClick = { storeFilter = null }, label = { Text("All stores") })
                    stores.forEach { st ->
                        val label = if (st == Store.BACKUP && storeFilter == st && systemFilter != null) {
                            "${st.label} · ${Systems.label(systemFilter)}"
                        } else st.label
                        FilterChip(selected = storeFilter == st, onClick = { storeFilter = st }, label = { Text(label) })
                        if (st == Store.BACKUP && storeFilter == st) Box {
                            IconButton(onClick = { systemMenu = true }) {
                                Icon(Icons.Default.FilterList, "Filter by console")
                            }
                            DropdownMenu(expanded = systemMenu, onDismissRequest = { systemMenu = false }) {
                                DropdownMenuItem(
                                    text = { Text("All consoles") },
                                    onClick = { systemFilter = null; systemMenu = false },
                                    trailingIcon = { if (systemFilter == null) Icon(Icons.Default.Check, null) },
                                )
                                systems.forEach { sys ->
                                    DropdownMenuItem(
                                        text = { Text(Systems.label(sys)) },
                                        onClick = { systemFilter = sys; systemMenu = false },
                                        trailingIcon = { if (systemFilter == sys) Icon(Icons.Default.Check, null) },
                                    )
                                }
                            }
                        }
                    }
                }
            }
            Text(
                "${rows.count { !it.game.isPlaceholder }} games · ${rows.count { !it.game.isPlaceholder && it.ports > 0 }} with Android ports · " +
                    "${catalogPorts.size} ports in catalog",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
            )
            if (loading && library.isNotEmpty()) {
                LinearProgressIndicator(Modifier.fillMaxWidth().padding(horizontal = 16.dp))
            }
            if (loading && library.isEmpty()) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        CircularProgressIndicator()
                        Text("Reading your libraries…", Modifier.padding(top = 12.dp))
                    }
                }
            } else {
                LazyVerticalGrid(
                    columns = GridCells.Adaptive(160.dp),
                    contentPadding = PaddingValues(12.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    items(shown, key = { it.game.key }) { r -> GameCard(r, onClick = { onOpen(r.game.key) }) }
                }
            }
        }
    }
}

@Composable
fun StoreBadge(store: Store, modifier: Modifier = Modifier, label: String = store.label) {
    val color = when (store) {
        Store.STEAM -> Color(0xFF1B2838)
        Store.GOG -> Color(0xFF6C2BD9)
        Store.EPIC -> Color(0xFF2A2A2A)
        Store.BACKUP -> Color(0xFF00695C)
    }
    Text(
        label,
        style = MaterialTheme.typography.labelSmall,
        color = Color.White,
        modifier = modifier.background(color, RoundedCornerShape(4.dp)).padding(horizontal = 6.dp, vertical = 2.dp),
    )
}

@Composable
private fun GameCard(r: LibRow, onClick: () -> Unit) {
    Card(Modifier.fillMaxWidth().clickable(onClick = onClick)) {
        Box {
            Cover(r.game, Modifier.fillMaxWidth().aspectRatio(460f / 215f))
            StoreBadge(r.game.store, Modifier.padding(4.dp), r.game.badge)
        }
        Column(Modifier.padding(horizontal = 8.dp, vertical = 6.dp)) {
            Text(r.game.name, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            val info = listOfNotNull(
                // "One-tap" only where PortHub really does it all; otherwise its steps guide the rest.
                when {
                    r.automatic -> "One-tap setup"
                    r.ports > 0 -> "Guided setup"
                    else -> null
                },
                (if (r.ports == 1) "1 port" else "${r.ports} ports").takeIf { r.ports > 1 },
            ).joinToString(" · ")
            Text(
                info.ifEmpty { " " },
                style = MaterialTheme.typography.labelSmall,
                color = if (r.automatic) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

/** The game's art, or its name on a coloured panel when no store or catalog image exists. */
@Composable
fun Cover(game: dev.porthub.store.LibraryGame, modifier: Modifier = Modifier) {
    val bg = Color(Systems.get(game.meta["system"])?.color ?: 0xFF2E3440)
    if (game.imageUrl != null) {
        // Console box art is mostly portrait, so show all of it on the console colour instead of cropping
        // (Switch eShop banners are already wide).
        val fit = game.store == Store.BACKUP && game.meta["system"] != "switch"
        AsyncImage(
            model = game.imageUrl, contentDescription = null,
            contentScale = if (fit) ContentScale.Fit else ContentScale.Crop,
            modifier = if (fit) modifier.background(bg) else modifier,
        )
        return
    }
    Box(modifier.background(bg), contentAlignment = Alignment.Center) {
        Text(
            game.name,
            style = MaterialTheme.typography.titleMedium,
            color = Color.White,
            textAlign = androidx.compose.ui.text.style.TextAlign.Center,
            maxLines = 3,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp),
        )
    }
}
