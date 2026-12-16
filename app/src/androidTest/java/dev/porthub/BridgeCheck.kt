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
 * `-e drivers a.zip,b.zip` adds each package to the driver library, gives the app the last one that was accepted and then takes them
 * out of the library again (the app keeps its copy; `-e drivers none` has it go back to Android's driver). `-e safe 1` asks for a safe start.
 */
class BridgeCheck : Instrumentation() {
    private lateinit var pkg: String
    private var panel: String? = null
    private var drivers: List<String> = emptyList()
    private var safe = false
    override fun onCreate(arguments: Bundle) { super.onCreate(arguments); pkg = arguments.getString("pkg").orEmpty(); panel = arguments.getString("panel")
        drivers = arguments.getString("drivers").orEmpty().split(',').filter { it.isNotEmpty() }; safe = arguments.getString("safe") != null; start()
    }

    @Suppress("DEPRECATION")
    override fun onStart() {
        val out = Bundle()
        panel?.let { PanelShots.show(this, it); return finish(Activity.RESULT_OK, out) }
        val ctx = targetContext
        val cert = ctx.packageManager.getPackageInfo(pkg, PackageManager.GET_SIGNING_CERTIFICATES).signingInfo!!.apkContentsSigners[0].toByteArray()
        val bridge = PortBridge(ctx, CoroutineScope(Dispatchers.IO))
        waitForIdleSync() // the app has its services
        if (drivers.isNotEmpty() || safe) {
            runBlocking {
                val registry = PortHubApp.services.drivers
                val before = registry.installed.value.map { it.id }
                out.putString("supported", registry.supported().toString())
                val added = drivers.filter { it != "none" }.mapNotNull { zip ->
                    runCatching { registry.add(Uri.fromFile(java.io.File(zip))) }.onSuccess { out.putString("added-$zip", "$it usable ${registry.usable(it)}") }
                        .onFailure { out.putString("refused-$zip", it.toString()) }.getOrNull()
                }
                if (drivers.isNotEmpty()) added.lastOrNull().let { d -> out.putString("sent", bridge.setDriver(pkg, cert, d, d?.let(registry::folder)).toString()) }
                added.filter { it.id !in before }.forEach { registry.remove(it) }
                out.putString("left", registry.installed.value.toString())
                if (safe) out.putString("safe", bridge.startSafe(pkg, cert).toString())
                out.putString("status", bridge.status(pkg, cert).toString())
            }
            return finish(Activity.RESULT_OK, out)
        }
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
