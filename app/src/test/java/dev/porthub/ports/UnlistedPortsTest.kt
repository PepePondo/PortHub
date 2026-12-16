package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Test

class UnlistedPortsTest {
    @Test
    fun aRepoPortHubDroppedStaysOutWhateverTheCatalogSays() {
        fun port(id: String, repo: String) = CatalogPort(id = id, sources = listOf("https://github.com/$repo"))
        val ports = listOf(port("slaytheamethyst", "ModinMobileSTS/SlayTheAmethystModded"), port("sts2", "Ekyso/StS2-Launcher"))
        assertEquals(listOf("sts2"), Catalog.withoutUnlisted(ports).map { it.id })
    }
}
