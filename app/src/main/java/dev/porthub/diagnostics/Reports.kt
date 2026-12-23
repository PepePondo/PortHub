package dev.porthub.diagnostics

import dev.porthub.ports.PortJson
import kotlinx.serialization.Serializable
import java.io.File
import java.util.UUID

/** One part of a report the player looks through. [required] parts can't be left out: without them the rest says nothing. */
data class ReportPart(val id: String, val title: String, val text: String, val required: Boolean = false)

/**
 * A report before the player has gone through it. [about]: the game, or PortHub itself.
 * [play]: it says how a game runs, instead of what went wrong. Those never become GitHub issues.
 */
data class ReportDraft(val about: String, val parts: List<ReportPart>, val made: Long = System.currentTimeMillis(), val play: Boolean = false) {
    /** Exactly what leaves PortHub: [words] from the player, then the parts that aren't in [without]. Nothing is added after this. */
    fun text(words: String, without: Set<String>): String = ReportCleaner.clean(
        (listOfNotNull(words.trim().take(MAX_WORDS).ifEmpty { null }?.let { (if (play) "Note" else "What happened") + ":\n$it" }) + kept(without).map { "${it.title}:\n${it.text.trim()}" }).joinToString("\n\n")
    )

    fun kept(without: Set<String>) = parts.filter { it.text.isNotBlank() && (it.required || it.id !in without) }

    companion object { const val MAX_WORDS = 4_000 }
}

/** A report the player has gone through. [text] is what they saw, and never changes afterwards. */
@Serializable
data class KeptReport(
    /** Sent along, so a report that arrives twice counts once. */
    val id: String, val about: String, val made: Long, val text: String,
    /** The player said it may be sent. Without this it only stays on the device. */
    val approved: Boolean = false, val sent: Boolean = false, val tries: Int = 0, val nextTry: Long = 0, val problem: String? = null,
    /** See [ReportDraft.play]. */
    val play: Boolean = false,
)

/** Sends one report. There is none yet: PortHub has no server to send reports to, so nothing is ever sent. */
fun interface ReportSender {
    sealed interface Answer {
        data object Taken : Answer
        /** [afterMs]: how long the server asked to wait, if it said. */
        data class Later(val afterMs: Long? = null) : Answer
        data class Refused(val why: String) : Answer
    }
    suspend fun send(report: KeptReport): Answer
}

/** The reports the player made: at most [MAX], for seven days. One file each, in PortHub's private storage. */
class ReportQueue(private val dir: File, private val now: () -> Long = System::currentTimeMillis, private val chance: () -> Double = Math::random) {
    private fun file(id: String) = File(dir, "${UUID.fromString(id)}.json")

    /** Newest first. Old ones, and files that can't be read, are deleted on the way. */
    @Synchronized fun all(): List<KeptReport> {
        val found = dir.listFiles().orEmpty().filter { it.name.endsWith(".json") }.mapNotNull { f ->
            runCatching { PortJson.decodeFromString(KeptReport.serializer(), f.readText()) }.getOrNull().also { if (it == null) f.delete() }
        }.sortedByDescending { it.made }
        val (keep, drop) = found.withIndex().partition { (i, r) -> i < MAX && now() - r.made <= KEEP_MS }
        drop.forEach { file(it.value.id).delete() }
        return keep.map { it.value }
    }

    @Synchronized fun keep(about: String, text: String, play: Boolean = false): KeptReport =
        KeptReport(UUID.randomUUID().toString(), about, now(), text, play = play).also { write(it); all() }

    @Synchronized fun delete(id: String) { file(id).delete() }

    /** The player agrees to send [id], or takes that back. */
    @Synchronized fun approve(id: String, yes: Boolean) = change(id) { it.copy(approved = yes, tries = 0, nextTry = 0, problem = null) }

    /** Sends what the player approved and is due. Returns when to call again, or null when nothing waits. */
    suspend fun send(by: ReportSender): Long? {
        for (r in all().filter { it.waits && it.nextTry <= now() }) {
            // Deleted or taken back while an earlier one was being sent.
            if (all().none { it.id == r.id && it.waits }) continue
            val answer = try { by.send(r) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { ReportSender.Answer.Later() }
            change(r.id) {
                when (answer) {
                    ReportSender.Answer.Taken -> it.copy(sent = true, problem = null)
                    is ReportSender.Answer.Refused -> it.copy(approved = false, problem = answer.why)
                    is ReportSender.Answer.Later -> it.copy(tries = it.tries + 1, nextTry = now() + maxOf(answer.afterMs?.coerceAtMost(KEEP_MS) ?: 0, wait(it.tries)))
                }
            }
        }
        return all().filter { it.waits }.minOfOrNull { it.nextTry }
    }

    private val KeptReport.waits get() = approved && !sent

    /** Twice as long after every try, up to six hours, and never the same for every device at once. */
    private fun wait(tries: Int): Long = ((60_000L shl tries.coerceAtMost(9)).coerceAtMost(6 * 3_600_000L) * (0.5 + chance() / 2)).toLong()

    @Synchronized private fun change(id: String, how: (KeptReport) -> KeptReport) {
        val r = file(id).takeIf { it.isFile }?.let { runCatching { PortJson.decodeFromString(KeptReport.serializer(), it.readText()) }.getOrNull() } ?: return
        write(how(r))
    }

    private fun write(r: KeptReport) {
        dir.mkdirs()
        val part = File(dir, "${r.id}.part")
        part.writeText(PortJson.encodeToString(KeptReport.serializer(), r))
        java.nio.file.Files.move(part.toPath(), file(r.id).toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING)
    }

    companion object {
        const val MAX = 20
        const val KEEP_MS = 7 * 86_400_000L
    }
}

/** A new issue on GitHub with the start of a report filled in. The page's address can't hold a whole one, so the player pastes that. */
object IssueLink {
    private const val MAX = 6_000

    fun of(about: String, text: String): String {
        val note = "\n\n(The whole report is copied. Paste it here.)"
        val start = "https://github.com/PepePondo/PortHub/issues/new?title=" + enc("$about: ") + "&body="
        // Whole lines, as many as fit.
        val lines = text.lines(); var n = 0; var size = start.length + enc(note).length
        while (n < lines.size && size + enc(lines[n] + "\n").length <= MAX) size += enc(lines[n++] + "\n").length
        return start + enc(lines.take(n).joinToString("\n") + if (n < lines.size) note else "")
    }

    private fun enc(s: String) = java.net.URLEncoder.encode(s, "UTF-8").replace("+", "%20")
}

/** How a crash report's text is laid out: a line with the version and the device, the crash, then what PortHub logged before it. */
object CrashText {
    const val LOG = "\n\nPortHub's log before that:\n"

    /** The crash without its first line, and the log, if there is one. */
    fun split(report: String): Pair<String, String?> {
        val why = report.substringBefore(LOG)
        return why.substringAfter('\n').ifBlank { why } to report.substringAfter(LOG, "").ifBlank { null }
    }
}
