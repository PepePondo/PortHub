package dev.porthub

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

class StartScreenTest {
    @Test fun aFreshInstallStartsWithTheGuide() = assertEquals(StartScreen.SETUP, StartScreen.first(setupDone = false, hasGames = false))

    @Test fun withoutAnAccountTheLibraryOpensOnceTheGuideIsDone() = assertEquals(StartScreen.LIBRARY, StartScreen.first(setupDone = true, hasGames = false))

    @Test fun anUpdateDoesNotShowTheGuideToSomeoneWithGames() = assertEquals(StartScreen.LIBRARY, StartScreen.first(setupDone = false, hasGames = true))

    @Test fun theGuideLeadsToAddGamesAndNeverToTheAccounts() {
        assertEquals(listOf("library", "add"), StartScreen.afterSetup(StartScreen.After.ADD))
        for (how in StartScreen.After.entries) assertFalse(StartScreen.ACCOUNTS in StartScreen.afterSetup(how))
        assertEquals(listOf("library"), StartScreen.afterSetup(StartScreen.After.SKIP))
    }

    @Test fun backReturnsToThePageItCameFrom() {
        var pages = StartScreen.afterSetup(StartScreen.After.ADD)
        for (next in listOf("accounts", "login:GOG")) pages = StartScreen.open(pages, next)
        pages = StartScreen.back(pages)
        assertEquals("accounts", pages.last())
        pages = StartScreen.back(pages)
        assertEquals("add", pages.last())
        pages = StartScreen.back(pages)
        assertEquals(listOf("library"), pages)
        assertEquals(listOf("library"), StartScreen.back(pages))
    }

    @Test fun anotherCopyOfAGameTakesItsPlace() {
        val pages = StartScreen.open(StartScreen.open(listOf("library"), "game:STEAM:1"), "game:GOG:2")
        assertEquals(listOf("library", "game:GOG:2"), pages)
        assertEquals(pages, StartScreen.open(pages, "game:GOG:2"))
    }
}
