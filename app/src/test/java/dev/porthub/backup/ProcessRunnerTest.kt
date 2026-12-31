package dev.porthub.backup

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.io.File

/** A stand-in for hactool, run as a child JVM: prints lines, sleeps, exits with a given code. */
object FakeTool {
    @JvmStatic
    fun main(args: Array<String>) {
        when (args[0]) {
            "ok" -> { println("Saving romfs/a.bin"); println("Saving romfs/b.bin"); System.out.flush(); System.exit(0) }
            "fail" -> { println("[WARN] Unable to read header"); System.out.flush(); System.exit(3) }
            "hang" -> { println("started"); System.out.flush(); Thread.sleep(120_000) }
        }
    }
}

class ProcessRunnerTest {
    private fun fake(mode: String): List<String> {
        val java = File(System.getProperty("java.home"), "bin/java").path
        return listOf(java, "-cp", System.getProperty("java.class.path"), FakeTool::class.java.name, mode)
    }

    @Test fun `returns output and exit code`() = runBlocking {
        val lines = mutableListOf<String>()
        val r = ProcessRunner.run(fake("ok"), idleLimitMs = 60_000, pollMs = 100) { lines += it }
        assertEquals(0, r.exit)
        assertEquals(listOf("Saving romfs/a.bin", "Saving romfs/b.bin"), lines)
        val failed = ProcessRunner.run(fake("fail"), idleLimitMs = 60_000, pollMs = 100)
        assertEquals(3, failed.exit)
        assertTrue(failed.output.contains("Unable to read header"))
    }

    @Test fun `cancelling kills the process promptly`() = runBlocking {
        val started = CompletableDeferred<Unit>()
        val job = async(Dispatchers.IO) {
            ProcessRunner.run(fake("hang"), idleLimitMs = 600_000, pollMs = 100) { started.complete(Unit) }
        }
        withTimeout(30_000) { started.await() }
        val t0 = System.currentTimeMillis()
        job.cancel()
        try {
            withTimeout(10_000) { job.await() }
            fail("expected cancellation")
        } catch (_: CancellationException) {
        }
        assertTrue("took ${System.currentTimeMillis() - t0} ms", System.currentTimeMillis() - t0 < 10_000)
    }

    @Test fun `a process that goes quiet is stopped`() = runBlocking {
        val t0 = System.currentTimeMillis()
        try {
            withTimeout(30_000) { ProcessRunner.run(fake("hang"), idleLimitMs = 1_500, pollMs = 100) }
            fail("expected the idle limit to stop it")
        } catch (e: IllegalStateException) {
            assertTrue(e.message!!, e.message!!.contains("stopped responding"))
        }
        assertTrue(System.currentTimeMillis() - t0 < 20_000)
    }

    private suspend fun stoppedAfter(quietLimitMs: Long, cpu: (Process) -> Long?): Long {
        val t0 = System.currentTimeMillis()
        try {
            withTimeout(30_000) { ProcessRunner.run(fake("hang"), idleLimitMs = 1_500, pollMs = 100, quietLimitMs = quietLimitMs, cpuTime = cpu) }
            fail("expected a limit to stop it")
        } catch (_: IllegalStateException) {
        }
        return System.currentTimeMillis() - t0
    }

    @Test fun `a quiet process that is still at work gets longer, but not for ever`() = runBlocking {
        var used = 0L
        val took = stoppedAfter(5_000) { used += 50; used }
        assertTrue("took $took ms", took in 5_000..20_000)
    }

    @Test fun `a quiet process that does nothing gets no longer`() = runBlocking {
        val took = stoppedAfter(25_000) { 40 }
        assertTrue("took $took ms", took < 15_000)
        assertTrue(stoppedAfter(25_000) { null } < 15_000)
    }

    @Test fun `counts the processor time of a process and those it started`() {
        val proc = java.nio.file.Files.createTempDirectory("proc").toFile()
        fun stat(pid: Int, parent: Int, vararg times: Int) = File(proc, "$pid").apply { mkdirs() }
            .resolve("stat").writeText("$pid (a (b) c) S $parent 1 1 0 -1 4 0 0 0 0 ${times.joinToString(" ")} 20 0 1 0 99\n")
        try {
            stat(10, 1, 100, 20, 3, 4); stat(11, 10, 50, 5, 0, 0); stat(12, 11, 7, 0, 0, 0); stat(13, 1, 9_000, 0, 0, 0)
            File(proc, "self").mkdirs(); File(proc, "14").mkdirs()
            assertEquals(127L + 55 + 7, ProcessRunner.cpuTicks(10, proc))
            assertEquals(null, ProcessRunner.cpuTicks(99, proc))
        } finally {
            proc.deleteRecursively()
        }
    }

    private val gb = 1L shl 30
    private val botw = 14_476_288_345L + 993_855_424L // base + update, as on the Retroid
    private fun plan(sharedFree: Long, privateFree: Long, same: Boolean) =
        SwitchConvert.planSpace(botw, sharedFree, privateFree, same)

    @Test fun `with an adopted SD card the temporary copy goes to internal storage`() {
        // Shared storage on the card has 20 GB free; the built-in drive has 61 GB.
        assertEquals(SwitchConvert.Companion.SpacePlan.Work(inPrivate = true), plan(20 * gb, 61 * gb, same = false))
    }

    @Test fun `the extracted game still has to fit on shared storage`() {
        // The Retroid as reported: 11 GB free on the card, 61 GB on the built-in drive.
        val p = plan(11 * gb, 61 * gb, same = false)
        assertTrue(p is SwitchConvert.Companion.SpacePlan.TooSmall)
        val msg = (p as SwitchConvert.Companion.SpacePlan.TooSmall).message
        assertTrue(msg, msg.contains("extracted game") && msg.contains("11.0 GB free") && msg.contains("internal storage, which has room"))
    }

    @Test fun `on one volume both copies have to fit`() {
        assertEquals(SwitchConvert.Companion.SpacePlan.Work(inPrivate = true), plan(40 * gb, 40 * gb, same = true))
        assertTrue(plan(25 * gb, 25 * gb, same = true) is SwitchConvert.Companion.SpacePlan.TooSmall)
    }

    @Test fun `with a full internal drive the temporary copy goes next to the dump`() {
        assertEquals(SwitchConvert.Companion.SpacePlan.Work(inPrivate = false), plan(40 * gb, 2 * gb, same = false))
    }
}
