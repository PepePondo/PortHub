package dev.porthub.ports

import android.content.Context
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.withTimeoutOrNull
import java.security.MessageDigest

/** What a port says about itself over the bridge. Null: it didn't say. */
data class PortStatus(
    /** The game is open right now, so its files and saves must be left alone. */
    val running: Boolean?,
    /** It can read Internal storage, where its files are. */
    val storage: Boolean?,
    /** It has stayed open long enough at least once to count as working. */
    val ran: Boolean?,
)

/**
 * PortHub's side of the bridge: calls to a content provider inside the port's app. Ports answer only the PortHub that set
 * them up, and PortHub only calls an app signed with the certificate it expects. Every call is optional: a port without a
 * bridge, or with a newer one, just has no status.
 *
 * Protocol 1: provider "<package>.porthub", methods "capabilities" ([PROTOCOL], [METHODS]) and "status" ("running",
 * "storage", "ran"). Hades' save provider (HadesSaves) is older and has its own methods, with the same checks.
 */
class PortBridge(private val context: Context, private val scope: CoroutineScope) {

    /** Whether [authority] belongs to [pkg], and [pkg] is signed with [certificate]. */
    fun trusted(pkg: String, authority: String, certificate: ByteArray?): Boolean = Build.VERSION.SDK_INT >= 28 && certificate != null &&
        context.packageManager.resolveContentProvider(authority, 0)?.packageName == pkg &&
        context.packageManager.hasSigningCertificate(pkg, certificate, PackageManager.CERT_INPUT_RAW_X509)

    /** The status of [pkg], an app PortHub built and signed with [certificate]. Null when it has no bridge or doesn't answer in time. */
    suspend fun status(pkg: String, certificate: ByteArray?): PortStatus? {
        val authority = "$pkg.porthub"
        if (!trusted(pkg, authority, certificate)) return null
        val uri = Uri.parse("content://$authority")
        // The call can't be cancelled, so it's left behind if the port hangs.
        val answer = scope.async(Dispatchers.IO) {
            runCatching {
                val can = context.contentResolver.call(uri, "capabilities", null, null)
                if (can?.getInt(PROTOCOL) != 1 || "status" !in can.getStringArray(METHODS).orEmpty()) null
                else context.contentResolver.call(uri, "status", null, null)
            }.getOrNull()
        }
        val b = withTimeoutOrNull(TIMEOUT_MS) { answer.await() } ?: return null
        fun flag(b: Bundle, key: String) = if (b.containsKey(key)) b.getBoolean(key) else null
        return PortStatus(flag(b, "running"), flag(b, "storage"), flag(b, "ran"))
    }

    /** What a port PortHub builds needs to know to recognise it: written into the app's porthub.properties. */
    fun hostProperties(): String {
        val cert = signers(context, context.packageName).firstOrNull() ?: return ""
        return "host=${context.packageName}\nhostCert=$cert\n"
    }

    companion object {
        const val PROTOCOL = "protocol"
        const val METHODS = "methods"
        private const val TIMEOUT_MS = 5_000L

        /** SHA-256 of each certificate [pkg] is signed with, the current one first. Empty when it isn't installed. */
        fun signers(context: Context, pkg: String): List<String> = runCatching {
            val pm = context.packageManager
            @Suppress("DEPRECATION")
            val found = if (Build.VERSION.SDK_INT >= 28) pm.getPackageInfo(pkg, PackageManager.GET_SIGNING_CERTIFICATES).signingInfo?.apkContentsSigners
            else pm.getPackageInfo(pkg, PackageManager.GET_SIGNATURES).signatures
            found.orEmpty().map { sha256(it.toByteArray()) }
        }.getOrDefault(emptyList())

        fun sha256(bytes: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
    }
}
