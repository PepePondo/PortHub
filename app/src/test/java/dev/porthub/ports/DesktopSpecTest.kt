package dev.porthub.ports

import kotlinx.serialization.decodeFromString
import kotlinx.serialization.json.Json
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class DesktopSpecTest {
    private val existing = """{"packageName":"example.app","root":"Game","exe":"bin/App.exe","home":"Saves"}"""

    @Test fun existingGamesHaveNoExtraArguments() {
        assertEquals("", Json.decodeFromString<DesktopSpec>(existing).arguments)
    }

    @Test fun windowsArgumentsKeepTheirQuoting() {
        val spec = Json.decodeFromString<DesktopSpec>(
            existing.dropLast(1) + ""","arguments":"App -log=\"folder with spaces\""}"""
        )
        assertEquals("App -log=\"folder with spaces\"", spec.arguments)
        assertEquals("bin/App.exe", spec.exe)
    }

    @Test fun argumentsCannotAddPropertiesOrTruncateTheCommandLine() {
        for (separator in listOf("\\n", "\\r", "\\u0000")) {
            assertThrows(IllegalArgumentException::class.java) {
                Json.decodeFromString<DesktopSpec>(existing.dropLast(1) + ""","arguments":"App${separator}host=other"}""")
            }
        }
    }
}
