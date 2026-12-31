package dev.porthub.backup

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch

/** Output and exit code of a finished process. */
data class ProcessResult(val output: String, val exit: Int)

/**
 * Runs a command line by line, for long-running tools like hactool:
 *  - cancelling the calling coroutine kills the process;
 *  - if it prints nothing for [idleLimitMs] it is killed and this throws IllegalStateException, unless it's still at work:
 *    then only after [quietLimitMs] (the same time by default);
 *  - otherwise returns its output (stderr merged; capped at [maxOutput] chars) and exit code.
 */
object ProcessRunner {
    suspend fun run(
        command: List<String>,
        env: Map<String, String> = emptyMap(),
        idleLimitMs: Long,
        pollMs: Long = 30_000,
        maxOutput: Int = 200_000,
        quietLimitMs: Long = idleLimitMs,
        cpuTime: (Process) -> Long? = ::cpuTicks,
        onLine: (String) -> Unit = {},
    ): ProcessResult = coroutineScope {
        val pb = ProcessBuilder(command).redirectErrorStream(true)
        pb.environment().putAll(env)
        val p = pb.start()
        val watch = Watch()
        // A separate coroutine, so it can kill the process while this one is blocked reading its output.
        val watcher = launch(Dispatchers.IO) {
            try {
                var used = 0L
                var lastWork = watch.lastOutput
                while (true) {
                    delay(pollMs)
                    val now = System.currentTimeMillis()
                    if (quietLimitMs > idleLimitMs) cpuTime(p)?.let {
                        if (it - used >= WORK_TICKS) { used = it; lastWork = now }
                    }
                    if (now - watch.lastOutput > quietLimitMs || now - maxOf(watch.lastOutput, lastWork) > idleLimitMs) {
                        watch.idleKilled = true
                        p.destroyForcibly()
                    }
                }
            } finally {
                if (p.isAlive) p.destroyForcibly()
            }
        }
        val sb = StringBuilder()
        try {
            p.inputStream.bufferedReader().useLines { lines ->
                lines.forEach { line ->
                    watch.lastOutput = System.currentTimeMillis()
                    if (sb.length < maxOutput) sb.appendLine(line)
                    onLine(line)
                }
            }
        } catch (_: java.io.IOException) {
            // The stream closes under us when the process is killed; the checks below say why.
        }
        val exit = p.waitFor()
        watcher.cancel()
        coroutineContext.ensureActive() // cancelled: stop here with a CancellationException
        check(!watch.idleKilled) { "stopped responding (no output for ${(System.currentTimeMillis() - watch.lastOutput) / 1000} s), so it was stopped" }
        ProcessResult(sb.toString(), exit)
    }

    /** A tenth of a second of processor time: a process that hangs uses less than that between two looks. */
    private const val WORK_TICKS = 10L

    /** The processor time [p] and the processes it started have used, in hundredths of a second, or null when Android doesn't say. */
    private fun cpuTicks(p: Process): Long? = PID.find(p.toString())?.let { cpuTicks(it.groupValues[1].toInt(), java.io.File("/proc")) }

    private val PID = Regex("""pid=(\d+)""")

    internal fun cpuTicks(pid: Int, proc: java.io.File): Long? {
        val parents = HashMap<Int, Int>()
        val ticks = HashMap<Int, Long>()
        for (dir in proc.listFiles().orEmpty()) {
            val id = dir.name.toIntOrNull() ?: continue
            // Its name, in brackets, may hold spaces. After that: state, parent, ..., utime, stime, and both of its ended children.
            val stat = try { java.io.File(dir, "stat").readText() } catch (_: java.io.IOException) { continue }
            val fields = stat.substringAfterLast(") ", "").split(' ')
            if (fields.size < 15) continue
            parents[id] = fields[1].toIntOrNull() ?: continue
            ticks[id] = fields.subList(11, 15).sumOf { it.toLongOrNull() ?: 0L }
        }
        if (pid !in ticks) return null
        return ticks.entries.sumOf { (id, t) ->
            if (generateSequence(id) { parents[it] }.take(8).any { it == pid }) t else 0L
        }
    }

    private class Watch {
        @Volatile var lastOutput = System.currentTimeMillis()
        @Volatile var idleKilled = false
    }
}
