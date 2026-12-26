package dev.porthub.providers

import dev.porthub.ports.Recipe
import dev.porthub.setup.SetupStep

/** Games in one of PortHub's own runners: the files go to shared storage, then PortHub builds the app that runs them there. */
abstract class RunnerProvider(override val id: String) : PortProvider {
    override val ownApp = true

    protected abstract fun packageName(recipe: Recipe): String

    /** Where the files and saves went, for the player. */
    protected abstract fun places(recipe: Recipe): String

    override fun steps(recipe: Recipe) = listOf(SetupStep.PREPARE, SetupStep.BUILD, SetupStep.INSTALL)

    override suspend fun prepare(host: SetupHost) {
        host.step(SetupStep.PREPARE)
        host.say("Putting the game files in place")
        host.run(SetupPart.FILES, "Moving game files") { place(host) }
        host.step(SetupStep.BUILD)
        host.say("Building ${host.game.name} for Android")
        host.run(SetupPart.APP, "Building ${host.game.name}") { build(host) }
    }

    override suspend fun buildAgain(host: SetupHost): String {
        if (!host.runner.placed) {
            host.step(SetupStep.PREPARE)
            host.progress(SetupPart.FILES, null, "Moving the game files into place")
            place(host)
        }
        host.step(SetupStep.BUILD)
        return build(host)
    }

    /** The files only count as in place once all of them are. */
    private suspend fun place(host: SetupHost): String {
        host.runner.placed = false
        return host.placeFiles().also { host.runner.placed = true }
    }

    private suspend fun build(host: SetupHost): String {
        host.installMade(packageName(host.recipe)) { host.runner.build(it) }
        // A new install has none. Not worth failing the setup over: the Graphics settings send it again.
        try {
            host.runner.sendDriver()
        } catch (e: kotlinx.coroutines.CancellationException) {
            throw e
        } catch (_: Exception) {
        }
        return "Installed ${host.game.name}. ${places(host.recipe)}"
    }
}

object MacProvider : DesktopProvider("macos") {
    override fun handles(recipe: Recipe) = recipe.macos != null
}

object WindowsProvider : DesktopProvider("windows") {
    override fun handles(recipe: Recipe) = recipe.windows != null
}

abstract class DesktopProvider(id: String) : RunnerProvider(id) {
    override fun packageName(recipe: Recipe) = requireNotNull(recipe.desktop).packageName
    override fun places(recipe: Recipe) = recipe.desktop!!.let { "Its files are in Internal storage/${it.root}, saves in Internal storage/${it.home}" }
}

object GodotProvider : RunnerProvider("godot") {
    override fun handles(recipe: Recipe) = recipe.godot != null
    override fun packageName(recipe: Recipe) = requireNotNull(recipe.godot).packageName
    /** The files may be on the SD card. */
    override fun places(recipe: Recipe) = "Its files are in ${recipe.data.target}, saves in Internal storage/${recipe.godot!!.saves}"
}
