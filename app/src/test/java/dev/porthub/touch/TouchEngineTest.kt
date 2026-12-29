package dev.porthub.touch

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class TouchEngineTest {
    private val profile = TouchProfile("Test").apply {
        controls += TouchControl(TouchControl.STICK, "LEFT", 0.2f, 0.7f, 1f)
        controls += TouchControl(TouchControl.DPAD, "DPAD", 0.2f, 0.25f, 1f)
        controls += TouchControl(TouchControl.BUTTON, "A", 0.9f, 0.8f, 1f)
        controls += TouchControl(TouchControl.BUTTON, "B", 0.8f, 0.5f, 1f)
        controls += TouchControl(TouchControl.BUTTON, "R2", 0.9f, 0.1f, 1f)
    }
    private val engine = TouchEngine(profile).apply { area(0f, 0f, 2000f, 1000f) }
    private fun c(i: Int) = profile.controls[i]

    @Test fun movingAndAttackingAtTheSameTime() {
        engine.down(0, engine.x(c(0)), engine.y(c(0)))
        engine.move(0, engine.x(c(0)) + 300, engine.y(c(0)))
        engine.down(7, engine.x(c(2)), engine.y(c(2)))
        engine.down(3, engine.x(c(3)), engine.y(c(3)))
        engine.down(4, engine.x(c(4)), engine.y(c(4)))
        assertEquals(3, engine.buttons())
        assertEquals("past its edge a stick is fully pushed", 1f, engine.axes()[0], 0.001f)
        assertEquals(1f, engine.axes()[5], 0f)
        engine.up(7)
        assertEquals("the others stay held", 2, engine.buttons())
        assertEquals(1f, engine.axes()[0], 0.001f)
        engine.up(0); engine.up(3); engine.up(4)
        assertEquals(0, engine.buttons())
        assertTrue(engine.axes().all { it == 0f })
    }

    @Test fun nothingStaysPressed() {
        engine.down(0, engine.x(c(2)), engine.y(c(2)))
        engine.releaseAll(); assertEquals(0, engine.buttons())
        engine.down(0, engine.x(c(2)), engine.y(c(2)))
        engine.use(profile.copy()); assertEquals(0, engine.buttons())
        val a = engine.profile().controls[2]
        engine.down(0, engine.x(a), engine.y(a))
        engine.area(0f, 0f, 1000f, 2000f); assertEquals("the screen turned", 0, engine.buttons())
    }

    @Test fun deadZoneAndSensitivity() {
        val r = engine.halfWidth(c(0))
        fun push(part: Float): Float { engine.down(0, engine.x(c(0)), engine.y(c(0))); engine.move(0, engine.x(c(0)), engine.y(c(0)) + r * part); return engine.axes()[1] }
        profile.deadzone = 0.2f
        assertEquals(0f, push(0.19f), 0f)
        assertEquals(0.5f, push(0.6f), 0.001f)
        profile.sensitivity = 2f
        assertEquals(1f, push(0.6f), 0.001f)
    }

    @Test fun theDpadHasDiagonals() {
        fun at(dx: Float, dy: Float): Int { engine.down(0, engine.x(c(1)), engine.y(c(1))); engine.move(0, engine.x(c(1)) + dx, engine.y(c(1)) + dy); return engine.buttons() }
        assertEquals(0, at(5f, 5f))
        assertEquals(TouchControl.RIGHT, at(100f, 10f))
        assertEquals(TouchControl.UP, at(0f, -100f))
        assertEquals(TouchControl.DOWN or TouchControl.LEFT, at(-90f, 90f))
    }

    @Test fun otherTouchesBelongToTheGame() {
        assertNull(engine.down(0, 1000f, 500f))
        engine.move(0, engine.x(c(2)), engine.y(c(2)))
        assertEquals("a finger can't slide onto a control", 0, engine.buttons())
    }

    @Test fun theDefaultLayoutIsTheXboxStyleGamepad() {
        assertEquals("Standard gamepad", TouchSettings.standard().profile().name)
    }

    @Test fun playersSeeTheXboxNames() {
        val names = listOf("L1" to "LB", "R1" to "RB", "L2" to "LT", "R2" to "RT", "START" to "MENU", "A" to "A")
        for ((bind, name) in names) assertEquals(name, TouchControl(TouchControl.BUTTON, bind, 0f, 0f, 1f).text())
    }

    /** Games built with an earlier PortHub refuse a layout with a name they don't know. */
    @Test fun layoutsAreSavedWithTheNamesEarlierGamesKnow() {
        val known = setOf("A", "B", "X", "Y", "L1", "R1", "L2", "R2", "L3", "R3", "START", "SELECT", "LEFT", "RIGHT", "DPAD", "MENU")
        for (p in TouchProfile.presets()) for (c in p.controls) assertTrue("${p.name}: ${c.bind}", c.bind in known)
        assertTrue(known.containsAll(TouchControl.BUTTONS))
        assertEquals(listOf("L1", "R1", "L2", "R2"), listOf("LB", "RB", "LT", "RT").map { TouchControl(TouchControl.BUTTON, it, 0f, 0f, 1f).bind })
    }

    @Test fun theFormerStandardHasTheBumpersOnTop() {
        val p = TouchSettings.formerStandard().profile()
        assertEquals("Action", p.name)
        assertEquals(listOf(0.07f, 0.07f, 0.2f, 0.2f), listOf("L1", "R1", "L2", "R2").map { b -> p.controls.first { it.bind == b }.y })
    }

    @Test fun triggersSitAboveTheBumpers() {
        val p = TouchSettings.standard().profile()
        fun y(bind: String) = p.controls.first { it.bind == bind }.y
        assertTrue("LT above LB", y("L2") < y("L1"))
        assertTrue("RT above RB", y("R2") < y("R1"))
    }

    @Test fun bumpersAndTriggersKeepTheirBitsAndAxes() {
        val p = TouchProfile("T").apply {
            controls += TouchControl(TouchControl.BUTTON, "LB", 0.1f, 0.1f, 1f)
            controls += TouchControl(TouchControl.BUTTON, "RB", 0.9f, 0.1f, 1f)
            controls += TouchControl(TouchControl.BUTTON, "LT", 0.1f, 0.3f, 1f)
            controls += TouchControl(TouchControl.BUTTON, "RT", 0.9f, 0.3f, 1f)
        }
        val e = TouchEngine(p).apply { area(0f, 0f, 2000f, 1000f) }
        fun press(i: Int) { val c = p.controls[i]; e.down(i, e.x(c), e.y(c)) }
        press(0); press(1); press(2); press(3)
        assertEquals((1 shl 9) or (1 shl 10), e.buttons())
        assertEquals(1f, e.axes()[4], 0f)
        assertEquals(1f, e.axes()[5], 0f)
    }

    @Test fun presetsFitEveryScreen() {
        for (p in TouchProfile.presets()) {
            assertEquals(p.name, 1, p.controls.count { it.kind == TouchControl.MENU })
            assertTrue(p.name, p.controls.all { it.valid() } && p.controls.size <= TouchProfile.MOST_CONTROLS)
            for ((w, h) in listOf(1920f to 1080f, 2400f to 1080f, 2048f to 1536f)) {
                val e = TouchEngine(p).apply { area(0f, 0f, w, h) }
                for (a in p.controls) {
                    assertTrue(e.x(a) - e.halfWidth(a) >= -0.01 && e.x(a) + e.halfWidth(a) <= w + 0.01 && e.y(a) - e.halfHeight(a) >= -0.01 && e.y(a) + e.halfHeight(a) <= h + 0.01)
                    assertEquals("${p.name}: ${a.text()} on ${w}x$h is under another control", a, e.at(e.x(a), e.y(a)))
                    for (b in p.controls) if (a !== b) {
                        val round = !wide(a) && !wide(b)
                        val apart = if (round) Math.hypot((e.x(a) - e.x(b)).toDouble(), (e.y(a) - e.y(b)).toDouble()) >= e.halfWidth(a) + e.halfWidth(b) - 1
                            else Math.abs(e.x(a) - e.x(b)) >= e.halfWidth(a) + e.halfWidth(b) - 1 || Math.abs(e.y(a) - e.y(b)) >= e.halfHeight(a) + e.halfHeight(b) - 1
                        assertTrue("${p.name}: ${a.text()} and ${b.text()} overlap on ${w}x$h", apart)
                    }
                }
            }
        }
    }
    private fun wide(c: TouchControl) = c.halfWidth(1f) != c.halfHeight(1f)

    @Test fun editsCanBeUndone() {
        val e = TouchEdit(profile)
        e.selected = 2
        e.begin(); e.moveTo(0.513f, 2f)
        assertEquals("snapped", 0.52f, e.control().x, 0.0001f); assertEquals("kept on the screen", 1f, e.control().y, 0f)
        assertTrue(e.duplicate()); assertEquals(6, e.profile().controls.size)
        assertTrue(e.delete()); assertEquals(5, e.profile().controls.size)
        e.undo(); e.undo(); e.undo()
        assertEquals(0.9f, e.profile().controls[2].x, 0f); assertFalse(e.canUndo())
        e.redo(); assertEquals(0.52f, e.profile().controls[2].x, 0.0001f)
        assertEquals("the original isn't touched", 0.9f, profile.controls[2].x, 0f)
    }

    @Test fun thePortHubButtonStays() {
        val e = TouchEdit(TouchProfile.presets()[0])
        e.selected = e.profile().controls.indexOfFirst { it.kind == TouchControl.MENU }
        assertFalse(e.delete()); assertFalse(e.duplicate())
        assertNotNull(e.control())
        while (e.add(TouchControl.BUTTON, "A")) Unit
        assertEquals(TouchProfile.MOST_CONTROLS, e.profile().controls.size)
    }
}
