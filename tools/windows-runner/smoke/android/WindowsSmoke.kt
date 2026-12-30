package dev.porthub

import android.app.Activity
import android.app.Instrumentation
import android.os.Bundle
import android.os.SystemClock
import dev.porthub.ports.ApkSource
import dev.porthub.ports.DataSpec
import dev.porthub.ports.DesktopSpec
import dev.porthub.ports.Recipe
import kotlinx.coroutines.runBlocking
import java.io.File

/** Test-only host. No catalog entries, accounts, downloads or network calls needed. */
class WindowsSmoke : Instrumentation() {
    private lateinit var step: String

    override fun onCreate(arguments: Bundle) {
        super.onCreate(arguments)
        step = arguments.getString("step").orEmpty()
        start()
    }

    override fun onStart() {
        waitForIdleSync()
        val result = Bundle()
        val status = try {
            check(targetContext.packageName == "dev.porthub.winsmoke")
            val services = PortHubApp.services
            val dir = "Download/PortHubWindowsSmoke"
            val spec = DesktopSpec(
                packageName = "dev.porthub.winfixture", root = "$dir/Game",
                exe = "Example/Binaries/Win64/Probe.exe", home = "$dir/Home",
                arguments = "Probe \"two words\"",
                libraries = listOf("Engine/Binaries/Module.dll", "Engine/Binaries/Core.dll")
            )
            val recipe = Recipe(
                id = "windows-smoke", name = "Windows runner fixture",
                apk = ApkSource(packageName = spec.packageName),
                data = DataSpec(mode = "shared", target = spec.root), windows = spec
            )
            val builder = services.desktopBuilder
            val folder = requireNotNull(builder.rootDir(spec).parentFile)
            when (step) {
                "build" -> {
                    check(builder.hasGame(spec)) { "Missing fixture files" }
                    builder.setPlaced(spec, true)
                    val apk = runBlocking { builder.build(recipe) { _, _ -> } }
                    apk.copyTo(File(folder, "fixture.apk"), overwrite = true)
                }
                "launch" -> {
                    val log = File(folder, "Logs/game.log")
                    check(!log.exists()) { "Move the previous test log first" }
                    check(services.actions.launchPort(recipe))
                    val deadline = SystemClock.elapsedRealtime() + 30_000
                    var output = ""
                    while (SystemClock.elapsedRealtime() < deadline) {
                        if (log.isFile) output = log.readText()
                        if ("[kd] ended with " in output || "smoke FAIL" in output) break
                        SystemClock.sleep(200)
                    }
                    val lines = output.lines()
                    check(lines.any { it.trim() == "[kd] ended with 0" } &&
                        "smoke PASS" in output && "smoke FAIL" !in output &&
                        lines.count { it.endsWith("smoke finally") } == 2 &&
                        lines.count { it.endsWith("smoke caught") } == 2) {
                        "Runner did not pass. Check Logs/game.log.\n" + output.takeLast(900)
                    }
                }
                else -> error("Expected build or launch")
            }
            result.putString("smoke", "$step OK")
            Activity.RESULT_OK
        } catch (failure: Exception) {
            result.putString("failure", failure.stackTraceToString().take(1800))
            Activity.RESULT_CANCELED
        }
        finish(status, result)
    }
}
