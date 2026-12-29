package dev.porthub.ui

import dev.porthub.setup.Readiness
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class HeroActionTest {
    @Test fun historyDoesNotOverrideAnIncompleteOrChangedInstall() {
        for (played in listOf(0L, 100L)) {
            assertEquals(HeroAction.FINISH, heroAction(Readiness.UNFINISHED, played))
            assertEquals(HeroAction.REVIEW, heroAction(Readiness.REPLACED, played))
            assertEquals(HeroAction.REVIEW, heroAction(Readiness.NOT_INSTALLED, played))
        }
        assertFalse(HeroAction.PROGRESS.launch)
        assertFalse(HeroAction.FINISH.launch)
        assertFalse(HeroAction.REVIEW.launch)
    }

    @Test fun firstLaunchAndReturningPlayers() {
        assertEquals(HeroAction.READY, heroAction(Readiness.READY, 0))
        assertEquals(HeroAction.CONTINUE, heroAction(Readiness.READY, 100))
        assertEquals(HeroAction.FINISH, heroAction(Readiness.STEPS_LEFT, 0))
        assertTrue(heroAction(Readiness.STEPS_LEFT, 100).launch)
        assertEquals(HeroAction.INSTALLED, heroAction(Readiness.UNKNOWN, 0))
        assertTrue(HeroAction.INSTALLED.launch)
    }
}
