package dev.porthub.ports

import kotlinx.serialization.decodeFromString
import kotlinx.serialization.json.Json
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class DesktopSpecTest {
    @get:Rule val tmp = TemporaryFolder()
    private val existing = """{"packageName":"example.app","root":"Game","exe":"bin/App.exe","home":"Saves"}"""

    @Test fun existingGamesHaveNoExtraArguments() {
        val spec = Json.decodeFromString<DesktopSpec>(existing)
        assertEquals("", spec.arguments)
        assertTrue(spec.libraries.isEmpty())
        assertEquals("", spec.windowsProperties())
    }

    @Test fun rebuildingRequiresAllLaunchFiles() {
        val spec = Json.decodeFromString<DesktopSpec>(existing)
        tmp.newFolder("bin")
        tmp.newFile(spec.exe)
        assertTrue(spec.hasLaunchFiles(tmp.root))
        val withLibraries = spec.copy(libraries = listOf("bin/Engine.dll", "Core.dll"))
        tmp.newFile("bin/Engine.dll")
        assertFalse(withLibraries.hasLaunchFiles(tmp.root))
        tmp.newFile("Core.dll")
        assertTrue(withLibraries.hasLaunchFiles(tmp.root))
    }

    @Test fun gameLibrariesKeepTheirRelativePaths() {
        val spec = Json.decodeFromString<DesktopSpec>(
            existing.dropLast(1) + ""","libraries":["bin/Engine.dll","Shared Files/Core.DLL"]}"""
        )
        assertEquals("\nlibraries=bin/Engine.dll|Shared Files/Core.DLL\n", spec.windowsProperties())
    }

    @Test fun gameLibrariesRejectAmbiguousOrExternalPaths() {
        val spec = Json.decodeFromString<DesktopSpec>(existing)
        for (path in listOf("/a.dll", "C:/a.dll", "bin\\a.dll", "x/../a.dll", "./a.dll", "a//b.dll",
            "a|b.dll", "a\nhost=b.dll", "x/.dll", "a.exe", "x".repeat(508) + ".dll")) {
            assertThrows(IllegalArgumentException::class.java) { spec.copy(libraries = listOf(path)) }
        }
        assertThrows(IllegalArgumentException::class.java) { spec.copy(libraries = listOf("Bin/A.dll", "a.DLL")) }
        assertThrows(IllegalArgumentException::class.java) { spec.copy(libraries = List(33) { "$it.dll" }) }
    }

    @Test fun windowsArgumentsKeepTheirQuoting() {
        val spec = Json.decodeFromString<DesktopSpec>(
            existing.dropLast(1) + ""","arguments":"App -log=\"folder with spaces\""}"""
        )
        assertEquals("App -log=\"folder with spaces\"", spec.arguments)
        assertEquals("\narguments=App -log=\"folder with spaces\"\n", spec.windowsProperties())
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
