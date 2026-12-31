package dev.porthub.bridge

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class OpenGameTest {
    @Test fun `look up the process that started the game and accept older markers`() {
        org.junit.Assert.assertEquals(21443, Starts.startingPid("21443"))
        for (legacy in listOf("", "-", "-1", "2147483648")) org.junit.Assert.assertEquals(0, Starts.startingPid(legacy))
    }

    @Test fun `a process Android started ahead of time isn't an open game`() = assertFalse(BridgeProvider.open(400, 0))

    @Test fun `a game in the background is open`() = assertTrue(BridgeProvider.open(400, 1))

    @Test fun `a game on screen is open`() = assertTrue(BridgeProvider.open(100, 1))

    @Test fun `a process that still does something is open`() = assertTrue(BridgeProvider.open(300, 0))

    @Test fun `it counts as open when Android doesn't say`() = assertTrue(BridgeProvider.open(400, -1))
}
