package dev.porthub.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.ports.FileAccess
import dev.porthub.vault.Browse
import dev.porthub.vault.Folders
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * PortHub's own way to choose a folder or zip. Android's picker can't be used with a controller: its D-pad doesn't reach "Use this folder".
 * It lists shared storage itself, so it needs file access; without it, it asks for that and offers Android's picker.
 */
@Composable
internal fun FileBrowser() {
    val imports = PortHubApp.services.imports
    val browse by imports.browse.collectAsStateWithLifecycle()
    browse?.let { FileBrowser(it, imports::chosen, imports::pickWithAndroid) { imports.browse.value = null } }
}

@Composable
private fun FileBrowser(browse: Browse, choose: (File) -> Unit, android: () -> Unit, close: () -> Unit) {
    val ctx = LocalContext.current
    var granted by remember { mutableStateOf(FileAccess.granted(ctx)) }
    LifecycleResumeEffect(Unit) { granted = FileAccess.granted(ctx); onPauseOrDispose {} }
    val what = if (browse.zip) "ZIP archive" else "folder"
    if (!granted) return PanelDialog(close, bottom = true) {
        val first = remember { FocusRequester() }
        FocusFirst(first)
        Text("Choose a $what with your controller", style = MaterialTheme.typography.titleLarge)
        Text("PortHub needs to see your files for that. Android calls it \"${FileAccess.label}\". Without it, you can use Android's own file picker, which needs the touchscreen.", color = PanelColors.subtle)
        SecondaryButton("Use Android's picker", onClick = android)
        PrimaryButton("Allow file access", Modifier.focusRequester(first)) { ctx.startActivity(FileAccess.settingsIntent(ctx)) }
    }

    val roots = remember { Folders.roots(ctx) }
    /** Where the player is; empty: the list of storages. */
    var at by rememberSaveable { mutableStateOf(roots.firstOrNull()?.second?.path.orEmpty()) }
    /** The folder just left by going up, which gets the focus back. */
    var from by rememberSaveable { mutableStateOf<String?>(null) }
    fun open(path: String) { from = null; at = path }
    fun up() {
        // The storages have their own buttons, so there's nothing above one.
        if (at.isEmpty() || roots.any { it.second.path == at }) return close()
        from = at
        at = File(at).parent.orEmpty()
    }
    PanelDialog({ up() }, rememberScrollState(), bottom = true, scrolls = false) {
        val shown by produceState<Pair<String, Folders.Listed>?>(null, at) { value = at to withContext(Dispatchers.IO) { Folders.list(at, browse.zip) } }
        val list = shown?.takeIf { it.first == at }?.second
        val root = roots.firstOrNull { at == it.second.path || at.startsWith(it.second.path + "/") }
        Text("Choose a $what", style = MaterialTheme.typography.titleLarge)
        // One press to the other storage, from any folder.
        if (root != null && roots.size > 1) Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            roots.forEachIndexed { i, r ->
                FilterChip(
                    r == root, { open(r.second.path) }, { Text(r.first, maxLines = 1) }, Modifier.focusRing(RoundedCornerShape(8.dp)),
                    leadingIcon = { Icon(if (i == 0) Icons.Outlined.PhoneAndroid else Icons.Outlined.SdCard, null, Modifier.size(18.dp)) },
                )
            }
        }
        Text(
            if (root == null) "Where is it?" else ("Current location: " + root.first + at.removePrefix(root.second.path).replace("/", " / ")),
            style = MaterialTheme.typography.bodyMedium, color = PanelColors.subtle, maxLines = 2, overflow = TextOverflow.StartEllipsis,
        )
        key(at) {
            val first = remember { FocusRequester() }
            // Sideways it's above the list: below it, a controller would have to pass every folder.
            val wide = androidx.compose.ui.platform.LocalConfiguration.current.let { it.screenWidthDp > it.screenHeightDp }
            val use: @Composable () -> Unit = {
                if (!browse.zip && root != null && at != root.second.path && list?.readable == true)
                    // By name: the folder the player is in, not the one the ring is on.
                    PrimaryButton("Use \"${File(at).name}\" folder", if (list.folders.isEmpty()) Modifier.focusRequester(first) else Modifier) { choose(File(at)) }
            }
            if (wide) use()
            Column(Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(vertical = 6.dp)) {
                if (root == null) FocusFirst(first)
                if (root == null) roots.forEachIndexed { i, (name, dir) ->
                    val here = if (from == null) i == 0 else dir.path == from
                    IconRow(if (i == 0) Icons.Outlined.PhoneAndroid else Icons.Outlined.SdCard, name, "%.1f GB free".format(dir.usableSpace / 1e9), if (here) Modifier.focusRequester(first) else Modifier) { open(dir.path) }
                } else if (list == null) LinearProgressIndicator(Modifier.fillMaxWidth())
                else {
                    FocusFirst(first)
                    val target = list.folders.indexOfFirst { it.path == from }.takeIf { it >= 0 }
                    if (at != root.second.path) IconRow(Icons.Outlined.ArrowUpward, "Parent folder", null, tint = PanelColors.subtle) { up() }
                    val none = list.folders.isEmpty() && list.zips.isEmpty()
                    if (none) Text(if (list.readable) (if (browse.zip) "No folders or ZIP archives in here." else "No folders in here.") else "Android doesn't let apps look in here.", Modifier.padding(10.dp), color = PanelColors.subtle)
                    list.zips.forEachIndexed { i, f ->
                        IconRow(Icons.Outlined.FolderZip, f.name, size(f.length()), if (i == 0 && target == null) Modifier.focusRequester(first) else Modifier, MaterialTheme.colorScheme.primary) { choose(f) }
                    }
                    list.folders.forEachIndexed { i, f ->
                        val here = if (target != null) i == target else i == 0 && list.zips.isEmpty()
                        IconRow(Icons.Outlined.Folder, f.name, null, if (here) Modifier.focusRequester(first) else Modifier) { open(f.path) }
                    }
                }
            }
            if (!wide) use()
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            LinkText("Cancel", arrow = false, onClick = close)
            LinkText("Use Android's picker", arrow = false, onClick = android)
        }
    }
}

private fun size(bytes: Long) = when { bytes >= 1_000_000_000 -> "%.1f GB".format(bytes / 1e9); bytes >= 1_000_000 -> "${bytes / 1_000_000} MB"; else -> "under 1 MB" }
