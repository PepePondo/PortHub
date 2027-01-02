package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class Outrun2006DmillerzxRecipeTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "outrun-2006-dmillerzx" }

    @Test fun checksTheLayoutBeforePlacingFiles() {
        val data = recipe.data
        assertEquals("shared", data.mode)
        assertEquals("ROMs/ports/outrun2006", data.target)
        assertFalse(recipe.verified)
        assertTrue(Regex(recipe.apk.assetPattern).matches("outrun2-c2c-android-v1.1.12-preview.apk"))
        val root = Files.createTempDirectory("port-layout").toFile()
        try {
            val paths = listOf(
                "OR2006C2C.EXE",
                "Media/test.bin",
                "Cars/test.bin",
                "Stage/test.bin",
                "Scripts/test.bin",
                "Sprite/test.bin",
            )
            for (path in paths) {
                val file = File(root, path)
                file.parentFile!!.mkdirs()
                file.writeText("fixture")
            }
            assertTrue(DataPlacer.planFiles(root, data).missing.isEmpty())
            assertTrue(File(root, paths.first()).delete())
            assertTrue("OR2006C2C.EXE" in DataPlacer.planFiles(root, data).missing)
        } finally {
            root.deleteRecursively()
        }
    }
}
