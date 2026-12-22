package dev.porthub.providers

import dev.porthub.ports.Recipe
import dev.porthub.setup.SetupStep

/** macOS games: the files go to shared storage, then PortHub builds the app that runs them there. */
object MacProvider : PortProvider {
    override val id = "macos"
    override val ownApp = true

    override fun handles(recipe: Recipe) = recipe.macos != null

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
        if (!host.mac.placed) {
            host.step(SetupStep.PREPARE)
            host.progress(SetupPart.FILES, null, "Moving the game files into place")
            place(host)
        }
        host.step(SetupStep.BUILD)
        return build(host)
    }

    /** The files only count as in place once all of them are. */
    private suspend fun place(host: SetupHost): String {
        host.mac.placed = false
        return host.placeFiles().also { host.mac.placed = true }
    }

    private suspend fun build(host: SetupHost): String {
        val spec = requireNotNull(host.recipe.macos)
        host.installMade(spec.packageName) { host.mac.build(it) }
        // A new install has none. Not worth failing the setup over: the Graphics settings send it again.
        try {
            host.mac.sendDriver()
        } catch (e: kotlinx.coroutines.CancellationException) {
            throw e
        } catch (_: Exception) {
        }
        return "Installed ${host.game.name}. Its files are in Internal storage/${spec.root}, saves in Internal storage/${spec.home}"
    }
}
