package dev.porthub.store

import dev.porthub.ports.DataSpec
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class PlacedFilesTest {
    @get:Rule val tmp = TemporaryFolder()
    private fun put(path: String) = File(tmp.root, path).apply { parentFile!!.mkdirs(); writeText("x") }
    private fun found(paths: List<String>, spec: DataSpec = DataSpec(mode = "shared"), keep: List<File> = emptyList()) =
        PlacedFiles.find(tmp.root, PlacedFiles.names(paths, spec), keep).map { it.relativeTo(tmp.root).invariantSeparatorsPath }.toSet()

    @Test fun onlyTheGamesOwnFilesAreFound() {
        put("koa.exe"); put("data/patch_0.pak"); put("saves/1.sav"); put("port.log")
        assertEquals(setOf("koa.exe", "data/patch_0.pak"), found(listOf("koa.exe", "Data\\patch_0.pak", "data/not_there.pak")))
    }

    @Test fun theGameMayHaveBeenDeeperInTheDownload() {
        put("data/a.pak")
        assertEquals(setOf("data/a.pak"), found(listOf("Game/Windows/data/a.pak")))
    }

    @Test fun renamedAndPackedFilesCount() {
        put("game.droid"); put("levels.zip"); put("levels2.zip.part")
        assertEquals(
            setOf("game.droid", "levels.zip", "levels2.zip.part"),
            found(listOf("data.win"), DataSpec(mode = "shared", rename = mapOf("data.win" to "game.droid"), pack = mapOf("levels" to "levels.zip", "levels2" to "levels2.zip"))),
        )
    }

    @Test fun filesOfMovedFoldersCount() {
        put("res/data/a.res"); put("res/data/other.res")
        assertEquals(
            setOf("res/data/a.res"),
            found(listOf("res/pc/hd/data/a.res"), DataSpec(mode = "shared", folders = mapOf("res/pc/hd/data" to "res/data"))),
        )
    }

    @Test fun savesStayEvenWithAGameFilesName() {
        put("save/options.ini"); put("options.ini")
        assertEquals(setOf("options.ini"), found(listOf("save/options.ini", "options.ini"), keep = listOf(File(tmp.root, "save"))))
        // A port that saves among the game's files: only names from the game's list go.
        put("slot1.sav")
        assertEquals(setOf("options.ini"), found(listOf("options.ini"), keep = listOf(tmp.root)))
    }

    @Test fun emptyFoldersGoAndOthersStay() {
        val game = put("data/deep/a.pak"); val save = put("saves/1.sav")
        PlacedFiles.delete(listOf(game), listOf(tmp.root))
        assertFalse(File(tmp.root, "data").exists())
        assertTrue(save.exists())
    }
}
