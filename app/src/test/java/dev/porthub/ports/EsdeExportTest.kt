package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class EsdeExportTest {
    private fun app(id: String, title: String, pkg: String, activity: String? = null) = EsdeExport.App(id, title, pkg, activity)

    @Test fun writesPackageNameOnly() {
        val list = EsdeExport.shortcuts(listOf(
            app("hades-vulkan", "Hades", "dev.porthub.hades"),
            app("blasphemous", "Blasphemous", "dev.porthub.blasphemous"),
        ))
        assertEquals(listOf("Hades.app", "Blasphemous.app"), list.map { it.fileName })
        assertEquals(listOf("dev.porthub.hades", "dev.porthub.blasphemous"), list.map { it.contents })
        assertTrue(list.none { it.contents.contains('\n') })
    }

    @Test fun activityIsAppendedWithSlash() {
        val one = EsdeExport.shortcuts(listOf(app("openjkdf2", "Star Wars Jedi Knight: Dark Forces II", "org.openjkdf2.app.porthub", "org.openjkdf2.app.PortHubLauncher"))).single()
        assertEquals("org.openjkdf2.app.porthub/org.openjkdf2.app.PortHubLauncher", one.contents)
        assertEquals("Star Wars Jedi Knight Dark Forces II.app", one.fileName)
    }

    @Test fun onlyStartActivitiesEsdeCanLaunchAloneAreDirect() {
        // No extras and no file-access prompt: ES-DE can start it as package/activity.
        assertEquals("org.openjkdf2.app.PortHubLauncher", EsdeExport.directActivity(StartSpec("org.openjkdf2.app.PortHubLauncher"), false))
        // A port started with extras (idTech4A's game=, Xash3D's gamedir=) would start wrong from ES-DE.
        assertNull(EsdeExport.directActivity(StartSpec("com.n0n3m4.DIII4A.GameLauncher", extras = mapOf("game" to "doom3")), true))
        // An activity that skips the port's file-access prompt is direct only once access was allowed.
        assertNull(EsdeExport.directActivity(StartSpec("su.xash.engine.XashActivity", needsFileAccess = true), false))
        assertEquals("su.xash.engine.XashActivity", EsdeExport.directActivity(StartSpec("su.xash.engine.XashActivity", extras = emptyMap(), needsFileAccess = true), true))
        assertNull(EsdeExport.directActivity(null, true))
    }

    @Test fun invalidFileCharactersBecomeSpaces() {
        val one = EsdeExport.shortcuts(listOf(app("a/b", "A/B: C?\n \"Game\"", "com.example.game"))).single()
        assertEquals("A B C Game.app", one.fileName)
    }

    @Test fun emptyTitleFallsBackToRecipeId() {
        val one = EsdeExport.shortcuts(listOf(app("my-port", "///", "com.example.game"))).single()
        assertEquals("my-port.app", one.fileName)
    }

    @Test fun duplicateTargetsAreExportedOnce() {
        val list = EsdeExport.shortcuts(listOf(
            app("celeste-android", "Celeste", "org.celesteandroid.celeste"),
            app("celeste-android-fork", "Celeste", "org.celesteandroid.celeste"),
        ))
        assertEquals(listOf("Celeste.app"), list.map { it.fileName })
        assertEquals(listOf("org.celesteandroid.celeste"), list.map { it.contents })
    }

    @Test fun sameGameTitleDifferentAppsGetStableSuffixes() {
        val list = EsdeExport.shortcuts(listOf(
            app("celeste-android", "Celeste", "org.celesteandroid.celeste"),
            app("celeste-other", "Celeste", "com.other.celeste"),
        ))
        assertEquals(listOf("Celeste.app", "Celeste (celeste-other).app"), list.map { it.fileName })
        assertEquals(listOf("org.celesteandroid.celeste", "com.other.celeste"), list.map { it.contents })
    }

    @Test fun skipsInvalidPackagesAndHandlesCaseInsensitiveNames() {
        val list = EsdeExport.shortcuts(listOf(
            app("bad", "No Package", " "),
            app("space", "Bad Package", "com.bad package"),
            app("one", "Game", "com.one.game"),
            app("two", "game", "com.two.game"),
        ))
        assertEquals(listOf("Game.app", "game (two).app"), list.map { it.fileName })
        assertEquals(listOf("com.one.game", "com.two.game"), list.map { it.contents })
    }

    @Test fun veryLongTitlesAreTruncatedByBytesNotCharacters() {
        // 100 three-byte characters are 300 bytes: the stem must stay within the byte limit, whole.
        val one = EsdeExport.shortcuts(listOf(app("cjk", "あ".repeat(100), "com.example.game"))).single()
        assertTrue(one.fileName.toByteArray(Charsets.UTF_8).size <= 124)
        assertEquals("あ".repeat(40) + ".app", one.fileName)
    }

    // Selection against the shipped recipes: several share one package, so an installed runner
    // must not make every game in it look installed.
    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
    private fun shipped(id: String) = recipes.single { it.id == id }
    private fun title(recipe: Recipe): String = recipe.game?.takeIf { it.isNotBlank() } ?: recipe.name

    @Test fun installingOneSharedRunnerGameDoesNotExportItsSiblings() {
        val ral = "com.app.ralaunch.porthub"
        val selection = EsdeExport.select(
            recipes,
            journalDone = mapOf("terraria-tmodloader" to ral),
            recorded = mapOf("terraria-tmodloader" to ral),
            installed = setOf(ral),
            homePackages = mapOf("terraria-tmodloader" to "dev.porthub.home.terraria_tmodloader"),
            launchable = setOf(ral),
        )
        assertEquals(emptyList<EsdeExport.App>(), selection.apps)
        assertEquals(listOf(title(shipped("terraria-tmodloader"))), selection.needHome)
        assertTrue(selection.notDirect.isEmpty())
    }

    @Test fun homeAppExportsOnlyTheGameItWasMadeFor() {
        val runner = "net.perfectdreams.butterscotch.porthub"
        val home = "dev.porthub.home.undertale_butterscotch"
        val selection = EsdeExport.select(
            recipes,
            journalDone = mapOf("undertale-butterscotch" to runner),
            recorded = mapOf("undertale-butterscotch" to runner),
            installed = setOf(runner, home),
            homePackages = mapOf("undertale-butterscotch" to home),
            launchable = setOf(runner, home),
        )
        assertEquals(listOf(EsdeExport.App("undertale-butterscotch", title(shipped("undertale-butterscotch")), home)), selection.apps)
        assertTrue(selection.needHome.isEmpty() && selection.notDirect.isEmpty())
    }

    @Test fun anEngineInstalledAsACompanionIsNotTheGameItself() {
        val pkg = "su.xash.engine"
        val recordedOnly = EsdeExport.select(
            recipes,
            journalDone = emptyMap(),
            recorded = mapOf("xash3d-half-life" to pkg),
            installed = setOf(pkg),
            homePackages = emptyMap(),
            launchable = setOf(pkg),
        )
        assertTrue(recordedOnly.apps.isEmpty() && recordedOnly.needHome.isEmpty() && recordedOnly.notDirect.isEmpty())

        // Once Half-Life itself was set up, it counts — and is reported as not launchable from ES-DE.
        val setUp = EsdeExport.select(
            recipes,
            journalDone = mapOf("xash3d-half-life" to pkg),
            recorded = mapOf("xash3d-half-life" to pkg),
            installed = setOf(pkg),
            homePackages = emptyMap(),
            launchable = setOf(pkg),
        )
        assertEquals(listOf(title(shipped("xash3d-half-life"))), setUp.notDirect)
        assertTrue(setUp.apps.isEmpty())
    }

    @Test fun sharedPackageGamesAreOnlyReportedWhenSetUp() {
        val pkg = "io.github.moronigranja.alabasterdawn.porthub"
        val selection = EsdeExport.select(
            recipes,
            journalDone = mapOf("crosscode" to pkg),
            recorded = mapOf("crosscode" to pkg),
            installed = setOf(pkg),
            homePackages = emptyMap(),
            launchable = setOf(pkg),
        )
        assertEquals(listOf(title(shipped("crosscode"))), selection.notDirect)
        assertTrue(selection.apps.isEmpty())
    }

    @Test fun anUnsharedPackageCountsWithoutAnyRecord() {
        // Installs made before PortHub kept records: the package belongs to one recipe only.
        val users = recipes.mapNotNull { it.apk.packageName }.groupingBy { it }.eachCount()
        val recipe = recipes.first {
            it.launch == null && it.start == null && it.apk.packageName?.let { pkg -> users[pkg] == 1 } == true
        }
        val pkg = recipe.apk.packageName!!
        val selection = EsdeExport.select(
            recipes,
            journalDone = emptyMap(),
            recorded = emptyMap(),
            installed = setOf(pkg),
            homePackages = emptyMap(),
            launchable = setOf(pkg),
        )
        assertEquals(listOf(EsdeExport.App(recipe.id, title(recipe), pkg)), selection.apps)
    }

    @Test fun catalogInstallsWithNoBundledRecipeAreExported() {
        val selection = EsdeExport.select(
            recipes,
            journalDone = mapOf("catalog-123" to "com.example.port"),
            recorded = mapOf("catalog-123" to "com.example.port"),
            installed = setOf("com.example.port"),
            homePackages = emptyMap(),
            launchable = setOf("com.example.port"),
            extraTitles = mapOf("catalog-123" to "Some Game"),
        )
        assertEquals(listOf(EsdeExport.App("catalog-123", "Some Game", "com.example.port")), selection.apps)
    }
}
