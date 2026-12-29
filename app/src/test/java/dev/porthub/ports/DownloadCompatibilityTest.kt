package dev.porthub.ports

import dev.porthub.steam.SteamDownloads
import org.junit.Assert.*
import org.junit.Test

class DownloadCompatibilityTest {
    private val builds = listOf("game-x86_64.apk", "game-arm64-v8a.apk", "game-universal.apk", "game-armv7.apk")

    @Test fun followsTheDeviceAbiOrder() {
        assertEquals(1, compatibleAsset(builds, listOf("arm64-v8a", "armeabi-v7a")))
        assertEquals(0, compatibleAsset(builds, listOf("x86_64", "x86")))
        assertEquals(3, compatibleAsset(builds, listOf("armeabi-v7a")))
        assertEquals(2, compatibleAsset(builds, listOf("x86")))
    }

    @Test fun rejectsExplicitMismatchButAllowsUntaggedApks() {
        assertNull(compatibleAsset(listOf("game-x86_64.apk"), listOf("x86")))
        assertNull(compatibleAsset(listOf("game-arm64.apk"), listOf("armeabi-v7a")))
        assertEquals(1, compatibleAsset(listOf("game-arm64.apk", "game.apk"), listOf("x86")))
        assertEquals(0, compatibleAsset(listOf("game-AARCH64.zip"), listOf("arm64-v8a")))
    }

    @Test fun takesTheLatestFixAddedToARelease() {
        val fixes = listOf("port-0.3.4.apk", "port-0.3.4v2.apk", "port-0.3.4v10.apk", "port-0.3.4v5.apk", "other-0.3.4v20.apk")
        assertEquals(2, latestFix(fixes, 0))
        assertEquals(2, latestFix(fixes, 1))
        assertEquals(1, latestFix(listOf("game-arm64-v8a.apk", "game-armeabi-v7a.apk"), 1))
        assertEquals(0, latestFix(listOf("port-legacy.apk", "port-0.3.4v2.apk"), 0))
    }

    @Test fun finishedFilesCountUntilTheNextChunkDoes() {
        assertEquals(0L, SteamDownloads.receivedBytes(emptyMap(), emptyMap()))
        assertEquals(500L, SteamDownloads.receivedBytes(emptyMap(), mapOf(1 to 500L)))
        assertEquals(1_300L, SteamDownloads.receivedBytes(mapOf(1 to 900L, 2 to 100L), mapOf(1 to 500L, 2 to 400L)))
    }

    @Test fun progressComesFromBytesActuallyOnDisk() {
        assertEquals(0f, SteamDownloads.progressFraction(0, 0))
        assertEquals(0f, SteamDownloads.progressFraction(0, 4_830))
        assertEquals(.25f, SteamDownloads.progressFraction(1_000, 4_000))
        assertEquals(.99f, SteamDownloads.progressFraction(9_000, 4_830))
    }
}
