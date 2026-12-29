package dev.porthub.providers

import dev.porthub.ports.Recipe
import dev.porthub.setup.SetupStep
import dev.porthub.store.LibraryGame

/** Ports that import a game built into their own app: nothing is copied. Building and installing are one step in the journal. */
object EmbedProvider : PortProvider {
    override val id = "embed"
    override val ownApp = false

    override fun handles(recipe: Recipe) = recipe.embed != null

    override fun steps(recipe: Recipe) = listOf(SetupStep.BUILD)

    override suspend fun prepare(host: SetupHost) {
        host.step(SetupStep.BUILD)
        host.say("Preparing ${host.game.name} for automatic import")
        host.run(SetupPart.APP, "Building ${host.recipe.name}") { build(host) }
    }

    private suspend fun build(host: SetupHost): String {
        val name = host.recipe.name
        val apk = host.embed.build { p, m -> host.progress(SetupPart.APP, p, m) }
        try {
            if (host.embed.fromAuthor()) {
                val answer = host.ask(
                    waiting = "Waiting for you to replace $name…",
                    title = "Replace $name",
                    text = "$name is already installed from its own release, so Android won't let PortHub's " +
                        "build replace it until it's uninstalled. Uninstalling deletes its saves: if you've played, " +
                        "cancel, open it and use Backup saves first, then Import PC saves after setup.",
                    confirm = "Uninstall and continue",
                )
                check(answer) { "$name is still installed, so PortHub's build couldn't be installed" }
                check(host.embed.uninstall()) { "$name wasn't uninstalled" }
            }
            return "Installed $name. Game files will import automatically on first launch." + host.embed.install(apk)
        } finally {
            apk.delete()
        }
    }

    override fun nextStep(recipe: Recipe, game: LibraryGame) = " — the port imports the game the first time it opens"
}
