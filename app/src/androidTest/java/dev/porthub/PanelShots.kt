package dev.porthub

import android.app.Instrumentation
import android.content.Intent
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import dev.porthub.saves.SavePlan
import dev.porthub.ui.BackupsContent
import dev.porthub.ui.ConflictContent
import dev.porthub.ui.PanelBody
import dev.porthub.ui.PortHubTheme
import dev.porthub.ui.SyncContent
import dev.porthub.ui.SyncLabel
import java.io.File

/**
 * Shows the saves panels with made-up data, to compare them with the plan's pictures:
 * `am instrument -w -e panel sync|conflict|conflictoff|backups dev.porthub.test/dev.porthub.BridgeCheck`
 */
object PanelShots {
    fun show(i: Instrumentation, panel: String) {
        val activity = i.startActivitySync(Intent(i.targetContext, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as ComponentActivity
        i.runOnMainSync {
            activity.setContent { PortHubTheme { Box(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background), Alignment.Center) { Show(panel) } } }
        }
        Thread.sleep(15_000)
    }

    @Composable private fun Show(panel: String) {
        val now = System.currentTimeMillis(); val day = 86_400_000L
        val plan = SavePlan(null, true, emptyList(), emptyList(), 0, emptyList(), now - 3_600_000, now - day, 3, 128_000, 3, 124_000, false)
        Column(horizontalAlignment = Alignment.End) {
            SyncLabel(false) {}
            PanelBody {
                when (panel) {
                    "conflict" -> ConflictContent(plan, true) {}
                    "conflictoff" -> ConflictContent(plan, false) {}
                    "backups" -> BackupsContent("SilksongAndroid", listOf(File("2026-12-16 01-37-16 device")), true, {}, {})
                    else -> SyncContent("SilksongAndroid", now - day, true, false, null, {}, {}, {}, {})
                }
            }
        }
    }
}
