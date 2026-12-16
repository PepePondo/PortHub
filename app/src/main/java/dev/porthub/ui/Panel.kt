package dev.porthub.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties

/** Colours and parts of PortHub's panels, after the plan's UI references (V7 pages 31 to 36). */
internal object PanelColors {
    val panel = Color(0xFF231F2C)
    val item = Color(0xFF362F42)
    val selected = Color(0xFF3F3253)
    val good = Color(0xFF9FD8AE)
    val subtle = Color(0xFFB4AEC2)
}

internal val PanelItemShape = RoundedCornerShape(10.dp)

@Composable
internal fun PanelDialog(onDismiss: () -> Unit, content: @Composable ColumnScope.() -> Unit) =
    Dialog(onDismiss, DialogProperties(usePlatformDefaultWidth = false)) { PanelBody(content) }

@Composable
internal fun PanelBody(content: @Composable ColumnScope.() -> Unit) = CompositionLocalProvider(LocalContentColor provides Color.White) {
    Column(
        Modifier.padding(16.dp).widthIn(max = 560.dp).fillMaxWidth().background(PanelColors.panel, RoundedCornerShape(18.dp))
            .verticalScroll(rememberScrollState()).padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp), content = content,
    )
}

/** A panel's full-width button with its label on the left. [primary]: the one the panel is for. */
@Composable
internal fun PanelButton(
    label: String, onClick: () -> Unit, modifier: Modifier = Modifier.fillMaxWidth(), primary: Boolean = false, enabled: Boolean = true,
) = Button(
    onClick, modifier.heightIn(min = 48.dp).focusRing(PanelItemShape), enabled = enabled, shape = PanelItemShape,
    contentPadding = PaddingValues(horizontal = 16.dp, vertical = 10.dp),
    colors = ButtonDefaults.buttonColors(
        containerColor = if (primary) MaterialTheme.colorScheme.primary else PanelColors.item,
        contentColor = if (primary) MaterialTheme.colorScheme.onPrimary else Color.White,
        disabledContainerColor = PanelColors.item.copy(alpha = 0.5f), disabledContentColor = Color.White.copy(alpha = 0.4f),
    ),
) { Text(label, Modifier.weight(1f), textAlign = TextAlign.Start, fontWeight = FontWeight.SemiBold) }
