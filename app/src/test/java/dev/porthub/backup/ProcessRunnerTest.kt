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

    @Test fun `conversion asks for twice the dump size plus headroom`() {
        val gb = 1L shl 30
        val mb = 1L shl 20
        assertEquals(2 * 8 * gb + 8 * gb / 10 + 512 * mb, SwitchConvert.spaceNeeded(8 * gb, 0))
        assertEquals(SwitchConvert.spaceNeeded(9 * gb, 0), SwitchConvert.spaceNeeded(8 * gb, gb))
    }
}
