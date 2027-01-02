package dev.porthub.store

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class DownloadHomeTest {
    @get:Rule val temp = TemporaryFolder()

    @Test fun otherVolumeMustBeAvailableAndUnused() {
        val internal = temp.newFolder("internal")
        val card = temp.newFolder("card")
        val game = LibraryGame(Store.STEAM, "123", "Test")
        val first = File(internal, "steam/123")
        val second = File(card, "steam/123")
        assertEquals(card, GameFiles.alternative(game, first, internal, card))
        assertEquals(internal, GameFiles.alternative(game, second, internal, card))
        assertNull(GameFiles.alternative(game, first, internal, null))
        assertNull(GameFiles.alternative(game, first, internal, internal))
        assertNull(GameFiles.alternative(game, first, internal, File(card, "gone")))
        assertTrue(second.mkdirs())
        File(second, "partial").writeText("keep")
        assertNull(GameFiles.alternative(game, first, internal, card))
        assertEquals("keep", File(second, "partial").readText())
    }

    @Test fun internalOnlyAndNonStoreSourcesCannotSwitch() {
        val internal = temp.newFolder("internal")
        val card = temp.newFolder("card")
        for ((store, id) in listOf(Store.STEAM to "1145360", Store.BACKUP to "123", Store.EPIC to "../other")) {
            val game = LibraryGame(store, id, "Test")
            val dir = File(internal, "${store.name.lowercase()}/$id")
            assertNull(GameFiles.alternative(game, dir, internal, card))
        }
    }

    @Test fun aNewDownloadFollowsTheSwitch() {
        assertTrue(GameFiles.usesCard(null, preferCard = true) { false })
        assertFalse(GameFiles.usesCard(null, preferCard = false) { false })
    }

    @Test fun anOlderDownloadInInternalStorageStaysThere() = assertFalse(GameFiles.usesCard(null, preferCard = true) { true })

    @Test fun aPlacedDownloadIgnoresTheSwitch() {
        assertTrue(GameFiles.usesCard("card", preferCard = false) { false })
        assertFalse(GameFiles.usesCard("internal", preferCard = true) { false })
    }

    @Test fun aGameOfManyFilesGoesToInternalStorageWhenThereIsRoom() {
        val room = GameFiles.MANY_FILES_ROOM
        assertTrue(GameFiles.avoidsCard(manyFiles = true, downloaded = false, internalFree = room))
        assertFalse(GameFiles.avoidsCard(manyFiles = true, downloaded = false, internalFree = room - 1))
        assertFalse(GameFiles.avoidsCard(manyFiles = true, downloaded = true, internalFree = room))
        assertFalse(GameFiles.avoidsCard(manyFiles = false, downloaded = false, internalFree = room))
    }
}
