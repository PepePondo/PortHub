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

    @Test fun countsPendingDepotsBeforeFirstChunk() {
        assertEquals(0f, SteamDownloads.transferFraction(emptyList(), 0))
        assertEquals(.25f, SteamDownloads.transferFraction(listOf(.5f), 2))
        assertEquals(.5f, SteamDownloads.transferFraction(listOf(1f, 0f), 2))
        assertEquals(.75f, SteamDownloads.transferFraction(listOf(1f, .5f), 0))
        assertTrue(SteamDownloads.transferFraction(listOf(1f), 0) < 1f)
        // Two small depots are done and the big one has barely started.
        val sizes = mapOf(1 to 50L, 2 to 50L, 3 to 9_900L)
        assertEquals(.01f, SteamDownloads.transferFraction(mapOf(1 to 1f, 2 to 1f), sizes, 0), .0001f)
        assertEquals(.505f, SteamDownloads.transferFraction(mapOf(1 to 1f, 2 to 1f, 3 to .5f), sizes, 0), .0001f)
        // A depot without a known size: count them equally, as before.
        assertEquals(.5f, SteamDownloads.transferFraction(mapOf(1 to 1f, 9 to 0f), sizes, 0))
    }
}
