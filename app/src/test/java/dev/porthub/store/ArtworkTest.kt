package dev.porthub.store

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class ArtworkTest {
    private val steam = Art(tall = listOf("s/library_600x900.jpg"), header = listOf("s/header.jpg"), wide = listOf("s/capsule.jpg"))
    private val gog = Art(tall = listOf("g/tall"), wide = listOf("g/wide"))
    private val epic = Art(tall = listOf("e/tall"), wide = listOf("e/wide"))

    @Test fun steamComesFirst() {
        val a = Artwork.merge(steam, gog, epic, "own")
        assertEquals(listOf("s/library_600x900.jpg", "g/tall", "e/tall"), a.tall.take(3))
        assertEquals("s/header.jpg", a.header.first())
        assertEquals("s/capsule.jpg", a.wide.first())
    }

    @Test fun closerShapeFillsIn() {
        val a = Artwork.merge(Art(), gog, epic, null)
        assertEquals("g/tall", a.tall.first())
        assertEquals("g/wide", a.header.first())
        assertEquals("e/wide", a.wide.first())
    }

    @Test fun steamsPaddedCoverComesAfterRealBoxArt() {
        val a = Artwork.merge(steam.copy(tall = listOf("s/portrait.png")), gog, null, null)
        assertEquals(listOf("g/tall", "s/portrait.png"), a.tall.take(2))
    }

    @Test fun readsSteamsAnswer() {
        val a = Artwork.parseSteam(Json.parseToJsonElement(
            """{"response":{"store_items":[{"appid":7,"assets":{"library_capsule":"ab/library_600x900.jpg","header":"header.jpg"}},{"appid":8}]}}""",
        ).jsonObject)
        assertEquals(setOf(7), a.keys)
        assertEquals("https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/7/ab/library_600x900.jpg", a[7]!!.tall.single())
        assertEquals(emptyList<String>(), a[7]!!.wide)
    }

    @Test fun matchesTitles() {
        fun best(t: String, vararg found: String) = Artwork.bestMatch(t, found.map { it to it })
        assertEquals("Heroes Of Might And Magic III", best("Heroes of Might and Magic® 3: Complete",
            "Heroes of Might and Magic III Remake", "Heroes Of Might And Magic III"))
        assertEquals("Beneath a Steel Sky (1994)", best("Beneath a Steel Sky", "Beneath a Steel Sky Prologue Comic", "Beneath a Steel Sky (1994)"))
        assertNull(best("Hotline Miami", "Hotline Miami 2: Wrong Number", "PAYDAY 2: Hotline Miami"))
        assertNull(best("Fallout", "Fallout 4", "Fallout: New Vegas"))
    }

    @Test fun searchesWithoutEditionLabels() {
        assertEquals("Heroes of Might and Magic 3", Artwork.searchTerm("Heroes of Might and Magic® 3: Complete"))
        assertEquals("Gold", Artwork.searchTerm("Gold"))
    }
}
