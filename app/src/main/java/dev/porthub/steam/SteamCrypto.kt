package dev.porthub.steam

import javax.crypto.Cipher

/**
 * JavaSteam 1.8.0 decrypts every chunk of a download with BouncyCastle, in plain Java: 16 MB/s on an S24 FE, where Android's own
 * provider does 769 MB/s. The build points DepotChunk here (NativeChunkAes in build.gradle.kts).
 *
 * Only DepotChunk: signing in over TCP needs an RSA cipher that Android's provider doesn't have, so the rest of JavaSteam keeps
 * BouncyCastle.
 */
object SteamCrypto {
    private const val ANDROID = "AndroidOpenSSL"
    private const val JAVASTEAM = "BC"

    private val provider: String by lazy { choose { Cipher.getInstance(it, ANDROID) } }

    /** The provider for a chunk's ciphers. */
    @JvmStatic
    fun chunkProvider(): String = provider

    /** Android's, if it [has] both ciphers a chunk needs. */
    internal fun choose(has: (String) -> Unit): String =
        if (runCatching { has("AES/ECB/NoPadding"); has("AES/CBC/PKCS7Padding") }.isSuccess) ANDROID else JAVASTEAM
}
