package dev.porthub.ports

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.file.Files
import java.util.zip.ZipInputStream

/** One ZIP per switch. Store only PNGs by texture name, never paths or code from the archive. */
class TexturePackFolder(dir: File) : ModFolder(dir) {
    override val adds get() = "PNG texture ZIP"
    override fun exists() = true

    override fun list() = super.list().map { mod ->
        val preview = folder(mod.id).listFiles()?.filter { it.extension == "png" && it.isFile }
            ?.minByOrNull { it.name }?.takeIf { it.length() <= 4 * 1024 * 1024 && runCatching { checkPng(it) }.isSuccess }
        mod.copy(texturePreview = preview)
    }

    override fun add(zip: InputStream, name: String): List<String> {
        val id = name.trim().take(80)
        if (id.isBlank() || id.startsWith('.') || id.any { it < ' ' || it in "/\\:*?\"<>|" }) {
            throw IOException("Rename the texture ZIP and try again")
        }
        if (folder(id).exists()) throw IOException("There is already a pack named $id. Rename the ZIP to keep both.")
        if (!dir.isDirectory && !dir.mkdirs()) throw IOException("Check storage space and file access for PortHub")
        // Left behind when PortHub was closed in the middle of an import.
        dir.listFiles { f -> f.isDirectory && f.name.startsWith(".import-") }?.forEach { it.deleteRecursively() }
        val stage = Files.createTempDirectory(dir.toPath(), ".import-").toFile()
        try {
            val names = mutableSetOf<String>()
            var entries = 0
            var total = 0
            val buffer = ByteArray(8192)
            ZipInputStream(zip.buffered()).use { z ->
                while (true) {
                    val entry = z.nextEntry ?: break
                    if (++entries > 256) throw IOException("Choose a smaller pack with at most 256 entries")
                    val path = entry.name.removeSuffix("/")
                    if ('\\' in path || ':' in path || path.split('/').any { it.isBlank() || it.startsWith('.') }) {
                        throw IOException("Unsafe texture ZIP path. Choose another pack.")
                    }
                    if (entry.isDirectory) {
                        if (z.read() != -1) throw IOException("Invalid directory in texture ZIP")
                        continue
                    }
                    val file = path.substringAfterLast('/')
                    val preview = file.endsWith(".jpg", true) || file.endsWith(".jpeg", true)
                    if (!preview && (!file.endsWith(".png", true) || file.length > 128 || file.any { it < ' ' || it in "*?\"<>|" })) {
                        throw IOException("Choose a pack of PNG textures only. Windows plugins cannot run here.")
                    }
                    val base = file.dropLast(4)
                    if (!preview && !names.add(base.lowercase())) throw IOException("Pack has repeated texture names")
                    val out = File(stage, if (preview) ".skip" else "$base.png")
                    var size = 0
                    out.outputStream().use { stream ->
                        while (true) {
                            val n = z.read(buffer)
                            if (n == -1) break
                            size += n
                            total += n
                            if (size > 4 * 1024 * 1024 || total > 32 * 1024 * 1024) {
                                throw IOException("Use images up to 4 MiB each and 32 MiB per pack")
                            }
                            if (!preview) stream.write(buffer, 0, n)
                        }
                    }
                    if (preview) out.delete() else checkPng(out)
                }
            }
            if (names.isEmpty()) throw IOException("Choose a ZIP containing PNG textures")
            File(stage, "manifest.json").writeText("{}")
            if (folder(id).exists() || !stage.renameTo(File(dir, id))) throw IOException("Could not install $id. Check space and pack name.")
            return listOf(id)
        } finally {
            stage.deleteRecursively()
        }
    }

    private fun checkPng(file: File) {
        val header = ByteArray(24)
        val png = file.length() >= 33 && file.inputStream().use { it.read(header) == header.size } &&
            ByteBuffer.wrap(header).run {
                long == 0x89504e470d0a1a0aUL.toLong() && long == 0x0000000d49484452L && int in 1..1024 && int in 1..1024
            }
        if (!png) throw IOException("Use PNG textures up to 1024 × 1024 that match the game's original dimensions")
    }
}
