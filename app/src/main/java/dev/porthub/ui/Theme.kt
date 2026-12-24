package dev.porthub.ui

import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LocalRippleConfiguration
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RippleConfiguration
import androidx.compose.material3.darkColorScheme
import androidx.compose.material.ripple.RippleAlpha
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.gestures.LocalBringIntoViewSpec
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

private val Colors = darkColorScheme(
    primary = Color(0xFFBD91FF),
    onPrimary = Color(0xFF1B092D),
    secondary = Color(0xFFA4D007),
    background = Color(0xFF0C0C10),
    surface = Color(0xFF17171E),
    surfaceVariant = Color(0xFF26252F),
    onSurfaceVariant = Color(0xFFC0BDCF),
    // Warnings are amber and failures red; blue ([PanelColors.notice]) only informs.
    tertiary = Color(0xFFEFBD65),
    error = Color(0xFFEF929F),
)

/**
 * Material's focus highlight is a faint 10% tint, easy to lose on a handheld held at arm's length: make the
 * focused button, menu item or list row stand out for D-pad users. Lavender, so it doesn't grey out what's under it.
 */
@OptIn(ExperimentalMaterial3Api::class)
private val HandheldRipple = RippleConfiguration(
    color = Color(0xFFD3B5FF),
    rippleAlpha = RippleAlpha(draggedAlpha = 0.16f, focusedAlpha = 0.22f, hoveredAlpha = 0.08f, pressedAlpha = 0.16f),
)

@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun PortHubTheme(content: @Composable () -> Unit) = MaterialTheme(colorScheme = Colors) {
    val room = with(LocalDensity.current) { RingRoom.toPx() }
    CompositionLocalProvider(
        LocalRippleConfiguration provides HandheldRipple, LocalBringIntoViewSpec provides remember(room) { RingScroll(room) }, content = content,
    )
}

/** Distances and sizes the screens share (V4 design, page 2). Text wraps or scrolls; controls never get smaller than [touch]. */
internal object Dim {
    val gap = 12.dp
    val gutter = 24.dp
    val portrait = 20.dp
    val touch = 48.dp
    val primary = 56.dp
    val row = 60.dp
    /** The widest a column of text or settings gets. */
    val column = 840.dp
}

/** Buttons, art and panels all have the same corners. */
internal val Corner = RoundedCornerShape(12.dp)
