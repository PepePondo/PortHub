package dev.porthub.diagnostics

import dev.porthub.builds.BuildRecord
import dev.porthub.touch.TouchProfile
import dev.porthub.touch.TouchSettings

/** What's around a game that often explains a problem with it, in words for a report: its controls and its files. */
object Around {
    /** Every button a gamepad can have, by Android's number. */
    private val BUTTONS = listOf(
        96 to "A", 97 to "B", 98 to "C", 99 to "X", 100 to "Y", 101 to "Z", 102 to "L1", 103 to "R1", 104 to "L2", 105 to "R2", 106 to "THUMBL", 107 to "THUMBR", 108 to "START", 109 to "SELECT", 110 to "MODE",
        19 to "UP", 20 to "DOWN", 21 to "LEFT", 22 to "RIGHT",
    ) + (1..16).map { 187 + it to "$it" }
    val KEYS = BUTTONS.map { it.first }.toIntArray()

    /**
     * A controller by its maker's and model's numbers, never its name, which can be a person's. The buttons and axes tell whether this
     * Android knows the model: one it doesn't know has numbered buttons, or its triggers and right stick on other axes, and games mix them up.
     * [has]: which of [KEYS] it has.
     */
    fun pad(vendor: Int, product: Int, has: BooleanArray, axes: List<String>): String =
        "%04x:%04x".format(vendor, product) + ", buttons: " + BUTTONS.filterIndexed { i, _ -> has.getOrElse(i) { false } }.joinToString(" ") { it.second }.ifEmpty { "none" } +
            ", axes: " + axes.distinct().sorted().joinToString(" ").ifEmpty { "none" }

    /** Which touch buttons a game shows. A layout's name goes along only when it's one of PortHub's own. */
    fun touch(t: TouchSettings): String {
        if (!t.on) return "Touch buttons: off"
        val p = t.profile()
        val name = if (TouchProfile.presets().any { it.name == p.name }) p.name else "the player's own layout"
        return "Touch buttons: $name, ${p.controls.size} controls" + if (t.hideWithPad) ", hidden while a controller is connected" else ", also shown with a controller"
    }

    /** Which files the game was set up from: a version that differs from the one PortHub was tested with explains many failures. */
    fun files(r: BuildRecord, store: String, tested: Boolean?): String {
        val b = r.build
        return listOfNotNull(
            "Game files: " + (if (r.request.local) "the player's own" else "from $store") + ", ${r.request.platform.label}" + r.request.arch?.let { " $it-bit" }.orEmpty(),
            b.version?.let { "version $it" }, b.buildId?.takeIf { it != b.version }?.let { "build $it" }, r.request.branch?.takeIf { it != "public" }?.let { "branch $it" },
            b.files.takeIf { it.isNotEmpty() }?.let { f -> "${f.size} files, ${f.sumOf { it.size } shr 20} MB" },
            when (tested) { true -> "same code as a tested version"; false -> "not a tested version"; null -> null },
            b.manifests.takeIf { it.isNotEmpty() }?.entries?.take(8)?.joinToString(prefix = "manifests ") { "${it.key}=${it.value}" },
        ).joinToString(", ")
    }

    /** When the app was installed: a game PortHub built before a fix came out doesn't have it yet, whatever PortHub's own version is. */
    fun installed(at: Long): String = ", installed " + java.text.SimpleDateFormat("yyyy-MM-dd", java.util.Locale.ROOT).format(java.util.Date(at))

    /** Android's name for how hot the device is (PowerManager.getCurrentThermalStatus). A hot one slows games down. */
    fun heat(status: Int): String = listOf("normal", "light", "moderate", "severe", "critical", "emergency", "shutdown").getOrElse(status) { "$status" }
}
