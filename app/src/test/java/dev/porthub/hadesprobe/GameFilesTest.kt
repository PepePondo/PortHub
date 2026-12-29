package dev.porthub.hadesprobe

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertThrows
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayOutputStream
import java.io.DataOutputStream
import java.io.File
import java.io.IOException
import java.security.MessageDigest

/** Updating the runner checks every game file again. The Steam download may be gone by then. */
class GameFilesTest {
    @get:Rule val tmp = TemporaryFolder()

    private val screen = "Content/Game/GUI/ResolutionScreen.sjson"
    private val help = "Content/Game/Text/en/HelpText.en.sjson"

    private fun update(dir: File, name: String, original: String) {
        val bytes = original.toByteArray()
        val list = ByteArrayOutputStream().also { b ->
            DataOutputStream(b).run {
                writeInt(1); writeLong(bytes.size.toLong()); writeUTF(name); writeUTF(name); writeLong(bytes.size.toLong())
                write(MessageDigest.getInstance("SHA-256").digest(bytes))
            }
        }
        GameFiles.importAll(dir, list.toByteArray().inputStream(), { throw IOException("Download unavailable") }) { _, _, _, _ -> }
        assertArrayEquals(bytes, File(dir, name).readBytes())
    }

    private fun changed(name: String, text: String, kept: String? = null): File {
        val dir = tmp.newFolder().canonicalFile
        File(dir, name).apply { parentFile!!.mkdirs() }.writeText(text)
        if (kept != null) File(dir, ".porthub-widescreen/orig/$name").apply { parentFile!!.mkdirs() }.writeText(kept)
        return dir
    }

    @Test fun takesBackTheFpsButton() {
        for (nl in listOf("\n", "\r\n")) {
            val before = "    ResolutionButton =\n    {\n      Y = 460\n    }\n\n    VSyncButton =\n    {\n    }\n\n"
            val after = "    ConfirmButton =\n    {\n    }\n"
            val button = "    FPSButton =\n    {\n      InheritFrom = \"VSyncButton\"\n      AttachTo = \"VSyncButton\"\n      OffsetX = 0\n" +
                "      OffsetY = 62\n      Font = \"AlegreyaSansRegular\"\n      HelpTextId = \"ResolutionScreen_FPS\"\n    }\n\n"
            val now = (before.replace("460", "522") + button + after).replace("\n", nl)
            update(changed(screen, now), screen, (before + after).replace("\n", nl))
        }
    }

    @Test fun takesBackTheFpsHelpText() {
        val before = "    {\n      Id = \"ResolutionScreen_VSync\"\n      DisplayName = \"VSync\"\n    }\n"
        val text = "    {\n      Id = \"ResolutionScreen_FPS\"\n      DisplayName = \"Fps\"\n      Description = \"Limits the game's frame rate. AUTO follows the display refresh rate.\"\n    }\n"
        update(changed(help, "$before$text  }\n"), help, "$before  }\n")
    }

    @Test fun takesTheFileFromBeforeAWideScreen() = update(changed(screen, "// porthub-widescreen 2400x1080\n{}\n", kept = "{ }\n"), screen, "{ }\n")

    @Test fun aFileItCannotTellStillNeedsTheDownload() {
        assertThrows(IOException::class.java) { update(changed(screen, "something else", kept = "older"), screen, "{ }\n") }
    }
}
