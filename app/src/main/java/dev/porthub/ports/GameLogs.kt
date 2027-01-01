package dev.porthub.ports

import java.io.File

/** Finds what a game wrote about its own runs in its folder. PortHub's own runners use fixed names; other engines and ports have theirs. */
internal object GameLogs {
    private val desktop = "Logs/game.log" to "Logs/game.prev.log"
    private val ours = listOf("last-run.log" to "previous-run.log", desktop)

    /** DesktopBuilder puts Logs beside the recipe's game folder, independent of the store title. */
    fun desktopLog(root: File, before: Boolean = false) = File(root.parentFile, if (before) desktop.second else desktop.first)
    /** Where ports and engines usually put them. Only these are looked through: a game's folder can hold thousands of files. */
    private val folders = listOf("", "Logs", "logs", "log", "Saves", "Saves/Logs", "Saves/logs")
    private val name = Regex("""(?i).*\.log|(?:.*[_ -])?(?:log|output|crash|error|stderr|stdout)s?(?:[_ -].*)?\.txt|player\.txt""")

    /**
     * The log of the last run in one of [dirs], or with [before] of the one before it. An empty log says nothing, so it's passed over.
     * Of a game with names of its own the newest counts, and with [before] the one after that.
     */
    fun find(dirs: List<File>, before: Boolean = false, desktopRoot: File? = null): File? {
        if (desktopRoot != null) {
            desktopLog(desktopRoot, before).takeIf(::says)?.let { return it }
            desktopLog(desktopRoot, !before).takeIf(::says)?.let { return it }
        }
        for (dir in dirs) {
            for ((last, previous) in ours) File(dir, if (before) previous else last).takeIf(::says)?.let { return it }
        }
        val others = dirs.flatMap { dir -> folders.map { if (it.isEmpty()) dir else File(dir, it) } }.map { runCatching { it.canonicalFile }.getOrDefault(it) }.distinct()
            .flatMap { it.listFiles { f -> name.matches(f.name) }.orEmpty().toList() }.filter(::says).sortedByDescending { it.lastModified() }
        return if (before) others.getOrNull(1) ?: others.firstOrNull() else others.firstOrNull()
    }

    /**
     * What Android's own parts say about themselves while a game runs. A single video fills hundreds of lines with it, and the game's own words get
     * pushed out. The same goes for the Mac runner's list of plain properties it keeps for the game, and for
     * the steps of single draws the IL2CPP loader writes down.
     */
    private val chatter = Regex("^\\S+ \\S+ (?:[VDI]/(?:CCodec\\w*|MediaCodec\\w*|ReflectedParamUpdater|BufferPoolAccessor[\\d.]*|SurfaceUtils|GraphicsEnvironment|NetworkSecurityConfig|ApplicationLoaders|Gralloc\\d)|W/Codec2Client) *\\(.*|^\\w+: objc: .* (?:stored|read) as property$|^\\S+ \\S+ I/porthub-il2cpp *\\(.*\\[cbuf] trace .*")

    /** The end of [log] without that chatter. */
    fun tail(log: File): String = logTail(log).lineSequence().filterNot(chatter::matches).joinToString("\n")

    private fun says(f: File) = f.isFile && f.canRead() && f.length() > 0
}
