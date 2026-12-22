package dev.porthub.providers

import dev.porthub.ports.Recipe
import dev.porthub.ports.UnityPlayerSpec
import dev.porthub.ports.UnitySpec
import dev.porthub.setup.SetupStep
import dev.porthub.store.LibraryGame
import java.io.File

/**
 * How PortHub sets up one kind of port. A provider says which steps a setup takes and does the work between the game's
 * download and opening it. It gets everything through [SetupHost], so it never sees store accounts or the UI.
 */
interface PortProvider {
    val id: String

    fun handles(recipe: Recipe): Boolean

    /** Whether the installed app is PortHub's own, not another developer's port. */
    val ownApp: Boolean

    /** The steps between the download and opening the game, in the order [prepare] takes them. */
    fun steps(recipe: Recipe): List<SetupStep>

    /** How many steps the setup's messages count, the download included. */
    val counted: Int get() = 3

    /** The shared folder the game's files go to. [folder] is the game's name as a folder. */
    fun sharedFolder(recipe: Recipe, folder: String): String? = recipe.data.target

    /** Installs the app and puts the files in place. Safe to run again: what's already right is left alone. */
    suspend fun prepare(host: SetupHost)

    /** What the player does next in the port, after "Ready". */
    fun nextStep(recipe: Recipe, game: LibraryGame): String = ""
}

/** The parts of a setup that have a job of their own, so the game page can follow each. */
enum class SetupPart { APP, FILES }

/** What a provider may use while it sets up [recipe] for [game]. */
interface SetupHost {
    val game: LibraryGame
    val recipe: Recipe
    val folder: String
    val unity: UnityTools

    /** Records in the journal that [step] began. */
    fun step(step: SetupStep)

    /** Shows [message] on the setup. */
    fun say(message: String)

    /** Shows [message] on the running [part]. */
    fun progress(part: SetupPart, progress: Float?, message: String)

    /** Runs [work] as [part]'s job. It returns what to tell the player. */
    suspend fun run(part: SetupPart, label: String, work: suspend () -> String)

    /** Asks the player. The setup waits for the answer. */
    suspend fun ask(waiting: String, title: String, text: String, confirm: String, url: String? = null, urlLabel: String? = null): Boolean

    fun needsInstall(): Boolean

    /** Downloads the port's own app and installs it. */
    suspend fun installPort(): String

    /** Installs the apps the port runs in, if they're missing. */
    suspend fun installCompanions()

    /** Copies the downloaded files to where the port reads them. */
    suspend fun placeFiles(): String

    /**
     * Installs the app [build] makes from the checked download. It isn't built again when the same one is waiting to be
     * installed, or was installed just before PortHub was cut off.
     */
    suspend fun installBuilt(packageName: String, build: suspend (GameBuild) -> File)

    /** The setup of a kind of port that has no provider of its own yet. */
    suspend fun legacy()
}

/** The download an app is built from. [unchanged] tells whether a file is the same as in the build copied there last. */
class GameBuild(val files: File, val unchanged: (File) -> Boolean, val progress: (Float?, String) -> Unit)

/** Unity's player and PortHub's builder for it. */
interface UnityTools {
    /** Whether something still has to be downloaded from Unity, which needs the player to agree to its terms first. */
    fun needsTerms(spec: UnitySpec): Boolean
    fun acceptTerms()
    suspend fun build(recipe: Recipe, folder: String, from: GameBuild): File
}

object Providers {
    val all: List<PortProvider> = listOf(MacProvider, UnityProvider, HadesProvider, EmbedProvider, ApkProvider)

    /** The provider for [recipe]. Everything without a special kind is a plain port. */
    fun of(recipe: Recipe): PortProvider = all.first { it.handles(recipe) }
}

internal fun megabytes(spec: UnityPlayerSpec) = spec.size / (1024 * 1024)
