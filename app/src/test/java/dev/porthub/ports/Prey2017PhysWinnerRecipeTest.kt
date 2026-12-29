package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class Prey2017PhysWinnerRecipeTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == "prey-2017-phys-winner" }

    @Test fun checksTheLayoutBeforePlacingFiles() {
        val data = recipe.data
        assertEquals("shared", data.mode)
        assertEquals("Prey_2017", data.target)
        assertFalse(recipe.verified)
        assertTrue(Regex(recipe.apk.assetPattern).matches("prey-0.3-dev-e2c76388.apk"))
        val root = Files.createTempDirectory("port-layout").toFile()
        try {
            val paths = listOf(
                "Binaries/Danielle/x64/Release/PreyDll.dll",
                "Binaries/Danielle/x64/Release/bink2w64.dll",
                "GameSDK/Precache/patch.pak",
                "system.cfg",
                "Engine/test.bin",
                "Localization/test.bin",
            )
            for (path in paths) {
                val file = File(root, path)
                file.parentFile!!.mkdirs()
                file.writeText("fixture")
            }
            assertTrue(DataPlacer.planFiles(root, data).missing.isEmpty())
            assertTrue(File(root, paths.first()).delete())
            assertTrue("Binaries/Danielle/x64/Release/PreyDll.dll" in DataPlacer.planFiles(root, data).missing)
        } finally {
            root.deleteRecursively()
        }
    }
}
