package dev.porthub.ports

import dev.porthub.device.DriverPolicy
import org.junit.Assert.*
import org.junit.Test

class FfxTest {
    @Test fun signatureAndAndroidVersionMustMatch() {
        val pin = "ab".repeat(32)
        val other = "12".repeat(32)
        val ffx = OwnApp.Ffx
        assertTrue(ffx.acceptsHost(31, pin, listOf(pin)))
        assertFalse(ffx.acceptsHost(30, pin, listOf(pin)))
        assertFalse(ffx.acceptsHost(33, pin, listOf(other)))
        assertFalse(ffx.acceptsHost(33, pin, listOf(pin, other)))
        assertFalse(ffx.acceptsHost(33, "", emptyList()))
        assertFalse(ffx.acceptsHost(33, "", listOf("")))
    }

    @Test fun ownAppIdentity() {
        val ffx = OwnApp.Ffx
        val r = Recipe(ffx.recipe, name = ffx.game, apk = ApkSource(packageName = ffx.packageName), data = DataSpec("private"))
        assertFalse(ffx in OwnApp.all)
        assertSame(ffx, OwnApp.of(r))
        assertSame(ffx, OwnApp.of(359870))
        assertNull(OwnApp.of(r.copy(data = DataSpec("shared"))))
        val qa = dev.porthub.BuildConfig.APPLICATION_ID == "dev.porthub.rp5qa"
        assertEquals(if (qa) "dev.porthub.ffxrunner" else "dev.porthub.ffxrunner.release", ffx.packageName)
        assertEquals(if (qa) "ffx-hd-qa" else "ffx-hd", ffx.recipe)
        assertTrue(ffx.driver)
        assertFalse(ffx.readsZip)
    }
    @Test fun steamSetupUsesOnlyTheFirstGame() {
        val app = OwnApp.Ffx
        val r = app.entry
        val game = app.library()
        assertEquals(r, RecipeRepository(listOf(r)).forGame(game).single())
        assertEquals(359870, r.steamCheck)
        assertTrue(r.experimental && r.automatic && !r.verified)
        val saves = requireNotNull(r.saves)
        assertEquals("PortHub/Final Fantasy X/Saves", saves.target)
        assertEquals("%WinMyDocuments%SQUARE ENIX/FINAL FANTASY X&X-2 HD Remaster/FINAL FANTASY X/", saves.cloud)
        assertFalse(saves.upload || saves.gogUpload)
        assertNull(saves.gog)
        assertEquals(app.packageName, r.touchPackage)
        val options = requireNotNull(r.settings).options
        assertEquals(listOf("porthub_shadows", "porthub_fxaa"), options.map { it.id })
        for (o in options) {
            assertTrue(o.valid)
            assertTrue(o.choices.single { it.value == o.default }.flags.isEmpty())
            assertEquals(mapOf(o.id to true), o.choices.single { it.value == "on" }.flags)
            assertEquals(mapOf(o.id to false), o.choices.single { it.value == "off" }.flags)
        }
        assertEquals(dev.porthub.providers.EmbedProvider, dev.porthub.providers.Providers.of(r))
        val globs = r.buildRequest(game, "public").files.map(DataPlacer::globToRegex)
        fun matches(name: String) = globs.any { it.matches(name) }
        for (name in app.required + "magicFiles/FFX/sub/file") assertTrue(name, matches(name))
        for (name in listOf("FFX-2.exe", "data/FFX-2_Data.vbf", "magicFiles/FFX-2/sub/file", "other.dll"))
            assertFalse(name, matches(name))
        assertNull(r.copy(steamAppIds = listOf(1)).steamCheck)
        assertNull(OwnApp.Dishonored.steamActivity)
    }
    @Test fun launchOnlyOverridesTheGraphicsOptionsSelected() {
        val recipe = OwnApp.Ffx.entry
        val store = object : GameSettings.Store {
            private val saved = mutableMapOf<String, String?>()
            override fun get(key: String) = saved[key]
            override fun put(values: Map<String, String?>) { saved.putAll(values) }
        }
        val settings = GameSettings(store)
        val options = requireNotNull(recipe.settings).usable(recipe)
        fun flags() = mutableMapOf<String, Boolean>().also { settings.apply(recipe, mutableMapOf(), it) }
        assertTrue(flags().isEmpty())
        settings.set(recipe, options.first(), "off")
        assertEquals(mapOf("porthub_shadows" to false), flags())
        settings.set(recipe, options.last(), "on")
        assertEquals(mapOf("porthub_shadows" to false, "porthub_fxaa" to true), flags())
        settings.reset(recipe)
        assertTrue(flags().isEmpty())
    }

    @Test fun sharedSlotsRejectChangesAndUnrelatedFiles() {
        val dir = java.nio.file.Files.createTempDirectory("slot-test").toFile()
        try {
            val store = SharedSlots(dir, OwnApp.Ffx.saveSlots)
            val slot = "ffx_000"
            val original = ByteArray(26880) { 1 }
            val changed = ByteArray(26880) { 2 }
            assertNull(store.read(slot))
            store.replace(slot, null, original)
            assertArrayEquals(original, store.read(slot))
            assertTrue(runCatching { store.replace(slot, null, changed) }.isFailure)
            assertTrue(runCatching { store.replace(slot, original, ByteArray(12)) }.isFailure)
            assertArrayEquals(original, store.read(slot))
            store.replace(slot, original, changed)
            assertTrue(runCatching { store.replace(slot, original, original) }.isFailure)
            assertArrayEquals(changed, store.read(slot))
            for (n in listOf("../ffx_000", "ffx_999", "ffx2_000", "GameSetting.ini", "ffx_001.tmp")) {
                assertTrue(n, runCatching { store.read(n) }.isFailure)
            }
            dir.resolve("GameSetting.ini").writeText("keep")
            assertEquals(listOf(slot), store.names().toList())
            dir.resolve(slot).writeBytes(ByteArray(12))
            assertTrue(runCatching { store.read(slot) }.isFailure)
            assertTrue(runCatching { store.replace(slot, null, original) }.isFailure)
            assertEquals(12L, dir.resolve(slot).length())
            assertEquals(2, dir.listFiles()!!.size)
        } finally { dir.deleteRecursively() }
    }

    @Test fun useTestedDriverOrSystem() {
        assertTrue(OwnApp.Ffx.needsFallback("Adreno (TM) 650", "1.1.128"))
        assertTrue(OwnApp.Ffx.needsFallback("Adreno 650", "1.2"))
        assertFalse(OwnApp.Ffx.needsFallback("Adreno 650", "1.3"))
        assertFalse(OwnApp.Ffx.needsFallback("Mali-G610", "1.1"))
        assertFalse(OwnApp.Ffx.needsFallback("Xclipse 920", "1.2"))
        assertFalse(OwnApp.Ffx.needsFallback(null, null))
        fun choose(game: String?, global: String?) =
            DriverPolicy.choose({ it in setOf("tested", "tested2") }, perGame = game, global = global)
        assertEquals("tested", choose(null, "tested"))
        assertEquals("tested2", choose("tested2", "tested"))
        assertEquals("tested", choose("broken", "tested"))
        assertEquals(DriverPolicy.SYSTEM, choose(DriverPolicy.SYSTEM, "tested"))
        assertEquals(DriverPolicy.SYSTEM, choose("broken", null))
    }
}
