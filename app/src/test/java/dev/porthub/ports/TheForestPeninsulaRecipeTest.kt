package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class TheForestPeninsulaRecipeTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "the-forest-peninsula" }

    @Test fun checksTheLayoutBeforePlacingFiles() {
        val data = recipe.data
        assertEquals("shared", data.mode)
        assertEquals("Android/obb/ch.plum.theforest", data.target)
        assertFalse(recipe.verified)
        assertTrue(Regex(recipe.apk.assetPattern).matches("ProjectPeninsula-Android-Lazy-0.2.6.apk"))
        val root = Files.createTempDirectory("port-layout").toFile()
        try {
            val paths = listOf(
                "TheForest.exe",
                "TheForest_Data/globalgamemanagers",
                "TheForest_Data/Managed/Assembly-CSharp.dll",
                "TheForest_Data/Plugins/fmod.dll",
            )
            for (path in paths) {
                val file = File(root, path)
                file.parentFile!!.mkdirs()
                file.writeText("fixture")
            }
            assertTrue(DataPlacer.planFiles(root, data).missing.isEmpty())
            assertTrue(File(root, paths.first()).delete())
            assertTrue("TheForest.exe" in DataPlacer.planFiles(root, data).missing)
        } finally {
            root.deleteRecursively()
        }
    }
}
