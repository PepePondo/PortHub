package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class ResidentEvil7XhynRecipeTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "resident-evil-7-xhyn" }

    @Test fun checksTheLayoutBeforePlacingFiles() {
        val data = recipe.data
        assertEquals("shared", data.mode)
        assertEquals("Android/media/ch.plum.re7recomp/game", data.target)
        assertFalse(recipe.verified)
        assertTrue(Regex(recipe.apk.assetPattern).matches("ResidentEvil7-Android-Lazy-0.3.5.apk"))
        val root = Files.createTempDirectory("port-layout").toFile()
        try {
            val paths = listOf(
                "re7.exe",
                "re_chunk_000.pak",
            )
            for (path in paths) {
                val file = File(root, path)
                file.parentFile!!.mkdirs()
                file.writeText("fixture")
            }
            assertTrue(DataPlacer.planFiles(root, data).missing.isEmpty())
            assertTrue(File(root, paths.first()).delete())
            assertTrue("re7.exe" in DataPlacer.planFiles(root, data).missing)
        } finally {
            root.deleteRecursively()
        }
    }
}
