package dev.porthub.ui

import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import org.junit.Assert.assertEquals
import org.junit.Assert.assertSame
import org.junit.Test

class ActivityTasksTest {
    private val game = LibraryGame(Store.STEAM, "70", "Half-Life")

    @Test fun pausedAloneStillShowsOnHome() {
        val paused = Task(game.name, "Paused", game)
        val tasks = Tasks(emptyList(), emptyList(), emptyList(), paused = listOf(paused))
        assertEquals(1, tasks.count)
        assertEquals("1 paused", tasks.summary)
        assertSame(paused, tasks.firstGame)
    }

    @Test fun attentionComesFirstAndCompletedGamesDoNotCount() {
        val waiting = Task("Waiting", "", game)
        val done = Task("Done", "", game)
        val tasks = Tasks(
            active = listOf(Task("Active", "", game)),
            attention = listOf(Task("No game", ""), waiting),
            recent = listOf(done),
            queued = listOf(Task("Queued", "", game)),
            paused = listOf(Task("Paused", "", game)),
        )
        assertEquals(5, tasks.count)
        assertSame(waiting, tasks.firstGame)
        val history = Tasks(emptyList(), emptyList(), listOf(done))
        assertEquals(0, history.count)
        assertSame(done, history.firstGame)
    }
}
