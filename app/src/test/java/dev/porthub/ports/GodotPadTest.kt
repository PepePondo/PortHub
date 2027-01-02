package dev.porthub.ports

import dev.porthub.godotrunner.GodotPad
import dev.porthub.touch.TouchControl
import java.io.File
import org.junit.Assert.*
import org.junit.Test

class GodotPadTest {
    private class Recorder(signed: Boolean) : GodotPad(signed) {
        val events = mutableListOf<String>()
        override fun connect() { events.add("connect") }
        override fun button(index: Int, down: Boolean) { events.add("button $index $down") }
        override fun axis(index: Int, value: Float) { events.add("axis $index $value") }
        override fun hat(x: Int, y: Int) { events.add("hat $x $y") }
    }

    @Test fun onlyConnectOnUseAndReleaseEverythingTogether() {
        val pad = Recorder(true)
        val axes = FloatArray(6)
        pad.update(0, axes)
        assertTrue(pad.events.isEmpty())
        val pressed = 1 or (1 shl 10) or TouchControl.UP or TouchControl.RIGHT
        axes[1] = -0.7f
        axes[4] = 1f
        repeat(2) { pad.update(pressed, axes) }
        axes.fill(0f)
        pad.update(0, axes)
        assertEquals(listOf("connect", "button 0 true", "button 10 true", "hat 1 -1", "axis 1 -0.7", "axis 4 1.0",
            "button 0 false", "button 10 false", "hat 0 0", "axis 1 0.0", "axis 4 -1.0"), pad.events)
    }

    @Test fun triggersMatchTheAndroidPlayerAndSticksKeepTheirRange() {
        for (v in listOf("4.1.1", "4.2.2", "4.4.1", "4.6.3")) {
            val spec = GodotSpec("example", v, LibsSpec("url", emptyMap()), "file.pck", "saves")
            assertEquals("", GodotBuilder.inputProperties(spec))
            val props = GodotBuilder.inputProperties(spec.copy(gamepad = true)).lines()
            assertTrue("touch=on" in props)
            val pad = Recorder("signedTriggers=on" in props)
            pad.update(0, floatArrayOf(0f, 0f, -0.25f, 0.6f, 0f, 0.25f))
            pad.update(0, FloatArray(6))
            assertEquals(listOf("connect", "axis 2 -0.25", "axis 3 0.6", if (v == "4.6.3") "axis 5 0.25" else "axis 5 -0.5",
                "axis 2 0.0", "axis 3 0.0", if (v == "4.6.3") "axis 5 0.0" else "axis 5 -1.0"), pad.events)
        }
    }

    @Test fun recipeAndTemplateAgreeAndPointerGamesKeepDirectTaps() {
        val games = RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).filter { it.godot != null }
        assertTrue(games.any { it.touch })
        assertTrue(games.any { !it.touch })
        for (r in games) {
            val spec = requireNotNull(r.godot)
            assertEquals(r.id, if (spec.gamepad) spec.packageName else null, r.touchPackage)
            assertEquals(r.id, r.touch, "touch=on" in GodotBuilder.inputProperties(spec).lines())
        }
    }
}
