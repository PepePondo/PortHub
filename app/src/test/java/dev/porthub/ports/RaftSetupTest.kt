package dev.porthub.ports

import java.io.File
import org.junit.Assert.*
import org.junit.Test

class RaftSetupTest {
    private val recipe = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())
        .single { it.id == RaftSetup.ID }

    @Test fun isolatedRuntime() {
        assertNotNull(RaftSetup.forBuild(recipe, false).unavailable)
        assertTrue(RaftSetup.forBuild(recipe, true).automatic && recipe.experimental && !recipe.verified)
        assertEquals("dev.porthub.raft", recipe.apk.packageName)
        assertEquals("v0.1.0", recipe.apk.tag)
        assertEquals("https://github.com/arieco57/raft-recomp/releases/download/v0.1.0/RaftRecomp-Installer.apk", recipe.apk.directUrl)
        assertTrue(Regex(recipe.apk.assetPattern).matches("RaftRecomp-Installer.apk"))
        assertFalse(Regex(recipe.apk.assetPattern).matches("Raft-Android-0.1.0-aot.apk"))
        assertThrows(IllegalStateException::class.java) { RaftSetup.validateRuntime(File("src/main/assets/recipes.json")) }
    }

    @Test fun needsTheWindowsRuntimeAndData() {
        RaftSetup.checkArchive(emptyList())
        assertThrows(IllegalArgumentException::class.java) { RaftSetup.checkVersion(byteArrayOf().inputStream()) }
        assertThrows(IllegalArgumentException::class.java) {
            RaftSetup.checkVersion(ByteArray(3_211_776).inputStream())
        }
        for (path in listOf("Raft.exe", RaftSetup.ASSEMBLY, "Raft_Data/StreamingAssets", "Raft_Data/level0")) {
            assertTrue(path in recipe.data.requiredFiles)
            assertThrows(IllegalArgumentException::class.java) { RaftSetup.checkArchive(listOf(path)) }
        }
    }
}
