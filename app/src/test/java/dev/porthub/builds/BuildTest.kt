package dev.porthub.builds

import dev.porthub.ports.DataPlacer
import dev.porthub.ports.DataSpec
import dev.porthub.ports.RecipeRepository
import dev.porthub.store.BuildRecords
import dev.porthub.store.LibraryGame
import dev.porthub.store.Store
import kotlinx.serialization.json.Json
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder

class BuildTest {
    @get:Rule val tmp = TemporaryFolder()

    private val steam = StoreProductRef(Store.STEAM, "274520")
    private val request = BuildRequest(steam, Platform.LINUX, "64", "public", listOf(274523))

    private fun file(root: File, rel: String, text: String = rel) = File(root, rel).apply { parentFile!!.mkdirs(); writeText(text) }
    private fun file(root: File, rel: String, bytes: ByteArray) = File(root, rel).apply { parentFile!!.mkdirs(); writeBytes(bytes) }
    private fun entry(root: File, rel: String) = File(root, rel).let { FileEntry(rel, it.length(), BuildCheck.hash(it, "sha1")!!) }
    private fun record(files: List<FileEntry>, r: BuildRequest = request, account: String? = "me") =
        BuildRecord.of(r, StoreBuild(manifests = mapOf("274523" to "1"), files = files), account)

    // ---------------------------------------------------------------- models

    @Test fun aRecordSurvivesSaving() {
        val r = record(listOf(FileEntry("a/b.txt", 3, "sha1:00")))
        assertEquals(r, Json.decodeFromString(BuildRecord.serializer(), Json.encodeToString(BuildRecord.serializer(), r)))
        val store = BuildRecords(tmp.newFolder())
        store.write("EPIC:a/b?c", r)
        assertEquals(r, store.read("EPIC:a/b?c"))
    }

    @Test fun anUnreadableRecordIsNoRecord() {
        val dir = tmp.newFolder()
        File(dir, "STEAM%3A1.json").writeText("{\"request\":")
        assertNull(BuildRecords(dir).read("STEAM:1"))
    }

    @Test fun theSameNumberInTwoStoresIsTwoProducts() {
        val gog = request.copy(product = StoreProductRef(Store.GOG, "274520"))
        assertNotEquals(request.selection, gog.selection)
        assertNotNull(BuildCheck.mismatch(record(emptyList()), gog, "me"))
    }

    @Test fun anotherVersionIsAnotherDownload() {
        assertEquals("a download from before versions could be chosen still counts", "STEAM|274520|||LINUX|64|public|274523|", request.selection)
        assertNotEquals(request.selection, request.copy(version = "1.1.8").selection)
        assertNotNull(BuildCheck.mismatch(record(emptyList()), request.copy(version = "1.1.8"), "me"))
    }

    @Test fun epicProductsNeedAllTheirIds() {
        fun epic(ns: String) = LibraryGame(Store.EPIC, "App", "Game", meta = mapOf("namespace" to ns, "catalogItemId" to "c")).product
        assertNotEquals(BuildRequest(epic("one")).selection, BuildRequest(epic("two")).selection)
    }

    @Test fun theFingerprintFollowsContentNotOrder() {
        val a = FileEntry("a", 4, "sha1:01"); val b = FileEntry("b", 4, "sha1:02")
        assertEquals(record(listOf(a, b)).fingerprint, record(listOf(b, a)).fingerprint)
        assertNotEquals(record(listOf(a, b)).fingerprint, record(listOf(a, b.copy(hash = "sha1:03"))).fingerprint)
        assertNotEquals(record(listOf(a)).fingerprint, record(listOf(a), request.copy(platform = Platform.WINDOWS)).fingerprint)
    }

    // ----------------------------------------------------------------- reuse

    @Test fun aDownloadIsReusedOnlyForTheSameBuildAndAccount() {
        val r = record(emptyList())
        assertNull(BuildCheck.mismatch(r, request, "me"))
        assertNull(BuildCheck.mismatch(r, request.copy(depots = listOf(274523, 274523)), "me"))
        assertTrue("Windows" in BuildCheck.mismatch(r, request.copy(platform = Platform.WINDOWS), "me")!!)
        assertTrue("beta" in BuildCheck.mismatch(r, request.copy(branch = "beta"), "me")!!)
        assertNotNull(BuildCheck.mismatch(r, request.copy(depots = listOf(1)), "me"))
        assertTrue("account" in BuildCheck.mismatch(r, request, "you")!!)
        assertNull("signed out", BuildCheck.mismatch(r, request, null))
    }

    @Test fun sameSizeDifferentContentIsFoundByReadingIt() {
        val dir = tmp.newFolder()
        file(dir, "Managed/Assembly-CSharp.dll", "good")
        val list = listOf(entry(dir, "Managed/Assembly-CSharp.dll"))
        file(dir, "Managed/Assembly-CSharp.dll", "evil")
        assertTrue(BuildCheck.damaged(list, contents = false) { File(dir, it) }.isEmpty())
        assertEquals(listOf("Managed/Assembly-CSharp.dll"), BuildCheck.damaged(list, contents = true) { File(dir, it) })
    }

    @Test fun missingAndShortFilesAreFound() {
        val dir = tmp.newFolder()
        file(dir, "dlc/extra.pak", "1234"); file(dir, "main.pak", "1234")
        val list = listOf(entry(dir, "dlc/extra.pak"), entry(dir, "main.pak"), FileEntry("empty.txt", 0))
        File(dir, "dlc/extra.pak").delete(); file(dir, "main.pak", "12")
        assertEquals(listOf("dlc/extra.pak", "main.pak"), BuildCheck.damaged(list, contents = false) { File(dir, it) })
    }

    @Test fun onlyFilesTheStoreNoLongerListsAreStale() {
        val dir = tmp.newFolder()
        listOf("Game.exe", "old/level.dat", ".DepotDownloader/depot.config").forEach { file(dir, it) }
        assertEquals(listOf("old/level.dat"), BuildCheck.stale(dir, listOf(FileEntry("game.EXE", 8)))
            .map { it.relativeTo(dir).invariantSeparatorsPath })
    }

    // ----------------------------------------------------------------- paths

    @Test fun pathsOutsideTheGameAreRefused() {
        assertEquals("Data/a.txt", BuildPaths.normalize("\\Data\\.\\a.txt"))
        for (bad in listOf("../x", "a/../../x", "..\\x", "C:\\x", "c:x", "", "/", "a\u0000b")) {
            assertThrows(bad, IOException::class.java) { BuildPaths.normalize(bad) }
        }
    }

    @Test fun namesThatDifferOnlyInCaseMustBeTheSameFile() {
        fun unique(vararg p: Pair<String, String>) = BuildPaths.unique(p.toList(), { it.first }, { it.second })
        assertEquals(1, unique("Data/a" to "1", "data/A" to "1").size)
        assertThrows(IOException::class.java) { unique("Data/a" to "1", "data/A" to "2") }
    }

    @Test fun onlyGogsOwnNotesMayDiffer() {
        assertTrue(BuildPaths.isGogNote("goggame-1207658877.info"))
        assertFalse(BuildPaths.isGogNote("Data/goggame-1.info"))
        assertFalse(BuildPaths.isGogNote("SE1_00.gro"))
    }

    @Test fun aRequiredFolderCountsAsThere() {
        val dl = tmp.newFolder()
        file(dl, "Singularity/Binaries/game.exe")
        val spec = DataSpec(mode = "shared", target = "x", requiredFiles = listOf("Binaries", "RvGame"))
        assertEquals(listOf("RvGame"), DataPlacer.planFiles(dl, spec).missing)
    }

    @Test fun twoPossibleGameFoldersAreRefused() {
        val dl = tmp.newFolder()
        file(dl, "one/GEODATA/a.dat"); file(dl, "two/geodata/a.dat")
        val e = assertThrows(WrongBuildException::class.java) {
            DataPlacer.planFiles(dl, DataSpec(mode = "shared", target = "x", rootMarker = "GEODATA"))
        }
        assertTrue("one, two" in e.message!!)
    }

    // ------------------------------------------------------------- inspector

    private fun le(size: Int, fill: ByteBuffer.() -> Unit) = ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN).apply(fill).array()
    private val pe = le(256) { putShort(0, 0x5A4D); putInt(0x3C, 128); putInt(128, 0x4550); putShort(132, 0x8664.toShort()) }
    private val elf = le(64) { putInt(0, 0x464C457F); putShort(18, 62) }
    private val arm64Mac = le(64) { putInt(0, 0xFEEDFACF.toInt()); putInt(4, 0x0100000C) }

    @Test fun programsAreKnownByTheirHeaders() {
        val dir = tmp.newFolder()
        assertEquals(Executable(Platform.WINDOWS, setOf("x86_64")), BuildInspector.executable(file(dir, "a", pe)))
        assertEquals(Executable(Platform.LINUX, setOf("x86_64")), BuildInspector.executable(file(dir, "b", elf)))
        assertEquals(Executable(Platform.MACOS, setOf("arm64")), BuildInspector.executable(file(dir, "c", arm64Mac)))
        val fat = ByteBuffer.allocate(64).apply { putInt(0xCAFEBABE.toInt()); putInt(2); putInt(8, 0x01000007); putInt(28, 0x0100000C) }.array()
        assertEquals(setOf("x86_64", "arm64"), BuildInspector.executable(file(dir, "d", fat))!!.archs)
        val javaClass = ByteBuffer.allocate(64).apply { putInt(0xCAFEBABE.toInt()); putInt(52) }.array()
        for (other in listOf(javaClass, "MZ".toByteArray(), "MZ".toByteArray() + ByteArray(100), ByteArray(0), "plain text, nothing else".toByteArray())) {
            assertNull(BuildInspector.executable(file(dir, "e", other)))
        }
    }

    @Test fun theWrongSystemsBuildIsRefused() {
        val win = tmp.newFolder().also { file(it, "Darkwood.exe", pe) }
        val e = assertThrows(WrongBuildException::class.java) { BuildCheck.requirePlatform(BuildInspector.inspect(win), request, "Darkwood") }
        assertTrue(e.message!!, "Windows build" in e.message!! && "the Linux build" in e.message!!)
        // Linux builds of .NET games hold Windows libraries; data-only downloads hold no programs.
        val linux = tmp.newFolder().also { file(it, "Darkwood.x86_64", elf); file(it, "Managed/a.dll", pe) }
        BuildCheck.requirePlatform(BuildInspector.inspect(linux), request, "Darkwood")
        BuildCheck.requirePlatform(BuildInspector.inspect(tmp.newFolder()), request, "Darkwood")
    }

    private fun unity(version: String, backend: String, name: String = "globalgamemanagers") = tmp.newFolder().also {
        file(it, "sub/Game_Data/$name", ByteArray(48) + "$version\u0000".toByteArray()); File(it, "sub/Game_Data/$backend").mkdirs()
    }

    @Test fun theUnityVersionAndBackendMustMatch() {
        val mono = BuildInspector.inspect(unity("2021.3.30f1", "Managed"), "Game_Data")
        assertEquals("2021.3.30f1", mono.unity)
        BuildCheck.requireUnity(mono, "2021.3.30f1", il2cpp = false, "Game")
        val e = assertThrows(WrongBuildException::class.java) { BuildCheck.requireUnity(mono, "2021.3.45f2", false, "Game") }
        assertTrue("2021.3.30f1" in e.message!! && "2021.3.45f2" in e.message!!)
        assertThrows(WrongBuildException::class.java) { BuildCheck.requireUnity(mono, "2021.3.30f1", true, "Game") }
        val packed = BuildInspector.inspect(unity("2020.3.17f1", "il2cpp_data", "data.unity3d"), "Game_Data")
        BuildCheck.requireUnity(packed, "2020.3.17f1", il2cpp = true, "Game")
    }

    @Test fun switchingVersionsRemovesOnlyTheOtherOnesUntouchedFiles() {
        val dir = tmp.newFolder("game"); file(tmp.root, "outside.txt")
        val names = listOf("both.dll", "Old.dll", "changed.cfg", "../outside.txt")
        for (n in names.take(3)) file(dir, n)
        val before = names.map { FileEntry(it, File(dir, it).length()) }
        file(dir, "changed.cfg", "the player's own settings"); file(dir, "save.dat")
        assertEquals(listOf("Old.dll"), BuildCheck.leftBehind(dir, before, listOf(FileEntry("Both.dll", 1))).map { it.name })
    }

    // -------------------------------------------------------------- variants

    @Test fun aDownloadMustBeExactlyOneKnownBuild() {
        val dir = tmp.newFolder().also { file(it, "game.dll", "v1") }
        val v1 = BuildVariant("v1", platform = Platform.LINUX, fingerprints = mapOf("game.dll" to BuildCheck.hash(File(dir, "game.dll"), "sha256")!!))
        val v2 = v1.copy(id = "v2", fingerprints = mapOf("game.dll" to "sha256:00"))
        val found = BuildInspection(setOf(Platform.LINUX))
        fun match(vararg v: BuildVariant) = BuildCheck.match(v.toList(), record(emptyList()), found, { File(dir, it) }, "Game").id
        assertEquals("v1", match(v1, v2))
        assertThrows(WrongBuildException::class.java) { match(v2) }
        assertThrows(WrongBuildException::class.java) { match(v1, v1.copy(id = "copy")) }
        assertThrows(WrongBuildException::class.java) { match(v1.copy(stores = listOf(Store.GOG))) }
        assertThrows(WrongBuildException::class.java) { match(v1.copy(requiredFiles = listOf("dlc.pak"))) }
    }

    // --------------------------------------------------------------- recipes

    private val recipes = RecipeRepository.parse(File("src/main/assets/recipes.json").readText())

    @Test fun everyBundledRecipeAsksForAKnownSystem() {
        for (r in recipes) assertNotNull(r.id, Platform.of(r.steam.os))
        val r = recipes.single { it.id == "darkwood-unity" }
        assertEquals(request, r.buildRequest(LibraryGame(Store.STEAM, "274520", "Darkwood"), "public"))
        assertEquals("steam:274520", r.gameId)
    }

    @Test fun windowsStoresSayWhenAPortNeedsAnotherSystemsBuild() {
        val repo = RecipeRepository(recipes)
        val epic = repo.forGame(LibraryGame(Store.EPIC, "1", "Darkwood")).single { it.id == "darkwood-unity" }
        assertTrue("Linux" in epic.unavailable!!)
        val gog = LibraryGame(Store.GOG, "1", "Darkwood")
        val onGog = repo.forGame(gog).single { it.id == "darkwood-unity" }
        assertNull(onGog.unavailable)
        assertEquals(Platform.LINUX, onGog.buildRequest(gog, "public").platform)
        assertNull(repo.forGame(LibraryGame(Store.STEAM, "274520", "Darkwood")).single { it.id == "darkwood-unity" }.unavailable)
        assertFalse(repo.forGame(LibraryGame(Store.GOG, "2", "FTL: Faster Than Light")).any { it.unavailable?.contains("Linux") == true })
    }
}
