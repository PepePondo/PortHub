package dev.porthub.ports

import dev.porthub.touch.TouchControl
import dev.porthub.touch.TouchProfile
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.intOrNull

/**
 * Butterscotch receives a layout per game, even though its APK is shared. Retain the recipe's
 * actions, including keyboard and mouse emulation. [keyboard] maps virtual key codes to the places
 * of named buttons, e.g. a game's Z action at A. A missing control keeps its original placement.
 */
@Serializable
data class GameMakerPositions(val keyboard: Map<String, String> = emptyMap()) {
    private fun JsonObject.value(name: String) = (this[name] as? JsonPrimitive)?.content

    private fun match(element: JsonObject, controls: List<TouchControl>): TouchControl? {
        fun find(kind: String, bind: String? = null) = controls.firstOrNull { it.kind == kind && (bind == null || it.bind == bind) }
        return when (element.value("type")) {
            "AnalogJoystick" -> find(TouchControl.STICK, element.value("stick") ?: return null)
            "Joystick" -> find(TouchControl.DPAD) ?: find(TouchControl.STICK, "LEFT")
            "Key" -> {
                val binding = element["binding"] as? JsonObject ?: return null
                val button = when (binding.value("type")) {
                    "GamepadButton" -> buttons.getOrNull((binding["button"] as? JsonPrimitive)?.intOrNull ?: return null)
                    "Keyboard" -> keyboard[binding.value("vk")]
                    else -> null
                }
                find(TouchControl.BUTTON, button ?: return null)
            }
            else -> null
        }
    }

    internal fun place(layout: JsonArray, profile: TouchProfile): JsonArray = JsonArray(layout.map { item ->
        val element = item as? JsonObject ?: return@map item
        val type = element.value("type")
        // Keep the runner's menu and speed controls together, clear of the shared right trigger.
        if (type == "Menu" || type == "FastForward") {
            return@map JsonObject(element + mapOf("positionX" to JsonPrimitive(if (type == "Menu") 0.46 else 0.54)))
        }
        val c = match(element, profile.controls) ?: return@map item
        // Butterscotch uses square buttons. PortHub's shoulder buttons are short rectangles.
        val diameter = when {
            c.kind != TouchControl.BUTTON -> 0.30f
            c.bind in listOf("A", "B", "X", "Y", "L3", "R3") -> 0.14f
            else -> 0.11f
        } * c.size
        val edge = diameter / 2
        JsonObject(element + mapOf(
            "positionX" to JsonPrimitive(c.x.coerceIn(edge, 1 - edge)),
            "positionY" to JsonPrimitive(c.y.coerceIn(edge, 1 - edge)),
            "scale" to JsonPrimitive(diameter),
            "opacity" to JsonPrimitive(profile.opacity),
        ))
    })

    private companion object {
        // Butterscotch Gamepad.Button order, which differs from SDL's.
        val buttons = listOf("A", "B", "X", "Y", "L1", "R1", "L2", "R2", "SELECT", "START", "L3", "R3")
    }
}
