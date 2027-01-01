package dev.porthub.ports

import java.io.File
import java.nio.file.Files
import java.nio.file.StandardCopyOption

internal class SlotFormat(val name: Regex, val bytes: Int)

/** One save per transaction. The client must still have the exact copy it wants to replace. */
internal class SharedSlots(private val dir: File, private val format: SlotFormat) {
    private fun slot(name: String): File {
        require(format.name.matches(name) && '/' !in name && '\\' !in name && name !in listOf(".", ".."))
        check(dir.canonicalFile == dir.absoluteFile)
        return File(dir, name).also { check(it.canonicalFile == it.absoluteFile) }
    }

    fun names(): Array<String> {
        if (!dir.exists()) return emptyArray()
        return checkNotNull(dir.list()).filter(format.name::matches).toTypedArray()
    }

    fun read(name: String): ByteArray? = synchronized(lock) {
        val file = slot(name)
        if (!file.exists()) return null
        check(file.isFile && file.length() == format.bytes.toLong())
        file.readBytes().also { check(it.size == format.bytes) }
    }

    fun replace(name: String, expected: ByteArray?, data: ByteArray) = synchronized(lock) {
        val file = slot(name)
        require(data.size == format.bytes)
        check(dir.isDirectory || dir.mkdirs())
        val part = File.createTempFile(".save", ".part", dir)
        try {
            part.outputStream().use { it.write(data); it.fd.sync() }
            check(read(name).contentEquals(expected)) { "Save changed in PortHub. Both versions were kept." }
            Files.move(part.toPath(), file.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
            Unit
        } finally { part.delete() }
    }

    private companion object { val lock = Any() }
}
