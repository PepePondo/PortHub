package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class FuriMak340RecipeTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "furi-mak340" }

    @Test fun checksTheLayoutBeforePlacingFiles() {
        val data = recipe.data
        assertEquals("private", data.mode)
        assertTrue(recipe.automatic)
        assertFalse(recipe.verified)
        assertTrue(Regex(recipe.apk.assetPattern).matches("furi-port-0.1.2.apk"))
        val root = Files.createTempDirectory("port-layout").toFile()
        try {
            val paths = listOf(
                "Furi_Data/Managed/Assembly-CSharp.dll",
                "Furi_Data/globalgamemanagers",
                "Furi_Data/StreamingAssets/Audio/GeneratedSoundBanks/Windows/Init.bnk",
                "Furi_Data/StreamingAssets/aa/StandaloneWindows64/test.bin",
            )
            for (path in paths) {
                val file = File(root, path)
                file.parentFile!!.mkdirs()
                file.writeText("fixture")
            }
            assertTrue(DataPlacer.planFiles(root, data).missing.isEmpty())
            assertTrue(File(root, paths.first()).delete())
            assertTrue("Furi_Data/Managed/Assembly-CSharp.dll" in DataPlacer.planFiles(root, data).missing)
        } finally {
            root.deleteRecursively()
        }
    }
}
