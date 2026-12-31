package dev.porthub.diagnostics

import dev.porthub.builds.BuildRecord
import dev.porthub.builds.BuildRequest
import dev.porthub.builds.FileEntry
import dev.porthub.builds.StoreBuild
import dev.porthub.store.Store
import dev.porthub.builds.StoreProductRef
import dev.porthub.touch.TouchSettings
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class AroundTest {
    @Test fun aControllerAndroidDoesNotKnowCanBeTold() {
        fun has(vararg keys: Int) = BooleanArray(Around.KEYS.size) { Around.KEYS[it] in keys }
        assertEquals("054c:0ce6, buttons: A B, axes: RX X Y", Around.pad(0x54c, 0xce6, has(96, 97), listOf("X", "Y", "RX", "X")))
        assertEquals("054c:0ce6, buttons: 1 16, axes: none", Around.pad(0x54c, 0xce6, has(188, 203), emptyList()))
    }

    @Test fun aLayoutsOwnNameStaysOnTheDevice() {
        val t = TouchSettings.standard()
        assertTrue(Around.touch(t), "Standard gamepad" in Around.touch(t))
        t.profile().name = "Sam's layout"
        assertFalse("Sam" in Around.touch(t)); assertTrue("own layout" in Around.touch(t))
        t.on = false
        assertEquals("Touch buttons: off", Around.touch(t))
    }

    @Test fun theFilesSayWhichVersionTheyAre() {
        val build = StoreBuild(buildId = "77", version = "1.0.4", manifests = mapOf("2142792" to "8333"), files = listOf(FileEntry("a", 3L shl 20), FileEntry("b", 1L shl 20)))
        val request = BuildRequest(StoreProductRef(Store.STEAM, "2142790"), branch = "beta")
        val said = Around.files(BuildRecord.of(request, build, "account hash"), "Steam", false)
        assertEquals("Game files: from Steam, ${request.platform.label}, version 1.0.4, build 77, branch beta, 2 files, 4 MB, not a tested version, manifests 2142792=8333", said)
        assertTrue(Around.files(BuildRecord.of(request.copy(local = true), StoreBuild(), null), "Steam", null).startsWith("Game files: the player's own, "))
    }

    @Test fun onlyAReportThatSaysNothingIsAskedFor() {
        val facts = SendFacts("some-game", "v1", "1", "Pocket", "13")
        for (type in ProblemType.entries) { assertNotNull(facts.ask(type, " ")); assertNull(facts.ask(type, "it closes")) }
        assertNull(facts.ask(null, ""))
        assertNull(facts.copy(setup = "no room").ask(ProblemType.SETUP, "")); assertNull(facts.copy(crash = Trouble("boom")).ask(ProblemType.CRASH, ""))
        assertNotNull(facts.copy(crash = Trouble("boom")).ask(ProblemType.GRAPHICS, ""))
    }
}
