package dev.porthub.ports

import kotlinx.serialization.ExperimentalSerializationApi
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/**
 * Where a port's mod loader looks: [dir] is its Mods folder, relative to shared storage. [installer]: the game has no
 * loader, and PortHub puts the mods into its files ("mistria": [MistriaMods]).
 */
@Serializable
data class ModsSpec(val dir: String, val installer: String? = null)

/** One value of a mod's config file. [path]: the keys that lead to it. [value]: as text. */
data class ModOption(val path: List<String>, val value: String, val kind: Kind) {
    enum class Kind { SWITCH, WHOLE, NUMBER, TEXT }

    val name: String get() = path.joinToString(" › ") { it.replace('_', ' ').replace(Regex("(?<=[a-z0-9])(?=[A-Z])"), " ") }

    /** [text] as this option's JSON, or null when it doesn't fit. */
    fun parse(text: String): JsonPrimitive? = when (kind) {
        Kind.SWITCH -> text.toBooleanStrictOrNull()?.let(::JsonPrimitive)
        Kind.WHOLE -> text.trim().toLongOrNull()?.let(::JsonPrimitive)
        Kind.NUMBER -> text.trim().toDoubleOrNull()?.takeIf { it.isFinite() }?.let(::JsonPrimitive)
        Kind.TEXT -> JsonPrimitive(text)
    }
}

/** [id]: the mod's folder, relative to the Mods folder. [options]: what its config file holds; empty before its first run. */
data class Mod(val id: String, val name: String, val version: String, val author: String, val on: Boolean, val options: List<ModOption>)

/**
 * The mods in [dir], the folder a game's own mod loader reads. A mod that's switched off waits in the folder next to it
 * ("Mods (off)"), where no loader looks; nothing is deleted. Options are the mod's own config.json, so they last for as
 * long as the mod does, and the game sees them the next time it starts.
 */
class ModFolder(private val dir: File) {
    private val off = File(dir.parentFile, "${dir.name} (off)")

    fun exists(): Boolean = dir.isDirectory || off.isDirectory

    fun list(): List<Mod> = (find(dir).map { read(dir, it, true) } + find(off).map { read(off, it, false) })
        .distinctBy { it.id }.sortedWith(compareBy({ it.name.lowercase() }, { it.id }))

    fun isOff(id: String): Boolean = !File(dir, id).exists() && File(off, id).isDirectory

    /** The folder of mod [id], wherever it is now. Refuses a path that leads out of the Mods folder. */
    fun folder(id: String): File {
        require(id.isNotBlank() && id.split('/').none { it.isEmpty() || it == "." || it == ".." } && '\\' !in id) { "Not a mod: $id" }
        return File(if (isOff(id)) off else dir, id)
    }

    fun set(id: String, on: Boolean) {
        val from = folder(id)
        if (!from.isDirectory) throw IOException("$id isn't there any more")
        val to = File(if (on) dir else off, id)
        if (from == to) return
        if (to.exists()) throw IOException("There is already a $id in ${to.parentFile?.name}")
        to.parentFile?.mkdirs()
        if (!from.renameTo(to)) throw IOException("Android didn't let PortHub move $id")
    }

    /** Changes one option and keeps the rest of the file. The file as the mod made it is kept once, for [restore]. */
    fun setOption(id: String, option: ModOption, text: String) {
        val value = option.parse(text) ?: throw IllegalArgumentException("\"$text\" doesn't fit ${option.name}")
        val file = File(folder(id), CONFIG)
        val root = parse(file) ?: throw IOException("$id has no options PortHub can read")
        val changed = JsonConfig.replace(root, option.path, value) ?: throw IOException("${option.name} isn't in the mod's options any more")
        val kept = File(file.parentFile, KEPT)
        if (!kept.exists()) file.copyTo(kept)
        val part = File(file.parentFile, "$CONFIG.part")
        part.writeText(JsonConfig.write(changed))
        Files.move(part.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING)
    }

    fun changed(id: String): Boolean = File(folder(id), KEPT).isFile

    /** Puts the options back as they were before PortHub first changed them. */
    fun restore(id: String) {
        val kept = File(folder(id), KEPT)
        if (kept.isFile) Files.move(kept.toPath(), File(folder(id), CONFIG).toPath(), StandardCopyOption.REPLACE_EXISTING)
    }

    private fun read(root: File, folder: File, on: Boolean): Mod {
        val file = manifest(folder)
        if (file?.name == TOML) {
            val lines = file.takeIf { it.length() <= BIGGEST }?.let { f -> runCatching { f.readLines() }.getOrNull() }.orEmpty().takeWhile { !it.trimStart().startsWith("[") }
            fun text(key: String) = lines.firstNotNullOfOrNull { Regex("\\s*$key\\s*=\\s*([\"'])(.*?)\\1.*").matchEntire(it.removePrefix("\uFEFF")) }?.groupValues?.get(2)?.trim()?.take(80).orEmpty()
            return Mod(folder.relativeTo(root).invariantSeparatorsPath, text("name").ifEmpty { folder.name }, text("version"), text("author"), on, emptyList())
        }
        val manifest = file?.let(::parse)
        fun text(key: String) = (manifest?.entries?.firstOrNull { it.key.equals(key, ignoreCase = true) }?.value as? JsonPrimitive)
            ?.takeIf { it !is JsonNull }?.content?.trim()?.take(80).orEmpty()
        return Mod(
            folder.relativeTo(root).invariantSeparatorsPath, text("name").ifEmpty { folder.name }, text("version"), text("author"), on,
            parse(File(folder, CONFIG))?.let { JsonConfig.options(it) }.orEmpty(),
        )
    }

    companion object {
        private const val MANIFEST = "manifest.json"
        private const val TOML = "manifest.toml"
        private const val CONFIG = "config.json"
        /** Options saved by PortHub when it replaces its own mod with a newer one, and the mod's first ones. */
        private const val KEPT = "config.json.porthub-original"
        val SETTINGS_FILES = listOf(CONFIG, KEPT)
        private const val BIGGEST = 1_000_000L

        private fun parse(file: File): JsonObject? =
            if (!file.isFile || file.length() > BIGGEST) null
            else runCatching { file.readText() }.getOrNull()?.let(JsonConfig::parse)

        /** SMAPI and PortHub's loader read manifest.json; Slay the Spire 2 names the file after the mod's folder; Fields of Mistria's may be TOML. */
        private fun manifest(folder: File): File? = listOf(MANIFEST, "${folder.name}.json", TOML).map { File(folder, it) }.firstOrNull { it.isFile }

        /** Folders with a manifest, also inside folders that only group mods. Loaders skip names that start with a dot. */
        private fun find(dir: File, depth: Int = 3): List<File> = dir.listFiles { f -> f.isDirectory && !f.name.startsWith(".") }.orEmpty()
            .flatMap { if (manifest(it) != null) listOf(it) else if (depth > 1) find(it, depth - 1) else emptyList() }
    }
}

/** Settings kept as JSON: a mod's config.json, or a game's own file. */
internal object JsonConfig {
    /** Mod files are written by hand: comments and trailing commas are common. */
    @OptIn(ExperimentalSerializationApi::class)
    private val JSON = Json { isLenient = true; allowComments = true; allowTrailingComma = true; prettyPrint = true; prettyPrintIndent = "  " }

    fun parse(text: String): JsonObject? = runCatching { JSON.parseToJsonElement(text.removePrefix("\uFEFF")) as? JsonObject }.getOrNull()

    fun write(o: JsonObject): String = JSON.encodeToString(JsonElement.serializer(), o)

    fun options(o: JsonObject, at: List<String> = emptyList()): List<ModOption> = o.flatMap { (key, v) ->
        val path = at + key
        when {
            v is JsonObject && path.size < 4 -> options(v, path)
            v !is JsonPrimitive || v is JsonNull -> emptyList()
            v.isString -> listOf(ModOption(path, v.content, ModOption.Kind.TEXT))
            v.content == "true" || v.content == "false" -> listOf(ModOption(path, v.content, ModOption.Kind.SWITCH))
            v.content.toLongOrNull() != null -> listOf(ModOption(path, v.content, ModOption.Kind.WHOLE))
            v.content.toDoubleOrNull() != null -> listOf(ModOption(path, v.content, ModOption.Kind.NUMBER))
            else -> emptyList()
        }
    }

    fun replace(o: JsonObject, path: List<String>, value: JsonPrimitive): JsonObject? {
        val old = o[path.first()] ?: return null
        val new = if (path.size == 1) value else replace(old as? JsonObject ?: return null, path.drop(1), value) ?: return null
        return JsonObject(o.toMutableMap().also { it[path.first()] = new })
    }
}
