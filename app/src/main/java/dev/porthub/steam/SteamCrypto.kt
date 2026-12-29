package dev.porthub.steam

import java.security.GeneralSecurityException
import javax.crypto.Cipher

/** Called only by DepotChunk.process (see ChunkCiphers in build.gradle.kts).
 * JavaSteam also uses its own provider for TCP sign-in. Leave that provider in place. */
object SteamCrypto {
    @JvmStatic
    fun chunkCipher(transformation: String, fallback: String): Cipher = try {
        Cipher.getInstance(transformation, "AndroidOpenSSL")
    } catch (_: GeneralSecurityException) {
        Cipher.getInstance(transformation, fallback)
    }
}
