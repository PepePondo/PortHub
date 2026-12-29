package dev.porthub.device

import dev.porthub.ports.ApkSource
import dev.porthub.ports.DesktopSpec
import dev.porthub.ports.GodotSpec
import dev.porthub.ports.LibsSpec
import dev.porthub.ports.PortJson
import dev.porthub.ports.Recipe
import dev.porthub.ports.DataSpec
import dev.porthub.ports.RecipeRepository
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class CompatibilityTest {
    private val retroid = DeviceProfile(
        "Moorechip", "Retroid Pocket 5", sdk = 33, abis = listOf("arm64-v8a", "armeabi-v7a", "armeabi"),
        gles = "3.2", gpu = "Adreno (TM) 650", vulkan = "1.1", probed = true,
    )
    private val port = Recipe(id = "p", name = "Port", apk = ApkSource(repo = "a/b"), data = DataSpec(mode = "shared", target = "x"))
    private fun rules(needs: PortNeeds) = CompatibilityRules(ports = mapOf("p" to needs))
    private val needs = PortNeeds("v1", "p.apk", minSdk = 30, abis = listOf("arm64-v8a"), vulkan = "1.1")
    private fun check(d: DeviceProfile = retroid, r: CompatibilityRules = rules(needs), release: String? = "v1", recipe: Recipe = port) =
        CompatibilityResolver.check(recipe, d, r, release)

    @Test fun aDeviceThatMeetsEverythingFits() = assertEquals(Compatibility(Fit.MEETS), check())

    @Test fun unmetNeedsOfTheReleaseBeingInstalledBlock() {
        val c = check(retroid.copy(sdk = 29))
        assertEquals(Fit.BLOCKED, c.fit)
        assertEquals(listOf("Needs Android 11. This device has Android 10."), c.blocks)
        assertEquals(Fit.BLOCKED, check(retroid.copy(abis = listOf("armeabi-v7a"))).fit)
        assertEquals(Fit.BLOCKED, check(retroid.copy(vulkan = "1.0")).fit)
        assertEquals(Fit.BLOCKED, check(retroid.copy(vulkan = DeviceProfile.NONE)).fit)
    }

    @Test fun needsReadFromAnotherReleaseOnlyAdvise() {
        val old = retroid.copy(sdk = 29)
        for (release in listOf(null, "v2")) {
            val c = check(old, release = release)
            assertEquals(Fit.LIMITED, c.fit)
            assertTrue(c.blocks.isEmpty())
            assertTrue("as of release v1" in c.advice.single())
        }
        // A recipe pinned to that very release is certain without asking; a moving tag never is.
        assertEquals(Fit.BLOCKED, check(old, release = null, recipe = port.copy(apk = ApkSource(repo = "a/b", tag = "v1"))).fit)
        val moving = rules(needs.copy(release = "continuous"))
        assertEquals(Fit.LIMITED, check(old, moving, null, port.copy(apk = ApkSource(repo = "a/b", tag = "continuous"))).fit)
    }

    @Test fun aWindowsGameNeedsAndroid12AndVulkan11() {
        val game = port.copy(apk = ApkSource(packageName = "p"), windows = DesktopSpec("p", "PortHub/Game", "Game.exe", "PortHub/Saves"))
        fun of(d: DeviceProfile) = check(d, CompatibilityRules(), null, game)
        assertEquals(Fit.MEETS, of(retroid).fit)
        assertEquals(listOf("Needs Android 12. This device has Android 11."), of(retroid.copy(sdk = 30)).blocks)
        assertEquals(listOf("Needs Vulkan 1.1. This device has Vulkan 1.0."), of(retroid.copy(vulkan = "1.0")).blocks)
        assertEquals(Fit.UNKNOWN, of(retroid.copy(vulkan = null)).fit)
    }

    @Test fun godotChecksTheRendererChosenByTheRecipe() {
        val spec = GodotSpec("p", "4.2.2", LibsSpec("engine", emptyMap()), "game.pck", "PortHub/Saves")
        fun of(d: DeviceProfile, opengl: Boolean) = check(d, CompatibilityRules(), null,
            port.copy(apk = ApkSource(packageName = "p"), godot = spec.copy(opengl = opengl)))

        val glOnly = retroid.copy(gles = "3.0", vulkan = DeviceProfile.NONE)
        assertEquals(Fit.MEETS, of(glOnly, opengl = true).fit)
        assertEquals(Fit.BLOCKED, of(glOnly, opengl = false).fit)
        assertEquals(Fit.UNKNOWN, of(glOnly.copy(gles = null), opengl = true).fit)
        val oldGl = retroid.copy(gles = "2.0")
        assertEquals(listOf("Needs OpenGL ES 3.0. This device has OpenGL ES 2.0."), of(oldGl, opengl = true).blocks)
        assertEquals(Fit.MEETS, of(retroid, opengl = false).fit)
    }

    @Test fun whatIsntKnownNeverBlocks() {
        val c = check(retroid.copy(vulkan = null))
        assertEquals(Fit.UNKNOWN, c.fit)
        assertTrue(c.blocks.isEmpty() && c.advice.isEmpty())
        assertEquals(Fit.UNKNOWN, check(r = CompatibilityRules()).fit)
    }

    @Test fun knownProblemsAndTestsCountForTheirModelOnly() {
        val issue = IssueRule("p", "retroid pocket 5", "It closes at launch.", "seen")
        assertEquals(Fit.LIMITED, check(r = rules(needs).copy(issues = listOf(issue))).fit)
        assertEquals(Fit.MEETS, check(retroid.copy(model = "Other"), rules(needs).copy(issues = listOf(issue))).fit)
        assertEquals(Fit.TESTED, check(r = rules(needs).copy(tested = listOf(TestedRule("p", "Retroid Pocket 5", "2026-12-15")))).fit)
        val both = rules(needs).copy(tested = listOf(TestedRule("p", "Retroid Pocket 5", "2026-12-15")))
        assertEquals("a need that isn't met beats an old test", Fit.BLOCKED, check(retroid.copy(sdk = 29), both).fit)
    }

    @Test fun onlyTestedGraphicsNeedsBlock() {
        val said = NeedRule("p", vulkan = "1.3", evidence = "README")
        assertEquals(Fit.LIMITED, check(r = rules(needs).copy(needs = listOf(said))).fit)
        assertEquals(Fit.BLOCKED, check(r = rules(needs).copy(needs = listOf(said.copy(tested = true)))).fit)
    }

    @Test fun aMissingCpuFeatureWarnsButNeverBlocks() {
        val r = CompatibilityRules(needs = listOf(NeedRule("p", cpu = "i8mm", release = "v1", evidence = "")))
        assertEquals(Fit.LIMITED, check(retroid.copy(cpuFeatures = listOf("asimd")), r).fit)
        assertEquals(Fit.MEETS, check(retroid.copy(cpuFeatures = listOf("asimd", "i8mm")), r).fit)
        assertEquals(Fit.UNKNOWN, check(retroid, r).fit)
    }

    @Test fun anotherMakersGraphicsChipWarnsButNeverBlocks() {
        val r = CompatibilityRules(needs = listOf(NeedRule("p", gpu = "Adreno", evidence = "e")))
        assertEquals(Fit.MEETS, check(retroid.copy(gpu = "Adreno (TM) 650"), r).fit)
        assertEquals(Fit.UNKNOWN, check(retroid.copy(gpu = null), r).fit)
        val mali = check(retroid.copy(gpu = "Mali-G68"), r)
        assertEquals(Fit.LIMITED, mali.fit)
        assertEquals(listOf("Its author made it for Adreno graphics chips. This device has Mali-G68."), mali.advice)
    }

    @Test fun aSavedProfileKeepsItsSchema() {
        val saved = PortJson.encodeToString(DeviceProfile.serializer(), retroid.copy(schema = DeviceProfile.SCHEMA))
        assertEquals(DeviceProfile.SCHEMA, PortJson.decodeFromString(DeviceProfile.serializer(), saved).schema)
        // Files from before it was written down don't pass for new ones.
        assertEquals(0, PortJson.decodeFromString(DeviceProfile.serializer(), PortJson.encodeToString(DeviceProfile.serializer(), retroid)).schema)
    }

    @Test fun onlyWhatEveryCoreCanDoCounts() {
        val info = "processor\t: 0\nFeatures\t: fp asimd\nprocessor\t: 7\nFeatures\t: fp asimd i8mm\n"
        assertEquals(listOf("asimd", "fp"), DeviceProfiles.cpuFeatures(info))
        assertEquals(emptyList<String>(), DeviceProfiles.cpuFeatures("Hardware : x"))
    }

    @Test fun versionsCompareAsNumbers() {
        assertTrue(CompatibilityResolver.atLeast("1.10", "1.9"))
        assertTrue(CompatibilityResolver.atLeast("3.0", "2.1"))
        assertFalse(CompatibilityResolver.atLeast("1.3", "2.0"))
        assertEquals(listOf("8", "8.1", "12L", "13", "16"), listOf(26, 27, 32, 33, 36).map(CompatibilityResolver::androidName))
    }

    // ------------------------------------------------------------- bundled rules

    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
    private val bundled = PortJson.decodeFromString(CompatibilityRules.serializer(), File("src/main/assets/compatibility.json").readText())

    @Test fun everyBundledRuleNamesARecipe() {
        val ids = recipes.map { it.id }.toSet()
        val named = bundled.ports.keys + bundled.needs.map { it.recipe } + bundled.issues.map { it.recipe } + bundled.tested.map { it.recipe }
        assertEquals(emptySet<String>(), named.toSet() - ids)
        assertTrue(bundled.ports.size > 80)
        assertTrue((bundled.needs.map { it.evidence } + bundled.issues.map { it.evidence }).all { it.isNotBlank() })
    }

    @Test fun noVerifiedRecipeIsBlockedOnTheRetroidItWasTestedOn() {
        for (r in recipes.filter { it.verified && it.unavailable == null }) {
            val c = CompatibilityResolver.check(r, retroid, bundled, bundled.ports[r.id]?.release)
            assertTrue("${r.id}: ${c.blocks + c.advice}", c.blocks.isEmpty() && c.advice.isEmpty())
        }
    }

    @Test fun gamesWith32BitEnginesAreStoppedOn64BitOnlyDevices() {
        val only64 = retroid.copy(abis = listOf("arm64-v8a"))
        val gungeon = recipes.single { it.id == "etg-unity" }
        assertEquals(Fit.BLOCKED, CompatibilityResolver.check(gungeon, only64, bundled).fit)
        assertTrue(CompatibilityResolver.check(recipes.single { it.id == "megabonk-unity" }, only64, bundled).blocks.isEmpty())
    }

    @Test fun aBlockedRecipeSaysWhyInsteadOfOfferingSetup() {
        val repo = RecipeRepository(recipes)
        val game = LibraryGame(Store.STEAM, "274520", "Darkwood")
        assertNull(repo.forGame(game).single { it.id == "darkwood-unity" }.unavailable)
        repo.blocked = { "Needs a newer device." }
        assertEquals("Needs a newer device.", repo.forGame(game).single { it.id == "darkwood-unity" }.unavailable)
    }

    // ------------------------------------------------------------------ drivers

    @Test fun bothDesktopRunnersCanUseThePlayersDriver() {
        val files = DesktopSpec("p", "PortHub/Game", "Game.exe", "PortHub/Saves")
        assertTrue(port.copy(windows = files).drivers)
        assertTrue(port.copy(macos = files).drivers)
        assertFalse(port.drivers)
    }

    @Test fun theSystemDriverIsTheFallback() {
        val usable = { id: String -> id == "good" }
        assertEquals("system", DriverPolicy.choose(usable))
        assertEquals("system", DriverPolicy.choose(usable, global = "missing"))
        assertEquals("good", DriverPolicy.choose(usable, perGame = "missing", global = "good"))
        assertEquals("the player's choice for the game wins", "system", DriverPolicy.choose(usable, perGame = "system", recommended = "good"))
        assertEquals("good", DriverPolicy.choose(usable, required = "good", perGame = "system"))
    }
}
