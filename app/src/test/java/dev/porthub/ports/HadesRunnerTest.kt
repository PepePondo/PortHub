package dev.porthub.ports

import dev.porthub.hadesprobe.GameFiles
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class HadesRunnerTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun apk(vararg names: String): File = tmp.newFile().also { f ->
        ZipOutputStream(f.outputStream()).use { z -> names.forEach { z.putNextEntry(ZipEntry("assets/install/$it")); z.write(it.toByteArray()); z.closeEntry() } }
    }
    private val all = arrayOf("files.bin", "authority", "libfmod.so", "libfmodstudio.so")

    @Test fun takesOnlyWhatTheInstalledAppWasBuiltWith() {
        val files = HadesSetup.carriedBy(apk(*all, "runner", "other"), tmp.newFolder())
        assertEquals(all.toSet(), files.map { it.second }.toSet())
        files.forEach { (f, name) -> assertEquals(name, f.readText()) }
    }

    @Test fun refusesAnAppWithoutItsFileList() {
        assertThrows(IllegalStateException::class.java) { HadesSetup.carriedBy(apk("authority"), tmp.newFolder()) }
    }

    @Test fun knowsWhichRunnerAnAppHas() {
        assertEquals("runner", HadesSetup.runnerIn(apk(*all, "runner")))
        assertNull(HadesSetup.runnerIn(apk(*all))) // set up before PortHub wrote it down
    }

    private fun apkWithProperties(properties: String): File = tmp.newFile().also { f ->
        ZipOutputStream(f.outputStream()).use { z ->
            z.putNextEntry(ZipEntry("assets/porthub.properties")); z.write(properties.toByteArray()); z.closeEntry()
        }
    }

    private fun filesBin(vararg paths: String): ByteArray {
        val bytes = java.io.ByteArrayOutputStream()
        java.io.DataOutputStream(bytes).use { out ->
            out.writeInt(paths.size)
            out.writeLong(paths.size.toLong())
            for (path in paths) {
                out.writeUTF(path)
                out.writeUTF(HadesSetup.destination(path))
                out.writeLong(0)
                out.write(ByteArray(32))
            }
        }
        return bytes.toByteArray()
    }

    private fun apkWithInventory(vararg paths: String): File = tmp.newFile().also { f ->
        ZipOutputStream(f.outputStream()).use { z ->
            z.putNextEntry(ZipEntry("assets/install/files.bin")); z.write(filesBin(*paths)); z.closeEntry()
        }
    }

    @Test fun rebuildingAnOlder720pInstallKeepsItsTexturesAndSave() {
        val game = tmp.newFolder().canonicalFile
        val path = "Content/Win/Packages/720p/Launch.pkg"
        val texture = File(game, path).apply { parentFile!!.mkdirs(); writeText("existing texture") }
        val save = File(game, "Users/Profile1.sav").apply { parentFile!!.mkdirs(); writeText("progress") }
        val old = tmp.newFile()
        ZipOutputStream(old.outputStream()).use { zip ->
            zip.putNextEntry(ZipEntry("assets/install/files.bin"))
            HadesSetup.inventory(listOf(texture to path), java.io.DataOutputStream(zip)) {}
            zip.closeEntry()
            for (name in all.drop(1)) {
                zip.putNextEntry(ZipEntry("assets/install/$name"))
                zip.write(name.toByteArray())
                zip.closeEntry()
            }
        }
        val files = HadesSetup.carriedBy(old, tmp.newFolder())
        val properties = HadesSetup.driverProperties("host=dev.porthub\n", checkNotNull(HadesSetup.installedBc3(old)))
        assertFalse("bc3=on" in properties)
        val inventory = files.single { it.second == "files.bin" }.first
        GameFiles.importAll(game, inventory.inputStream(), { error("Existing texture should be reused") }, { _, _, _, _ -> })
        assertEquals("existing texture", texture.readText())
        assertEquals("progress", save.readText())
    }

    @Test fun knowsWhetherAnInstalledHadesUsesBc3Textures() {
        assertTrue(HadesSetup.installedBc3(apkWithProperties("drivers=on\ntouch=on\nbc3=on\nhost=dev.porthub\n")) == true)
        assertFalse(HadesSetup.installedBc3(apkWithProperties("drivers=on\ntouch=on\nhost=dev.porthub\n")) == true)
        assertNull(HadesSetup.installedBc3(apk(*all)))
    }

    @Test fun installedFilesListDecidesBc3ForOlderInstallsWithoutProperties() {
        assertEquals(true, HadesSetup.installedBc3(apkWithInventory("Content/Win/Packages/BC3/Launch.pkg", "x64Vk/Hades.exe")))
        assertEquals(false, HadesSetup.installedBc3(apkWithInventory("Content/Win/Packages/720p/Launch.pkg", "x64Vk/Hades.exe")))
        // Properties only matter when the inventory doesn't mention either package set.
        assertNull(HadesSetup.installedBc3(apkWithInventory("x64Vk/Hades.exe")))
    }
}
