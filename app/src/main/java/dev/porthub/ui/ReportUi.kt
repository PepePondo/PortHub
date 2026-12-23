package dev.porthub.ui

import android.content.ClipData
import android.content.Intent
import android.net.Uri
import android.text.format.DateUtils
import android.text.format.Formatter
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.selection.toggleable
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.PortHubApp
import dev.porthub.diagnostics.IssueLink
import dev.porthub.diagnostics.KeptReport
import dev.porthub.diagnostics.ReportDraft
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

internal enum class ReportPage { MAIN, READ, GITHUB }

/** Goes through a report before anything is done with it. Shown over whatever screen is open. PortHub itself sends nothing. */
@Composable
fun ReportDialog() {
    val s = PortHubApp.services
    val draft by s.actions.reportDraft.collectAsStateWithLifecycle()
    val old by s.actions.openReport.collectAsStateWithLifecycle()
    draft?.let { d -> androidx.compose.runtime.key(d.made) { Review(d, null) { s.actions.closeReport() } } }
        ?: old?.let { r -> androidx.compose.runtime.key(r.id) { Review(ReportDraft(r.about, emptyList(), r.made, r.play), r) { s.actions.closeReport() } } }
}

@Composable
private fun Review(draft: ReportDraft, old: KeptReport?, close: () -> Unit) {
    val s = PortHubApp.services
    val ctx = LocalContext.current
    val clipboard = LocalClipboardManager.current
    val scope = rememberCoroutineScope()
    var words by rememberSaveable { mutableStateOf("") }
    var without by remember { mutableStateOf(emptySet<String>()) }
    var page by remember { mutableStateOf(ReportPage.MAIN) }
    var said by remember { mutableStateOf<String?>(null) }
    var kept by remember { mutableStateOf(old) }
    val text by produceState(old?.text, words, without) {
        if (old == null) { value = null; value = withContext(Dispatchers.Default) { draft.text(words, without) } }
    }

    /** Every way out keeps the same text, once. */
    fun use(done: suspend (String) -> String?) {
        val t = text ?: return
        scope.launch {
            said = try {
                if (kept?.text != t) kept = withContext(Dispatchers.IO) { s.reports.keep(draft.about, t, draft.play) }
                done(t)
            } catch (e: Exception) {
                if (e is kotlinx.coroutines.CancellationException) throw e
                e.message ?: "That didn't work"
            }
        }
    }
    // Each page has its own place, so the next one starts at its top.
    val scrolls = remember { ReportPage.entries.associateWith { androidx.compose.foundation.ScrollState(0) } }
    PanelDialog({ if (page == ReportPage.MAIN) close() else page = ReportPage.MAIN }, scrolls.getValue(page)) {
        when (page) {
            ReportPage.READ -> ReadContent(text.orEmpty()) { page = ReportPage.MAIN }
            ReportPage.GITHUB -> GitHubContent({
                page = ReportPage.MAIN
                use { t ->
                    clipboard.setText(AnnotatedString(t))
                    ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(IssueLink.of(draft.about, t))))
                    "The report is copied. Paste it into the issue on GitHub."
                }
            }) { page = ReportPage.MAIN }
            ReportPage.MAIN -> ReportContent(
                draft, words, { words = it.take(ReportDraft.MAX_WORDS) }, without, { id, on -> without = if (on) without - id else without + id },
                bytes = text?.toByteArray()?.size?.toLong(), said = said, old = old != null,
                onRead = { page = ReportPage.READ }, onGitHub = { page = ReportPage.GITHUB },
                onShare = {
                    use { t ->
                        val uri = withContext(Dispatchers.IO) { s.actions.shareableReport(t) }
                        val send = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_STREAM, uri).putExtra(Intent.EXTRA_SUBJECT, (if (draft.play) "How it runs: " else "PortHub report: ") + draft.about)
                            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                        send.clipData = ClipData.newRawUri(null, uri)
                        ctx.startActivity(Intent.createChooser(send, "Share the report")); null
                    }
                },
                onCopy = { use { t -> clipboard.setText(AnnotatedString(t)); "Copied" } },
                onSave = { use { t -> withContext(Dispatchers.IO) { s.actions.saveReport(draft.about, t) } } },
                onDelete = { old?.let { r -> scope.launch { withContext(Dispatchers.IO) { s.reports.delete(r.id) }; close() } } },
                onClose = close,
            )
        }
    }
}

@Composable
internal fun ReportContent(
    draft: ReportDraft, words: String, onWords: (String) -> Unit, without: Set<String>, onPart: (String, Boolean) -> Unit, bytes: Long?, said: String?, old: Boolean,
    onRead: () -> Unit, onGitHub: () -> Unit, onShare: () -> Unit, onCopy: () -> Unit, onSave: () -> Unit, onDelete: () -> Unit, onClose: () -> Unit,
) {
    val ctx = LocalContext.current
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Text(if (draft.play) "How it runs" else if (old) "Report" else "Report a problem", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
        Text(draft.about + if (old) " / ${dated(draft.made)}" else "", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
    }
    if (!old) {
        OutlinedTextField(words, onWords, Modifier.fillMaxWidth(), label = { Text(if (draft.play) "Anything to add? (optional)" else "What went wrong? (optional)") }, minLines = 2, maxLines = 6)
        GroupLabel("What's in it")
        Column {
            for (p in draft.parts) if (p.text.isNotBlank()) Row(
                Modifier.fillMaxWidth().focusRing(Corner, 2.dp).clip(Corner)
                    .toggleable(p.required || p.id !in without, enabled = !p.required, role = Role.Switch) { onPart(p.id, it) }
                    .heightIn(min = 52.dp).padding(horizontal = 8.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically,
            ) {
                Column(Modifier.weight(1f)) {
                    Text(p.title, fontWeight = FontWeight.SemiBold)
                    Text(if (p.required) "Always included" else Formatter.formatShortFileSize(ctx, p.text.toByteArray().size.toLong()), style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
                }
                if (!p.required) Switch(p.id !in without, null)
            }
        }
    }
    val ready = bytes != null
    PanelButton("Read the whole report" + (bytes?.let { "  (${Formatter.formatShortFileSize(ctx, it)})" } ?: ""), onRead, enabled = ready)
    Text(
        "PortHub sends nothing by itself. Account names, addresses and names of your own files are taken out, but read it before you share it.",
        style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle,
    )
    if (draft.play) Text("PortHub can't collect these yet. You can share it with whoever makes the port, and it stays on this device.", style = MaterialTheme.typography.bodySmall, color = PanelColors.subtle)
    else PanelButton("Open a GitHub issue", onGitHub, primary = true, enabled = ready)
    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        PanelButton("Share", onShare, Modifier.weight(1f), enabled = ready)
        PanelButton("Copy", onCopy, Modifier.weight(1f), enabled = ready)
        PanelButton("Save", onSave, Modifier.weight(1f), enabled = ready)
    }
    // Below the buttons, so that they stay where they are.
    said?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = PanelColors.good) }
    if (old) PanelButton("Delete this report", onDelete)
    PanelButton("Close", onClose)
}

@Composable
internal fun GitHubContent(onOpen: () -> Unit, onBack: () -> Unit) {
    Text("GitHub issues are public", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
    Text("Anyone can read what you post there, and copies can stay around after you delete it. You need a GitHub account.")
    Text("Your browser opens with the start of the report filled in. The whole report is copied, so you can paste it in. Nothing is posted until you submit it there.")
    PanelButton("Copy and open GitHub", onOpen, primary = true)
    PanelButton("Back", onBack)
}

/** The report in pieces a D-pad can step through. */
@Composable
internal fun ReadContent(text: String, onBack: () -> Unit) {
    val pieces = remember(text) { text.lines().chunked(8).map { it.joinToString("\n") } }
    Text("The whole report", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
    PanelButton("Back", onBack)
    LazyColumn(Modifier.fillMaxWidth().heightIn(max = 420.dp).background(PanelColors.item, Corner)) {
        items(pieces) {
            Text(it, Modifier.fillMaxWidth().focusRing(Corner, 2.dp).focusable().padding(horizontal = 10.dp, vertical = 2.dp), style = MaterialTheme.typography.bodySmall, fontFamily = FontFamily.Monospace)
        }
    }
}

private fun dated(ms: Long) = DateUtils.getRelativeTimeSpanString(ms, System.currentTimeMillis(), DateUtils.MINUTE_IN_MILLIS).toString()

/** The reports made lately, and a new one about PortHub itself. */
@Composable
internal fun ReportRows() {
    val s = PortHubApp.services
    val open by s.actions.openReport.collectAsStateWithLifecycle()
    val draft by s.actions.reportDraft.collectAsStateWithLifecycle()
    FlatRow("Report a problem with PortHub", "For a game, use the menu on its page") { s.actions.reviewAppReport() }
    val made by produceState(emptyList<KeptReport>(), open, draft) { value = withContext(Dispatchers.IO) { s.reports.all() } }
    for (r in made) FlatRow((if (r.play) "How it runs: " else "Report: ") + r.about, "Made ${dated(r.made)}. Kept on this device for 7 days") { s.actions.openReport(r) }
}
