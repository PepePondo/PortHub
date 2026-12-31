package dev.porthub.ports

import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import kotlinx.serialization.Serializable
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * What each game's page offers, using the real recipes.json and extra_ports.json plus a trimmed snapshot of
 * the OpenPortsGames catalog (src/test/resources/catalog_sample.json). Each case is a wrong match that was
 * fixed once; these keep it from coming back.
 */
class OffersTest {
    @Serializable
    private data class PortsFile(val ports: List<CatalogPort> = emptyList())

    private val recipes = RecipeRepository(RecipeRepository.parse(File("src/main/assets/recipes.json").readText()))

    private val catalog: CatalogIndex = run {
        fun load(f: File) = PortJson.decodeFromString(PortsFile.serializer(), f.readText()).ports
        val sample = load(File(javaClass.classLoader!!.getResource("catalog_sample.json")!!.toURI()))
        val listed = sample.mapNotNull { it.githubRepo?.lowercase() }.toSet()
        // Same merge as Catalog.parse: the catalog's own entry wins over extra_ports.json.
        CatalogIndex(sample + load(File("src/main/assets/extra_ports.json")).filter { it.githubRepo?.lowercase() !in listed })
    }

    private fun steam(appId: Int, name: String) = LibraryGame(Store.STEAM, appId.toString(), name)
    private fun gog(name: String) = LibraryGame(Store.GOG, "1", name)
    private fun offers(g: LibraryGame) = Offers.forGame(g, recipes, catalog.matchesFor(g.name))
    private fun PortOffers.recipeIds() = recipes.map { it.id }.toSet()
    private fun PortOffers.genericIds() = generic.map { it.id }.toSet()
    private fun PortOffers.consoleIds() = consolePorts.map { it.id }.toSet()

    @Test fun `Steam DOOM is the 2016 game, so it gets no classic DOOM setup and the Switch port is a console port`() {
        val o = offers(steam(379720, "DOOM"))
        assertEquals(emptySet<String>(), o.recipeIds())
        assertEquals(emptySet<String>(), o.genericIds())
        assertEquals(setOf("doom-2016-android"), o.consoleIds())
    }

    @Test fun `Oblivion GOTY on Steam gets the Oblivion port, Remastered does not`() {
        assertTrue("oblivion-android" in offers(steam(22330, "The Elder Scrolls IV: Oblivion Game of the Year Edition (2009)")).recipeIds())
        val remastered = offers(steam(2623190, "The Elder Scrolls IV: Oblivion Remastered"))
        assertEquals(emptySet<String>(), remastered.recipeIds())
        assertFalse("x-ttom795-oblivion-android-the-elder-scrolls-iv-oblivion" in remastered.genericIds())
    }

    @Test fun `Oblivion GOTY on GOG matches by title`() {
        assertTrue("oblivion-android" in offers(gog("The Elder Scrolls IV: Oblivion Game of the Year Edition")).recipeIds())
    }

    @Test fun `Skyrim 2011 gets the Skyrim ports, Special Edition does not`() {
        assertTrue(offers(steam(72850, "The Elder Scrolls V: Skyrim")).recipeIds().containsAll(setOf("skyrim-android-ttom", "skyrim-androidborn")))
        val se = offers(steam(489830, "The Elder Scrolls V: Skyrim Special Edition"))
        assertEquals(emptySet<String>(), se.recipeIds())
        assertEquals(emptySet<String>(), se.genericIds())
    }

    @Test fun `a port the catalog lists twice isn't offered again when ours says it can't use this copy`() {
        val game = steam(409710, "BioShock Remastered")
        val twice = catalog.ports.first { it.githubRepo == "phys-winner/pc_decomp_bs1" }.copy(id = "bioshock-again", title = "BioShock (Android Classic Port)")
        val o = Offers.forGame(game, recipes, listOf(twice))
        assertEquals(setOf("bioshock-classic-steam"), o.recipeIds())
        assertEquals(emptySet<String>(), o.genericIds())
    }

    @Test fun `Tomb Raider 2013 is not offered OpenLara`() {
        val o = offers(steam(203160, "Tomb Raider"))
        assertEquals(emptySet<String>(), o.recipeIds())
        assertFalse("open-lara" in o.genericIds())
    }

    @Test fun `Steam's Need for Speed Most Wanted is the 2012 game`() {
        val o = offers(steam(1262560, "Need for Speed™ Most Wanted"))
        assertEquals(emptySet<String>(), o.recipeIds())
        assertEquals(emptySet<String>(), o.genericIds())
        assertTrue(o.consolePorts.isNotEmpty())
    }

    @Test fun `Call of Duty HQ is not offered the 2003 Call of Duty port`() {
        val o = offers(steam(1938090, "Call of Duty®"))
        assertFalse("callofrecomp" in o.recipeIds())
        assertFalse("call-of-duty-1-5-android" in o.genericIds())
    }

    @Test fun `GTA IV recomps are console ports for the Steam copy`() {
        val o = offers(steam(12210, "Grand Theft Auto IV: The Complete Edition"))
        assertEquals(emptySet<String>(), o.genericIds())
        assertTrue("gta-iv-liberty-recomp" in o.consoleIds())
    }

    @Test fun `Noita gets each store's own port`() {
        assertEquals(setOf("noitadroid-steam"), offers(steam(881100, "Noita")).recipeIds())
        assertEquals(setOf("noitadroid-gog"), offers(gog("Noita")).recipeIds())
        assertTrue(offers(steam(881100, "Noita")).recipes.all { it.unavailable == null })
    }

    @Test fun `Prison Architect gets PriDroid on Steam and GOG, each with its own sign-in`() {
        val onSteam = offers(steam(233450, "Prison Architect")).recipes.single()
        assertEquals("pridroid-steam", onSteam.id)
        assertEquals(null, onSteam.unavailable)
        // A launcher-only recipe with no Steam app ids (PriDroid signs in to GOG) still matches GOG copies.
        assertEquals(setOf("pridroid-gog"), offers(gog("Prison Architect")).recipeIds())
    }

    @Test fun `System Shock asks GOG for the version with loose files, and Steam for no version`() {
        val onGog = gog("System Shock: Enhanced Edition")
        val recipe = offers(onGog).recipes.single()
        assertEquals("1.1.8", recipe.buildRequest(onGog, "public").version)
        assertEquals(null, recipe.buildRequest(steam(410710, "System Shock: Enhanced Edition"), "public").version)
    }

    @Test fun `Linux recipes take GOG's Linux build but not Epic's Windows one, and are verified per store`() {
        val onGog = offers(gog("Darkwood")).recipes.single { it.id == "darkwood-unity" }
        assertEquals(null, onGog.unavailable)
        assertFalse("tested with Steam's copy only", onGog.verified)
        assertTrue(offers(steam(274520, "Darkwood")).recipes.single { it.id == "darkwood-unity" }.verified)
        assertTrue("tested with both", offers(gog("Enter the Gungeon")).recipes.single { it.id == "etg-unity" }.verified)
        val onEpic = offers(LibraryGame(Store.EPIC, "x", "Enter the Gungeon")).recipes.single { it.id == "etg-unity" }
        assertTrue("Linux" in onEpic.unavailable!!)
    }

    @Test fun `Launchers that download from Steam don't match a GOG copy`() {
        val o = offers(gog("Project Zomboid"))
        assertEquals(emptySet<String>(), o.recipeIds())
        assertEquals(emptySet<String>(), o.genericIds())
        assertEquals(setOf("zomdroid", "zomdroid-etonedemid", "zomdroid-liamelui"), offers(steam(108600, "Project Zomboid")).recipeIds())
    }

    @Test fun `Plants vs Zombies GOTY gets PvZ Portable plus the unavailable entries`() {
        val o = offers(steam(3590, "Plants vs. Zombies: Game of the Year"))
        assertEquals(setOf("pvz-portable", "pvz-dlc-edition", "pvz-fusion"), o.recipeIds())
        assertEquals(emptySet<String>(), o.genericIds())
    }

    @Test fun `Console backups only get the recipes the scanner matched, and console ports stay offered`() {
        val backup = LibraryGame(Store.BACKUP, "b1", "DOOM", meta = mapOf("system" to "switch", "recipes" to "xash3d-half-life"))
        val o = offers(backup)
        assertEquals(setOf("xash3d-half-life"), o.recipeIds())
        assertEquals(emptySet<String>(), o.consoleIds())
        assertTrue("doom-2016-android" in o.genericIds())
    }

    @Test fun `Title matching ignores edition labels but not sequel numbers`() {
        assertTrue(Catalog.sameGame("The Elder Scrolls III: Morrowind Game of the Year Edition", "The Elder Scrolls III: Morrowind"))
        assertTrue(Catalog.sameGame("Half-Life™", "Half-Life"))
        assertFalse(Catalog.sameGame("Forza Horizon 4", "Forza Horizon"))
        assertFalse(Catalog.sameGame("DOOM 3", "DOOM"))
        assertTrue(Catalog.sameGame("Final Fantasy VII", "Final Fantasy 7"))
        assertFalse(Catalog.sameGame("Mega Man X", "Mega Man 10"))
    }

    @Test fun `recipes json is well formed`() {
        val all = recipes.all
        assertEquals("duplicate recipe ids", all.size, all.map { it.id }.toSet().size)
        val modes = setOf("shared", "stage", "saf", "none", "source", "unity", "private")
        for (r in all) {
            assertTrue("${r.id}: unknown data.mode ${r.data.mode}", r.data.mode in modes)
            if (r.data.mode == "private") {
                val app = requireNotNull(OwnApp.of(r)) { "${r.id}: private mode without an entry in OwnApp" }
                assertEquals(app.packageName, r.apk.packageName)
                assertEquals(listOf(app.steamApp), r.steamAppIds)
                assertEquals("porthub", r.embed?.assetsDir)
            }
            if (r.data.mode == "unity") assertNotNull("${r.id}: unity mode without a unity block", r.unity)
            if (r.data.mode == "shared" || r.data.mode == "stage") assertFalse("${r.id}: no data.target", r.data.target.isNullOrBlank())
            r.unavailable?.let { assertTrue("${r.id}: blank unavailable reason", it.isNotBlank()) }
            if (r.unavailable == null && r.unity == null && r.desktop == null && r.godot == null) assertTrue("${r.id}: no APK source", r.apk.repo != null || r.apk.directUrl != null)  // Unity and macOS games are built on the device
            // The app compiles these as Kotlin (Java) regexes; a pattern that only works in Python would crash setup.
            for (p in listOf(r.apk.assetPattern) + r.apk.extraAssets) {
                runCatching { Regex(p) }.onFailure { throw AssertionError("${r.id}: pattern $p doesn't compile: ${it.message}") }
            }
        }
    }

    @Test fun `looking a title up finds the same ports as comparing it with every one`() {
        val names = catalog.ports.map { it.game } + catalog.ports.flatMap { p -> listOf("GOTY Edition", "Deluxe", "HD", "2", "Redux").map { "${p.game} $it" } } +
            listOf("", "HD", "Gold", "Doom", "Morrowind Game of the Year Edition", "Forza Horizon 4")
        val byGame = catalog.ports.groupBy { Catalog.normalize(it.game) }
        for (name in names) {
            val key = Catalog.normalize(name)
            val all = byGame[key] ?: byGame.entries.filter { Catalog.sameKey(key, it.key) }.flatMap { it.value }
            assertEquals(name, all, catalog.matchesFor(name))
        }
    }

    @Test fun `a library of thousands of games is matched quickly`() {
        // It ran on every change of a library and froze PortHub for seconds each time.
        val games = (1..5000).map { gog("Some Game of the Year $it Edition") }
        games.take(50).forEach { offers(it) }
        val start = System.nanoTime()
        games.forEach { offers(it) }
        val ms = (System.nanoTime() - start) / 1_000_000
        println("matched 5000 games in $ms ms")
        assertTrue("took $ms ms", ms < 2_000)
    }
}
