package dev.porthub.backup

import android.content.Context
import android.net.Uri
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Turns the user's own .nsp / .xci dumps into the extracted exefs + romfs folders many Switch ports want,
 * using the bundled hactool (github.com/SciresM/hactool, ISC licence; built by tools/build-hactool.sh) and
 * the prod.keys the user imported from their own console. PortHub never ships or downloads keys.
 *
 * hactool reads keys from $HOME/.switch/{prod,title}.keys, so it runs with HOME set to a private folder.
 *
 * Cancelling the calling coroutine kills hactool and removes the partly written output. hactool is also
 * stopped if it prints nothing for [IDLE_LIMIT_MS] (it prints a line per file it writes).
 */
class SwitchConvert(private val context: Context) {
    private val home = File(context.filesDir, "hactool-home")
    private val keysDir = File(home, ".switch")
    private val prodKeys = File(keysDir, "prod.keys")
    private val titleKeys = File(keysDir, "title.keys")
    private val binary get() = File(context.applicationInfo.nativeLibraryDir, "libhactool.so")

    fun hasKeys() = prodKeys.isFile && prodKeys.length() > 0
    fun available() = binary.canExecute()

    /** Copies the picked prod.keys into private storage after a sanity check. Throws with a readable message. */
    fun importKeys(uri: Uri) {
        val text = context.contentResolver.openInputStream(uri)!!.use { it.readBytes() }
        check(text.size < 256 * 1024) { "That file is too big to be a prod.keys file" }
        val s = text.decodeToString()
        val names = Regex("""^\s*([a-z0-9_]+)\s*=\s*[0-9a-fA-F]+\s*$""", RegexOption.MULTILINE).findAll(s).map { it.groupValues[1] }.toSet()
        check("header_key" in names) { "That doesn't look like a prod.keys file (no header_key)" }
        check(names.any { it.startsWith("key_area_key_application_") || it.startsWith("master_key_") }) {
            "That prod.keys has no key_area_key_application or master_key entries"
        }
        keysDir.mkdirs()
        prodKeys.writeBytes(text)
    }

    fun deleteKeys() {
        prodKeys.delete(); titleKeys.delete()
    }

    /**
     * Extracts [base] (plus [update], if given: its program is applied over the base's, as a title update)
     * into [dest]/exefs and [dest]/romfs. Returns a short summary. Throws with a readable message.
     */
    suspend fun convert(base: File, update: File?, dest: File, onProgress: (String) -> Unit): String = withContext(Dispatchers.IO) {
        check(hasKeys()) { "Import your prod.keys in Accounts first" }
        check(available()) { "The extractor isn't included in this build" }
        for (f in listOfNotNull(base, update)) {
            val ext = f.extension.lowercase()
            check(ext != "nsz" && ext != "xcz") { "${f.name} is compressed (.${ext}); decompress it to .${if (ext == "nsz") "nsp" else "xci"} first" }
            check(ext == "nsp" || ext == "xci") { "${f.name} isn't an .nsp or .xci" }
        }
        val parent = dest.absoluteFile.parentFile!!.apply { mkdirs() }
        val needed = spaceNeeded(base.length(), update?.length() ?: 0)
        check(parent.usableSpace > needed) {
            "Not enough free storage: converting needs about ${needed / 1_048_576} MB, ${parent.usableSpace / 1_048_576} MB free"
        }
        val work = File(parent, ".porthub-convert-${base.nameWithoutExtension}")
        work.deleteRecursively()
        var finished = false
        try {
            onProgress("Opening ${base.name}")
            val baseNcas = unpack(base, File(work, "base"))
            val updNcas = update?.let { onProgress("Opening ${it.name}"); unpack(it, File(work, "update")) }
            writeTitleKeys(work)

            onProgress("Finding the game's program")
            val baseProgram = programNca(baseNcas) ?: error("No game program found in ${base.name}. Is it a game (not an update or DLC)?")
            val updProgram = updNcas?.let { programNca(it) ?: error("No program found in ${update.name}. Is it a title update?") }

            dest.mkdirs()
            File(dest, "exefs").deleteRecursively(); File(dest, "romfs").deleteRecursively()
            onProgress("Writing exefs and romfs")
            val args = buildList {
                if (updProgram != null) add("--basenca=${baseProgram.path}")
                add("--exefsdir=${File(dest, "exefs").path}")
                add("--romfsdir=${File(dest, "romfs").path}")
                add((updProgram ?: baseProgram).path)
            }
            val (out, exit) = run(args, onProgress)
            if ("Unable to match rights id" in out) error("Missing the title key: the dump's ticket (.tik) wasn't found. Re-dump it with its ticket")
            check(exit == 0) { "hactool stopped with an error (exit $exit): ${out.lastLines(3)}" }

            val exefs = File(dest, "exefs")
            val romfsFiles = File(dest, "romfs").walkTopDown().count { it.isFile }
            check(File(exefs, "main").isFile) { "Extraction failed: no exefs/main was written. hactool said: ${out.lastLines(3)}" }
            check(romfsFiles > 0) {
                "Extraction failed: the romfs is empty. This game may use compressed data hactool can't read, or the keys don't match the game's firmware"
            }
            finished = true
            "Wrote exefs and romfs ($romfsFiles files)${if (update != null) " with ${update.name} applied" else ""} to ${dest.path}"
        } finally {
            work.deleteRecursively()
            titleKeys.delete()
            // Don't leave a half-written game behind (cancelled, failed or out of space).
            if (!finished) {
                File(dest, "exefs").deleteRecursively(); File(dest, "romfs").deleteRecursively()
            }
        }
    }

    /** Unpacks an XCI's secure partition or an NSP into [dir]; returns its .nca files (not metadata ones). */
    private suspend fun unpack(file: File, dir: File): List<File> {
        dir.mkdirs()
        val xci = file.extension.equals("xci", true)
        val (out, exit) = run(listOf(if (xci) "-txci" else "-tpfs0", if (xci) "--securedir=${dir.path}" else "--outdir=${dir.path}", file.path)) {}
        val ncas = dir.listFiles().orEmpty().filter { it.name.endsWith(".nca", true) && !it.name.endsWith(".cnmt.nca", true) }
        check(exit == 0 && ncas.isNotEmpty()) { "Couldn't open ${file.name}: ${out.lastLines(2)}" }
        return ncas
    }

    /** The largest NCA whose header says Program (a cartridge can hold a bundled update too; the base is biggest). */
    private suspend fun programNca(ncas: List<File>): File? {
        // An NCA hactool can't read (non-zero exit) just isn't the program, so the exit code isn't checked here.
        for (nca in ncas.sortedByDescending { it.length() }) {
            val (out, _) = run(listOf("-i", nca.path)) {}
            if (out.lines().any { it.startsWith("Content Type:") && it.substringAfter(':').trim() == "Program" }) return nca
        }
        return null
    }

    /**
     * Collects title keys from the dump's tickets into title.keys (rights id = encrypted title key), which
     * hactool decrypts with the titlekek from prod.keys. Deleted again after the conversion.
     */
    private fun writeTitleKeys(work: File) {
        val lines = work.walkTopDown().filter { it.isFile && it.name.endsWith(".tik", true) }.mapNotNull { tik ->
            val b = tik.readBytes()
            if (b.size < 4) return@mapNotNull null
            val sigType = (b[0].toInt() and 0xFF) or ((b[1].toInt() and 0xFF) shl 8) or ((b[2].toInt() and 0xFF) shl 16) or ((b[3].toInt() and 0xFF) shl 24)
            val body = when (sigType) {
                0x10000, 0x10003 -> 0x240 // RSA-4096
                0x10001, 0x10004 -> 0x140 // RSA-2048
                0x10002, 0x10005 -> 0x80  // ECDSA
                else -> return@mapNotNull null
            }
            if (b.size < body + 0x170) return@mapNotNull null
            val titleKey = b.copyOfRange(body + 0x40, body + 0x50)
            val rightsId = b.copyOfRange(body + 0x160, body + 0x170)
            "${rightsId.hex()}=${titleKey.hex()}"
        }.toList()
        if (lines.isNotEmpty()) titleKeys.writeText(lines.joinToString("\n", postfix = "\n"))
    }

    /** Runs hactool (see [ProcessRunner]: cancelling kills it, as does [IDLE_LIMIT_MS] without output). */
    private suspend fun run(args: List<String>, onLine: (String) -> Unit): Pair<String, Int> {
        val r = try {
            ProcessRunner.run(listOf(binary.path, "-k", prodKeys.path) + args, mapOf("HOME" to home.path), IDLE_LIMIT_MS) { line ->
                // hactool prints "Saving ..." per file while writing romfs.
                if (line.startsWith("Saving")) onLine(line.removePrefix("Saving").trim().substringAfterLast('/'))
            }
        } catch (e: IllegalStateException) {
            error("hactool ${e.message}")
        }
        return r.output to r.exit
    }

    private fun String.lastLines(n: Int) = lines().filter { it.isNotBlank() }.takeLast(n).joinToString(" ")

    private fun ByteArray.hex() = joinToString("") { "%02x".format(it) }

    companion object {
        const val IDLE_LIMIT_MS = 30L * 60 * 1000

        /**
         * Free space a conversion needs: the containers are unpacked first (about their size), then the game is
         * written out (about the same again), plus 10% and 512 MB of headroom so storage isn't left full.
         */
        fun spaceNeeded(baseBytes: Long, updateBytes: Long): Long {
            val inputs = baseBytes + updateBytes
            return inputs * 2 + inputs / 10 + 512L * 1_048_576
        }
    }
}
