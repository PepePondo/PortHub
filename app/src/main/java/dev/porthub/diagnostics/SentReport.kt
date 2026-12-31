package dev.porthub.diagnostics

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

/** What a problem is about, for the gateway. The names never change. */
enum class ProblemType(val label: String) {
    SETUP("Setting it up"), CRASH("It crashes"), GRAPHICS("Graphics"), SOUND("Sound"), CONTROLS("Controls"), SAVES("Saves"), OTHER("Something else");
    val sent get() = name.lowercase()
}

/** An error or crash as the gateway takes it: one line, and the first lines of where it happened. */
data class Trouble(val error: String?, val stack: String? = null) {
    companion object {
        /** From a crash's text. Of a Java crash, the exception; of a native one, its signal and the calls. */
        fun of(text: String): Trouble {
            val lines = text.lines().map { it.trimEnd() }
            val at = lines.indexOfFirst { it.trimStart().startsWith("at ") }
            if (at > 0) {
                val from = (at - 1 downTo 0).takeWhile { lines[it].isNotBlank() }.minOrNull() ?: at
                return Trouble(lines[from].trim(), lines.drop(from).joinToString("\n"))
            }
            val calls = lines.indexOfFirst { it.trimStart().startsWith("#0") }
            // The thread's name can hold anything, and the calls say more.
            val error = lines.filter { it.startsWith("Signal: ") || it.startsWith("Message: ") }.ifEmpty { listOfNotNull(lines.firstOrNull { it.isNotBlank() }) }
            return Trouble(error.joinToString("; ") { it.trim() }.ifEmpty { null }, if (calls < 0) null else lines.drop(calls).joinToString("\n"))
        }
    }
}

/**
 * What a player can send about a game or PortHub: fields with a fixed meaning, and with a problem the [parts] of the report the player
 * left in, such as logs. The same form as in tools/gateway/src/report.js, which refuses anything else. Null fields aren't sent.
 */
@Serializable
data class SentReport(
    val v: Int, val consent: Int, val id: String, val kind: String, val port: String, val release: String, val app: String, val model: String, val android: String,
    val chip: String? = null, val gpu: String? = null, val driver: String? = null, val engine: String? = null,
    val result: String? = null, val smooth: String? = null, val problems: List<String>? = null,
    val type: String? = null, val abi: String? = null, val step: String? = null, val error: String? = null, val stack: String? = null,
    val words: String? = null,
    /** The report's parts by their id ([ReportPart.id]), cut to size. */
    val parts: Map<String, String>? = null,
) {
    fun json(): String = JSON.encodeToString(serializer(), this)

    companion object {
        /** Goes up when [dev.porthub.ui.ReportPage.SEND] tells players something else about sending: together with the gateway's own. */
        const val CONSENT = 2
        /** The gateway takes 48 KB. */
        const val MAX_BYTES = 48 * 1024 - 256
        /** The parts the gateway knows, with what's shown as their name and how many characters of each are sent at most. */
        val PARTS = linkedMapOf(
            "about" to ("About" to 2_000), "crash" to ("Crash" to 9_000), "runs" to ("How the game closed" to 9_000), "game" to ("The game's log" to 18_000),
            "log" to ("PortHub's log" to 12_000), "state" to ("Settings and state" to 3_000), "device" to ("Device" to 3_000),
        )
        private val JSON = Json { encodeDefaults = false; explicitNulls = false }

        private val NAMES = mapOf(
            "v" to "Form", "consent" to "Consent text", "id" to "Random id", "kind" to "Kind", "port" to "Port", "release" to "Port version", "app" to "PortHub", "model" to "Device",
            "android" to "Android", "chip" to "Chip", "gpu" to "Graphics chip", "driver" to "Graphics driver", "engine" to "Runs on", "result" to "How it runs", "smooth" to "How smooth",
            "problems" to "Problems", "type" to "About", "abi" to "CPU type", "step" to "Setup step", "error" to "Error", "stack" to "First lines of the crash", "words" to "What you wrote",
        )

        /** [json] for reading: every field that is sent, with nothing left out. Without [whole] the parts are only named, with their sizes. */
        fun readable(json: String, whole: Boolean = true): String = Json.parseToJsonElement(json).jsonObject.entries.joinToString("\n") { (name, value) ->
            if (value is JsonObject) return@joinToString value.entries.joinToString("\n") { (id, part) ->
                val text = part.jsonPrimitive.content
                "${PARTS[id]?.first ?: id}:" + if (whole) "\n$text" else " ${text.lines().size} lines"
            }
            if (name == "stack" && !whole) return@joinToString "${NAMES[name]}: ${value.jsonPrimitive.content.lines().size} lines"
            val text = if (value is JsonArray) value.joinToString { it.jsonPrimitive.content } else value.jsonPrimitive.content
            "${NAMES[name] ?: name}:${if ('\n' in text) "\n" else " "}$text"
        }
    }
}

/** What PortHub knows for a [SentReport] before the player has said what it's about. */
data class SendFacts(
    val port: String, val release: String, val app: String, val model: String, val android: String, val chip: String? = null, val gpu: String? = null, val driver: String? = null,
    /** How it runs. Null: this is about a problem. */
    val play: PlayReport? = null,
    val engine: String? = null, val abi: String = "arm64-v8a",
    /** The setup step that failed, and its error. */
    val step: String? = null, val setup: String? = null,
    val crash: Trouble? = null,
    /** How it ended when that wasn't a crash as far as Android knows ([GameRuns.oddEnd]). Only for a player who says it crashes. */
    val oddEnd: Trouble? = null,
) {
    /** What the problem probably is. The player can change it. */
    val guess: ProblemType? get() = when { step != null -> ProblemType.SETUP; crash != null -> ProblemType.CRASH; else -> null }

    /**
     * What to ask a player who wrote nothing about a problem of this [type]. Null when PortHub knows an error, which says enough: logs
     * alone don't show a wrong picture, a missing sound or a button that does something else.
     */
    fun ask(type: ProblemType?, words: String): String? = if (play != null || words.isNotBlank()) null else when (type) {
        null -> null
        ProblemType.SETUP -> if (setup != null) null else "What did you press, and where did it stop?"
        ProblemType.CRASH -> if (crash != null) null else "When does it close: at the start, or after doing something? Does it happen every time?"
        ProblemType.GRAPHICS -> "What looks wrong, and where in the game? Is it always there?"
        ProblemType.SOUND -> "What is missing or wrong: music, voices, effects, or all of it?"
        ProblemType.CONTROLS -> "Do you use touch or a controller, and which one? What did you press, and what happened?"
        ProblemType.SAVES -> "What happened to the save, and what did you do before that?"
        ProblemType.OTHER -> "What happened, and what did you expect?"
    }

    /**
     * The report as it's shown and sent. Setup errors and crashes have fields of their own only in a report about them: those tell the
     * gateway which reports are about the same problem. [parts]: what goes with it, whatever it's about.
     */
    fun report(id: String, words: String, type: ProblemType?, parts: List<ReportPart> = emptyList()): SentReport {
        val crash = (crash ?: oddEnd).takeIf { play == null && type == ProblemType.CRASH }
        val setup = play == null && type == ProblemType.SETUP
        var r = SentReport(
            v = SentReport.CONSENT, consent = SentReport.CONSENT, id = id, kind = if (play != null) "play" else "problem", port = port, release = line(release, 100) ?: "not known", app = line(app, 30) ?: "not known",
            model = line(model, 100) ?: "not known", android = line(android, 20) ?: "not known", chip = line(chip, 60), gpu = line(gpu, 100), driver = line(driver, 100), engine = line(engine, 60),
            result = play?.result?.name, smooth = play?.smooth?.name, problems = play?.problems?.map { it.name }?.ifEmpty { null },
            type = if (play == null) (type ?: ProblemType.OTHER).sent else null, abi = if (play == null) abi else null,
            step = if (setup) line(step, 60) else null, error = line(if (setup) this.setup else crash?.error, 500), stack = text(crash?.stack, 6_000, whole = true), words = text(words, ReportDraft.MAX_WORDS),
            parts = if (play != null) null else SentReport.PARTS.entries.mapNotNull { (part, about) ->
                parts.firstOrNull { it.id == part }?.let { text(middleOut(it.text, about.second), about.second) }?.let { part to it }
            }.toMap().ifEmpty { null },
        )
        // Letters outside English take more room, so the limits on length alone don't keep it small enough.
        while (r.json().toByteArray().size > SentReport.MAX_BYTES) r = when {
            // The logs first: they're the longest.
            r.parts?.values.orEmpty().any { it.length > SHORTEST } -> r.copy(parts = r.parts!!.maxBy { it.value.length }.let { (part, text) -> r.parts!! + (part to middleOut(text, text.length * 4 / 5)) })
            r.stack != null -> r.copy(stack = r.stack!!.lines().let { l -> l.take(l.size * 3 / 4) }.joinToString("\n").ifEmpty { null })
            else -> r.copy(words = text(r.words, r.words!!.length * 9 / 10))
        }
        return r
    }

    internal companion object {
        /** Parts aren't made shorter than this. */
        private const val SHORTEST = 1_000

        /**
         * [text] in at most [most] characters. Of a longer one the start and the end stay, in whole lines: a log begins with what the game runs
         * on, and ends with what went wrong.
         */
        fun middleOut(text: String, most: Int): String {
            if (text.length <= most) return text
            val room = most - 40
            val start = text.take(room / 4).let { if ('\n' in it) it.substringBeforeLast('\n') else "" }
            val end = text.takeLast(room - start.length).let { if ('\n' in it) it.substringAfter('\n') else it }
            val left = (text.count { it == '\n' } - start.count { it == '\n' } - end.count { it == '\n' } - if (start.isEmpty()) 0 else 1).coerceAtLeast(1)
            return "$start\n[$left ${if (left == 1) "line" else "lines"} left out]\n$end".trim()
        }

        /** Characters that hide text or turn its direction: the gateway takes them out too, and what's shown is what's sent. */
        private val HIDDEN = Regex("[\\u0000-\\u0008\\u000b-\\u001f\\u007f-\\u009f\\u200b-\\u200f\\u2028-\\u202e\\u2060-\\u2069\\ufeff]")

        /** [whole]: ends with a whole line. */
        private fun text(s: String?, most: Int, whole: Boolean = false): String? {
            val clean = ReportCleaner.clean(s.orEmpty().replace("\r\n", "\n").replace('\r', '\n').replace(HIDDEN, "")).trim()
            if (clean.length <= most) return clean.ifEmpty { null }
            val cut = clean.take(if (clean[most - 1].isHighSurrogate()) most - 1 else most)
            return (if (whole && '\n' in cut) cut.substringBeforeLast('\n') else cut).trim().ifEmpty { null }
        }

        private fun line(s: String?, most: Int) = text(s.orEmpty().replace(Regex("\\s+"), " "), most)
    }
}
