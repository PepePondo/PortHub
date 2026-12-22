package dev.porthub.providers

import dev.porthub.ports.ApkSource
import dev.porthub.ports.DataSpec
import dev.porthub.ports.Recipe
import dev.porthub.ports.RecipeRepository
import dev.porthub.ports.UnitySpec
import dev.porthub.setup.SetupStep
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class ProvidersTest {
    private val hades = RecipeRepository.parse(File("../tools/hades-runner/recipe.json").readText())
    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()) + hades
    private val game = LibraryGame(Store.STEAM, "1", "Some: Game")
    private val port = Recipe(id = "p", name = "Port", apk = ApkSource(), data = DataSpec(mode = "shared", target = "Port"))
    private val unity = recipes.first { it.unity != null && it.unity!!.classLibs == null }

    /** What the setup did for each kind of port before there were providers. */
    private fun stepsBefore(r: Recipe) = when {
        r.macos != null -> listOf(SetupStep.PREPARE, SetupStep.BUILD, SetupStep.INSTALL)
        r.unity != null || r.hadesAudio != null -> listOf(SetupStep.BUILD, SetupStep.INSTALL)
        r.embed != null -> listOf(SetupStep.BUILD)
        else -> if (r.needsGameFiles) listOf(SetupStep.INSTALL, SetupStep.PREPARE) else listOf(SetupStep.INSTALL)
    }

    private fun nextBefore(r: Recipe) = when {
        r.hadesAudio != null -> ""
        r.embed != null -> " — the port imports the game the first time it opens"
        r.data.mode == "stage" -> " — now follow the steps under \"Finish in the port\""
        r.data.mode == "source" -> " — pick ${game.meta["path"]} when the port asks for your game"
        else -> ""
    }

    @Test fun `every recipe is set up as it was before`() {
        for (r in recipes) {
            val p = Providers.of(r)
            assertEquals(r.id, stepsBefore(r), p.steps(r))
            assertEquals(r.id, nextBefore(r), p.nextStep(r, game))
            assertEquals(r.id, if (r.unity != null) "PortHub/F" else r.data.target, p.sharedFolder(r, "F"))
            assertEquals(r.id, r.unity != null || r.macos != null || r.hadesAudio != null, p.ownApp)
            if (r.hadesAudio == null) assertEquals(r.id, if (r.unity != null || r.embed != null) 2 else 3, p.counted)
        }
        assertEquals("every kind is covered", Providers.all.toSet(), recipes.map(Providers::of).toSet())
        assertEquals(Providers.all.size, Providers.all.map { it.id }.toSet().size)
    }

    @Test fun `a plain port is installed, then what it runs in, then its files`() {
        val host = FakeHost(port)
        runBlocking { Providers.of(port).prepare(host) }
        assertEquals(listOf("INSTALL", "install", "companions", "PREPARE", "place"), host.did)
        assertEquals(ApkProvider.steps(port), host.steps)
    }

    @Test fun `an installed port only gets its files, and a launcher gets none`() {
        val installed = FakeHost(port, installed = true)
        runBlocking { ApkProvider.prepare(installed) }
        assertEquals(listOf("companions", "PREPARE", "place"), installed.did)
        val launcher = FakeHost(port.copy(data = DataSpec(mode = "none")), installed = true)
        runBlocking { ApkProvider.prepare(launcher) }
        assertEquals(listOf("companions"), launcher.did)
    }

    @Test fun `files aren't copied when the port wasn't installed`() {
        val host = FakeHost(port, installFails = true)
        assertThrows(IllegalStateException::class.java) { runBlocking { ApkProvider.prepare(host) } }
        assertFalse("place" in host.did)
    }

    @Test fun `Unity's terms are asked once, before anything is built`() {
        val host = FakeHost(unity, terms = true)
        runBlocking { Providers.of(unity).prepare(host) }
        assertEquals(listOf("BUILD", "ask", "accept", "build ${unity.unity!!.packageName}"), host.did)
        val again = FakeHost(unity)
        runBlocking { UnityProvider.prepare(again) }
        assertEquals(listOf("BUILD", "build ${unity.unity!!.packageName}"), again.did)
    }

    @Test fun `saying no to Unity's terms builds nothing`() {
        val host = FakeHost(unity, terms = true, answer = false)
        assertThrows(IllegalStateException::class.java) { runBlocking { UnityProvider.prepare(host) } }
        assertEquals(listOf("BUILD", "ask"), host.did)
    }

    @Test fun `the other kinds still run their old setup`() {
        for (r in recipes.filter { Providers.of(it) is LegacyProvider }) {
            val host = FakeHost(r)
            runBlocking { Providers.of(r).prepare(host) }
            assertEquals(r.id, listOf("legacy"), host.did)
        }
        assertTrue(recipes.any { Providers.of(it) == HadesProvider })
    }

    private inner class FakeHost(
        override val recipe: Recipe, private val installed: Boolean = false, private val installFails: Boolean = false,
        private val terms: Boolean = false, private val answer: Boolean = true,
    ) : SetupHost {
        val did = mutableListOf<String>()
        val steps = mutableListOf<SetupStep>()
        override val game = this@ProvidersTest.game
        override val folder = "Some Game"
        override val unity = object : UnityTools {
            override fun needsTerms(spec: UnitySpec) = terms
            override fun acceptTerms() { did += "accept" }
            override suspend fun build(recipe: Recipe, folder: String, from: GameBuild) = File("app.apk")
        }
        override fun step(step: SetupStep) { steps += step; did += step.name }
        override fun say(message: String) = Unit
        override fun progress(part: SetupPart, progress: Float?, message: String) = Unit
        override suspend fun run(part: SetupPart, label: String, work: suspend () -> String) { work() }
        override suspend fun ask(waiting: String, title: String, text: String, confirm: String, url: String?, urlLabel: String?): Boolean {
            did += "ask"
            return answer
        }
        override fun needsInstall() = !installed
        override suspend fun installPort(): String { check(!installFails) { "no" }; did += "install"; return "" }
        override suspend fun installCompanions() { did += "companions" }
        override suspend fun placeFiles(): String { did += "place"; return "" }
        override suspend fun installBuilt(packageName: String, build: suspend (GameBuild) -> File) { did += "build $packageName" }
        override suspend fun legacy() { did += "legacy" }
    }
}
