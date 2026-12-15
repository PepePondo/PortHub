package dev.porthub.saves

import dev.porthub.ports.SaveSpec
import dev.porthub.steam.SteamCloudSaves.CloudFile
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.security.MessageDigest

class SaveSyncTest {
    @get:Rule val tmp = TemporaryFolder()

    private class FakeCloud : CloudTransport {
        val files = LinkedHashMap<String, Pair<ByteArray, Long>>()
        var uploads = 0
        var takeOnly = Int.MAX_VALUE
        var corrupt = false
        var beforeList: (Int) -> Unit = {}
        private var lists = 0
        fun put(path: String, text: String, time: Long = 1000) { files["%Root%$path"] = text.toByteArray() to time }
        fun text(path: String) = files["%Root%$path"]?.first?.decodeToString()
        override suspend fun list(appId: Int): List<CloudFile> {
            beforeList(++lists)
            return files.map { (p, f) -> CloudFile(p, p, f.first.size, f.second, MessageDigest.getInstance("SHA-1").digest(f.first)) }
        }
        override suspend fun download(appId: Int, file: CloudFile, dest: File) {
            dest.writeBytes(files.getValue(file.path).first.let { if (corrupt) ByteArray(it.size) else it })
        }
        override suspend fun upload(appId: Int, files: Map<CloudFile, File>, onProgress: (String) -> Unit) {
            uploads++
            files.entries.take(takeOnly).forEach { (c, f) -> this.files[c.path] = f.readBytes() to 2000L }
            if (takeOnly < files.size) throw IOException("connection lost")
        }
    }

    private val cloud = FakeCloud()
    private lateinit var root: File
    private lateinit var backups: File
    private lateinit var state: File
    private var asked = 0

    @Before fun folders() { root = tmp.newFolder("saves"); backups = File(tmp.root, "backups"); state = File(tmp.root, "state/a.json") }

    private fun engine(upload: Boolean = true) =
        SaveSync(cloud, 1, SaveSpec("%Root%", "x", listOf("logs/"), upload), root, backups, state, File(tmp.root, "staging"))

    private fun sync(answer: Side? = null, upload: Boolean = true, want: Side? = null, safe: () -> Unit = {}) =
        runBlocking { engine(upload).sync(want, { asked++; answer }, { safe() }, {}) }

    private fun device(path: String, text: String) = File(root, path).apply { parentFile?.mkdirs(); writeText(text) }
    private fun backup(side: String) = backups.listFiles().orEmpty().single { side in it.name }

    @Test fun firstSyncOntoAnEmptyDeviceDownloadsWithoutAsking() {
        cloud.put("a.sav", "one"); cloud.put("sub/b.sav", "two"); cloud.put("logs/x", "log")
        assertEquals(Side.CLOUD, sync()!!.from)
        assertEquals("two", File(root, "sub/b.sav").readText())
        assertFalse(File(root, "logs").exists())
        assertEquals(0, asked)
        assertNull(sync()!!.from)
    }

    @Test fun differentCopiesThatWereNeverSyncedAsk() {
        cloud.put("a.sav", "pc!"); device("a.sav", "dev") // same size
        assertNull(sync(answer = null))
        assertEquals("dev", File(root, "a.sav").readText()); assertEquals("pc!", cloud.text("a.sav"))
        assertEquals(1, asked)
    }

    @Test fun onlyTheSideThatChangedIsCopiedWhateverTheClocksSay() {
        cloud.put("a.sav", "one"); sync()
        device("a.sav", "two").setLastModified(1) // far older than the cloud's time
        assertEquals(Side.DEVICE, sync()!!.from)
        assertEquals("two", cloud.text("a.sav")); assertEquals("one", File(backup("Steam Cloud"), "a.sav").readText())
        cloud.put("a.sav", "thr", time = 1)
        assertEquals(Side.CLOUD, sync()!!.from)
        assertEquals("thr", File(root, "a.sav").readText()); assertEquals("two", File(backup("device"), "a.sav").readText())
        assertEquals(0, asked)
    }

    @Test fun changesOnBothSidesAskEvenInDifferentFiles() {
        cloud.put("a.sav", "a1"); cloud.put("b.sav", "b1"); sync()
        device("a.sav", "a2"); cloud.put("b.sav", "b2")
        assertNull(sync(answer = null)); assertEquals(1, asked)
        assertEquals(Side.CLOUD, sync(answer = Side.CLOUD)!!.from)
        assertEquals("a1", File(root, "a.sav").readText()); assertEquals("b2", File(root, "b.sav").readText())
        assertEquals("a2", File(backup("device"), "a.sav").readText())
    }

    @Test fun nothingIsSentWhileUploadsAreOff() {
        cloud.put("a.sav", "one"); sync(upload = false)
        device("a.sav", "two")
        assertThrows(IOException::class.java) { sync(upload = false) }
        assertEquals(0, cloud.uploads); assertEquals("one", cloud.text("a.sav")); assertEquals("two", File(root, "a.sav").readText())
    }

    @Test fun aDeletionIsNeverPassedOn() {
        cloud.put("a.sav", "a"); cloud.put("b.sav", "b"); sync()
        cloud.files.remove("%Root%b.sav")
        assertEquals(1, sync()!!.goneFromCloud); assertEquals("b", File(root, "b.sav").readText())
        File(root, "a.sav").delete()
        assertEquals(Side.CLOUD, sync()!!.from); assertEquals("a", File(root, "a.sav").readText())
        assertEquals(0, cloud.uploads)
    }

    @Test fun aPartUploadIsReportedAndFinishedNextTime() {
        cloud.put("a.sav", "a1"); cloud.put("b.sav", "b1"); sync()
        device("a.sav", "a2"); device("b.sav", "b2"); cloud.takeOnly = 1
        val e = assertThrows(IOException::class.java) { sync() }
        assertTrue(e.message!!, "1 of 2" in e.message!!)
        cloud.takeOnly = Int.MAX_VALUE
        val r = sync()!!
        assertEquals(Side.DEVICE, r.from); assertEquals(1, r.files); assertEquals("b2", cloud.text("b.sav")); assertEquals(0, asked)
    }

    @Test fun aChangeInTheCloudMeanwhileStopsIt() {
        cloud.put("a.sav", "one"); sync()
        device("a.sav", "two")
        var n = 0
        cloud.beforeList = { if (++n == 2) cloud.put("a.sav", "pc2") }
        assertThrows(IOException::class.java) { sync() }
        assertEquals(0, cloud.uploads); assertEquals("pc2", cloud.text("a.sav")); assertEquals("two", File(root, "a.sav").readText())
        assertFalse(backups.exists())
    }

    @Test fun damagedDownloadsAndOpenGamesChangeNothing() {
        cloud.put("a.sav", "one"); sync()
        cloud.put("a.sav", "two"); cloud.corrupt = true
        assertThrows(IOException::class.java) { sync() }
        cloud.corrupt = false
        assertThrows(IOException::class.java) { sync { throw IOException("open") } }
        assertEquals("one", File(root, "a.sav").readText())
    }

    private fun sync(safe: () -> Unit) = sync(null, true, null, safe)

    private fun cutOff(nowOnDevice: String) {
        cloud.put("a.sav", "one"); sync()
        val old = File(backups, "cut").apply { mkdirs() }; File(old, "a.sav").writeText("one")
        val sha = MessageDigest.getInstance("SHA-1").digest("new".toByteArray()).joinToString("") { "%02x".format(it) }
        device("a.sav", nowOnDevice); device("b.sav", "new")
        val s = engine().read().copy(pending = PendingDownload(old.path, listOf("a.sav"), listOf("b.sav"), mapOf("a.sav" to sha, "b.sav" to sha)))
        state.writeText(dev.porthub.ports.PortJson.encodeToString(SyncState.serializer(), s))
    }

    @Test fun aCutOffDownloadIsUndone() {
        cutOff("new"); assertNull(sync()!!.from)
        assertEquals("one", File(root, "a.sav").readText()); assertFalse(File(root, "b.sav").exists())
    }

    @Test fun savesPlayedAfterACutOffDownloadAreLeftAlone() {
        cutOff("played"); sync()
        assertEquals("played", cloud.text("a.sav")); assertEquals("played", File(root, "a.sav").readText())
    }

    @Test fun aBackupCanBeRestoredAndTheCurrentSavesAreKept() {
        cloud.put("a.sav", "one"); sync(); cloud.put("a.sav", "two"); sync()
        val old = backup("device")
        val kept = runBlocking { engine().restore(old) {} }
        assertEquals("one", File(root, "a.sav").readText()); assertEquals("two", File(kept!!, "a.sav").readText())
        assertThrows(IOException::class.java) { runBlocking { engine().restore(root) {} } }
    }

    @Test fun anUnreadableRecordStopsInsteadOfGuessing() {
        cloud.put("a.sav", "one"); state.parentFile!!.mkdirs(); state.writeText("{broken")
        assertThrows(IOException::class.java) { sync() }
        assertFalse(File(root, "a.sav").exists())
    }

    @Test fun askingForOneDirectionStillWarnsBeforeReplacingTheChangedCopy() {
        cloud.put("a.sav", "one"); sync(); device("a.sav", "two")
        assertNull(sync(answer = null, want = Side.CLOUD)); assertEquals(1, asked)
        assertEquals("two", File(root, "a.sav").readText())
        assertEquals(Side.CLOUD, sync(answer = Side.CLOUD, want = Side.CLOUD)!!.from)
        assertEquals("one", File(root, "a.sav").readText()); assertEquals("two", File(backup("device"), "a.sav").readText())
        device("a.sav", "thr"); assertEquals(Side.DEVICE, sync(want = Side.DEVICE)!!.from); assertEquals(2, asked)
    }

    @Test fun exportedSavesCanBeImportedAgain() {
        cloud.put("s/a.sav", "one"); sync()
        device("s/new.sav", "slot"); device("game/data.bin", "not a save")
        val zip = File(tmp.root, "x.zip")
        assertEquals(2, runBlocking { engine().export(zip) {} })
        device("s/a.sav", "two")
        val kept = runBlocking { zip.inputStream().use { engine().import(it) {} } }
        assertEquals("one", File(root, "s/a.sav").readText()); assertEquals("two", File(kept!!, "s/a.sav").readText())
        assertEquals(0, cloud.uploads)
    }

    @Test fun badZipsChangeNothing() {
        device("a.sav", "one")
        fun zip(name: String) = java.io.ByteArrayOutputStream().also { o ->
            java.util.zip.ZipOutputStream(o).use { it.putNextEntry(java.util.zip.ZipEntry(name)); it.write(1) }
        }.toByteArray()
        for (bytes in listOf(zip("../evil"), zip("C:/evil"), "no zip".toByteArray())) {
            assertThrows(Exception::class.java) { runBlocking { engine().import(bytes.inputStream()) {} } }
        }
        assertEquals(listOf("a.sav"), root.list()!!.toList()); assertFalse(File(tmp.root, "evil").exists())
    }

    @Test fun aSaveWrittenMomentsAgoIsNoticed() {
        val f = device("a.sav", "one")
        assertTrue(engine().justWritten())
        f.setLastModified(System.currentTimeMillis() - 60_000)
        assertFalse(engine().justWritten())
        device("logs/x", "log")
        assertFalse(engine().justWritten())
    }
}
