package dev.porthub.ports

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class PadNamesTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun managed(vararg files: Pair<String, String>): File =
        tmp.newFolder().also { d -> for ((name, text) in files) File(d, name).writeBytes(text.toByteArray(Charsets.ISO_8859_1)) }

    @Test fun `Rewired and InControl games pick a controller's layout by its name`() {
        assertTrue("Darkwood", picksPadsByName(managed("Rewired_Core.dll" to "", "Assembly-CSharp.dll" to "")))
        assertTrue("Enter the Gungeon", picksPadsByName(managed("Assembly-CSharp.dll" to "MZ\u0000InControl\u0000PlayStation4AndroidProfile\u0000")))
    }

    @Test fun `other games keep the controller's own name`() {
        assertFalse(picksPadsByName(managed("Assembly-CSharp.dll" to "MZ\u0000Player\u0000", "Unity.InputSystem.dll" to "")))
        assertFalse("InControl without Android's layouts", picksPadsByName(managed("InControl.dll" to "\u0000InControl\u0000")))
        assertFalse("only a word in the game's text", picksPadsByName(managed("Assembly-CSharp.dll" to "stay InControl! AndroidProfile")))
        assertFalse("no such folder (IL2CPP)", picksPadsByName(File(tmp.root, "gone")))
    }
}
