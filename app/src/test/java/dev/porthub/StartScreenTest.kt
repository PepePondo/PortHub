package dev.porthub

import org.junit.Assert.assertEquals
import org.junit.Test

class StartScreenTest {
    @Test fun aFreshInstallStartsWithTheGuide() = assertEquals(StartScreen.SETUP, StartScreen.first(setupDone = false, hasGames = false))

    @Test fun withoutAnAccountTheLibraryOpensOnceTheGuideIsDone() = assertEquals(StartScreen.LIBRARY, StartScreen.first(setupDone = true, hasGames = false))

    @Test fun anUpdateDoesNotShowTheGuideToSomeoneWithGames() = assertEquals(StartScreen.LIBRARY, StartScreen.first(setupDone = false, hasGames = true))

    @Test fun skippingTheGuideNeverLeadsToTheAccounts() {
        assertEquals(StartScreen.LIBRARY, StartScreen.afterSetup(addGames = false))
        assertEquals(StartScreen.ACCOUNTS, StartScreen.afterSetup(addGames = true))
    }
}
