package dev.porthub

import android.app.Activity
import android.app.Instrumentation
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import dev.porthub.ports.PortBridge
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.runBlocking

/**
 * Asks an installed game app for its status as PortHub, which adb's shell can't do (it has no package name there):
 * `am instrument -w -e pkg <package> dev.porthub.test/dev.porthub.BridgeCheck`. Prints the answer, or why there is none.
 */
class BridgeCheck : Instrumentation() {
    private lateinit var pkg: String
    private var panel: String? = null
    override fun onCreate(arguments: Bundle) { super.onCreate(arguments); pkg = arguments.getString("pkg").orEmpty(); panel = arguments.getString("panel"); start() }

    @Suppress("DEPRECATION")
    override fun onStart() {
        val out = Bundle()
        panel?.let { PanelShots.show(this, it); return finish(Activity.RESULT_OK, out) }
        val ctx = targetContext
        val cert = ctx.packageManager.getPackageInfo(pkg, PackageManager.GET_SIGNING_CERTIFICATES).signingInfo!!.apkContentsSigners[0].toByteArray()
        val bridge = PortBridge(ctx, CoroutineScope(Dispatchers.IO))
        out.putString("host", bridge.hostProperties().replace('\n', ' '))
        out.putString("status", runBlocking { bridge.status(pkg, cert) }.toString())
        out.putString("wrongCert", runBlocking { bridge.status(pkg, ByteArray(8)) }.toString())
        for (v in listOf(mapOf("height" to 720, "fps" to 30), mapOf("fps" to 60), mapOf("fps" to 9999), mapOf("path" to 1), emptyMap()))
            out.putString("configure-$v", runBlocking { bridge.configure(pkg, cert, v) }.toString())
        for (m in listOf("status", "nonsense")) out.putString("raw-$m", runCatching {
            ctx.contentResolver.call(Uri.parse("content://$pkg.porthub"), m, null, null).apply { this?.size() }.toString()
        }.getOrElse { it.toString() })
        finish(Activity.RESULT_OK, out)
    }
}
