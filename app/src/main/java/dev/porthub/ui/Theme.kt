package dev.porthub.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val Colors = darkColorScheme(
    primary = Color(0xFF66C0F4),
    onPrimary = Color(0xFF0B1A26),
    secondary = Color(0xFFA4D007),
    background = Color(0xFF101418),
    surface = Color(0xFF171D25),
    surfaceVariant = Color(0xFF1F2733),
    onSurfaceVariant = Color(0xFFB6C2CF),
)

@Composable
fun PortHubTheme(content: @Composable () -> Unit) = MaterialTheme(colorScheme = Colors, content = content)
