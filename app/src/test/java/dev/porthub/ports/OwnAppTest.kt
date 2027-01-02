package dev.porthub.ports

import java.io.File
import java.nio.file.Files
import org.junit.Assert.*
import org.junit.Test

class OwnAppTest {
    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
    private fun recipe(app: OwnApp) = recipes.single { it.id == app.recipe }

    @Test fun `each app has its own name and is set up by PortHub alone`() {
        assertEquals(OwnApp.all.size, OwnApp.all.map { it.packageName }.toSet().size)
        for (app in OwnApp.all) {
            val r = recipe(app)
            assertSame(app, OwnApp.of(r))
            assertEquals("dev.porthub.${app.template}", r.apk.packageName)
            assertTrue(r.automatic && r.stepsInPort().isEmpty())
            assertFalse("the adapter fits one release", r.apk.tag == "latest")
            assertThrows(IllegalStateException::class.java) { app.checkRelease(File("src/main/assets/recipes.json")) }
        }
    }

    @Test fun `only the adapter is taken from PortHub's part`() {
        // The port's own first classes.dex always stays.
        for (app in OwnApp.all) assertFalse("classes.dex" in app.adapter.values)
    }

    @Test fun `Dishonored takes the build with no translated game code`() {
        val name = Regex(recipe(OwnApp.Dishonored).apk.assetPattern)
        assertTrue(name.matches("Dishonored-Android-0.1.13-lazy.apk"))
        assertFalse(name.matches("Dishonored-Android-0.1.13-aot.apk"))
    }

    @Test fun `the same files keep the imported copy`() {
        val name = OwnApp.Dishonored.folderName("5\ta.upk\ta.upk\n")
        assertEquals(name, OwnApp.Dishonored.folderName("5\ta.upk\ta.upk\n"))
        assertNotEquals(name, OwnApp.Dishonored.folderName("6\ta.upk\ta.upk\n"))
    }

    @Test fun `Furi refuses other files`() {
        assertThrows(IllegalArgumentException::class.java) { OwnApp.Furi.checkIndex("x".toByteArray()) }
    }

    @Test fun `no path leaves the game's folder`() {
        val path = "Furi_Data/Managed/Assembly-CSharp.dll"
        OwnApp.checkPaths(listOf(path))
        assertThrows(IllegalArgumentException::class.java) { OwnApp.checkPaths(listOf(path, path)) }
        for (name in listOf("/root", "../x", "x/../y", "./x", "x\\y", "x//y", "", "a\nb", "a\tb"))
            assertThrows(IllegalArgumentException::class.java) { OwnApp.checkPaths(listOf("Furi_Data/$name")) }
    }

    @Test fun `the game's app reads files in the download only`() {
        val root = Files.createTempDirectory("own-app").toFile()
        try {
            val game = File(root, "game/data").apply { mkdirs() }.parentFile!!
            File(game, "data/a.bin").writeText("a")
            File(root, "secret").writeText("s")
            File(root, "game2").apply { mkdirs() }.resolve("b").writeText("b")
            assertEquals("a", OwnAppFiles.inside(game, listOf("data", "a.bin"))?.readText())
            for (path in listOf(emptyList(), listOf("data"), listOf("..", "secret"), listOf("data", "..", "..", "secret"), listOf("../secret"), listOf("..", "game2", "b"), listOf("data", "gone")))
                assertNull(path.toString(), OwnAppFiles.inside(game, path))
        } finally {
            root.deleteRecursively()
        }
    }
}
