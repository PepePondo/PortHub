package dev.porthub.ports

import dev.porthub.steam.SteamDownloads
import dev.porthub.steam.SteamManager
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

    @Test fun preallocatedCardFilesDoNotReleaseProgressBeforeChunksArrive() {
        val size = 64L shl 20
        val start = SteamDownloads.startingBytes(card = true, allocated = size)
        assertEquals(0f, SteamDownloads.progressFraction(start, size))
        val received = SteamDownloads.receivedBytes(mapOf(1 to size / 4), emptyMap())
        assertEquals(.25f, SteamDownloads.progressFraction(start + received, size))
        assertEquals(size / 4, SteamDownloads.startingBytes(card = false, allocated = size / 4))
    }

    @Test fun quickFailuresWaitForTheNextAllowedConnection() {
        assertEquals(5_000L, SteamManager.retryDelay(0))
        assertEquals(4_000L, SteamManager.retryDelay(1_000))
        assertEquals(3_000L, SteamManager.retryDelay(10_000))
    }

    @Test fun smallFilesAdvanceProgressWithoutCountingThemTwice() {
        val files = mapOf(1 to 100L, 2 to 50L)
        assertEquals(150L, SteamDownloads.receivedBytes(emptyMap(), files))
        assertEquals(250L, SteamDownloads.receivedBytes(mapOf(1 to 200L, 2 to 10L), files))
    }

    @Test fun onlySuccessCanReportCompletion() {
        assertEquals(0f, SteamDownloads.progressFraction(0, 0))
        assertEquals(0f, SteamDownloads.progressFraction(0, 4_830))
        assertEquals(.25f, SteamDownloads.progressFraction(1_000, 4_000))
        assertEquals(.99f, SteamDownloads.progressFraction(9_000, 4_830))
    }
}
