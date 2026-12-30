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
        assertEquals(Fit.UNFIT, c.fit)
        assertEquals(listOf("Needs Android 11. This device has Android 10."), c.unmet)
        assertEquals(Fit.UNFIT, check(retroid.copy(abis = listOf("armeabi-v7a"))).fit)
        assertEquals(Fit.UNFIT, check(retroid.copy(vulkan = "1.0")).fit)
        assertEquals(Fit.UNFIT, check(retroid.copy(vulkan = DeviceProfile.NONE)).fit)
    }

    @Test fun needsReadFromAnotherReleaseOnlyAdvise() {
        val old = retroid.copy(sdk = 29)
        for (release in listOf(null, "v2")) {
            val c = check(old, release = release)
            assertEquals(Fit.LIMITED, c.fit)
            assertTrue(c.unmet.isEmpty())
            assertTrue("as of release v1" in c.advice.single())
        }
        // A recipe pinned to that very release is certain without asking; a moving tag never is.
        assertEquals(Fit.UNFIT, check(old, release = null, recipe = port.copy(apk = ApkSource(repo = "a/b", tag = "v1"))).fit)
        val moving = rules(needs.copy(release = "continuous"))
        assertEquals(Fit.LIMITED, check(old, moving, null, port.copy(apk = ApkSource(repo = "a/b", tag = "continuous"))).fit)
    }

    @Test fun aWindowsGameNeedsAndroid12AndVulkan11() {
        val game = port.copy(apk = ApkSource(packageName = "p"), windows = DesktopSpec("p", "PortHub/Game", "Game.exe", "PortHub/Saves"))
        fun of(d: DeviceProfile) = check(d, CompatibilityRules(), null, game)
        assertEquals(Fit.MEETS, of(retroid).fit)
        assertEquals(listOf("Needs Android 12. This device has Android 11."), of(retroid.copy(sdk = 30)).unmet)
        assertEquals(listOf("Needs Vulkan 1.1. This device has Vulkan 1.0."), of(retroid.copy(vulkan = "1.0")).unmet)
        assertEquals(Fit.UNKNOWN, of(retroid.copy(vulkan = null)).fit)
    }

    @Test fun godotChecksTheRendererChosenByTheRecipe() {
        val spec = GodotSpec("p", "4.2.2", LibsSpec("engine", emptyMap()), "game.pck", "PortHub/Saves")
        fun of(d: DeviceProfile, opengl: Boolean) = check(d, CompatibilityRules(), null,
            port.copy(apk = ApkSource(packageName = "p"), godot = spec.copy(opengl = opengl)))

        val glOnly = retroid.copy(gles = "3.0", vulkan = DeviceProfile.NONE)
        assertEquals(Fit.MEETS, of(glOnly, opengl = true).fit)
        assertEquals(Fit.UNFIT, of(glOnly, opengl = false).fit)
        assertEquals(Fit.UNKNOWN, of(glOnly.copy(gles = null), opengl = true).fit)
        val oldGl = retroid.copy(gles = "2.0")
        assertEquals(listOf("Needs OpenGL ES 3.0. This device has OpenGL ES 2.0."), of(oldGl, opengl = true).unmet)
        assertEquals(Fit.MEETS, of(retroid, opengl = false).fit)
    }

    @Test fun whatIsntKnownNeverBlocks() {
        val c = check(retroid.copy(vulkan = null))
        assertEquals(Fit.UNKNOWN, c.fit)
        assertTrue(c.unmet.isEmpty() && c.advice.isEmpty())
        assertEquals(Fit.UNKNOWN, check(r = CompatibilityRules()).fit)
    }

    @Test fun knownProblemsAndTestsCountForTheirModelOnly() {
        val issue = IssueRule("p", "retroid pocket 5", "It closes at launch.", "seen")
        assertEquals(Fit.LIMITED, check(r = rules(needs).copy(issues = listOf(issue))).fit)
        assertEquals(Fit.MEETS, check(retroid.copy(model = "Other"), rules(needs).copy(issues = listOf(issue))).fit)
        assertEquals(Fit.TESTED, check(r = rules(needs).copy(tested = listOf(TestedRule("p", "Retroid Pocket 5", "2026-12-15")))).fit)
        val both = rules(needs).copy(tested = listOf(TestedRule("p", "Retroid Pocket 5", "2026-12-15")))
        assertEquals("a need that isn't met beats an old test", Fit.UNFIT, check(retroid.copy(sdk = 29), both).fit)
    }

    @Test fun onlyTestedGraphicsNeedsBlock() {
        val said = NeedRule("p", vulkan = "1.3", evidence = "README")
        assertEquals(Fit.LIMITED, check(r = rules(needs).copy(needs = listOf(said))).fit)
        assertEquals(Fit.UNFIT, check(r = rules(needs).copy(needs = listOf(said.copy(tested = true)))).fit)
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
        val named = bundled.ports.keys + bundled.needs.mapNotNull { it.recipe } + bundled.issues.map { it.recipe } + bundled.tested.map { it.recipe }
        assertEquals(emptySet<String>(), named.toSet() - ids)
        assertTrue(bundled.ports.size > 80)
        assertTrue("each need is about one recipe or one runner", bundled.needs.all { (it.recipe == null) != (it.runner == null) })
        assertEquals(emptySet<String>(), bundled.needs.mapNotNull { it.runner }.toSet() - NeedRule.RUNNERS)
        assertTrue((bundled.needs.map { it.evidence } + bundled.issues.map { it.evidence }).all { it.isNotBlank() })
    }

    @Test fun noVerifiedRecipeIsBlockedOnTheRetroidItWasTestedOn() {
        for (r in recipes.filter { it.verified && it.unavailable == null }) {
            val c = CompatibilityResolver.check(r, retroid, bundled, bundled.ports[r.id]?.release)
            assertTrue("${r.id}: ${c.unmet + c.advice}", c.unmet.isEmpty() && c.advice.isEmpty())
        }
    }

    // ------------------------------------------------- what the graphics driver can do

    /** What PortHub's probe said on a phone with a Mali-G68 (Android 13, driver r32p1), 2026-12-30. */
    private val mali = retroid.copy(
        model = "22101316UG", gpu = "Mali-G68 MC4", bc7 = false, bc3 = false,
        vulkanFeatures = listOf("robustBufferAccess", "geometryShader", "shaderStorageImageWriteWithoutFormat", "depthClamp", "depthBiasClamp", "sampleRateShading"),
        vulkanExtensions = listOf("VK_KHR_swapchain", "VK_EXT_transform_feedback"),
    )
    /** One that lacks what no runner of ours stands in for. */
    private val weak = mali.copy(vulkanFeatures = mali.vulkanFeatures.orEmpty() - "geometryShader")
    /** One with everything the bundled rules ask for, like the Retroid's and the Thor's. */
    private val able = retroid.copy(
        bc7 = true, bc3 = true, vulkanFeatures = bundled.needs.flatMap { it.features }, vulkanExtensions = bundled.needs.flatMap { it.extensions } + "VK_KHR_swapchain",
    )
    private val hades = RecipeRepository.parse(File("../tools/hades-runner/recipe.json").readText()).single()

    @Test fun signalisUsesGlesAndUnity2020TextureFallbackForMali() {
        val game = recipes.single { it.id == "signalis-unity" }
        val unity = requireNotNull(game.unity)
        assertFalse(unity.convertTextures)
        assertTrue(unity.gles3.isNotEmpty())
        assertEquals("-force-gles30", unity.unityArgs)
        for (profile in listOf(mali, able)) {
            val fit = CompatibilityResolver.check(game, profile, bundled)
            assertTrue(fit.unmet.toString(), fit.unmet.isEmpty())
        }
    }

    @Test fun aDriverWithoutWhatARunnerNeedsIsNamed() {
        for (id in listOf("holocure-windows", "otxo-windows")) {
            val recipe = recipes.single { it.id == id }
            assertTrue("the runner stands in for the rest", CompatibilityResolver.check(recipe, mali, bundled).let { it.unmet.isEmpty() && it.advice.isEmpty() })
            val c = CompatibilityResolver.check(recipe, weak, bundled)
            assertEquals(id, Fit.UNFIT, c.fit)
            assertTrue(c.unmet.single(), "Mali-G68 MC4" in c.unmet.single() && "Settings" in c.unmet.single())
            assertTrue(id, CompatibilityResolver.check(recipe, able, bundled).let { it.unmet.isEmpty() && it.advice.isEmpty() })
        }
        assertTrue("geometryShader" in CompatibilityResolver.check(recipes.single { it.id == "otxo-windows" }, weak, bundled).unmet.single())
    }

    @Test fun otherGamesDontCareWhatThatDriverLacks() {
        for (id in listOf("etg-unity", "bomb-rush-cyberfunk-unity", "buckshot-roulette-godot")) {
            val c = CompatibilityResolver.check(recipes.single { it.id == id }, mali, bundled)
            assertTrue("$id: $c", c.unmet.isEmpty() && c.advice.isEmpty())
        }
    }

    @Test fun hadesWarnsWhenItsTexturesHaveToBeConverted() {
        for (game in listOf(hades, recipes.single { it.id == "hades2-macos" })) {
            val c = CompatibilityResolver.check(game, mali, bundled)
            assertEquals(Fit.LIMITED, c.fit)
            assertTrue(c.unmet.isEmpty() && "converted" in c.advice.single())
        }
        assertEquals("BC3 will do", emptyList<String>(), CompatibilityResolver.check(hades, able.copy(bc7 = false), bundled).advice)
        val unsaid = CompatibilityResolver.check(hades, able.copy(bc7 = false, bc3 = null), bundled)
        assertEquals(Fit.UNKNOWN, unsaid.fit)
        assertTrue(unsaid.advice.isEmpty())
    }

    @Test fun aDriverThatWasntAskedIsNeverHeldAgainstIt() {
        val game = recipes.single { it.id == "holocure-windows" }
        assertTrue(CompatibilityResolver.check(game, retroid.copy(vulkanFeatures = null, vulkanExtensions = emptyList()), bundled).unmet.isEmpty())
        val windows = CompatibilityResolver.check(recipes.single { it.id == "otxo-windows" }, mali.copy(vulkanFeatures = null), bundled)
        assertEquals(Fit.UNKNOWN, windows.fit)
    }

    @Test fun aDriverThePlayerAddedCounts() {
        val game = recipes.single { it.id == "otxo-windows" }
        val added = InstalledDriver("d", "PanVK", library = "vk.so", files = emptyMap(), bytes = 1, gpu = "Mali-G68 (Panfrost)", vulkan = "1.2.3",
            features = able.vulkanFeatures, extensions = able.vulkanExtensions, bc7 = false, bc3 = false)
        assertEquals("1.2", mali.with(added).vulkan)
        assertTrue(CompatibilityResolver.check(game, mali.with(added), bundled).unmet.isEmpty())
        // One that lacks them too is named in the reason, not Android's own.
        assertTrue("Panfrost" in CompatibilityResolver.check(game, mali.with(added.copy(features = weak.vulkanFeatures)), bundled).unmet.single())
        // Added with an older PortHub, and not asked again yet.
        assertTrue(CompatibilityResolver.check(game, mali.with(added.copy(features = null)), bundled).unmet.isEmpty())
    }

    @Test fun theProbesListOnlyCountsWhenItsComplete() {
        val said = mapOf("vulkan.feature" to listOf("depthClamp", "alphaToOne"))
        assertNull(DeviceProfiles.features(said))
        assertEquals(listOf("alphaToOne", "depthClamp"), DeviceProfiles.features(said + ("vulkan.features" to listOf("1"))))
        assertEquals(emptyList<String>(), DeviceProfiles.features(mapOf("vulkan.features" to listOf("1"))))
        assertNull(DeviceProfiles.missing(mali, bundled))
        assertEquals("geometryShader", DeviceProfiles.missing(weak, bundled))
        assertNull(DeviceProfiles.missing(able, bundled))
        assertNull(DeviceProfiles.missing(retroid, bundled))
    }

    @Test fun gamesWith32BitEnginesAreStoppedOn64BitOnlyDevices() {
        val only64 = retroid.copy(abis = listOf("arm64-v8a"))
        val gungeon = recipes.single { it.id == "etg-unity" }
        assertEquals(Fit.UNFIT, CompatibilityResolver.check(gungeon, only64, bundled).fit)
        assertTrue(CompatibilityResolver.check(recipes.single { it.id == "megabonk-unity" }, only64, bundled).unmet.isEmpty())
    }

    /** The player decides: whatever a check finds, the game stays one that can be set up. */
    @Test fun noDeviceCheckTakesSetupAway() {
        val poor = mali.copy(sdk = 26, abis = listOf("x86"), vulkan = DeviceProfile.NONE, gles = "2.0", pageSize = 16384)
        val repo = RecipeRepository(recipes + hades)
        repo.runtime = { r -> RuntimeResolver.resolve(r, poor, bundled).recipe }
        for ((app, id) in listOf("274520" to "darkwood-unity", "1608640" to "otxo-windows", "1145350" to "hades2-macos", "1145360" to "hades-vulkan")) {
            val r = repo.forGame(LibraryGame(Store.STEAM, app, recipes.plus(hades).single { it.id == id }.game!!)).single { it.id == id }
            assertNull(id, r.unavailable)
            val c = CompatibilityResolver.check(r, poor, bundled)
            assertTrue(id, c.warns && c.fit == Fit.UNFIT)
        }
    }

    @Test fun hadesSaysWhatItNeeds() {
        assertFalse(CompatibilityResolver.check(hades, able.copy(pageSize = 4096), bundled).warns)
        fun said(d: DeviceProfile) = CompatibilityResolver.check(hades, d, bundled).unmet.single()
        assertTrue("Android 12" in said(able.copy(sdk = 30)))
        assertTrue("64-bit ARM" in said(able.copy(abis = listOf("armeabi-v7a"))))
        assertTrue("Vulkan 1.1" in said(able.copy(vulkan = "1.0")))
        assertTrue("16 KB" in said(able.copy(pageSize = 16384)))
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
