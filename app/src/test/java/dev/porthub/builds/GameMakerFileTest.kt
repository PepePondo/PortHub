package dev.porthub.builds

import dev.porthub.vault.Listing
import dev.porthub.vault.SourceFile
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder

class GameMakerFileTest {
    @get:Rule val tmp = TemporaryFolder()

    @Test fun `tells bytecode from a compiled game`() {
        val vm = GameMakerFile.read(file(data("Some Game", true)))!!
        assertEquals(GameMakerBuild("Some Game", "2.0.0.0", 17, compiled = false), vm)
        assertEquals(true, GameMakerFile.read(file(data("Some Game", false)))!!.compiled)
        assertEquals("an empty part", true, GameMakerFile.read(file(data("Some Game", null)))!!.compiled)
        // Cut off before the code: not known, so nothing is refused for it.
        assertNull(GameMakerFile.read(file(data("Some Game", true).copyOf(160)))!!.compiled)
        for (other in listOf(ByteArray(0), ByteArray(300), "FORMxxxxTEXT and more".toByteArray())) assertNull(GameMakerFile.read(file(other)))
    }

    @Test fun `a runner refuses a compiled game and says why`() {
        val dir = tmp.newFolder()
        File(dir, "data.win").writeBytes(data("Some Game", false))
        val e = assertThrows(WrongBuildException::class.java) { BuildCheck.requireBytecode(BuildInspector.inspect(dir), "Some Game") }
        assertTrue(e.message, "YYC" in e.message!!)
        File(dir, "data.win").writeBytes(data("Some Game", true))
        BuildCheck.requireBytecode(BuildInspector.inspect(dir), "Some Game")
        BuildCheck.requireBytecode(BuildInspector.inspect(tmp.newFolder()), "Some Game")
    }

    @Test fun `reads a picked file forwards without opening it again`() {
        val content = ByteArray(200_000) { (it * 31).toByte() }
        var opened = 0
        val listing = Listing(emptyList(), { opened++; ByteArrayInputStream(content) })
        val f = SourceFile("a", content.size.toLong(), 0)
        fun same(at: Int, n: Int) = assertArrayEquals(content.copyOfRange(at, minOf(content.size, at + n)), listing.read(f, at.toLong(), n))
        same(0, 128); same(128, 8); same(150_000, 8); same(199_990, 100)
        assertEquals(1, opened)
        same(5, 10); same(SourceFile("b", 1, 0).size.toInt() + 20, 4)
        assertEquals(2, opened)
        assertEquals(0, listing.read(f, 900_000, 4).size)
        same(0, 4)
        listing.close()
    }

    /** Games on this PC, when GAMEMAKER_GAMES lists their data.win files as path=vm or path=yyc, one per line of that file. */
    @Test fun `agrees about real games`() {
        val list = System.getenv("GAMEMAKER_GAMES")?.let(::File)?.takeIf { it.isFile }
        assumeTrue(list != null)
        for (line in list!!.readLines().filter { '=' in it }) {
            val b = GameMakerFile.read(File(line.substringBeforeLast('=')))
            assertEquals(line, line.endsWith("=yyc"), b!!.compiled)
            println("$b")
        }
    }

    @Test fun `names the functions of a game without its own scripts, reading forwards only`() {
        // More text than one read holds, so names lie across the edges.
        val many = (1..9000).map { "function_number_$it" }
        val bytes = withFunctions(listOf("scr_jump"), many + listOf("scr_jump", "gml_Script_x", "@@Other@@", "draw_text"))
        var reached = 0L
        val named = GameMakerFile.functions { at, size ->
            assertTrue("goes back from $reached to $at", at >= reached || at == 0L)
            val end = minOf(at + size, bytes.size.toLong())
            // The start is read once on its own, and the parts after it again from their beginning.
            if (at > 0) reached = end
            if (at >= bytes.size) ByteArray(0) else bytes.copyOfRange(at.toInt(), end.toInt())
        }
        assertEquals((many + "draw_text").toSet(), named)
        assertNull("no code to look at", GameMakerFile.functions(file(data("Some Game", false))))
        assertNull(GameMakerFile.functions(file(ByteArray(300))))
        assertNull("cut off", GameMakerFile.functions(file(bytes.copyOf(400))))
    }

    @Test fun `only what the tested version doesn't name is told`() {
        val runner = GameMakerRunner("r", "draw_text instance_create", mapOf("game" to "steam_init effect_create"))
        val named = setOf("draw_text", "steam_init", "psn_init", "video_open", "layer_script")
        assertEquals(listOf("layer_script", "video_open"), runner.lacking("game", named))
        assertEquals("nothing to compare with", emptyList<String>(), runner.lacking("other", named))
        assertEquals(emptyList<String>(), runner.lacking("game", setOf("draw_text", "effect_create")))
        assertTrue("video_open." in GameMakerRunner.explain(listOf("video_open")))
        assertTrue("a, b, c and 2 more." in GameMakerRunner.explain(listOf("a", "b", "c", "d", "e")))
    }

    @Test fun `the list covers every recipe on our GameMaker player`() {
        val runner = GameMakerRunner.parse(File("src/main/assets/gamemaker_functions.json").readText())
        val recipes = dev.porthub.ports.RecipeRepository.parse(File("src/main/assets/recipes.json").readText()).filter { it.gameMakerRunner }
        assertTrue(recipes.isNotEmpty())
        // A recipe that isn't on it would never warn: run tools/gamemaker_check.py --write with its game.
        for (r in recipes) assertEquals(r.id, listOf("made_up_function"), runner.lacking(r.id, setOf("made_up_function", "draw_text")))
    }

    /** What tools/gamemaker_check.py --json wrote about games on this PC, in the file GAMEMAKER_FUNCTIONS names. */
    @Test fun `names the same functions as the PC tool`() {
        val list = System.getenv("GAMEMAKER_FUNCTIONS")?.let(::File)?.takeIf { it.isFile }
        assumeTrue(list != null)
        for (g in kotlinx.serialization.json.Json.parseToJsonElement(list!!.readText()) as kotlinx.serialization.json.JsonArray) {
            val game = g as kotlinx.serialization.json.JsonObject
            fun text(e: kotlinx.serialization.json.JsonElement?) = (e as kotlinx.serialization.json.JsonPrimitive).content
            val names = (game["functions"] as kotlinx.serialization.json.JsonArray).map(::text).toSet()
            val path = File(text(game["file"])).let { if (it.isAbsolute) it else File(list.parentFile, it.path) }
            assertEquals(path.path, names, GameMakerFile.functions(path))
            println("${path.name}: ${names.size} the same")
        }
    }

    private fun file(bytes: ByteArray) = tmp.newFile().apply { writeBytes(bytes) }

    companion object {
        /** A made-up data.win. [code]: its code is in it, or null for an empty part of that name. */
        fun data(title: String, code: Boolean?): ByteArray {
            val out = ByteArrayOutputStream()
            fun part(name: String, content: ByteArray) {
                out.write(name.toByteArray()); out.write(int(content.size)); out.write(content)
            }
            val head = ByteBuffer.allocate(132).order(ByteOrder.LITTLE_ENDIAN).put(1, 17.toByte()).putInt(44, 2)
            val between = 8 + 40 + when (code) { true -> 8 + 24; null -> 8; false -> 0 }
            head.putInt(100, 8 + 8 + 132 + between + 8 + 4)
            part("GEN8", head.array())
            part("SPRT", ByteArray(40))
            if (code != false) part("CODE", ByteArray(if (code == true) 24 else 0))
            part("STRG", int(title.length) + title.toByteArray())
            return "FORM".toByteArray() + int(out.size()) + out.toByteArray()
        }

        /** A made-up data.win with these [scripts] of its own and code that names [functions]. */
        fun withFunctions(scripts: List<String>, functions: List<String>): ByteArray {
            val names = (scripts + functions).distinct()
            val code = 8 + 132 + 8 + 24
            val scpt = 4 + scripts.size * 12
            val func = 4 + functions.size * 12
            val texts = 8 + code + 8 + scpt + 8 + func + 8
            var at = texts
            val places = names.associateWith { n -> (at + 4).also { at += 4 + n.length } }
            val out = ByteArrayOutputStream()
            fun part(name: String, content: ByteArray) { out.write(name.toByteArray()); out.write(int(content.size)); out.write(content) }
            part("GEN8", ByteBuffer.allocate(132).order(ByteOrder.LITTLE_ENDIAN).put(1, 17.toByte()).array())
            val list = 8 + 8 + 132 + 8
            part("SCPT", ByteBuffer.allocate(scpt).order(ByteOrder.LITTLE_ENDIAN).putInt(scripts.size).apply {
                for (i in scripts.indices) putInt(list + 4 + scripts.size * 4 + i * 8)
                for (n in scripts) { putInt(places.getValue(n)); putInt(0) }
            }.array())
            part("CODE", ByteArray(24))
            part("FUNC", ByteBuffer.allocate(func).order(ByteOrder.LITTLE_ENDIAN).putInt(functions.size).apply { for (n in functions) { putInt(places.getValue(n)); putInt(1); putInt(0) } }.array())
            part("STRG", names.fold(ByteArrayOutputStream()) { b, n -> b.apply { write(int(n.length)); write(n.toByteArray()) } }.toByteArray())
            return "FORM".toByteArray() + int(out.size()) + out.toByteArray()
        }

        private fun int(v: Int) = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(v).array()
    }
}
