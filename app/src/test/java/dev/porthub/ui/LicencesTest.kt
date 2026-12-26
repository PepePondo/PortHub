package dev.porthub.ui

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class LicencesTest {
    private val assets = File("src/main/assets")
    private val notices = File("../THIRD_PARTY_NOTICES.md").readText()

    @Test fun everyLicenceHasItsText() {
        val all = Licence.parse(File(assets, "legal/index.json").readText())
        assertTrue(all.size >= 30)
        for (l in all) assertTrue(l.name, Licence.paragraphs(File(assets, l.file).readText()).isNotEmpty())
        val used = all.map { it.file }.toSet()
        assertEquals("texts nothing refers to", emptyList<String>(), File(assets, "legal").list()!!.filter { it.endsWith(".txt") && "legal/$it" !in used })
    }

    /** `libporthub_classes.so` and `libporthub_pad.so` are PortHub's own code only. */
    @Test fun everyNativeLibraryIsInTheNotices() {
        val own = setOf("libporthub_classes.so")
        val missing = File("src/main/jniLibs/arm64-v8a").list()!!.filter { it !in own && it !in notices }
        assertEquals(emptyList<String>(), missing)
    }
}
