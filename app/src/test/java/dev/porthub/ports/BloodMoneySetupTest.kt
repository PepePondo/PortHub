package dev.porthub.ports

import java.io.File
import java.nio.file.Files
import org.junit.Assert.*
import org.junit.Test

class BloodMoneySetupTest {
    private val r = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == BloodMoneySetup.ID }

    @Test fun automaticIsolatedPackage() {
        assertTrue(r.automatic && r.experimental && !r.verified)
        assertEquals("dev.porthub.bloodmoney", r.apk.packageName)
        assertEquals("v0.1.25", r.apk.tag)
        assertEquals("https://github.com/RobiasTheTieper/open-blood-money/releases/download/v0.1.25/openbloodmoney-v0.1.25-android-arm64.apk", r.apk.directUrl)
        assertTrue(Regex(r.apk.assetPattern).matches("openbloodmoney-v0.1.25-android-arm64.apk"))
        assertThrows(IllegalStateException::class.java) { BloodMoneySetup.validateRuntime(File("src/main/assets/recipes.json")) }
    }

    @Test fun onlyLayoutsAcceptedByTheRuntime() {
        BloodMoneySetup.checkArchive("", emptyList())
        BloodMoneySetup.checkArchive("Hitman Blood Money", emptyList())
        assertThrows(IllegalArgumentException::class.java) { BloodMoneySetup.checkArchive("Games/Hitman", emptyList()) }
        assertThrows(IllegalArgumentException::class.java) { BloodMoneySetup.checkArchive("", listOf("Scenes/M00")) }
    }

    @Test fun recognizesSteamCaseAndRejectsMissingScene() {
        val root = Files.createTempDirectory("hitman").toFile()
        try {
            for (name in listOf("Scenes/HitmanBloodMoney.ZIP", "Scenes/M00/M00.zip","pc_eng.str")) {
                File(root, name).apply { parentFile!!.mkdirs(); writeText("fixture") }
            }
            assertTrue(DataPlacer.planFiles(root, r.data).missing.isEmpty())
            assertTrue(File(root,"Scenes/HitmanBloodMoney.ZIP").delete())
            assertTrue(DataPlacer.planFiles(root, r.data).missing.isNotEmpty())
        } finally {
            root.deleteRecursively()
        }
    }
}
