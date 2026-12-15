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
import dev.porthub.ui.GateLine
import dev.porthub.ui.PanelBody
import dev.porthub.ui.PortHubTheme
import dev.porthub.ui.AdvancedTab
import dev.porthub.ui.ModsTab
import dev.porthub.ui.OptionsTab
import dev.porthub.ui.SavesTab
import dev.porthub.ui.SettingsFrame
import dev.porthub.ui.SettingsTab
import dev.porthub.ports.ChoiceSpec
import dev.porthub.ports.OptionSpec
import dev.porthub.ports.OptionTab
import androidx.compose.ui.focus.FocusRequester
import dev.porthub.ui.SyncContent
import dev.porthub.ui.SyncLabel
import java.io.File

/**
 * Shows the saves panels with made-up data, to compare them with the plan's pictures:
 * `am instrument -w -e panel sync|open|unknown|conflict|conflictoff|backups|settings-graphics|settings-controls|settings-mods|settings-saves|settings-advanced dev.porthub.test/dev.porthub.BridgeCheck`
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
        if (panel.startsWith("settings")) return Settings(SettingsTab.valueOf(panel.substringAfter('-').uppercase()))
        Column(horizontalAlignment = Alignment.End) {
            SyncLabel(false) {}
            PanelBody {
                when (panel) {
                    "conflict" -> ConflictContent(plan, true) {}
                    "conflictoff" -> ConflictContent(plan, false) {}
                    "backups" -> BackupsContent("SilksongAndroid", listOf(File("2026-12-16 01-37-16 device")), true, {}, {})
                    "open" -> SyncContent("SilksongAndroid", now - day, true, true, null, { GateLine(Actions.SaveGate.OPEN, false) {} }, {}, {}, {}, {})
                    "unknown" -> SyncContent("SilksongAndroid", now - day, true, true, null, { GateLine(Actions.SaveGate.UNKNOWN, false) {} }, {}, {}, {}, {})
                    else -> SyncContent("SilksongAndroid", now - day, true, false, null, {}, {}, {}, {}, {})
                }
            }
        }
    }

    @Composable private fun Settings(tab: SettingsTab) {
        val choices = listOf(ChoiceSpec("a", "Automatic"), ChoiceSpec("b", "Off"))
        val options = listOf("Touch overlay", "Controller layout", "Vibration").map { OptionSpec(it, OptionTab.CONTROLS, it, "a", choices) }
        SettingsFrame("SilksongAndroid", listOf("SilksongAndroid"), {}, SettingsTab.entries, tab, {}, FocusRequester(), {}, if (tab == SettingsTab.CONTROLS) ({}) else null) {
            when (tab) {
                SettingsTab.MODS -> ModsTab(listOf("AutoMap", "Healthbar & Damage Show", "Completionist Map")) {}
                SettingsTab.SAVES -> SavesTab(false, {}, {}, {})
                SettingsTab.ADVANCED -> AdvancedTab(true, true, 61_000_000, emptyList(), {}, {}, {})
                SettingsTab.GRAPHICS -> {
                    val all = PortHubApp.services.recipes.all
                    OptionsTab(all.first { it.id == "darkwood-unity" }.settings!!.options, mapOf("resolution" to "720"), true, false, {}) { _, _ -> }
                }
                else -> OptionsTab(options, emptyMap(), true, false, {}) { _, _ -> }
            }
        }
    }
}
