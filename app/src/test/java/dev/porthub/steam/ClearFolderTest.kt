package dev.porthub.steam

import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class ClearFolderTest {
    @get:Rule val tmp = TemporaryFolder()

    @Test fun onlyAnEmptyFolderInTheWayOfAFileGoes() {
        val game = tmp.newFolder("game")
        for (d in listOf("master.dat", "data/critter.dat", "full")) File(game, d).mkdirs()
        File(game, "full/a.txt").writeText("a"); File(game, "file.txt").writeText("b"); tmp.newFolder("outside")
        SteamDownloads.clearFolders(game, listOf("master.dat", "data/critter.dat", "full", "file.txt", "../outside", "", "missing"))
        assertEquals(listOf("data", "file.txt", "full"), game.list()!!.sorted())
        assertEquals(0, File(game, "data").list()!!.size)
        assertEquals(listOf("game", "outside"), tmp.root.list()!!.sorted())
    }
}
