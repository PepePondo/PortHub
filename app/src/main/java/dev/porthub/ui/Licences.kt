package dev.porthub.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.animateScrollBy
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** One of the works PortHub ships, in assets/legal/index.json (made by tools/licences.py). [file]: its licence, among the assets. */
@Serializable
internal data class Licence(val name: String, val licence: String, val file: String) {
    companion object {
        fun parse(json: String): List<Licence> = Json.decodeFromString(json)
        /** Pieces small enough to be laid out one at a time: some of the texts have thousands of lines. */
        fun paragraphs(text: String) = text.split(Regex("\n\\s*\n")).filter { it.isNotBlank() }.map { it.trimEnd() }
    }
}

/** Everything PortHub contains, each with the full text of its licence. */
@Composable
internal fun LicencesPage() {
    val assets = LocalContext.current.assets
    val all by produceState(emptyList<Licence>()) {
        value = withContext(Dispatchers.IO) { Licence.parse(assets.open("legal/index.json").bufferedReader().use { it.readText() }) }
    }
    var reading by remember { mutableStateOf<Licence?>(null) }
    StatusLine("PortHub is made with these. The ports it installs are separate apps with licences of their own.")
    Column { for (l in all) FlatRow(l.name, l.licence) { reading = l } }
    reading?.let { LicenceDialog(it) { reading = null } }
}

@Composable
private fun LicenceDialog(licence: Licence, onClose: () -> Unit) = Dialog(onClose, DialogProperties(usePlatformDefaultWidth = false)) {
    val assets = LocalContext.current.assets
    val parts by produceState(emptyList<String>()) {
        value = withContext(Dispatchers.IO) { Licence.paragraphs(assets.open(licence.file).bufferedReader().use { it.readText() }) }
    }
    val list = rememberLazyListState()
    val scope = rememberCoroutineScope()
    val focus = remember { FocusRequester() }
    FocusFirst(focus)
    Column(
        Modifier.padding(16.dp).widthIn(max = 640.dp).fillMaxWidth().background(PanelColors.panel, RoundedCornerShape(18.dp)).padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text(licence.name, style = MaterialTheme.typography.titleLarge, color = Color.White)
        // Text has nothing to select, so Up and Down scroll it. At its end, Down goes on to the button.
        LazyColumn(
            Modifier.weight(1f, fill = false).fillMaxWidth().focusRequester(focus).onKeyEvent { e ->
                val by = when (e.key) {
                    Key.DirectionDown -> if (list.canScrollForward) 1 else 0
                    Key.DirectionUp -> if (list.canScrollBackward) -1 else 0
                    else -> 0
                }
                if (by == 0) return@onKeyEvent false
                if (e.type == KeyEventType.KeyDown) scope.launch { list.animateScrollBy(by * list.layoutInfo.viewportSize.height * 0.6f) }
                true
            }.focusable(),
            state = list, verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            items(parts) { Text(it, style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle) }
        }
        PanelButton("Close", onClose, Modifier.fillMaxWidth().heightIn(min = 54.dp), primary = true)
    }
}
