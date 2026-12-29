package dev.porthub.touch

import dev.porthub.ports.GlobalTouchSync
import org.junit.Assert.assertEquals
import org.junit.Test

class TouchSyncTest {
    private val standards = setOf("s", "former")

    @Test fun inSyncNeedsNothing() {
        assertEquals(GlobalTouchSync.Action.NONE, GlobalTouchSync.decide("g", "g", "g", standards, false))
        assertEquals(GlobalTouchSync.Action.NONE, GlobalTouchSync.decide("g", null, "g", standards, false))
    }

    @Test fun editedInTheGameIsKeptAsThatGamesLayout() {
        assertEquals(GlobalTouchSync.Action.KEEP_LOCAL, GlobalTouchSync.decide("edited", "g", "g", standards, false))
        assertEquals(GlobalTouchSync.Action.KEEP_LOCAL, GlobalTouchSync.decide("edited", "g", "new", standards, true))
    }

    @Test fun untouchedCopyGetsTheGlobalPushed() {
        assertEquals(GlobalTouchSync.Action.PUSH_GLOBAL, GlobalTouchSync.decide("old", "old", "g", standards, false))
        assertEquals(GlobalTouchSync.Action.PUSH_GLOBAL, GlobalTouchSync.decide("s", null, "g", standards, false))
    }

    @Test fun customLayoutSurvivesGlobalChanges() {
        assertEquals(GlobalTouchSync.Action.KEEP_LOCAL, GlobalTouchSync.decide("custom", "custom", "new", standards, true))
        assertEquals(GlobalTouchSync.Action.NONE, GlobalTouchSync.decide("new", "custom", "new", standards, true))
    }

    @Test fun existingNonStandardLayoutIsTreatedAsCustomOnFirstSync() {
        assertEquals(GlobalTouchSync.Action.KEEP_LOCAL, GlobalTouchSync.decide("custom", null, "g", standards, false))
        assertEquals(GlobalTouchSync.Action.PUSH_GLOBAL, GlobalTouchSync.decide("s", null, "g", standards, false))
    }

    @Test fun anUnchangedGameGetsTheSharedLayout() {
        assertEquals("built with an earlier PortHub", GlobalTouchSync.Action.PUSH_GLOBAL, GlobalTouchSync.decide("former", null, "g", standards, false))
        assertEquals("installed again", GlobalTouchSync.Action.PUSH_GLOBAL, GlobalTouchSync.decide("s", "g", "g", standards, false))
    }
}
