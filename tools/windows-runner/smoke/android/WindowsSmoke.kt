package dev.porthub

import android.app.Activity
import android.app.Instrumentation
import android.os.Bundle
import android.os.SystemClock
import dev.porthub.ports.ApkSource
import dev.porthub.ports.DataSpec
import dev.porthub.ports.DesktopSpec
import dev.porthub.ports.LaunchSpec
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
                "launch", "private" -> {
                    // The private route runs the same NativeActivity in the current-SDK
                    // debug host. It needs neither a game APK nor shared storage access.
                    val privateRun = step == "private"
                    val path = if (privateRun) File(targetContext.filesDir, "fixture") else folder
                    val log = File(path, "Logs/game.log")
                    check(!log.exists()) { "Move the previous test log first" }
                    val launchRecipe = if (privateRun) {
                        for (name in spec.libraries + spec.exe) {
                            val file = File(path, "Game/$name")
                            file.parentFile!!.mkdirs()
                            context.assets.open(name).use { input ->
                                file.outputStream().use { output -> input.copyTo(output) }
                            }
                        }
                        recipe.copy(
                            apk = ApkSource(packageName = targetContext.packageName),
                            windows = null,
                            launch = LaunchSpec("dev.porthub.windowsrunner.GameActivity", spec.root)
                        )
                    } else recipe
                    check(services.actions.launchPort(launchRecipe))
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
                else -> error("Expected build, launch or private")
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
