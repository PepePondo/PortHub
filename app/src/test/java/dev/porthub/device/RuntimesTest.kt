package dev.porthub.device

import dev.porthub.ports.NativeLibs
import dev.porthub.ports.PortJson
import dev.porthub.ports.Recipe
import dev.porthub.ports.RecipeRepository
import dev.porthub.ports.UnityRuntime
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class RuntimesTest {
    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
    private val rules = PortJson.decodeFromString(CompatibilityRules.serializer(), File("src/main/assets/compatibility.json").readText())

    private val both = DeviceProfile(
        "Moorechip", "Retroid Pocket 5", sdk = 33, abis = listOf("arm64-v8a", "armeabi-v7a", "armeabi"), gles = "3.2", vulkan = "1.1", probed = true,
    )
    private val only64 = both.copy(model = "New phone", abis = listOf("arm64-v8a"))
    private val only32 = both.copy(model = "Old handheld", abis = listOf("armeabi-v7a", "armeabi"))

    // ------------------------------------------------------- the 32-bit games

    /** What an installed game, its saves and its engine hang on. [saves]: where cloud saves go. */
    private data class Pinned(val pkg: String, val data: String, val unity: String, val playerSha: String, val classLibs: String?, val saves: String, val appId: Int)

    /** A change here breaks updates, saves or the build for people who already play. It needs a test on a handheld, not just a new value. */
    private val pinned = mapOf(
        "etg-unity" to Pinned("dev.porthub.unity.etg", "EtG_Data", "2017.4.27f1", "d3c26cf79414", null, "PortHub/Enter the Gungeon/Saves", 311690),
        "card-survival-unity" to Pinned("dev.porthub.cardsurvival", "Card Survival - Tropical Island_Data", "2022.3.62f2", "f51e93972066", "468448e51a7a", "PortHub/Card Survival Tropical Island/Saves", 1694420),
        "stacklands-unity" to Pinned("dev.porthub.stacklands", "Stacklands_Data", "2022.3.4f1", "831a0d5ffc74", "2b568673601b", "PortHub/Stacklands/Saves", 1948280),
        "crow-country-unity" to Pinned("dev.porthub.crowcountry", "Crow Country_Data", "2022.3.49f1", "731ec029ad37", "9238ccd69b1d", "PortHub/Crow Country/Saves", 1996010),
        "bomb-rush-cyberfunk-unity" to Pinned("dev.porthub.bombrush", "Bomb Rush Cyberfunk_Data", "2021.3.20f1", "94c3f265c8ce", "685d4b3a9748", "PortHub/Bomb Rush Cyberfunk/Saves/SaveData", 1353230),
        "darkwood-unity" to Pinned("dev.porthub.darkwood", "Darkwood_Data", "2021.3.30f1", "57fae6037195", null, "PortHub/Darkwood/Saves", 274520),
        "ori-de-unity" to Pinned("dev.porthub.ori", "oriDE_Data", "5.3.2f1", "fd0345dae257", null, "PortHub/Ori and the Blind Forest Definitive Edition/Saves/Ori and the Blind Forest DE", 387290),
        "slime-rancher-unity" to Pinned("dev.porthub.slimerancher", "SlimeRancher_Data", "2019.4.29f1", "0e6e3ca61244", "cedf475588b4", "PortHub/Slime Rancher/Saves", 433340),
        "monster-train-unity" to Pinned("dev.porthub.monstertrain", "MonsterTrain_Data", "2019.4.4f1", "7319da726777", "fb8f50a3c664", "PortHub/Monster Train/Saves", 1102190),
        "risk-of-rain-2-unity" to Pinned("dev.porthub.ror2", "Risk of Rain 2_Data", "2021.3.45f2", "0e4476332c90", "1d286ba194ec", "PortHub/Risk of Rain 2", 632360),
    )
    private val games = pinned.keys.map { id -> recipes.single { it.id == id } }

    @Test fun `these are all the 32-bit Unity games`() =
        assertEquals(pinned.keys, recipes.filter { it.unity?.player?.abi == "armeabi-v7a" }.map { it.id }.toSet())

    @Test fun `their apps, saves and engines stay what they were`() {
        for (r in games) {
            val u = r.unity!!
            val now = Pinned(u.packageName, u.dataDir, u.player.version, u.player.sha256.take(12), u.classLibs?.digest?.take(12), r.saves!!.target, r.steamAppIds.single())
            assertEquals(r.id, pinned[r.id], now)
            assertNull("${r.id} isn't an IL2CPP game", u.il2cpp)
        }
    }

    @Test fun `everything in their apps is 32-bit`() {
        for (r in games) {
            val player = r.unity!!.player
            val names = player.libs.map { it.substringAfterLast('/') }
            assertTrue("${r.id}: ${player.libs}", player.libs.all { "/armeabi-v7a/" in it })
            assertEquals("${r.id}: a library is listed twice", names.distinct(), names)
            assertTrue("${r.id}: $names", "libmain.so" in names && "libunity.so" in names && names.any { it.startsWith("libmono") })
            r.unity.classLibs?.let { assertEquals("${r.id}: Mono's libraries are from the engine's own version", player.version, it.version) }
        }
    }

    @Test fun `they run where Android runs 32-bit apps, and say why where it doesn't`() {
        for (r in games) {
            val here = RuntimeResolver.resolve(r, both, rules)
            assertEquals(r.id, emptyList<String>(), here.chosen.unmet)
            if (r.unity!!.others.none { it.preferred }) assertEquals("${r.id} is used as it is", r, here.recipe)
            val there = CompatibilityResolver.check(r, only64, rules)
            assertEquals(r.id, listOf("This game runs on a 32-bit engine, and Android on this device only runs 64-bit apps."), there.unmet)
        }
        // The others aren't held back by it.
        for (r in recipes.filter { it.unity?.player?.abi == "arm64-v8a" }) assertEquals(r.id, emptyList<String>(), CompatibilityResolver.check(r, only64, rules).unmet)
    }

    @Test fun `other players PortHub offers are 64-bit, for the same game and from the same download`() {
        val offering = games.filter { it.unity!!.others.isNotEmpty() }
        assertEquals(setOf("bomb-rush-cyberfunk-unity", "darkwood-unity", "etg-unity", "risk-of-rain-2-unity", "slime-rancher-unity", "stacklands-unity"), offering.map { it.id }.toSet())
        for (r in offering) for (o in r.unity!!.others) {
            val own = r.unity.player
            assertEquals(listOf("arm64-v8a", own.version, own.url, own.sha256), listOf(o.player.abi, o.player.version, o.player.url, o.player.sha256))
            assertTrue(o.player.mono64 && o.player.libs.all { "/il2cpp/" in it && "/arm64-v8a/" in it } && "/il2cpp/" in o.player.classes)
            assertEquals("switching keeps both players' files", (own.libs + own.classes + own.alsoKeep).toSet(), (o.player.libs + o.player.classes + o.player.alsoKeep).toSet())
            assertEquals("64-bit phones get it by themselves", o.id, RuntimeResolver.resolve(r, only64, rules).chosen.id)
            // Risk of Rain 2 ran out of the 4 GB a 32-bit app can use (Galaxy Z Fold5, while loading shaders).
            assertEquals(r.id, r.id == "risk-of-rain-2-unity", o.preferred)
            assertEquals("others stay on the tested one", o.id.takeIf { o.preferred }, RuntimeResolver.resolve(r, both, rules).chosen.id)
            assertNull("the 32-bit one can still be chosen", RuntimeResolver.resolve(r, both, rules, wanted = "").chosen.id)
            assertEquals(o.id, RuntimeResolver.resolve(r, both, rules, wanted = o.id).chosen.id)

        }
    }

    // ---------------------------------------------------------------- choosing

    private val brc = games.single { it.id == "bomb-rush-cyberfunk-unity" }
    private fun runtime(id: String, abi: String, experimental: Boolean) = UnityRuntime(id, "Test $id", experimental, brc.unity!!.player.copy(abi = abi, version = "2021.3.99f1"))
    private fun with(vararg others: UnityRuntime) = brc.copy(unity = brc.unity!!.copy(others = others.toList()))
    private val trial = runtime("arm64", "arm64-v8a", experimental = true)
    private val done = runtime("arm64", "arm64-v8a", experimental = false)

    @Test fun `the recipe's own runtime comes first where it works`() {
        assertNull(RuntimeResolver.resolve(with(done), both, rules).chosen.id)
        assertNull(RuntimeResolver.resolve(with(trial), both, rules).chosen.id)
    }

    @Test fun `a preferred one is used where it runs, unless the player chose`() {
        val better = done.copy(preferred = true)
        assertEquals("arm64", RuntimeResolver.resolve(with(better), both, rules).chosen.id)
        assertNull(RuntimeResolver.resolve(with(better), both, rules, wanted = "").chosen.id)
        assertNull("not while it's a trial", RuntimeResolver.resolve(with(trial.copy(preferred = true)), both, rules).chosen.id)
        assertNull("not where it can't run", RuntimeResolver.resolve(with(runtime("x64", "x86_64", experimental = false).copy(preferred = true)), both, rules).chosen.id)
    }

    @Test fun `another one takes over where the recipe's own can't run`() {
        val c = RuntimeResolver.resolve(with(done), only64, rules)
        assertEquals("arm64", c.chosen.id)
        val u = c.recipe.unity!!
        assertEquals(listOf("arm64-v8a", "2021.3.99f1", "arm64"), listOf(u.player.abi, u.player.version, u.runtime))
        assertEquals("the same app and the same saves", brc.unity!!.packageName to brc.saves, u.packageName to c.recipe.saves)
        assertEquals(brc.unity.classLibs, u.classLibs)
        assertTrue(CompatibilityResolver.check(c.recipe, only64, rules).unmet.isEmpty())
    }

    @Test fun `a trial is only used when it's asked for`() {
        val c = RuntimeResolver.resolve(with(trial), only64, rules)
        assertNull(c.chosen.id)
        assertTrue("it says why it can't run", c.chosen.unmet.isNotEmpty())
        assertEquals("arm64", RuntimeResolver.resolve(with(trial), only64, rules, wanted = "arm64").chosen.id)
        assertEquals("arm64", RuntimeResolver.resolve(with(trial), both, rules, wanted = "arm64").chosen.id)
    }

    @Test fun `a choice this device can't run, or that's gone, isn't followed`() {
        assertNull(RuntimeResolver.resolve(with(runtime("x64", "x86_64", experimental = false)), both, rules, wanted = "x64").chosen.id)
        assertNull(RuntimeResolver.resolve(with(done), both, rules, wanted = "gone").chosen.id)
        val c = RuntimeResolver.resolve(with(done), only32, rules)
        assertTrue("PortHub's own tools need a 64-bit device", c.options.all { it.unmet.isNotEmpty() })
        assertNull(c.chosen.id)
    }

    @Test fun `tests with one runtime don't count for another`() {
        assertTrue(brc.verified)
        val c = RuntimeResolver.resolve(with(trial), both, rules, wanted = "arm64")
        assertFalse(c.recipe.verified)
        val tested = rules.copy(tested = rules.tested + TestedRule(brc.id, both.model, "2026-12-07"), issues = emptyList())
        assertEquals(Fit.TESTED, CompatibilityResolver.check(brc, both, tested).fit)
        assertEquals(Fit.MEETS, CompatibilityResolver.check(c.recipe, both, tested).fit)
    }

    @Test fun `a game page gets the recipe with the runtime chosen for the device`() {
        val repo = RecipeRepository(recipes.map { if (it.id == brc.id) with(done) else it })
        fun page() = repo.forGame(LibraryGame(Store.STEAM, "1353230", "Bomb Rush Cyberfunk")).single { it.id == brc.id }
        assertTrue("its own runtime doesn't suit the device", CompatibilityResolver.check(page(), only64, rules).unmet.isNotEmpty())
        repo.runtime = { RuntimeResolver.resolve(it, only64, rules).recipe }
        assertTrue(CompatibilityResolver.check(page(), only64, rules).unmet.isEmpty())
        assertEquals("arm64-v8a", page().unity!!.player.abi)
    }

    @Test fun `the engine is named with its version and CPU type`() {
        assertEquals("Unity 2021.3.20f1, 32-bit", RuntimeResolver.engine(brc))
        assertEquals("Unity 2021.3.99f1, 64-bit", RuntimeResolver.engine(RuntimeResolver.resolve(with(done), only64, rules).recipe))
        assertNull(RuntimeResolver.engine(recipes.first { it.unity == null }))
        // An installed game counts by what it runs as, not by the recipe's own player.
        assertEquals("Unity 2021.3.99f1, 64-bit", RuntimeResolver.engine(with(done), "64-bit"))
        for (bits in listOf("32-bit", null)) assertEquals("Unity 2021.3.20f1, 32-bit", RuntimeResolver.engine(with(done), bits))
    }

    @Test fun `recipes don't claim a runtime was chosen`() = assertTrue(recipes.none { it.unity?.runtime != null })

    // -------------------------------------------------------- native libraries

    private fun elf(bits: Int, machine: Int) = ByteArray(64).also { b ->
        byteArrayOf(0x7F, 'E'.code.toByte(), 'L'.code.toByte(), 'F'.code.toByte(), bits.toByte(), 1).copyInto(b)
        b[18] = machine.toByte()
    }

    @Test fun `a library for another CPU type never gets into an app`() {
        assertEquals(listOf("armeabi-v7a", "arm64-v8a", "x86", "x86_64"), listOf(elf(1, 40), elf(2, 183), elf(1, 3), elf(2, 62)).map(NativeLibs::abiOf))
        NativeLibs.check("libunity.so", elf(1, 40), "armeabi-v7a")
        val wrong = assertThrows(IllegalStateException::class.java) { NativeLibs.check("libunity.so", elf(2, 183), "armeabi-v7a") }
        assertEquals("libunity.so is for arm64-v8a, and this app needs armeabi-v7a", wrong.message)
        for (junk in listOf(ByteArray(0), ByteArray(64), "MZ".toByteArray() + ByteArray(64), elf(1, 183))) {
            assertNull(NativeLibs.abiOf(junk))
            assertThrows(IllegalStateException::class.java) { NativeLibs.check("x.so", junk, "armeabi-v7a") }
        }
    }
}
