package dev.porthub.ports

import dev.porthub.touch.TouchSettings
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.float

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class GameSettingsTest {
    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
    private val kept = HashMap<String, String>()
    private val settings = GameSettings(object : GameSettings.Store {
        override fun get(key: String) = kept[key]
        override fun put(values: Map<String, String?>) = values.forEach { (k, v) -> if (v == null) kept.remove(k) else kept[k] = v }
    })
    private fun recipe(id: String) = recipes.single { it.id == id }
    private fun launched(r: Recipe): Pair<Map<String, String>, Map<String, Boolean>> {
        val extras = mutableMapOf("porthub_game_path" to "/g", "porthub_touch" to "t", "porthub_layout" to "l")
        val flags = mutableMapOf("porthub_pad_mouse" to true)
        settings.apply(r, extras, flags)
        return extras to flags
    }

    @Test fun everyOptionInTheRecipesCanBeUsed() {
        val with = recipes.filter { it.settings != null }
        assertTrue(with.isNotEmpty())
        for (r in with) {
            assertEquals(r.id, r.settings!!.options, r.settings!!.usable(r))
            assertEquals(r.id, r.settings!!.options.size, r.settings!!.options.distinctBy { it.id }.size)
        }
    }

    @Test fun defaultsLeaveTheLaunchAlone() {
        for (id in listOf("gravity-circuit-love", "boneraiser-minions-butterscotch", "va-11-hall-a-butterscotch")) {
            assertEquals(mapOf("porthub_game_path" to "/g", "porthub_touch" to "t", "porthub_layout" to "l") to mapOf("porthub_pad_mouse" to true), launched(recipe(id)))
            assertFalse(settings.waiting(recipe(id), GameSettings.LAUNCH))
        }
    }

    @Test fun aChoiceChangesOnlyItsOwnExtras() {
        val g = recipe("gravity-circuit-love")
        settings.set(g, g.settings!!.options.single(), "off")
        assertEquals(setOf("porthub_game_path", "porthub_layout"), launched(g).first.keys)
        val b = recipe("boneraiser-minions-butterscotch")
        settings.set(b, b.settings!!.options.single(), "menu")
        val layout = PortJson.parseToJsonElement(launched(b).first.getValue("porthub_layout")) as kotlinx.serialization.json.JsonArray
        assertEquals(2, layout.size)
        val v = recipe("va-11-hall-a-butterscotch")
        settings.set(v, v.settings!!.options.single(), "off")
        assertEquals(mapOf("porthub_pad_mouse" to false), launched(v).second)
    }

    @Test fun aChangeWaitsForTheNextLaunch() {
        val g = recipe("gravity-circuit-love"); val o = g.settings!!.options.single()
        settings.set(g, o, "off")
        assertTrue(settings.waiting(g, GameSettings.LAUNCH))
        settings.markApplied(g, GameSettings.LAUNCH)
        assertFalse(settings.waiting(g, GameSettings.LAUNCH))
        assertTrue(settings.waiting(g, GameSettings.HOME))
        settings.reset(g)
        assertTrue(settings.waiting(g, GameSettings.LAUNCH))
        assertFalse(settings.waiting(g, GameSettings.HOME))
    }

    @Test fun sharedPositionsMoveExistingGameMakerActionsOnlyWhenChosen() {
        val profile = TouchSettings.standard().profile()
        profile.controls.first { it.bind == "A" }.apply { x = 0.79f; y = 0.57f; size = 1.25f }
        profile.opacity = 0.42f
        val games = recipes.filter { it.gameMakerRunner && it.launch?.padMouse == false }
        assertTrue(games.isNotEmpty())
        for (r in games) {
            val original = requireNotNull(r.launch?.layout)
            val option = r.settings!!.usable(r).single { o -> o.choices.any { it.sharedPositions != null } }
            val extras = mutableMapOf("porthub_layout" to original.toString())
            settings.apply(r, extras, mutableMapOf()) { error("Don't read the profile for the original layout") }
            assertEquals(original.toString(), extras["porthub_layout"])
            settings.set(r, option, "shared")
            settings.apply(r, extras, mutableMapOf()) { profile }
            val result = PortJson.parseToJsonElement(extras.getValue("porthub_layout")).jsonArray
            assertEquals(original.size, result.size)
            val changed = setOf("positionX", "positionY", "scale", "opacity")
            for (i in original.indices) assertEquals(r.id, original[i].jsonObject - changed, result[i].jsonObject - changed)
            val a = result.map { it.jsonObject }.single {
                val binding = it["binding"]?.jsonObject
                binding?.get("vk")?.toString() == "90" || binding?.get("button")?.toString() == "0"
            }
            assertEquals(0.79f, a.getValue("positionX").jsonPrimitive.float, 0.0001f)
            assertEquals(0.57f, a.getValue("positionY").jsonPrimitive.float, 0.0001f)
            assertEquals(0.175f, a.getValue("scale").jsonPrimitive.float, 0.0001f)
            assertEquals(0.42f, a.getValue("opacity").jsonPrimitive.float, 0.0001f)
            settings.reset(r)
            assertEquals(option.default, settings.values(r)[option.id])
        }
    }

    @Test fun missingButtonsKeepTheirActionsAndMouseOnlyGamesKeepTheirLayout() {
        val game = recipe("risk-of-rain-butterscotch")
        val layout = game.launch!!.layout!!
        val profile = TouchSettings.standard().profile()
        profile.controls.removeAll { it.bind == "A" }
        val placed = GameMakerPositions().place(layout, profile)
        val index = layout.indexOfFirst { it.jsonObject["binding"]?.jsonObject?.get("button")?.toString() == "0" }
        assertEquals(layout[index], placed[index])
        val mouse = recipe("va-11-hall-a-butterscotch")
        assertTrue(mouse.settings!!.usable(mouse).flatMap { it.choices }.none { it.sharedPositions != null })
        val other = game.copy(gameMakerRunner = false)
        assertTrue(other.settings!!.usable(other).isEmpty())
    }

    @Test fun theGameVersionIsRememberedPerPort() {
        val r = recipe("sts2-mobile-launcher")
        assertEquals(null, settings.branch(r))
        settings.setBranch(r, "public-beta")
        assertEquals("public-beta", settings.branch(r))
        assertEquals(null, settings.branch(r.copy(steam = SteamSpec())))
        settings.setBranch(r, "public")
        assertTrue(kept.isEmpty())
    }

    @Test fun badValuesAndOptionsAreIgnored() {
        val g = recipe("gravity-circuit-love"); val o = g.settings!!.options.single()
        kept["gravity-circuit-love|touch"] = "gone"
        assertEquals(mapOf("touch" to "auto"), settings.values(g))
        val bad = o.copy(choices = o.choices + ChoiceSpec("x", "X", extras = mapOf("porthub_game_path" to "/other")))
        assertTrue(SettingsSpec(1, listOf(bad)).usable(g).isEmpty())
        assertTrue(SettingsSpec(2, listOf(o)).usable(g).isEmpty())
        assertTrue(SettingsSpec(1, listOf(o)).usable(recipe("etg-unity")).isEmpty())
        val fps = recipe("etg-unity").settings!!.options.single()
        assertTrue(SettingsSpec(1, listOf(fps)).usable(g).isEmpty())
        assertTrue("not a Mono game", SettingsSpec(1, listOf(fps)).usable(recipe("tunic-unity")).isEmpty())
        assertFalse(fps.copy(choices = fps.choices + ChoiceSpec("0", "0", runner = mapOf("fps" to 1))).valid)
        assertFalse(fps.copy(choices = fps.choices + ChoiceSpec("x", "x", runner = mapOf("other" to 60))).valid)
    }

    @Test fun theRunnerGetsOnlyWhatWasChosen() {
        val d = recipe("darkwood-unity")
        assertEquals(emptyMap<String, Int>(), settings.runner(d))
        settings.set(d, d.settings!!.options.first { it.id == "fps" }, "30")
        assertEquals(mapOf("fps" to 30), settings.runner(d))
        settings.set(d, d.settings!!.options.first { it.id == "resolution" }, "720")
        assertEquals(mapOf("fps" to 30, "height" to 720), settings.runner(d))
        settings.reset(d)
        assertEquals(emptyMap<String, Int>(), settings.runner(d))
        assertEquals(null, settings.runner(recipe("gravity-circuit-love")))
    }

    @Test fun aReportHasTheEndOfTheLog() {
        val f = File.createTempFile("log", ".txt").apply { writeText("first line\nsecond\nthird\n") }
        assertEquals("third\n", logTail(f, 10)); assertEquals(f.readText(), logTail(f)); f.delete()
    }
}
